#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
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
    Ball = 3,
    UFO = 4,
    Robot = 5,
    Spider = 6,
    Swing = 7,
    Dual = 8,
    DashOrbs = 9,
    SpeedDemon = 10,
    EpicFullRun = 11
};

enum class DecoTheme : int {
    CyberNeon = 0,
    Synthwave = 1,
    DeepCore = 2,
    CleanModern = 3,
    ToxicAcid = 4,
    GoldenTemple = 5
};

enum class PrefabType : int {
    BossGauntlet = 0,
    Camera22Rig = 1,
    TeleportWarp = 2,
    SpeedSizeDrop = 3,
    ThreeCoinSkyway = 4,
    Area22Triggers = 5
};

struct ThemePalette {
    const char* name;
    int baseR, baseG, baseB;
    int detailR, detailG, detailB;
    int glowR, glowG, glowB;
    int bgR, bgG, bgB;
    int gndR, gndG, gndB;
    const char* glowHSV;
};

static constexpr std::array<ThemePalette, 6> kThemes {{
    { "Cyber Neon",    15,  30,  65,   0,  220, 255,  255, 40,  190,  8,  14, 34,   12, 22, 52,  "0a1.15a1.1a0a0" },
    { "Synthwave",     45,  15,  70,   255, 110, 40,  255, 50,  150,  26, 8,  42,   38, 12, 60,  "12a1.15a1.05a0a0" },
    { "Deep Core",     35,  12,  16,   255, 55,  55,  255, 200, 180,  20, 6,  8,    30, 10, 12,  "-6a1.2a1.1a0a0" },
    { "Clean Modern",  235, 242, 250,  60,  155, 255,  110, 205, 255,  215, 228, 242, 185, 205, 225, "0a0.85a1.05a0a0" },
    { "Toxic Acid",    14,  38,  20,   140, 255, 40,  50,  255, 130,  8,  22, 12,   12, 32, 18,  "8a1.2a1.1a0a0" },
    { "Golden Temple", 58,  40,  14,   255, 205, 65,  255, 240, 150,  32, 20, 8,    48, 32, 12,  "4a1.15a1.05a0a0" }
}};

struct SuiteState {
    int activeTab = 0; // 0: Gameplay, 1: GD Prefabs, 2: Deco & Triggers, 3: Editor Tools
    GameplayMode mode = GameplayMode::EpicFullRun;
    bool tightDifficulty = false;
    bool spawnUserCoins = true;
    PrefabType prefab = PrefabType::BossGauntlet;
    DecoTheme theme = DecoTheme::CyberNeon;
    int baseChannel = 1;
    int detailChannel = 2;
    int glowChannel = 3;
};

struct AIVerifierState {
    bool active = false;
    bool generatedRun = false;
    float startX = 0.f;
    float endX = 0.f;
    int inputCount = 0;
    bool verifiedComplete = false;
    bool p1Holding = false;
    bool p2Holding = false;
    float cooldownP1 = 0.f;
    float cooldownP2 = 0.f;
    float dashHoldTimerP1 = 0.f;
    float dashHoldTimerP2 = 0.f;
};

static SuiteState g_state;
static AIVerifierState g_verifier;

namespace EditorSuiteEngine {

    const char* getModeName(GameplayMode mode) {
        switch (mode) {
            case GameplayMode::Cube:        return "Cube";
            case GameplayMode::Wave:        return "Wave";
            case GameplayMode::Ship:        return "Ship";
            case GameplayMode::Ball:        return "Ball";
            case GameplayMode::UFO:         return "UFO";
            case GameplayMode::Robot:       return "Robot";
            case GameplayMode::Spider:      return "Spider";
            case GameplayMode::Swing:       return "Swing";
            case GameplayMode::Dual:        return "Dual";
            case GameplayMode::DashOrbs:    return "Dash & Orbs";
            case GameplayMode::SpeedDemon:  return "Speed Demon";
            case GameplayMode::EpicFullRun: return "Epic Full Run";
        }
        return "Cube";
    }

    const char* getPrefabName(PrefabType p) {
        switch (p) {
            case PrefabType::BossGauntlet:    return "Boss Monster Gauntlet";
            case PrefabType::Camera22Rig:     return "2.2 Camera Cinematic Rig";
            case PrefabType::TeleportWarp:    return "Teleport Portal Warp";
            case PrefabType::SpeedSizeDrop:   return "3x Mini Dual Drop Gate";
            case PrefabType::ThreeCoinSkyway: return "3-Coin Dash Skyway";
            case PrefabType::Area22Triggers:  return "2.2 Area Effect Wave";
        }
        return "Boss Monster Gauntlet";
    }

    const ThemePalette& getThemePalette(DecoTheme theme) {
        int idx = std::clamp(static_cast<int>(theme), 0, static_cast<int>(kThemes.size()) - 1);
        return kThemes[idx];
    }

    std::vector<bool> buildUsedGroupMap(LevelEditorLayer* lel) {
        std::vector<bool> used(10000, false);
        if (!lel || !lel->m_objects) return used;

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
        return used;
    }

    int findNextFreeGroupID(LevelEditorLayer* lel, int skipGroup = -1) {
        auto used = buildUsedGroupMap(lel);
        for (int id = 1; id < 10000; ++id) {
            if (id != skipGroup && !used[id]) return id;
        }
        return 1;
    }

    float getCameraCenterX(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer || !ui->m_editorLayer->m_objectLayer) {
            return 300.f;
        }
        float camX = -ui->m_editorLayer->m_objectLayer->getPositionX();
        float snapped = std::round((camX + 180.f) / 30.f) * 30.f;
        return std::max(180.f, snapped);
    }

    // Builds a solid block topped with a 3D frame + glow accent so gameplay looks great immediately
    void appendStyledBlock(std::ostringstream& ss, float x, float topY, int groupID) {
        ss << "1,1,2," << x << ",3," << topY
           << ",21," << g_state.baseChannel << ",22," << g_state.detailChannel << ",57," << groupID << ";";
        ss << "1,503,2," << x << ",3," << topY
           << ",21," << g_state.glowChannel << ",41,1,24,5,25,2,32,0.8,57," << groupID << ";";
        if (topY > 45.f) {
            ss << "1,211,2," << x << ",3," << (topY - 30.f)
               << ",21," << g_state.baseChannel << ",57," << groupID << ";";
        }
    }

    // 1. CUBE: Strictly trajectory-verified (+30u max step-up, wide runways, reachable orbs & pads)
    void appendCubeSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, bool withCoin, std::mt19937& rng) {
        for (int i = 0; i < 4; ++i) {
            appendStyledBlock(ss, x + i * 30.f, baseY, groupID);
        }
        ss << "1,12,2," << (x + 30.f) << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        x += 120.f;

        std::uniform_int_distribution<int> dist(0, 3);
        int patterns = tight ? 5 : 4;

        for (int i = 0; i < patterns; ++i) {
            int p = dist(rng);
            if (p == 0) {
                for (int b = 0; b < 6; ++b) {
                    appendStyledBlock(ss, x + b * 30.f, baseY, groupID);
                }
                ss << "1,8,2," << (x + 60.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                if (tight) {
                    ss << "1,8,2," << (x + 90.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                }
                x += 180.f;
            } else if (p == 1) {
                // Reachable +30u -> +60u -> +30u -> 0u staircase (peak jump = 58.75u)
                appendStyledBlock(ss, x, baseY, groupID);
                appendStyledBlock(ss, x + 30.f, baseY, groupID);
                for (int b = 0; b < 4; ++b) {
                    appendStyledBlock(ss, x + 90.f + b * 30.f, baseY + 30.f, groupID);
                }
                for (int b = 0; b < 4; ++b) {
                    appendStyledBlock(ss, x + 240.f + b * 30.f, baseY + 60.f, groupID);
                }
                if (withCoin && i == 1) {
                    ss << "1,1329,2," << (x + 285.f) << ",3," << (baseY + 105.f) << ",57," << groupID << ";";
                }
                for (int b = 0; b < 4; ++b) {
                    appendStyledBlock(ss, x + 390.f + b * 30.f, baseY + 30.f, groupID);
                }
                for (int b = 0; b < 4; ++b) {
                    appendStyledBlock(ss, x + 540.f + b * 30.f, baseY, groupID);
                }
                x += 660.f;
            } else if (p == 2) {
                // Runway -> Yellow Orb (36) -> +30u Platform -> Pink Orb (141) -> Ground Runway
                appendStyledBlock(ss, x, baseY, groupID);
                appendStyledBlock(ss, x + 30.f, baseY, groupID);
                ss << "1,36,2," << (x + 90.f) << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
                for (int b = 0; b < 4; ++b) {
                    appendStyledBlock(ss, x + 180.f + b * 30.f, baseY + 30.f, groupID);
                }
                ss << "1,141,2," << (x + 330.f) << ",3," << (baseY + 65.f) << ",57," << groupID << ";";
                for (int b = 0; b < 5; ++b) {
                    appendStyledBlock(ss, x + 420.f + b * 30.f, baseY, groupID);
                }
                x += 570.f;
            } else {
                // Yellow Pad (35) launch onto +60u elevated platform
                appendStyledBlock(ss, x, baseY, groupID);
                appendStyledBlock(ss, x + 30.f, baseY, groupID);
                ss << "1,35,2," << (x + 30.f) << ",3," << (baseY + 15.f) << ",57," << groupID << ";";
                for (int b = 0; b < 5; ++b) {
                    appendStyledBlock(ss, x + 150.f + b * 30.f, baseY + 60.f, groupID);
                }
                for (int b = 0; b < 4; ++b) {
                    appendStyledBlock(ss, x + 330.f + b * 30.f, baseY, groupID);
                }
                x += 450.f;
            }
        }
    }

    // 2. DASH & ORBS SHOWCASE: Green Dash Orb (1704) + S-Block (1829) + Spider Orb (3004) + Black Orb (1330)
    void appendDashOrbsSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool withCoin) {
        ss << "1,12,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";

        for (int b = 0; b < 4; ++b) appendStyledBlock(ss, x + b * 30.f, baseY, groupID);
        ss << "1,1704,2," << (x + 150.f) << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        for (
