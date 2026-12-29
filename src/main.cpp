#include <Geode/Geode.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include "gen.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace {
    using gen::BUILD_LAYER;
    using gen::DECO_LAYER;

    void commit(LevelEditorLayer* editor, gen::Out const& out) {
        if (out.count) editor->createObjectsFromString(out.data, false, false);
        Notification::create(fmt::format("Added {} objects", out.count), NotificationIcon::Success)->show();
    }

    unsigned seedSetting() {
        return static_cast<unsigned>(Mod::get()->getSettingValue<int64_t>("seed"));
    }

    void removeLayer(LevelEditorLayer* editor, int layer) {
        std::vector<GameObject*> doomed;
        for (auto obj : CCArrayExt<GameObject*>(editor->m_objects)) {
            if (obj->m_editorLayer == layer) doomed.push_back(obj);
        }
        for (auto obj : doomed) editor->removeObject(obj, false);
    }

    bool isMode(int id) {
        return id == 12 || id == 13 || id == 47 || id == 111 || id == 660 || id == 745 || id == 1331;
    }

    // Spike floors and ceilings that stay clear of the route implied by your objects.
    void buildAroundLayout(LevelEditorLayer* editor) {
        removeLayer(editor, BUILD_LAYER);
        std::vector<CCPoint> points;
        std::map<float, int> modes;
        for (auto obj : CCArrayExt<GameObject*>(editor->m_objects)) {
            if (obj->m_editorLayer == DECO_LAYER) continue;
            points.push_back(obj->getPosition());
            if (isMode(obj->m_objectID)) modes[obj->getPositionX()] = obj->m_objectID;
        }
        if (points.size() < 2) {
            Notification::create("Place a layout first", NotificationIcon::Warning)->show();
            return;
        }
        std::sort(points.begin(), points.end(), [](CCPoint a, CCPoint b) { return a.x < b.x; });
        auto modeAt = [&](float x) {
            auto it = modes.upper_bound(x);
            return it == modes.begin() ? 12 : std::prev(it)->second;
        };
        float const gap = static_cast<float>(Mod::get()->getSettingValue<int64_t>("gap"));
        gen::Out out;
        for (float x = 315.f; x < points.back().x; x += 30.f) {
            // Ball and spider depend on surfaces, so leave them alone.
            bool skip = false;
            for (float dx : {-180.f, 0.f, 180.f}) {
                int mode = modeAt(x + dx);
                if (mode == 47 || mode == 1331) skip = true;
            }
            if (skip) continue;

            auto first = std::lower_bound(points.begin(), points.end(), x - 165.f,
                [](CCPoint p, float v) { return p.x < v; });
            float lo = 100000.f, hi = -100000.f;
            for (auto it = first; it != points.end() && it->x <= x + 225.f; ++it) {
                lo = std::min(lo, it->y);
                hi = std::max(hi, it->y);
            }
            auto next = std::lower_bound(points.begin(), points.end(), x,
                [](CCPoint p, float v) { return p.x < v; });
            if (next != points.begin() && next != points.end()) {
                auto prev = std::prev(next);
                float t = (x - prev->x) / std::max(next->x - prev->x, 1.f);
                float y = prev->y + (next->y - prev->y) * t;
                lo = std::min(lo, y);
                hi = std::max(hi, y);
            }
            if (hi < lo) continue;

            float top = std::ceil((hi + gap) / 30.f) * 30.f;
            float bottom = std::floor((lo - gap) / 30.f) * 30.f;
            out.obj(8, x, top + 15.f, ",6,180");
            out.obj(1, x, top + 45.f);
            if (bottom >= 30.f) {
                out.obj(1, x, bottom - 45.f);
                out.obj(8, x, bottom - 15.f);
            } else if (bottom >= 0.f) {
                out.obj(8, x, 15.f);
            }
        }
        commit(editor, out);
    }

    void addDeco(LevelEditorLayer* editor, std::string const& prompt) {
        removeLayer(editor, DECO_LAYER);
        std::set<std::pair<int, int>> blocks;
        float end = 0.f;
        for (auto obj : CCArrayExt<GameObject*>(editor->m_objects)) {
            end = std::max(end, obj->getPositionX());
            if (obj->m_objectID == 1) {
                blocks.insert({static_cast<int>(std::lround(obj->getPositionX())),
                               static_cast<int>(std::lround(obj->getPositionY()))});
            }
        }
        gen::Out out;
        gen::decorate(out, blocks, 15.f, end, gen::pickDecos(prompt, seedSetting()), seedSetting());
        commit(editor, out);
    }

    void makeLevel(LevelEditorLayer* editor, std::string const& prompt, int difficulty, bool withDeco = true) {
        removeLayer(editor, BUILD_LAYER);
        removeLayer(editor, DECO_LAYER);
        float start = 0.f;
        for (auto obj : CCArrayExt<GameObject*>(editor->m_objects)) {
            start = std::max(start, obj->getPositionX() + 30.f);
        }
        start = std::ceil(start / 30.f) * 30.f;
        gen::Out out;
        std::set<std::pair<int, int>> blocks;
        gen::level(out, blocks, prompt, difficulty, start, seedSetting());
        float end = start;
        for (auto const& b : blocks) end = std::max(end, static_cast<float>(b.first));
        if (withDeco) gen::decorate(out, blocks, start, end, gen::pickDecos(prompt, seedSetting()), seedSetting());
        commit(editor, out);
    }
    style::Pos posOf(GameObject* obj) {
        return {static_cast<int>(std::lround(obj->getPositionX())),
                static_cast<int>(std::lround(obj->getPositionY()))};
    }

    std::string styleKey(std::string const& name) {
        return "style-" + (name.empty() ? std::string("default") : name);
    }

    void saveStyle(LevelEditorLayer* editor, std::string const& name) {
        std::set<style::Pos> blocks;
        std::vector<style::Item> decos;
        if (auto selected = editor->m_editorUI->getSelectedObjects()) {
            for (auto obj : CCArrayExt<GameObject*>(selected)) {
                if (obj->m_objectType == GameObjectType::Solid) blocks.insert(posOf(obj));
                else decos.push_back({obj->getPositionX(), obj->getPositionY(),
                                      std::string(obj->getSaveString(editor))});
            }
        }
        auto saved = style::learn(blocks, decos);
        if (saved.empty()) {
            Notification::create("Select decorated blocks first", NotificationIcon::Warning)->show();
            return;
        }
        Mod::get()->setSavedValue<std::string>(styleKey(name), saved);
        Notification::create("Style saved", NotificationIcon::Success)->show();
    }

    void applyStyle(LevelEditorLayer* editor, std::string const& name) {
        auto saved = name == "Tech" ? style::builtin(0) : name == "Hell" ? style::builtin(1)
            : name == "Modern" ? style::builtin(2) : Mod::get()->getSavedValue<std::string>(styleKey(name));
        if (saved.empty()) {
            Notification::create("No style with that name", NotificationIcon::Warning)->show();
            return;
        }
        std::set<style::Pos> all, targets;
        for (auto obj : CCArrayExt<GameObject*>(editor->m_objects)) {
            if (obj->m_objectType == GameObjectType::Solid) all.insert(posOf(obj));
        }
        if (auto selected = editor->m_editorUI->getSelectedObjects()) {
            for (auto obj : CCArrayExt<GameObject*>(selected)) {
                if (obj->m_objectType == GameObjectType::Solid) targets.insert(posOf(obj));
            }
        }
        if (targets.empty()) {
            removeLayer(editor, DECO_LAYER);
            targets = all;
        }
        gen::Out out;
        out.data = style::apply(saved, all, targets, DECO_LAYER, seedSetting(), out.count,
            static_cast<int>(Mod::get()->getSettingValue<int64_t>("density")),
            Mod::get()->getSettingValue<bool>("no-repeat"));
        commit(editor, out);
    }
}

class ArchitectPopup : public geode::Popup {
protected:
    LevelEditorLayer* m_editor = nullptr;
    TextInput* m_input = nullptr;
    CCLabelBMFont* m_label = nullptr;
    int m_difficulty = 2;
    CCLabelBMFont* m_styleLabel = nullptr;
    int m_style = 0;

    // Built-in pick, or your own saved style typed in the box.
    std::string styleName() {
        static char const* names[4] = {"Tech", "Hell", "Modern", "Mine"};
        return m_style == 3 ? std::string(m_input->getString()) : names[m_style];
    }

    void change(int by) {
        m_difficulty = (m_difficulty + by + 7) % 7;
        m_label->setString(gen::DIFFICULTIES[m_difficulty]);
    }

    bool init(LevelEditorLayer* editor) {
        if (!Popup::init(440.f, 300.f)) return false;
        m_editor = editor;
        this->setTitle("Doolys Mod");

        m_input = TextInput::create(290.f, "long crimson wave ship level");
        m_input->setCommonFilter(CommonFilter::Any);
        m_input->setMaxCharCount(120);
        m_mainLayer->addChildAtPosition(m_input, Anchor::Center, {0.f, 57.f});

        m_label = CCLabelBMFont::create(gen::DIFFICULTIES[m_difficulty], "bigFont.fnt");
        m_label->setScale(0.6f);
        m_mainLayer->addChildAtPosition(m_label, Anchor::Center, {0.f, 17.f});

        auto button = [this](char const* text, CCPoint pos, auto action) {
            auto sprite = ButtonSprite::create(text);
            sprite->setScale(0.65f);
            auto item = CCMenuItemExt::createSpriteExtra(sprite, [action](auto) { action(); });
            m_buttonMenu->addChildAtPosition(item, Anchor::Center, pos);
        };
        button("<", {-90.f, 17.f}, [this] { change(-1); });
        button(">", {90.f, 17.f}, [this] { change(1); });
        button("Make Level", {-70.f, -33.f}, [this] {
            makeLevel(m_editor, std::string(m_input->getString()), m_difficulty);
            this->onClose(nullptr);
        });
        button("Deco Only", {70.f, -33.f}, [this] {
            addDeco(m_editor, std::string(m_input->getString()));
            this->onClose(nullptr);
        });
        m_styleLabel = CCLabelBMFont::create("Style: Tech", "goldFont.fnt");
        m_styleLabel->setScale(0.6f);
        m_mainLayer->addChildAtPosition(m_styleLabel, Anchor::Center, {0.f, -96.f});
        button("Next", {120.f, -96.f}, [this] {
            static char const* labels[4] = {"Style: Tech", "Style: Hell", "Style: Modern", "Style: Mine"};
            m_style = (m_style + 1) % 4;
            m_styleLabel->setString(labels[m_style]);
        });
        auto info = [&](char const* label, float y, char const* title, char const* text) {
            button(label, {184.f, y}, [title, text] {
                FLAlertLayer::create(title, text, "OK")->show();
            });
        };
        info("Levels", 57.f, "Levels",
            "Cube, ship, UFO and wave sections.\nEasy to Extreme.\nShort, medium, long or XL.\nXL Demon Layout button.");
        info("Styles", 17.f, "Styles",
            "Tech: panels and lines.\nHell: red diamonds and spikes of color.\nModern: thin outlines and squares.\nMine: your saved style.");
        info("Decos", -33.f, "20 Decorations",
            "edges, sides, cores, dots, towers, ruins, river, debris, stars, chains, "
            "pillars, girders, windows, crystals, rain, speedlines, rings, arches, fog, embers");
        button("XL Demon Layout", {0.f, -120.f}, [this] {
            makeLevel(m_editor, "xl cube ship wave ufo", 5, false);
            this->onClose(nullptr);
        });
        button("Save Style", {-70.f, -70.f}, [this] {
            saveStyle(m_editor, std::string(m_input->getString()));
            this->onClose(nullptr);
        });
        button("Apply Style", {70.f, -70.f}, [this] {
            applyStyle(m_editor, styleName());
            this->onClose(nullptr);
        });
        return true;
    }

public:
    static ArchitectPopup* create(LevelEditorLayer* editor) {
        auto popup = new ArchitectPopup();
        if (popup->init(editor)) {
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }
};

class $modify(ArchitectPause, EditorPauseLayer) {
    bool init(LevelEditorLayer* editor) {
        if (!EditorPauseLayer::init(editor)) return false;

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        this->addChild(menu, 100);

        auto size = CCDirector::get()->getWinSize();
        float y = size.height - 30.f;
        auto button = [&](char const* label, auto action) {
            auto sprite = ButtonSprite::create(label);
            sprite->setScale(0.5f);
            auto item = CCMenuItemExt::createSpriteExtra(sprite, [this, action](auto) {
                action(m_editorLayer);
            });
            item->setPosition({size.width / 2.f, y});
            menu->addChild(item);
            y -= 24.f;
        };
        button("Doolys Mod", [](LevelEditorLayer* e) { ArchitectPopup::create(e)->show(); });
        button("Auto Build", buildAroundLayout);
        button("Clear Auto", [](LevelEditorLayer* e) {
            removeLayer(e, BUILD_LAYER);
            removeLayer(e, DECO_LAYER);
        });
        return true;
    }
};

class $modify(DoolyEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;
        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        this->addChild(menu, 100);
        auto sprite = ButtonSprite::create("Dooly");
        sprite->setScale(0.45f);
        auto item = CCMenuItemExt::createSpriteExtra(sprite, [this](auto) {
            ArchitectPopup::create(m_editorLayer)->show();
        });
        item->setPosition({110.f, CCDirector::get()->getWinSize().height - 55.f});
        menu->addChild(item);
        return true;
    }
};
