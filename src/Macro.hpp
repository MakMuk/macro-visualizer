#pragma once

#include <Geode/Geode.hpp>

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace mv {

    // One continuous hold of a button: pressed at `start`, released at `end` (seconds).
    struct Segment {
        double start = 0.0;
        double end = 0.0;
    };

    // One row of the bar: a single button on a single player.
    struct Lane {
        bool player2 = false;
        int button = 1; // 1 = jump/click, 2 = left, 3 = right (platformer)
        std::vector<Segment> segments; // sorted by time, never overlapping
    };

    struct Macro {
        std::string name;
        double fps = 240.0;
        double duration = 0.0; // seconds
        size_t presses = 0;
        std::vector<Lane> lanes;
    };

    // Owns the currently loaded macro and handles importing it.
    class MacroManager {
    public:
        static MacroManager& get();

        std::shared_ptr<Macro const> macro() const { return m_macro; }

        // Reads + parses a macro file. On success it becomes the active macro.
        geode::Result<> loadFromFile(std::filesystem::path const& path);

        void clear();

        // Opens the system file picker and loads whatever the user picks.
        void promptImport();

        // Re-loads the last imported macro (once per game session).
        void tryAutoLoad();

    private:
        std::shared_ptr<Macro const> m_macro;
        bool m_triedAutoLoad = false;
    };

}
