#include <Geode/Geode.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include "Macro.hpp"
#include "MacroBar.hpp"

using namespace geode::prelude;

// Adds the bar to the in-level UI.
class $modify(MVPlayLayer, PlayLayer) {
    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();

        mv::MacroManager::get().tryAutoLoad();

        if (m_uiLayer) {
            if (auto bar = mv::MacroBar::create()) {
                m_uiLayer->addChild(bar, 1000);
            }
        }
    }
};

// Adds "Import Macro" / "Clear" buttons to the pause menu.
class $modify(MVPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto const win = CCDirector::get()->getWinSize();

        auto menu = CCMenu::create();
        menu->setID("macro-menu"_spr);
        menu->setPosition({ 0.f, 0.f });

        auto importSpr = ButtonSprite::create("Import Macro", "goldFont.fnt", "GJ_button_01.png", .7f);
        auto importBtn = CCMenuItemSpriteExtra::create(importSpr, this, menu_selector(MVPauseLayer::onImportMacro));
        importBtn->setPosition({ win.width - 80.f, 42.f });
        menu->addChild(importBtn);

        auto clearSpr = ButtonSprite::create("Clear Macro", "goldFont.fnt", "GJ_button_06.png", .55f);
        auto clearBtn = CCMenuItemSpriteExtra::create(clearSpr, this, menu_selector(MVPauseLayer::onClearMacro));
        clearBtn->setPosition({ win.width - 80.f, 18.f });
        menu->addChild(clearBtn);

        this->addChild(menu, 10);
    }

    void onImportMacro(CCObject*) {
        mv::MacroManager::get().promptImport();
    }

    void onClearMacro(CCObject*) {
        if (!mv::MacroManager::get().macro()) {
            Notification::create("No macro is loaded", NotificationIcon::Warning)->show();
            return;
        }
        mv::MacroManager::get().clear();
        Notification::create("Macro cleared", NotificationIcon::Success)->show();
    }
};
