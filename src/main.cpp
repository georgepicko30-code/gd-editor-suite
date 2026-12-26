#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/loader/GameEvent.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace geode::prelude;

enum class GameplayMode : int {
    Cube = 0,
    Wave = 1,
    Ship = 2,
    Dual = 3,
    Mixed = 4
};

enum class DecoTheme : int {
    Neon = 0,
    Modern = 1,
    Core = 2,
    Sunset = 3
};

struct SuiteState {
    GameplayMode mode = GameplayMode::Wave;
    bool tightDifficulty = false;
    DecoTheme theme = DecoTheme::Neon;
    int baseChannel = 1;
    int glowChannel = 2;
};

static SuiteState g_state;

namespace EditorSuiteEngine {

    const char* getModeName(GameplayMode mode) {
        switch (mode) {
            case GameplayMode::Cube:  return "Cube";
            case GameplayMode::Wave:  return "Wave";
            case GameplayMode::Ship:  return "Ship";
            case GameplayMode::Dual:  return "Dual";
            case GameplayMode::Mixed: return "Mixed";
        }
        return "Cube";
    }

    const char* getThemeName(DecoTheme theme) {
        switch (theme) {
            case DecoTheme::Neon:   return "Neon";
            case DecoTheme::Modern: return "Modern";
            case DecoTheme::Core:   return "Core";
            case DecoTheme::Sunset: return "Sunset";
        }
        return "Neon";
    }

    // Scans all level objects and trigger targets to find the lowest unused Group ID (1..9999)
    int findNextFreeGroupID(LevelEditorLayer* lel) {
        std::vector<bool> used(10000, false);
        if (lel && lel->m_objects) {
            for (auto* obj : CCArrayExt<GameObject*>(lel->m_objects)) {
                if (!obj) continue;
                if (obj->m_groups && obj->m_groupCount > 0) {
                    int count = std::min<int>(obj->m_groupCount, 10);
                    for (int i = 0; i < count; ++i) {
                        short gid = (*obj->m_groups)[i];
                        if (gid > 0 && gid < 10000) {
                            used[gid] = true;
                        }
                    }
                }
                if (auto* eff = typeinfo_cast<EffectGameObject*>(obj)) {
                    if (eff->m_targetGroupID > 0 && eff->m_targetGroupID < 10000) {
                        used[eff->m_targetGroupID] = true;
                    }
                    if (eff->m_centerGroupID > 0 && eff->m_centerGroupID < 10000) {
                        used[eff->m_centerGroupID] = true;
                    }
                }
            }
        }
        for (int id = 1; id < 10000; ++id) {
            if (!used[id]) return id;
        }
        return 1;
    }

    float getCameraCenterX(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer || !ui->m_editorLayer->m_objectLayer) {
            return 300.f;
        }
        float camX = -ui->m_editorLayer->m_objectLayer->getPositionX();
        float snapped = std::round((camX + 180.f) / 30.f) * 30.f;
        return std::max(150.f, snapped);
    }

    void appendCubeSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, std::mt19937& rng) {
        std::uniform_int_distribution<int> dist(0, 2);
        ss << "1,12,2," << x << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
        x += 90.f;

        int steps = tight ? 5 : 4;
        for (int i = 0; i < steps; ++i) {
            int p = dist(rng);
            if (p == 0) {
                // Ground platform + spike jump
                ss << "1,1,2," << x << ",3," << baseY << ",57," << groupID << ";";
                ss << "1,1,2," << (x + 30.f) << ",3," << baseY << ",57," << groupID << ";";
                ss << "1,8,2," << (x + 30.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                if (tight) {
                    ss << "1,8,2," << (x + 60.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                }
                ss << "1,1,2," << (x + 60.f) << ",3," << baseY << ",57," << groupID << ";";
                x += 120.f;
            } else if (p == 1) {
                // Yellow Orb (36) -> high block
                ss << "1,36,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
                ss << "1,1,2," << (x + 60.f) << ",3," << (baseY + 60.f) << ",57," << groupID << ";";
                ss << "1,1,2," << (x + 90.f) << ",3," << (baseY + 60.f) << ",57," << groupID << ";";
                x += 150.f;
            } else {
                // Yellow Pad (35) launch
                ss << "1,1,2," << x << ",3," << baseY << ",57," << groupID << ";";
                ss << "1,35,2," << x << ",3," << (baseY + 15.f) << ",57," << groupID << ";";
                ss << "1,1,2," << (x + 90.f) << ",3," << (baseY + 90.f) << ",57," << groupID << ";";
                x += 150.f;
            }
        }
    }

    void appendWaveSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, std::mt19937& rng) {
        // Wave Portal (ID 660)
        ss << "1,660,2," << x << ",3," << (baseY + 75.f) << ",57," << groupID << ";";
        x += 60.f;

        float gap = tight ? 120.f : 150.f;
        float currentY = baseY + 30.f;
        std::uniform_int_distribution<int> dirDist(0, 1);

        int segments = 6;
        for (int s = 0; s < segments; ++s) {
            int dir = (s % 2 == 0) ? 1 : -1;
            if (s > 1) dir = dirDist(rng) == 0 ? 1 : -1;

            for (int step = 0; step < 3; ++step) {
                float floorY = currentY;
                float ceilY = currentY + gap;

                // Solid 45-degree slope (ID 321) + outer structural block (ID 1)
                int floorRot = (dir > 0) ? 0 : 90;
                int ceilRot  = (dir > 0) ? 180 : 270;

                ss << "1,321,2," << x << ",3," << floorY << ",6," << floorRot << ",57," << groupID << ";";
                ss << "1,1,2," << x << ",3," << (floorY - 30.f) << ",57," << groupID << ";";

                ss << "1,321,2," << x << ",3," << ceilY << ",6," << ceilRot << ",57," << groupID << ";";
                ss << "1,1,2," << x << ",3," << (ceilY + 30.f) << ",57," << groupID << ";";

                x += 30.f;
                currentY += dir * 30.f;
                currentY = std::clamp(currentY, baseY, baseY + 120.f);
            }
        }
        x += 30.f;
    }

    void appendShipSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, std::mt19937& rng) {
        // Ship Portal (ID 13)
        ss << "1,13,2," << x << ",3," << (baseY + 75.f) << ",57," << groupID << ";";
        x += 90.f;

        float ceilingY = baseY + (tight ? 180.f : 210.f);
        std::uniform_int_distribution<int> gateDist(0, 2);

        for (int g = 0; g < 5; ++g) {
            int gateType = gateDist(rng);
            float centerGapY = baseY + 60.f + gateType * 30.f;

            // Floor & Ceiling boundary blocks
            for (int dx = 0; dx < 120; dx += 30) {
                ss << "1,1,2," << (x + dx) << ",3," << baseY << ",57," << groupID << ";";
                ss << "1,1,2," << (x + dx) << ",3," << ceilingY << ",57," << groupID << ";";
            }

            // Pillar gate with floor spike + inverted ceiling spike
            ss << "1,1,2," << (x + 60.f) << ",3," << (centerGapY - 30.f) << ",57," << groupID << ";";
            ss << "1,8,2," << (x + 60.f) << ",3," << centerGapY << ",6,0,57," << groupID << ";";

            float topPillarY = centerGapY + (tight ? 90.f : 120.f);
            ss << "1,1,2," << (x + 60.f) << ",3," << (topPillarY + 30.f) << ",57," << groupID << ";";
            ss << "1,8,2," << (x + 60.f) << ",3," << topPillarY << ",6,180,57," << groupID << ";";

            // Pink Orb (ID 141) inside wide gates for dynamic ship tap
            if (gateType == 1) {
                ss << "1,141,2," << (x + 15.f) << ",3," << (centerGapY + 45.f) << ",57," << groupID << ";";
            }

            x += 150.f;
        }
    }

    void appendDualSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, std::mt19937& rng) {
        // Cube Portal (12) + Enable Dual Portal (286)
        ss << "1,12,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        ss << "1,286,2," << x << ",3," << (baseY + 90.f) << ",57," << groupID << ";";
        x += 90.f;

        float upperY = baseY + 120.f;
        std::uniform_int_distribution<int> dualDist(0, 1);

        for (int i = 0; i < 4; ++i) {
            int pattern = dualDist(rng);
            // Lower lane + Upper mirrored lane platforms
            for (int dx = 0; dx < 90; dx += 30) {
                ss << "1,1,2," << (x + dx) << ",3," << baseY << ",57," << groupID << ";";
                ss << "1,1,2," << (x + dx) << ",3," << upperY << ",57," << groupID << ";";
            }

            if (pattern == 0) {
                // Synchronized spike on both lanes
                ss << "1,8,2," << (x + 30.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                ss << "1,8,2," << (x + 30.f) << ",3," << (upperY + 30.f) << ",57," << groupID << ";";
                if (tight) {
                    ss << "1,8,2," << (x + 60.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                }
            } else {
                // Asymmetric Yellow Orb (36) on bottom + Pad (35) on top
                ss << "1,36,2," << (x + 120.f) << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
                ss << "1,35,2," << (x + 60.f) << ",3," << (upperY + 15.f) << ",57," << groupID << ";";
            }
            x += 150.f;
        }

        // Disable Dual Portal (ID 287) to cleanly merge back to single player
        ss << "1,287,2," << x << ",3," << (baseY + 60.f) << ",57," << groupID << ";";
        x += 90.f;
    }

    int generateGameplay(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;

        int groupID = findNextFreeGroupID(ui->m_editorLayer);
        std::random_device rd;
        std::mt19937 rng(rd());

        float x = getCameraCenterX(ui);
        float baseY = 105.f;
        std::ostringstream ss;

        switch (g_state.mode) {
            case GameplayMode::Cube:
                appendCubeSegment(ss, x, baseY, groupID, g_state.tightDifficulty, rng);
                break;
            case GameplayMode::Wave:
                appendWaveSegment(ss, x, baseY, groupID, g_state.tightDifficulty, rng);
                break;
            case GameplayMode::Ship:
                appendShipSegment(ss, x, baseY, groupID, g_state.tightDifficulty, rng);
                break;
            case GameplayMode::Dual:
                appendDualSegment(ss, x, baseY, groupID, g_state.tightDifficulty, rng);
                break;
            case GameplayMode::Mixed:
                appendCubeSegment(ss, x, baseY, groupID, g_state.tightDifficulty, rng);
                appendWaveSegment(ss, x, baseY, groupID, g_state.tightDifficulty, rng);
                appendShipSegment(ss, x, baseY, groupID, g_state.tightDifficulty, rng);
                appendDualSegment(ss, x, baseY, groupID, g_state.tightDifficulty, rng);
                break;
        }

        ui->pasteObjects(ss.str(), false, false);
        return groupID;
    }

    int applyDecoTheme(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        auto selected = ui->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            Notification::create("Select blocks first for Auto-Deco.", NotificationIcon::Warning)->show();
            return 0;
        }

        int groupID = findNextFreeGroupID(ui->m_editorLayer);
        int baseCol = g_state.baseChannel;
        int glowCol = g_state.glowChannel;
        std::ostringstream ss;

        for (auto* obj : CCArrayExt<GameObject*>(selected)) {
            if (!obj) continue;
            auto pos = obj->getPosition();

            switch (g_state.theme) {
                case DecoTheme::Neon:
                    // Outer neon glow (503) + inner bright core glow (1011) + corner trim (467)
                    ss << "1,503,2," << pos.x << ",3," << pos.y
                       << ",21," << glowCol << ",41,1,43,0a1.15a1.1a0a0,24,5,25,2,57," << groupID << ";";
                    ss << "1,1011,2," << pos.x << ",3," << pos.y
                       << ",21," << baseCol << ",24,5,25,3,32,0.85,57," << groupID << ";";
                    ss << "1,467,2," << pos.x << ",3," << pos.y
                       << ",21," << glowCol << ",24,5,25,4,57," << groupID << ";";
                    break;

                case DecoTheme::Modern:
                    // Clean outline border (504) + minimal center dot (725) + subtle drop glow (503)
                    ss << "1,504,2," << pos.x << ",3," << pos.y
                       << ",21," << baseCol << ",22," << glowCol << ",24,5,25,3,57," << groupID << ";";
                    ss << "1,725,2," << pos.x << ",3," << pos.y
                       << ",21," << glowCol << ",24,5,25,4,32,0.65,57," << groupID << ";";
                    ss << "1,503,2," << (pos.x + 3.f) << ",3," << (pos.y - 3.f)
                       << ",21," << baseCol << ",41,1,43,0a0.5a0.7a0a0,24,5,25,1,57," << groupID << ";";
                    break;

                case DecoTheme::Core:
                    // Multi-angle mechanical core plates (467 x2 rotated + inner detail 211 + glow 503)
                    ss << "1,467,2," << pos.x << ",3," << pos.y
                       << ",6,0,21," << baseCol << ",24,5,25,2,57," << groupID << ";";
                    ss << "1,467,2," << pos.x << ",3," << pos.y
                       << ",6,180,21," << glowCol << ",24,5,25,3,57," << groupID << ";";
                    ss << "1,211,2," << pos.x << ",3," << pos.y
                       << ",21," << baseCol << ",24,5,25,4,32,0.75,57," << groupID << ";";
                    ss << "1,503,2," << pos.x << ",3," << pos.y
                       << ",21," << glowCol << ",24,5,25,1,57," << groupID << ";";
                    break;

                case DecoTheme::Sunset:
                    // Warm hue-shifted top & bottom dual-tone glow (503) + soft frame (504)
                    ss << "1,503,2," << pos.x << ",3," << (pos.y + 4.f)
                       << ",21," << glowCol << ",41,1,43,22a1.1a1.05a0a0,24,5,25,2,57," << groupID << ";";
                    ss << "1,503,2," << pos.x << ",3," << (pos.y - 4.f)
                       << ",21," << baseCol << ",41,1,43,-18a1.15a0.95a0a0,24,5,25,2,57," << groupID << ";";
                    ss << "1,504,2," << pos.x << ",3," << pos.y
                       << ",21," << baseCol << ",24,5,25,3,57," << groupID << ";";
                    break;
            }
        }

        ui->pasteObjects(ss.str(), false, false);
        return groupID;
    }

    int insertTriggerRig(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;

        int targetGroup = findNextFreeGroupID(ui->m_editorLayer);
        float x = getCameraCenterX(ui);
        float y = 255.f;

        std::ostringstream ss;
        // Pulse (1006) + Move (901) + Alpha (1007) targeting the next free Group ID
        ss << "1,1006,2," << x << ",3," << y << ",51," << targetGroup << ",46,0.25;";
        ss << "1,901,2," << x << ",3," << (y + 30.f) << ",51," << targetGroup << ",28,0,29,30,10,0.4;";
        ss << "1,1007,2," << x << ",3," << (y + 60.f) << ",51," << targetGroup << ",35,0.65,10,0.3;";

        ui->pasteObjects(ss.str(), false, false);
        return targetGroup;
    }

    int assignNextFreeGroupToSelection(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        auto selected = ui->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            Notification::create("Select objects first to assign a Group ID.", NotificationIcon::Warning)->show();
            return 0;
        }

        int freeGroup = findNextFreeGroupID(ui->m_editorLayer);
        for (auto* obj : CCArrayExt<GameObject*>(selected)) {
            if (obj) {
                obj->addToGroup(freeGroup);
            }
        }
        ui->updateButtons();
        Notification::create(fmt::format("Assigned free Group ID #{} to selection.", freeGroup), NotificationIcon::Success)->show();
        return freeGroup;
    }

    void snapSelectionToGrid(EditorUI* ui) {
        if (!ui) return;
        auto selected = ui->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            Notification::create("Select objects first to snap to grid.", NotificationIcon::Warning)->show();
            return;
        }

        float grid = ui->m_gridSize > 0.f ? ui->m_gridSize : 30.f;
        for (auto* obj : CCArrayExt<GameObject*>(selected)) {
            if (!obj) continue;
            auto pos = obj->getPosition();
            obj->setPosition({
                std::round(pos.x / grid) * grid,
                std::round(pos.y / grid) * grid
            });
        }
        ui->updateButtons();
        Notification::create("Snapped selection to grid.", NotificationIcon::Success)->show();
    }
}

class EditorSuitePopup : public Popup {
protected:
    EditorUI* m_editorUI = nullptr;
    CCLabelBMFont* m_modeLabel = nullptr;
    CCLabelBMFont* m_diffLabel = nullptr;
    CCLabelBMFont* m_themeLabel = nullptr;
    CCLabelBMFont* m_baseColLabel = nullptr;
    CCLabelBMFont* m_glowColLabel = nullptr;
    CCLabelBMFont* m_freeGroupLabel = nullptr;

    bool init(EditorUI* editorUI) {
        if (!Popup::init(430.f, 285.f)) {
            return false;
        }
        m_editorUI = editorUI;
        this->setTitle("Editor Suite (GD 2.2091)");

        auto winSize = m_mainLayer->getContentSize();
        auto menu = CCMenu::create();
        menu->setPosition({ winSize.width / 2.f, winSize.height / 2.f });
        m_mainLayer->addChild(menu);

        // Free Group ID Status Banner
        m_freeGroupLabel = CCLabelBMFont::create("", "goldFont.fnt");
        m_freeGroupLabel->setScale(0.55f);
        m_freeGroupLabel->setPosition({ winSize.width / 2.f, winSize.height - 46.f });
        m_mainLayer->addChild(m_freeGroupLabel);

        // --- Row 1: Gameplay Mode + Difficulty Selector ---
        auto modeBtnSpr = ButtonSprite::create("Mode >", "goldFont.fnt", "GJ_button_04.png", 0.65f);
        auto modeBtn = CCMenuItemSpriteExtra::create(modeBtnSpr, this, menu_selector(EditorSuitePopup::onCycleMode));
        modeBtn->setPosition({ -145.f, 58.f });
        menu->addChild(modeBtn);

        m_modeLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_modeLabel->setScale(0.45f);
        m_modeLabel->setPosition({ winSize.width / 2.f - 55.f, winSize.height / 2.f + 58.f });
        m_mainLayer->addChild(m_modeLabel);

        auto diffBtnSpr = ButtonSprite::create("Density >", "goldFont.fnt", "GJ_button_04.png", 0.65f);
        auto diffBtn = CCMenuItemSpriteExtra::create(diffBtnSpr, this, menu_selector(EditorSuitePopup::onToggleDifficulty));
        diffBtn->setPosition({ 55.f, 58.f });
        menu->addChild(diffBtn);

        m_diffLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_diffLabel->setScale(0.45f);
        m_diffLabel->setPosition({ winSize.width / 2.f + 145.f, winSize.height / 2.f + 58.f });
        m_mainLayer->addChild(m_diffLabel);

        // --- Row 2: Deco Theme + Base/Glow Channel Selectors ---
        auto themeBtnSpr = ButtonSprite::create("Theme >", "goldFont.fnt", "GJ_button_05.png", 0.65f);
        auto themeBtn = CCMenuItemSpriteExtra::create(themeBtnSpr, this, menu_selector(EditorSuitePopup::onCycleTheme));
        themeBtn->setPosition({ -145.f, 14.f });
        menu->addChild(themeBtn);

        m_themeLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_themeLabel->setScale(0.45f);
        m_themeLabel->setPosition({ winSize.width / 2.f - 55.f, winSize.height / 2.f + 14.f });
        m_mainLayer->addChild(m_themeLabel);

        auto baseBtnSpr = ButtonSprite::create("Base Ch+", "goldFont.fnt", "GJ_button_05.png", 0.6f);
        auto baseBtn = CCMenuItemSpriteExtra::create(baseBtnSpr, this, menu_selector(EditorSuitePopup::onNextBaseChannel));
        baseBtn->setPosition({ 40.f, 14.f });
        menu->addChild(baseBtn);

        m_baseColLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_baseColLabel->setScale(0.4f);
        m_baseColLabel->setPosition({ winSize.width / 2.f + 95.f, winSize.height / 2.f + 14.f });
        m_mainLayer->addChild(m_baseColLabel);

        auto glowBtnSpr = ButtonSprite::create("Glow Ch+", "goldFont.fnt", "GJ_button_05.png", 0.6f);
        auto glowBtn = CCMenuItemSpriteExtra::create(glowBtnSpr, this, menu_selector(EditorSuitePopup::onNextGlowChannel));
        glowBtn->setPosition({ 145.f, 14.f });
        menu->addChild(glowBtn);

        m_glowColLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_glowColLabel->setScale(0.4f);
        m_glowColLabel->setPosition({ winSize.width / 2.f + 195.f, winSize.height / 2.f + 14.f });
        m_mainLayer->addChild(m_glowColLabel);

        // --- Row 3: Primary Action Buttons ---
        auto genSpr = ButtonSprite::create("Gen Gameplay", "goldFont.fnt", "GJ_button_01.png", 0.7f);
        auto genBtn = CCMenuItemSpriteExtra::create(genSpr, this, menu_selector(EditorSuitePopup::onGenerateGameplay));
        genBtn->setPosition({ -105.f, -38.f });
        menu->addChild(genBtn);

        auto decoSpr = ButtonSprite::create("Auto-Deco Sel", "goldFont.fnt", "GJ_button_02.png", 0.7f);
        auto decoBtn = CCMenuItemSpriteExtra::create(decoSpr, this, menu_selector(EditorSuitePopup::onAutoDeco));
        decoBtn->setPosition({ 105.f, -38.f });
        menu->addChild(decoBtn);

        // --- Row 4: Trigger Rig + Free Group + Grid Snap ---
        auto trigSpr = ButtonSprite::create("Trigger Rig", "goldFont.fnt", "GJ_button_04.png", 0.62f);
        auto trigBtn = CCMenuItemSpriteExtra::create(trigSpr, this, menu_selector(EditorSuitePopup::onInsertTriggerRig));
        trigBtn->setPosition({ -135.f, -86.f });
        menu->addChild(trigBtn);

        auto grpSpr = ButtonSprite::create("Free Group", "goldFont.fnt", "GJ_button_01.png", 0.62f);
        auto grpBtn = CCMenuItemSpriteExtra::create(grpSpr, this, menu_selector(EditorSuitePopup::onAssignFreeGroup));
        grpBtn->setPosition({ 0.f, -86.f });
        menu->addChild(grpBtn);

        auto snapSpr = ButtonSprite::create("Grid Snap", "goldFont.fnt", "GJ_button_05.png", 0.62f);
        auto snapBtn = CCMenuItemSpriteExtra::create(snapSpr, this, menu_selector(EditorSuitePopup::onSnapSelection));
        snapBtn->setPosition({ 135.f, -86.f });
        menu->addChild(snapBtn);

        auto hint = CCLabelBMFont::create("Keybinds: Alt+E (Menu) | Alt+G (Gen) | Alt+D (Deco) | Alt+F (Group) | Alt+S (Snap)", "chatFont.fnt");
        hint->setScale(0.55f);
        hint->setOpacity(185);
        hint->setPosition({ winSize.width / 2.f, 20.f });
        m_mainLayer->addChild(hint);

        this->refreshLabels();
        return true;
    }

    void refreshLabels() {
        int nextFree = (m_editorUI && m_editorUI->m_editorLayer)
            ? EditorSuiteEngine::findNextFreeGroupID(m_editorUI->m_editorLayer)
            : 1;

        m_freeGroupLabel->setString(fmt::format("Next Auto Free Group ID: #{}", nextFree).c_str());
        m_modeLabel->setString(EditorSuiteEngine::getModeName(g_state.mode));
        m_diffLabel->setString(g_state.tightDifficulty ? "Tight" : "Normal");
        m_themeLabel->setString(EditorSuiteEngine::getThemeName(g_state.theme));
        m_baseColLabel->setString(fmt::format("C{}", g_state.baseChannel).c_str());
        m_glowColLabel->setString(fmt::format("C{}", g_state.glowChannel).c_str());
    }

    void onCycleMode(CCObject*) {
        int next = (static_cast<int>(g_state.mode) + 1) % 5;
        g_state.mode = static_cast<GameplayMode>(next);
        this->refreshLabels();
    }

    void onToggleDifficulty(CCObject*) {
        g_state.tightDifficulty = !g_state.tightDifficulty;
        this->refreshLabels();
    }

    void onCycleTheme(CCObject*) {
        int next = (static_cast<int>(g_state.theme) + 1) % 4;
        g_state.theme = static_cast<DecoTheme>(next);
        this->refreshLabels();
    }

    void onNextBaseChannel(CCObject*) {
        g_state.baseChannel = (g_state.baseChannel % 20) + 1;
        this->refreshLabels();
    }

    void onNextGlowChannel(CCObject*) {
        g_state.glowChannel = (g_state.glowChannel % 20) + 1;
        this->refreshLabels();
    }

    void onGenerateGameplay(CCObject*) {
        int gid = EditorSuiteEngine::generateGameplay(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Generated {} gameplay (Group #{})", EditorSuiteEngine::getModeName(g_state.mode), gid), NotificationIcon::Success)->show();
        }
        this->onClose(nullptr);
    }

    void onAutoDeco(CCObject*) {
        int gid = EditorSuiteEngine::applyDecoTheme(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Applied {} deco (Group #{})", EditorSuiteEngine::getThemeName(g_state.theme), gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onInsertTriggerRig(CCObject*) {
        int gid = EditorSuiteEngine::insertTriggerRig(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Inserted Trigger Rig targeting Group #{}", gid), NotificationIcon::Success)->show();
        }
        this->onClose(nullptr);
    }

    void onAssignFreeGroup(CCObject*) {
        EditorSuiteEngine::assignNextFreeGroupToSelection(m_editorUI);
        this->refreshLabels();
    }

    void onSnapSelection(CCObject*) {
        EditorSuiteEngine::snapSelectionToGrid(m_editorUI);
        this->onClose(nullptr);
    }

public:
    static EditorSuitePopup* create(EditorUI* editorUI) {
        auto ret = new EditorSuitePopup();
        if (ret && ret->init(editorUI)) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }
};

// Register native Geode v6 keybind listeners once the game finishes loading
$on_game(Loaded) {
    listenForKeybindSettingPresses("open-suite-bind", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return;
        auto* lel = LevelEditorLayer::get();
        if (!lel || !lel->m_editorUI || lel->m_playbackMode == PlaybackMode::Playing) return;
        if (auto* popup = EditorSuitePopup::create(lel->m_editorUI)) {
            popup->show();
        }
    });

    listenForKeybindSettingPresses("quick-gameplay-bind", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return;
        auto* lel = LevelEditorLayer::get();
        if (!lel || !lel->m_editorUI || lel->m_playbackMode == PlaybackMode::Playing) return;
        int gid = EditorSuiteEngine::generateGameplay(lel->m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Quick-generated {} (Group #{})", EditorSuiteEngine::getModeName(g_state.mode), gid), NotificationIcon::Success)->show();
        }
    });

    listenForKeybindSettingPresses("quick-deco-bind", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return;
        auto* lel = LevelEditorLayer::get();
        if (!lel || !lel->m_editorUI || lel->m_playbackMode == PlaybackMode::Playing) return;
        int gid = EditorSuiteEngine::applyDecoTheme(lel->m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Applied {} deco (Group #{})", EditorSuiteEngine::getThemeName(g_state.theme), gid), NotificationIcon::Success)->show();
        }
    });

    listenForKeybindSettingPresses("quick-group-bind", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return;
        auto* lel = LevelEditorLayer::get();
        if (!lel || !lel->m_editorUI || lel->m_playbackMode == PlaybackMode::Playing) return;
        EditorSuiteEngine::assignNextFreeGroupToSelection(lel->m_editorUI);
    });

    listenForKeybindSettingPresses("quick-snap-bind", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return;
        auto* lel = LevelEditorLayer::get();
        if (!lel || !lel->m_editorUI || lel->m_playbackMode == PlaybackMode::Playing) return;
        EditorSuiteEngine::snapSelectionToGrid(lel->m_editorUI);
    });
}

class $modify(EditorSuiteUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) {
            return false;
        }

        auto spr = ButtonSprite::create("Suite", "goldFont.fnt", "GJ_button_01.png", 0.65f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(EditorSuiteUI::onOpenSuite));
        btn->setID("editor-suite-button"_spr);

        if (auto* menu = this->getChildByID("editor-buttons-menu")) {
            menu->addChild(btn);
            menu->updateLayout();
        } else {
            auto fallbackMenu = CCMenu::create();
            auto winSize = CCDirector::sharedDirector()->getWinSize();
            fallbackMenu->setPosition({ winSize.width - 55.f, winSize.height - 95.f });
            fallbackMenu->addChild(btn);
            this->addChild(fallbackMenu, 10);
        }

        return true;
    }

    void onOpenSuite(CCObject*) {
        if (auto* popup = EditorSuitePopup::create(this)) {
            popup->show();
        }
    }
};
