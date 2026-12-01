#include "Macro.hpp"

#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <matjson.hpp>

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <map>
#include <sstream>
#include <optional>
#include <string_view>
#include <system_error>
#include <tuple>

using namespace geode::prelude;

namespace mv {

namespace {

    struct RawInput {
        int64_t frame = 0;
        int button = 1;
        bool player2 = false;
        bool down = true;
    };

    struct ParsedFile {
        std::vector<RawInput> inputs;
        double fps = 0.0; // 0 = the file didn't say
    };

    // ------------------------------------------------------------------
    //  JSON  (GDR-style: {"framerate": 240, "inputs": [{"frame", "btn", "2p", "down"}]})
    // ------------------------------------------------------------------

    std::optional<double> numberField(matjson::Value const& obj, std::initializer_list<std::string_view> keys) {
        for (auto key : keys) {
            if (!obj.contains(key)) continue;
            auto const& v = obj[key];
            if (auto n = v.asDouble(); n.isOk()) return n.unwrap();
            if (auto b = v.asBool(); b.isOk()) return b.unwrap() ? 1.0 : 0.0;
        }
        return std::nullopt;
    }

    Result<ParsedFile> parseJson(std::string const& text) {
        auto parsed = matjson::parse(text);
        if (parsed.isErr()) {
            return Err("The file isn't valid JSON.");
        }
        matjson::Value const root = std::move(parsed).unwrap();

        ParsedFile out;
        matjson::Value const* list = nullptr;

        if (root.isArray()) {
            list = &root;
        }
        else if (root.isObject()) {
            if (auto fps = numberField(root, { "framerate", "fps", "tps" })) {
                out.fps = *fps;
            }
            if (root.contains("inputs")) {
                list = &root["inputs"];
            }
        }
        if (!list || !list->isArray()) {
            return Err("Couldn't find an \"inputs\" array in the JSON.");
        }

        for (auto const& item : list->asArray().unwrap()) {
            if (!item.isObject()) continue;

            auto frame = numberField(item, { "frame", "f", "tick" });
            if (!frame) continue;

            RawInput in;
            in.frame = std::max<int64_t>(0, static_cast<int64_t>(*frame));
            in.button = static_cast<int>(numberField(item, { "btn", "button" }).value_or(1.0));
            in.player2 = numberField(item, { "2p", "p2", "player2" }).value_or(0.0) != 0.0;
            in.down = numberField(item, { "down", "pressed", "press" }).value_or(1.0) != 0.0;
            out.inputs.push_back(in);
        }
        return Ok(std::move(out));
    }

    // ------------------------------------------------------------------
    //  Plain text:  "frame, action [, player [, button]]"  +  "fps 240"
    // ------------------------------------------------------------------

    std::string lower(std::string s) {
        for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }

    std::vector<std::string> splitTokens(std::string line) {
        for (auto& c : line) {
            if (c == ',' || c == ';' || c == '|' || c == '=' || c == ':' || c == '\t' || c == '\r') c = ' ';
        }
        std::vector<std::string> out;
        std::istringstream ss(line);
        std::string tok;
        while (ss >> tok) out.push_back(tok);
        return out;
    }

    std::optional<int64_t> toInt(std::string const& s) {
        int64_t v = 0;
        auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
        if (ec != std::errc() || ptr != s.data() + s.size()) return std::nullopt;
        return v;
    }

    // true = press, false = release
    std::optional<bool> toAction(std::string t) {
        t = lower(std::move(t));
        if (t == "1" || t == "down" || t == "press" || t == "pressed" || t == "click" || t == "d" || t == "p" || t == "true") return true;
        if (t == "0" || t == "up" || t == "release" || t == "released" || t == "u" || t == "r" || t == "false") return false;
        return std::nullopt;
    }

    // returns "is player 2?"
    std::optional<bool> toPlayer2(std::string t) {
        t = lower(std::move(t));
        if (t == "1" || t == "p1" || t == "1p") return false;
        if (t == "2" || t == "p2" || t == "2p") return true;
        return std::nullopt;
    }

    std::optional<int> toButton(std::string t) {
        t = lower(std::move(t));
        if (t == "1" || t == "jump" || t == "click") return 1;
        if (t == "2" || t == "left") return 2;
        if (t == "3" || t == "right") return 3;
        return std::nullopt;
    }

    Result<ParsedFile> parseText(std::string const& text) {
        ParsedFile out;
        std::istringstream stream(text);
        std::string line;
        int lineNo = 0;

        while (std::getline(stream, line)) {
            ++lineNo;
            if (auto pos = line.find('#'); pos != std::string::npos) line.erase(pos);
            if (auto pos = line.find("//"); pos != std::string::npos) line.erase(pos);

            auto tokens = splitTokens(line);
            if (tokens.empty()) continue;

            auto head = lower(tokens[0]);
            if (head == "fps" || head == "framerate" || head == "tps") {
                if (tokens.size() < 2) return Err(fmt::format("Line {}: missing a value after \"{}\".", lineNo, tokens[0]));
                out.fps = std::strtod(tokens[1].c_str(), nullptr);
                continue;
            }

            auto frame = toInt(tokens[0]);
            if (!frame) {
                // allow a CSV header row such as "frame,action"
                if (out.inputs.empty() && head == "frame") continue;
                return Err(fmt::format("Line {}: expected a frame number but found \"{}\".", lineNo, tokens[0]));
            }
            if (tokens.size() < 2) {
                return Err(fmt::format("Line {}: missing press/release after the frame number.", lineNo));
            }

            auto down = toAction(tokens[1]);
            if (!down) {
                return Err(fmt::format("Line {}: expected press/release (1/0 or down/up) but found \"{}\".", lineNo, tokens[1]));
            }

            RawInput in;
            in.frame = std::max<int64_t>(0, *frame);
            in.down = *down;

            if (tokens.size() > 2) {
                auto p = toPlayer2(tokens[2]);
                if (!p) return Err(fmt::format("Line {}: player must be 1 or 2, found \"{}\".", lineNo, tokens[2]));
                in.player2 = *p;
            }
            if (tokens.size() > 3) {
                auto b = toButton(tokens[3]);
                if (!b) return Err(fmt::format("Line {}: button must be 1/2/3 or jump/left/right, found \"{}\".", lineNo, tokens[3]));
                in.button = *b;
            }
            out.inputs.push_back(in);
        }
        return Ok(std::move(out));
    }

    // ------------------------------------------------------------------
    //  Raw inputs  ->  lanes of hold segments
    // ------------------------------------------------------------------

    Result<std::shared_ptr<Macro>> buildMacro(ParsedFile parsed, double fallbackFps, std::string name) {
        if (parsed.inputs.empty()) {
            return Err("The macro doesn't contain any inputs.");
        }

        double fps = parsed.fps > 0.0 ? parsed.fps : fallbackFps;
        if (fps <= 0.0) fps = 240.0;

        std::stable_sort(parsed.inputs.begin(), parsed.inputs.end(), [](RawInput const& a, RawInput const& b) {
            return a.frame < b.frame;
        });

        auto macro = std::make_shared<Macro>();
        macro->name = std::move(name);
        macro->fps = fps;

        std::map<std::pair<int, int>, size_t> laneIndex; // (player2, button) -> index into macro->lanes
        std::vector<int64_t> pressedAt;                  // per lane; -1 = button currently up
        int64_t lastFrame = 0;

        for (auto const& in : parsed.inputs) {
            auto key = std::make_pair(in.player2 ? 1 : 0, in.button);
            auto it = laneIndex.find(key);
            if (it == laneIndex.end()) {
                it = laneIndex.emplace(key, macro->lanes.size()).first;
                Lane lane;
                lane.player2 = in.player2;
                lane.button = in.button;
                macro->lanes.push_back(std::move(lane));
                pressedAt.push_back(-1);
            }
            size_t const idx = it->second;
            lastFrame = std::max(lastFrame, in.frame);

            if (in.down) {
                if (pressedAt[idx] < 0) {
                    pressedAt[idx] = in.frame;
                    ++macro->presses;
                }
            }
            else if (pressedAt[idx] >= 0) {
                macro->lanes[idx].segments.push_back({
                    static_cast<double>(pressedAt[idx]) / fps,
                    static_cast<double>(in.frame) / fps
                });
                pressedAt[idx] = -1;
            }
        }

        // anything still held at the end of the file gets closed off
        for (size_t i = 0; i < macro->lanes.size(); ++i) {
            if (pressedAt[i] >= 0) {
                macro->lanes[i].segments.push_back({
                    static_cast<double>(pressedAt[i]) / fps,
                    static_cast<double>(lastFrame + 1) / fps
                });
            }
        }

        // P1 lanes first, then P2; buttons in ascending order
        std::sort(macro->lanes.begin(), macro->lanes.end(), [](Lane const& a, Lane const& b) {
            return std::tie(a.player2, a.button) < std::tie(b.player2, b.button);
        });

        macro->duration = static_cast<double>(lastFrame + 1) / fps;
        return Ok(std::move(macro));
    }

    bool looksBinary(std::string const& text) {
        if (text.rfind("GDR", 0) == 0) return true;
        size_t const n = std::min<size_t>(text.size(), 512);
        for (size_t i = 0; i < n; ++i) {
            if (text[i] == '\0') return true;
        }
        return false;
    }

}

// ----------------------------------------------------------------------
//  MacroManager
// ----------------------------------------------------------------------

MacroManager& MacroManager::get() {
    static MacroManager instance;
    return instance;
}

Result<> MacroManager::loadFromFile(std::filesystem::path const& path) {
    GEODE_UNWRAP_INTO(auto text, utils::file::readString(path));

    // strip a UTF-8 BOM if there is one
    if (text.size() >= 3 && text.compare(0, 3, "\xEF\xBB\xBF") == 0) {
        text.erase(0, 3);
    }

    if (looksBinary(text)) {
        return Err(
            "This looks like a binary replay (.gdr / .mhr / .xd / ...). "
            "Only JSON and plain-text macros can be read right now."
        );
    }

    auto const first = text.find_first_not_of(" \t\r\n");
    bool const isJson = first != std::string::npos && (text[first] == '{' || text[first] == '[');

    GEODE_UNWRAP_INTO(auto parsed, isJson ? parseJson(text) : parseText(text));

    double const fallbackFps = static_cast<double>(Mod::get()->getSettingValue<int64_t>("default-fps"));
    GEODE_UNWRAP_INTO(auto macro, buildMacro(std::move(parsed), fallbackFps, utils::string::pathToString(path.filename())));

    m_macro = std::move(macro);
    Mod::get()->setSavedValue("last-macro", path);
    return Ok();
}

void MacroManager::clear() {
    m_macro = nullptr;
    Mod::get()->setSavedValue("last-macro", std::filesystem::path());
}

void MacroManager::promptImport() {
    utils::file::FilePickOptions options;

    utils::file::FilePickOptions::Filter filter;
    filter.description = "Macro files (JSON / text)";
    filter.files = { "*.json", "*.txt", "*.csv", "*.macro" };
    options.filters.push_back(std::move(filter));

    async::spawn(
        utils::file::pick(utils::file::PickMode::OpenFile, std::move(options)),
        [](Result<std::optional<std::filesystem::path>> result) {
            if (result.isErr()) {
                FLAlertLayer::create(
                    "Macro Visualizer",
                    fmt::format("Couldn't open the file picker:\n{}", result.unwrapErr()),
                    "OK"
                )->show();
                return;
            }

            auto picked = std::move(result).unwrap();
            if (!picked) return; // user cancelled

            auto loaded = MacroManager::get().loadFromFile(*picked);
            if (loaded.isErr()) {
                FLAlertLayer::create(
                    "Macro Visualizer",
                    fmt::format("Couldn't load that macro:\n{}", loaded.unwrapErr()),
                    "OK"
                )->show();
                return;
            }

            auto macro = MacroManager::get().macro();
            Notification::create(
                fmt::format("Loaded {} ({} presses, {:.1f}s)", macro->name, macro->presses, macro->duration),
                NotificationIcon::Success
            )->show();
        }
    );
}

void MacroManager::tryAutoLoad() {
    if (m_triedAutoLoad) return;
    m_triedAutoLoad = true;

    if (!Mod::get()->getSettingValue<bool>("auto-load-last")) return;

    auto path = Mod::get()->getSavedValue<std::filesystem::path>("last-macro");
    if (path.empty()) return;

    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return;

    auto res = loadFromFile(path);
    if (res.isErr()) {
        log::warn("Couldn't auto-load the last macro: {}", res.unwrapErr());
    }
}

}
