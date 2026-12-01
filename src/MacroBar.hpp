#pragma once

#include <Geode/Geode.hpp>

#include <vector>

namespace mv {

    // The on-screen bar. Add it to the PlayLayer's UI layer; it updates itself every frame.
    class MacroBar : public cocos2d::CCNode {
    public:
        static MacroBar* create();

    protected:
        bool init() override;
        void update(float dt) override;

    private:
        cocos2d::CCLayerColor* acquire();
        void releaseUnused();

        cocos2d::CCLayerColor* m_background = nullptr;
        cocos2d::CCLayerColor* m_nowLine = nullptr;
        std::vector<cocos2d::CCLayerColor*> m_pool; // reusable rectangles
        size_t m_used = 0;                          // how many were used this frame
    };

}
