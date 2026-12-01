#include "MacroBar.hpp"
#include "Macro.hpp"

#include <algorithm>

using namespace geode::prelude;

namespace mv {

namespace {

    GLubyte toByte(float v) {
        return static_cast<GLubyte>(std::clamp(v, 0.f, 255.f));
    }

    ccColor3B mix(ccColor3B a, ccColor3B b, float t) {
        return ccColor3B {
            toByte(a.r + (b.r - a.r) * t),
            toByte(a.g + (b.g - a.g) * t),
            toByte(a.b + (b.b - a.b) * t),
        };
    }

}

MacroBar* MacroBar::create() {
    auto ret = new MacroBar();
    if (ret->init()) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool MacroBar::init() {
    if (!CCNode::init()) return false;

    this->setID("macro-bar"_spr);

    m_background = CCLayerColor::create(ccc4(0, 0, 0, 255), 1.f, 1.f);
    this->addChild(m_background, 0);

    m_nowLine = CCLayerColor::create(ccc4(255, 255, 255, 255), 1.f, 1.f);
    this->addChild(m_nowLine, 2);

    this->setVisible(false);
    this->scheduleUpdate();
    return true;
}

CCLayerColor* MacroBar::acquire() {
    if (m_used == m_pool.size()) {
        auto rect = CCLayerColor::create(ccc4(255, 255, 255, 255), 1.f, 1.f);
        this->addChild(rect, 1);
        m_pool.push_back(rect);
    }
    auto rect = m_pool[m_used++];
    rect->setVisible(true);
    return rect;
}

void MacroBar::releaseUnused() {
    for (size_t i = m_used; i < m_pool.size(); ++i) {
        m_pool[i]->setVisible(false);
    }
}

void MacroBar::update(float) {
    auto* mod = Mod::get();
    auto* playLayer = PlayLayer::get();
    auto macro = MacroManager::get().macro();

    if (!playLayer || !macro || macro->lanes.empty() || !mod->getSettingValue<bool>("show-bar")) {
        this->setVisible(false);
        return;
    }
    this->setVisible(true);

    auto num = [&](char const* key) {
        return static_cast<float>(mod->getSettingValue<double>(key));
    };

    // ---- settings ------------------------------------------------------
    auto const win = CCDirector::get()->getWinSize();
    float const width   = win.width * num("bar-width") / 100.f;
    float const laneH   = num("lane-height");
    float const gap     = 3.f;
    float const pad     = 3.f;
    float const ahead   = std::max(num("lookahead"), 0.1f);
    float const behind  = std::max(num("lookbehind"), 0.f);
    float const opacity = std::clamp(num("opacity"), 0.05f, 1.f);

    ccColor3B const p1 = mod->getSettingValue<ccColor3B>("p1-color");
    ccColor3B const p2 = mod->getSettingValue<ccColor3B>("p2-color");
    ccColor3B const white { 255, 255, 255 };

    // ---- geometry ------------------------------------------------------
    size_t const laneCount = macro->lanes.size();
    float const height  = static_cast<float>(laneCount) * laneH + static_cast<float>(laneCount - 1) * gap + pad * 2.f;
    float const x0      = (win.width - width) / 2.f;
    float const yBottom = win.height * num("bar-y") / 100.f - height / 2.f;
    float const pps     = width / (ahead + behind); // pixels (units) per second

    // ---- time ----------------------------------------------------------
    // Level time in seconds, shifted by the user's timing offset.
    double const t    = playLayer->m_gameState.m_levelTime - mod->getSettingValue<double>("time-offset") / 1000.0;
    double const tMin = t - behind;
    double const tMax = t + ahead;

    auto xAt = [&](double time) {
        return x0 + static_cast<float>(time - tMin) * pps;
    };

    float const baseAlpha = opacity * 255.f;

    // ---- track background ---------------------------------------------
    m_background->setContentSize({ width, height });
    m_background->setPosition({ x0, yBottom });
    m_background->setOpacity(toByte(baseAlpha * 0.45f));

    // ---- bars ----------------------------------------------------------
    m_used = 0;
    for (size_t i = 0; i < laneCount; ++i) {
        auto const& lane = macro->lanes[i];
        float const laneY = yBottom + pad + static_cast<float>(laneCount - 1 - i) * (laneH + gap); // P1 on top
        ccColor3B const base = lane.player2 ? p2 : p1;

        // first segment that hasn't completely scrolled off to the left
        auto it = std::lower_bound(
            lane.segments.begin(), lane.segments.end(), tMin,
            [](Segment const& seg, double value) { return seg.end < value; }
        );

        for (; it != lane.segments.end() && it->start <= tMax; ++it) {
            bool const active = it->start <= t && t <= it->end;
            bool const past   = it->end < t;

            float const xs = xAt(std::max(it->start, tMin));
            float const xe = xAt(std::min(it->end, tMax));
            float const w  = std::min(std::max(xe - xs, 3.f), x0 + width - xs); // taps stay visible
            if (w <= 0.f) continue;

            auto* bar = this->acquire();
            bar->setContentSize({ w, laneH });
            bar->setPosition({ xs, laneY });
            bar->setColor(active ? mix(base, white, 0.45f) : base);
            bar->setOpacity(toByte(active ? baseAlpha * 1.5f : past ? baseAlpha * 0.35f : baseAlpha));

            // bright edge marks the exact moment to press
            if (it->start >= tMin) {
                auto* edge = this->acquire();
                edge->setContentSize({ 2.f, laneH });
                edge->setPosition({ xAt(it->start) - 1.f, laneY });
                edge->setColor(white);
                edge->setOpacity(toByte(past ? baseAlpha * 0.5f : baseAlpha * 1.6f));
            }
        }
    }
    this->releaseUnused();

    // ---- "now" line ----------------------------------------------------
    m_nowLine->setContentSize({ 2.f, height + 8.f });
    m_nowLine->setPosition({ xAt(t) - 1.f, yBottom - 4.f });
    m_nowLine->setOpacity(toByte(110.f + 120.f * opacity));
}

}
