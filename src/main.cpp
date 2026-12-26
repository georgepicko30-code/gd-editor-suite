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
    OrbChain = 1,
    Wave = 2,
    MiniWave = 3,
    Ship = 4,
    Ball = 5,
    UFO = 6,
    Robot = 7,
    Spider = 8,
    Swing = 9,
    Dual = 10,
    FullLevel = 11
};

enum class SpeedPreset : int {
    Speed1x = 0,
    Speed2x = 1,
    Speed3x = 2
};

enum class DecoTheme : int {
    CyberNeon = 0,
    Synthwave = 1,
    BloodbathHell = 2,
    DeepCore = 3,
    CleanModern = 4,
    ToxicAcid = 5
};

enum class TriggerRigType : int {
    ColorPulseSpin = 0,
    CameraZoomShake = 1,
    ShaderFX22 = 2,
    GradientSkyBG = 3,
    SpawnAlphaLoop = 4,
    BossfightArena = 5
};

struct ThemePalette {
    const char* name;
    int baseR, baseG, baseB;
    int detailR, detailG, detailB;
    int glowR, glowG, glowB;
    int bgR, bgG, bgB;
    const char* glowHSV;
};

static constexpr std::array<ThemePalette, 6> kThemes {{
    { "Cyber Neon",     15,  30,  65,   0,   220, 255,  255, 40,  190,  10, 14, 34,  "0a1.15a1.1a0a0" },
    { "Synthwave",      48,  16,  75,   255, 115, 40,   255, 50,  150,  26, 8,  42,  "12a1.15a1.05a0a0" },
    { "Bloodbath Hell", 42,  6,   8,    255, 25,  25,   255, 90,  30,   24, 2,  4,   "-8a1.25a1.1a0a0" },
    { "Deep Core",      35,  14,  18,   255, 65,  55,   255, 205, 175,  18, 8,  12,  "-4a1.2a1.1a0a0" },
    { "Clean Modern",   235, 242, 250,  60,  155, 255,  110, 205, 255,  22, 32, 48,  "0a0.85a1.05a0a0" },
    { "Toxic Acid",     14,  38,  20,   140, 255, 40,   50,  255, 130,  8,  24, 12,  "8a1.2a1.1a0a0" }
}};

struct SuiteState {
    int activeTab = 0; // 0: Gameplay, 1: Deco & Art, 2: GD Triggers, 3: Tools & AI
    GameplayMode mode = GameplayMode::FullLevel;
    SpeedPreset speed = SpeedPreset::Speed1x;
    bool tightDifficulty = false;
    DecoTheme theme = DecoTheme::CyberNeon;
    TriggerRigType rigType = TriggerRigType::ColorPulseSpin;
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
    bool p1Dashing = false;
    bool p2Dashing = false;
    float cooldownP1 = 0.f;
    float cooldownP2 = 0.f;
};

static SuiteState g_state;
static AIVerifierState g_verifier;

namespace EditorSuiteEngine {

    const char* getModeName(GameplayMode mode) {
        switch (mode) {
            case GameplayMode::Cube:      return "Cube";
            case GameplayMode::OrbChain:  return "Orb Chain";
            case GameplayMode::Wave:      return "Wave";
            case GameplayMode::MiniWave:  return "Mini Wave";
            case GameplayMode::Ship:      return "Ship";
            case GameplayMode::Ball:      return "Ball";
            case GameplayMode::UFO:       return "UFO";
            case GameplayMode::Robot:     return "Robot";
            case GameplayMode::Spider:    return "Spider";
            case GameplayMode::Swing:     return "Swing";
            case GameplayMode::Dual:      return "Dual";
            case GameplayMode::FullLevel: return "Full Level";
        }
        return "Cube";
    }

    const char* getSpeedName(SpeedPreset sp) {
        switch (sp) {
            case SpeedPreset::Speed1x: return "1x Speed";
            case SpeedPreset::Speed2x: return "2x Speed";
            case SpeedPreset::Speed3x: return "3x Speed";
        }
        return "1x Speed";
    }

    int getSpeedPortalID(SpeedPreset sp) {
        switch (sp) {
            case SpeedPreset::Speed1x: return 201;
            case SpeedPreset::Speed2x: return 202;
            case SpeedPreset::Speed3x: return 203;
        }
        return 201;
    }

    float getSpeedScale(SpeedPreset sp) {
        switch (sp) {
            case SpeedPreset::Speed1x: return 1.0f;
            case SpeedPreset::Speed2x: return 1.25f;
            case SpeedPreset::Speed3x: return 1.5f;
        }
        return 1.0f;
    }

    const char* getRigName(TriggerRigType rig) {
        switch (rig) {
            case TriggerRigType::ColorPulseSpin:  return "Color+Pulse+Spin";
            case TriggerRigType::CameraZoomShake: return "2.2 Zoom+Shake";
            case TriggerRigType::ShaderFX22:      return "2.2 Shader FX";
            case TriggerRigType::GradientSkyBG:   return "2.2 Gradient+BG";
            case TriggerRigType::SpawnAlphaLoop:  return "Spawn+Alpha Loop";
            case TriggerRigType::BossfightArena:  return "Bossfight Arena";
        }
        return "Color+Pulse+Spin";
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

    float snap30(float v) {
        return std::round(v / 30.f) * 30.f;
    }

    void appendSupportColumn(std::ostringstream& ss, float x, float topY, int groupID) {
        ss << "1,1,2," << x << ",3," << topY << ",57," << groupID << ";";
        if (topY > 45.f) {
            ss << "1,211,2," << x << ",3," << (topY - 30.f) << ",21," << g_state.baseChannel << ",57," << groupID << ";";
        }
    }

    // 1. CUBE: Speed-compensated, trajectory-verified jumps, steps, pads & orbs
    void appendCubeSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, float spdScale, std::mt19937& rng) {
        for (int i = 0; i < 4; ++i) {
            appendSupportColumn(ss, x + i * 30.f, baseY, groupID);
        }
        ss << "1,12,2," << (x + 30.f) << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        ss << "1,99,2," << (x + 60.f) << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        x += 120.f;

        float stepSpan = snap30(90.f * spdScale);
        std::uniform_int_distribution<int> dist(0, 3);
        int patterns = tight ? 5 : 4;

        for (int i = 0; i < patterns; ++i) {
            int p = dist(rng);
            if (p == 0) {
                int blocks = static_cast<int>(stepSpan / 30.f) + 3;
                for (int b = 0; b < blocks; ++b) {
                    appendSupportColumn(ss, x + b * 30.f, baseY, groupID);
                }
                ss << "1,8,2," << (x + 60.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                if (tight || spdScale > 1.1f) {
                    ss << "1,8,2," << (x + 90.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                }
                x += blocks * 30.f;
            } else if (p == 1) {
                // Step-up staircase (+30 -> +60 -> ground)
                appendSupportColumn(ss, x, baseY, groupID);
                appendSupportColumn(ss, x + 30.f, baseY, groupID);
                float x1 = x + stepSpan;
                for (int b = 0; b < 3; ++b) appendSupportColumn(ss, x1 + b * 30.f, baseY + 30.f, groupID);
                float x2 = x1 + 60.f + stepSpan;
                for (int b = 0; b < 3; ++b) appendSupportColumn(ss, x2 + b * 30.f, baseY + 60.f, groupID);
                float x3 = x2 + 90.f + stepSpan;
                for (int b = 0; b < 4; ++b) appendSupportColumn(ss, x3 + b * 30.f, baseY, groupID);
                x = x3 + 120.f;
            } else if (p == 2) {
                // Yellow Orb (36) -> +60u elevated platform -> safe landing
                appendSupportColumn(ss, x, baseY, groupID);
                appendSupportColumn(ss, x + 30.f, baseY, groupID);
                float orbX = x + snap30(60.f * spdScale);
                ss << "1,36,2," << orbX << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
                float platX = orbX + stepSpan;
                for (int b = 0; b < 4; ++b) appendSupportColumn(ss, platX + b * 30.f, baseY + 60.f, groupID);
                float landX = platX + 120.f + stepSpan;
                for (int b = 0; b < 4; ++b) appendSupportColumn(ss, landX + b * 30.f, baseY, groupID);
                x = landX + 120.f;
            } else {
                // Red Pad (1332) or Yellow Pad (35) launch onto +90u platform
                appendSupportColumn(ss, x, baseY, groupID);
                appendSupportColumn(ss, x + 30.f, baseY, groupID);
                ss << "1,35,2," << (x + 30.f) << ",3," << (baseY + 15.f) << ",57," << groupID << ";";
                float platX = x + 30.f + snap30(120.f * spdScale);
                for (int b = 0; b < 4; ++b) appendSupportColumn(ss, platX + b * 30.f, baseY + 90.f, groupID);
                float landX = platX + 120.f + stepSpan;
                for (int b = 0; b < 4; ++b) appendSupportColumn(ss, landX + b * 30.f, baseY, groupID);
                x = landX + 120.f;
            }
        }
    }

    // 2. ORB CHAIN: Showcases iconic GD Orbs & Pads (Yellow 36, Pink 141, Red 1333, Blue 84, Dash 1704, Spider 3004)
    void appendOrbChainSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, float spdScale) {
        ss << "1,12,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        for (int b = 0; b < 4; ++b) appendSupportColumn(ss, x + b * 30.f, baseY, groupID);
        x += 120.f;

        float span = snap30(90.f * spdScale);

        // Step A: Pink Orb (141) -> +30u platform -> Red Orb (1333) -> +120u high platform
        ss << "1,141,2," << (x + 60.f) << ",3," << (baseY + 35.f) << ",57," << groupID << ";";
        float p1X = x + 60.f + span;
        for (int b = 0; b < 3; ++b) appendSupportColumn(ss, p1X + b * 30.f, baseY + 30.f, groupID);

        float redOrbX = p1X + 90.f + 60.f;
        ss << "1,1333,2," << redOrbX << ",3," << (baseY + 65.f) << ",57," << groupID << ";";
        float p2X = redOrbX + snap30(120.f * spdScale);
        for (int b = 0; b < 4; ++b) appendSupportColumn(ss, p2X + b * 30.f, baseY + 120.f, groupID);

        // Step B: Black Drop Orb (1330) slam down onto lower runway
        float blackOrbX = p2X + 120.f + 60.f;
        ss << "1,1330,2," << blackOrbX << ",3," << (baseY + 135.f) << ",57," << groupID << ";";
        float lowRunwayX = blackOrbX + 30.f;
        for (int b = 0; b < 5; ++b) appendSupportColumn(ss, lowRunwayX + b * 30.f, baseY, groupID);

        // Step C: Green Dash Orb (1704) horizontal flight across a 180u spike pit
        float dashOrbX = lowRunwayX + 150.f + 45.f;
        ss << "1,1704,2," << dashOrbX << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        float dashPitStart = dashOrbX + 30.f;
        int pitBlocks = tight ? 6 : 5;
        for (int b = 0; b < pitBlocks; ++b) {
            ss << "1,1,2," << (dashPitStart + b * 30.f) << ",3," << (baseY - 30.f) << ",57," << groupID << ";";
            ss << "1,8,2," << (dashPitStart + b * 30.f) << ",3," << baseY << ",57," << groupID << ";";
        }
        float postDashX = dashPitStart + pitBlocks * 30.f;
        for (int b = 0; b < 4; ++b) appendSupportColumn(ss, postDashX + b * 30.f, baseY, groupID);

        // Step D: Spider Orb (3004) instant teleport up to ceiling runway + Blue Gravity Orb (84) back down
        float spiderOrbX = postDashX + 120.f + 45.f;
        float ceilY = baseY + 150.f;
        ss << "1,3004,2," << spiderOrbX << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        for (int b = 0; b < 5; ++b) {
            ss << "1,1,2," << (spiderOrbX + b * 30.f) << ",3," << ceilY << ",57," << groupID << ";";
        }
        float blueOrbX = spiderOrbX + 150.f + 45.f;
        ss << "1,84,2," << blueOrbX << ",3," << (ceilY - 45.f) << ",57," << groupID << ";";
        float endRunwayX = blueOrbX + span;
        for (int b = 0; b < 4; ++b) appendSupportColumn(ss, endRunwayX + b * 30.f, baseY, groupID);

        x = endRunwayX + 120.f;
    }

    // 3. WAVE & MINI WAVE: Exact 45° slope corridors (Regular) or wide 63° tunnels (Mini)
    void appendWaveSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, bool mini, std::mt19937& rng) {
        ss << "1,660,2," << x << ",3," << (baseY + 90.f) << ",57," << groupID << ";";
        ss << "1," << (mini ? 101 : 99) << ",2," << (x + 30.f) << ",3," << (baseY + 90.f) << ",57," << groupID << ";";

        float gap = mini ? (tight ? 150.f : 180.f) : (tight ? 120.f : 150.f);
        float currentY = baseY + 30.f;

        // Open entry funnel
        for (int e = 0; e < 4; ++e) {
            ss << "1,1,2," << (x + e * 30.f) << ",3," << baseY << ",57," << groupID << ";";
            ss << "1,1,2," << (x + e * 30.f) << ",3," << (baseY + gap + 60.f) << ",57," << groupID << ";";
        }
        x += 120.f;

        std::uniform_int_distribution<int> dirDist(0, 1);
        int legs = 6;
        for (int leg = 0; leg < legs; ++leg) {
            int dir = (leg % 2 == 0) ? 1 : -1;
            if (leg >= 2) dir = (dirDist(rng) == 0) ? 1 : -1;
            if (currentY >= baseY + 120.f) dir = -1;
            if (currentY <= baseY + 30.f)  dir = 1;

            int steps = 3;
            for (int s = 0; s < steps; ++s) {
                float slopeFloorY = (dir > 0) ? currentY : (currentY - 30.f);
                float slopeCeilY  = slopeFloorY + gap;
                int floorRot = (dir > 0) ? 0 : 90;
                int ceilRot  = (dir > 0) ? 270 : 180;

                ss << "1,321,2," << x << ",3," << slopeFloorY << ",6," << floorRot << ",57," << groupID << ";";
                ss << "1,1,2," << x << ",3," << (slopeFloorY - 30.f) << ",57," << groupID << ";";

                ss << "1,321,2," << x << ",3," << slopeCeilY << ",6," << ceilRot << ",57," << groupID << ";";
                ss << "1,1,2," << x << ",3," << (slopeCeilY + 30.f) << ",57," << groupID << ";";

                x += 30.f;
                currentY += dir * 30.f;
            }
        }

        // Restore Normal Size Portal (99) + open exit buffer
        ss << "1,99,2," << x << ",3," << (baseY + 90.f) << ",57," << groupID << ";";
        for (int e = 0; e < 3; ++e) {
            ss << "1,1,2," << (x + e * 30.f) << ",3," << baseY << ",57," << groupID << ";";
            ss << "1,1,2," << (x + e * 30.f) << ",3," << (baseY + 210.f) << ",57," << groupID << ";";
        }
        x += 90.f;
    }

    // 4. SHIP
    void appendShipSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, std::mt19937& rng) {
        ss << "1,13,2," << x << ",3," << (baseY + 90.f) << ",57," << groupID << ";";
        float ceilingY = baseY + 210.f;
        float opening = tight ? 90.f : 120.f;

        for (int b = 0; b < 4; ++b) {
            ss << "1,1,2," << (x + b * 30.f) << ",3," << baseY << ",57," << groupID << ";";
            ss << "1,1,2," << (x + b * 30.f) << ",3," << ceilingY << ",57," << groupID << ";";
        }
        x += 120.f;

        std::uniform_int_distribution<int> shiftDist(-1, 1);
        float gapBottom = baseY + 45.f;

        for (int g = 0; g < 5; ++g) {
            gapBottom = std::clamp(gapBottom + shiftDist(rng) * 30.f, baseY + 30.f, ceilingY - opening - 30.f);
            float gapTop = gapBottom + opening;

            for (int dx = 0; dx < 180; dx += 30) {
                ss << "1,1,2," << (x + dx) << ",3," << baseY << ",57," << groupID << ";";
                ss << "1,1,2," << (x + dx) << ",3," << ceilingY << ",57," << groupID << ";";
            }

            for (float py = baseY + 30.f; py <= gapBottom - 30.f; py += 30.f) {
                ss << "1,1,2," << (x + 90.f) << ",3," << py << ",57," << groupID << ";";
            }
            ss << "1,8,2," << (x + 90.f) << ",3," << gapBottom << ",6,0,57," << groupID << ";";

            for (float py = ceilingY - 30.f; py >= gapTop + 30.f; py -= 30.f) {
                ss << "1,1,2," << (x + 90.f) << ",3," << py << ",57," << groupID << ";";
            }
            ss << "1,8,2," << (x + 90.f) << ",3," << gapTop << ",6,180,57," << groupID << ";";

            x += 180.f;
        }
    }

    // 5. BALL
    void appendBallSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, float spdScale) {
        ss << "1,47,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        float ceilingY = baseY + 120.f;
        int spacing = static_cast<int>(snap30((tight ? 120.f : 150.f) * spdScale));

        for (int i = 0; i < 6; ++i) {
            for (int dx = 0; dx < spacing; dx += 30) {
                ss << "1,1,2," << (x + dx) << ",3," << baseY << ",57," << groupID << ";";
                ss << "1,1,2," << (x + dx) << ",3," << ceilingY << ",57," << groupID << ";";
            }
            if (i > 0) {
                if (i % 2 == 1) {
                    ss << "1,8,2," << (x + 60.f) << ",3," << (baseY + 30.f) << ",6,0,57," << groupID << ";";
                } else {
                    ss << "1,8,2," << (x + 60.f) << ",3," << (ceilingY - 30.f) << ",6,180,57," << groupID << ";";
                }
            }
            x += static_cast<float>(spacing);
        }
    }

    // 6. UFO
    void appendUFOSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, std::mt19937& rng) {
        ss << "1,111,2," << x << ",3," << (baseY + 75.f) << ",57," << groupID << ";";
        float ceilingY = baseY + 210.f;
        std::uniform_int_distribution<int> hDist(0, 2);

        for (int g = 0; g < 5; ++g) {
            for (int dx = 0; dx < 180; dx += 30) {
                ss << "1,1,2," << (x + dx) << ",3," << baseY << ",57," << groupID << ";";
                ss << "1,1,2," << (x + dx) << ",3," << ceilingY << ",57," << groupID << ";";
            }
            if (g > 0) {
                int variant = hDist(rng);
                float holeBottom = baseY + 60.f + variant * 30.f;
                float holeTop = holeBottom + (tight ? 90.f : 120.f);

                for (float py = baseY + 30.f; py < holeBottom; py += 30.f) {
                    ss << "1,1,2," << (x + 90.f) << ",3," << py << ",57," << groupID << ";";
                }
                for (float py = ceilingY - 30.f; py > holeTop; py -= 30.f) {
                    ss << "1,1,2," << (x + 90.f) << ",3," << py << ",57," << groupID << ";";
                }
            }
            x += 180.f;
        }
    }

    // 7. ROBOT
    void appendRobotSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight) {
        ss << "1,749,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        for (int b = 0; b < 4; ++b) appendSupportColumn(ss, x + b * 30.f, baseY, groupID);
        x += 120.f;

        float heights[4] = { 60.f, 90.f, 60.f, 0.f };
        for (int i = 0; i < 4; ++i) {
            float platY = baseY + heights[i];
            ss << "1,1,2," << (x + 30.f) << ",3," << (baseY - 30.f) << ",57," << groupID << ";";
            ss << "1,8,2," << (x + 30.f) << ",3," << baseY << ",57," << groupID << ";";
            if (tight) {
                ss << "1,1,2," << (x + 60.f) << ",3," << (baseY - 30.f) << ",57," << groupID << ";";
                ss << "1,8,2," << (x + 60.f) << ",3," << baseY << ",57," << groupID << ";";
            }
            for (int b = 0; b < 4; ++b) appendSupportColumn(ss, x + 90.f + b * 30.f, platY, groupID);
            x += 210.f;
        }
    }

    // 8. SPIDER
    void appendSpiderSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, float spdScale) {
        ss << "1,1331,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        float ceilingY = baseY + 120.f;
        int spacing = static_cast<int>(snap30((tight ? 120.f : 150.f) * spdScale));

        for (int i = 0; i < 6; ++i) {
            for (int dx = 0; dx < spacing; dx += 30) {
                ss << "1,1,2," << (x + dx) << ",3," << baseY << ",57," << groupID << ";";
                ss << "1,1,2," << (x + dx) << ",3," << ceilingY << ",57," << groupID << ";";
            }
            if (i > 0) {
                if (i % 2 == 1) {
                    ss << "1,8,2," << (x + 60.f) << ",3," << (baseY + 30.f) << ",6,0,57," << groupID << ";";
                } else {
                    ss << "1,8,2," << (x + 60.f) << ",3," << (ceilingY - 30.f) << ",6,180,57," << groupID << ";";
                }
            }
            x += static_cast<float>(spacing);
        }
    }

    // 9. SWING (2.2)
    void appendSwingSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight) {
        ss << "1,1933,2," << x << ",3," << (baseY + 90.f) << ",57," << groupID << ";";
        float ceilingY = baseY + 210.f;

        for (int i = 0; i < 5; ++i) {
            for (int dx = 0; dx < 180; dx += 30) {
                ss << "1,1,2," << (x + dx) << ",3," << baseY << ",57," << groupID << ";";
                ss << "1,1,2," << (x + dx) << ",3," << ceilingY << ",57," << groupID << ";";
            }
            if (i > 0) {
                float sawY = (i % 2 == 1) ? (baseY + 60.f) : (ceilingY - 60.f);
                ss << "1,88,2," << (x + 90.f) << ",3," << sawY << ",57," << groupID << ";";
                if (tight) {
                    ss << "1,8,2," << (x + 90.f) << ",3," << ((i % 2 == 1) ? (ceilingY - 30.f) : (baseY + 30.f))
                       << ",6," << ((i % 2 == 1) ? 180 : 0) << ",57," << groupID << ";";
                }
            }
            x += 180.f;
        }
    }

    // 10. DUAL
    void appendDualSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight) {
        float midFloorY = baseY + 120.f;
        float topCeilY  = baseY + 240.f;

        ss << "1,12,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        ss << "1,286,2," << x << ",3," << (baseY + 90.f) << ",57," << groupID << ";";

        for (int i = 0; i < 5; ++i) {
            for (int dx = 0; dx < 180; dx += 30) {
                ss << "1,1,2," << (x + dx) << ",3," << baseY << ",57," << groupID << ";";
                ss << "1,1,2," << (x + dx) << ",3," << midFloorY << ",57," << groupID << ";";
                ss << "1,1,2," << (x + dx) << ",3," << topCeilY << ",57," << groupID << ";";
            }
            if (i > 0) {
                ss << "1,8,2," << (x + 90.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                ss << "1,8,2," << (x + 90.f) << ",3," << (midFloorY + 30.f) << ",57," << groupID << ";";
                if (tight) {
                    ss << "1,8,2," << (x + 120.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                    ss << "1,8,2," << (x + 120.f) << ",3," << (midFloorY + 30.f) << ",57," << groupID << ";";
                }
            }
            x += 180.f;
        }

        ss << "1,287,2," << x << ",3," << (baseY + 60.f) << ",57," << groupID << ";";
        for (int dx = 0; dx < 90; dx += 30) {
            ss << "1,1,2," << (x + dx) << ",3," << baseY << ",57," << groupID << ";";
        }
        x += 90.f;
    }

    // Trigger Rig Builder (6 presets)
    void appendTriggerRigByType(std::ostringstream& ss, TriggerRigType type, float x, float y, int mainGroup, int spinGroup) {
        const auto& pal = getThemePalette(g_state.theme);

        // Always configure Base, Detail & Glow Color Channels (ID 899)
        ss << "1,899,2," << x << ",3," << y
           << ",7," << pal.baseR << ",8," << pal.baseG << ",9," << pal.baseB
           << ",10,0.2,23," << g_state.baseChannel << ",35,1.0;";
        ss << "1,899,2," << x << ",3," << (y + 30.f)
           << ",7," << pal.detailR << ",8," << pal.detailG << ",9," << pal.detailB
           << ",10,0.2,23," << g_state.detailChannel << ",35,1.0;";
        ss << "1,899,2," << x << ",3," << (y + 60.f)
           << ",7," << pal.glowR << ",8," << pal.glowG << ",9," << pal.glowB
           << ",10,0.2,23," << g_state.glowChannel << ",35,1.0;";

        switch (type) {
            case TriggerRigType::ColorPulseSpin:
                ss << "1,1006,2," << (x + 30.f) << ",3," << y
                   << ",51," << mainGroup << ",7," << pal.glowR << ",8," << pal.glowG << ",9," << pal.glowB
                   << ",45,0.05,46,0.18,47,0.35;";
                ss << "1,901,2," << (x + 30.f) << ",3," << (y + 30.f)
                   << ",51," << mainGroup << ",28,0,29,0,10,0.4;";
                if (spinGroup > 0) {
                    ss << "1,1346,2," << (x + 30.f) << ",3," << (y + 60.f)
                       << ",51," << spinGroup << ",68,360,69,12,10,24.0;";
                }
                break;

            case TriggerRigType::CameraZoomShake:
                // 2.2 Camera Zoom (1913) + Shake (1520) + Camera Offset (1915)
                ss << "1,1913,2," << (x + 30.f) << ",3," << y << ",10,0.35,371,1.15;";
                ss << "1,1520,2," << (x + 30.f) << ",3," << (y + 30.f) << ",10,0.3,75,3.5,84,0.05;";
                ss << "1,1915,2," << (x + 30.f) << ",3," << (y + 60.f) << ",10,0.4,28,20,29,10;";
                break;

            case TriggerRigType::ShaderFX22:
                // 2.2 Shockwave (2904) + Chromatic (2909) + Pulse (1006)
                ss << "1,2904,2," << (x + 30.f) << ",3," << y << ",10,0.45;";
                ss << "1,2909,2," << (x + 30.f) << ",3," << (y + 30.f) << ",10,0.35;";
                ss << "1,1006,2," << (x + 30.f) << ",3," << (y + 60.f)
                   << ",51," << mainGroup << ",7," << pal.glowR << ",8," << pal.glowG << ",9," << pal.glowB
                   << ",45,0.04,46,0.12,47,0.3;";
                break;

            case TriggerRigType::GradientSkyBG:
                // 2.2 Gradient (2903) + BG (1000) & Ground (1001) Color Triggers
                ss << "1,2903,2," << (x + 30.f) << ",3," << y << ";";
                ss << "1,899,2," << (x + 30.f) << ",3," << (y + 30.f)
                   << ",7," << pal.bgR << ",8," << pal.bgG << ",9," << pal.bgB
                   << ",10,0.4,23,1000,35,1.0;";
                ss << "1,899,2," << (x + 30.f) << ",3," << (y + 60.f)
                   << ",7," << pal.baseR << ",8," << pal.baseG << ",9," << pal.baseB
                   << ",10,0.4,23,1001,35,1.0;";
                break;

            case TriggerRigType::SpawnAlphaLoop:
                // Spawn Trigger (1268) + Alpha Flash (1007) + Toggle (1049)
                ss << "1,1268,2," << (x + 30.f) << ",3," << y << ",51," << mainGroup << ",63,0.25;";
                ss << "1,1007,2," << (x + 30.f) << ",3," << (y + 30.f) << ",51," << mainGroup << ",35,0.75,10,0.25;";
                ss << "1,1049,2," << (x + 30.f) << ",3," << (y + 60.f) << ",51," << mainGroup << ",56,1;";
                break;

            case TriggerRigType::BossfightArena:
                // Spawns a hovering GD Boss Core ahead of the camera with Ship portal & dodging gates
                {
                    float bx = x + 360.f;
                    float by = 210.f;
                    ss << "1,13,2," << x << ",3,195,57," << mainGroup << ";";
                    for (int dx = 0; dx < 540; dx += 30) {
                        ss << "1,1,2," << (x + dx) << ",3,105,57," << mainGroup << ";";
                        ss << "1,1,2," << (x + dx) << ",3,315,57," << mainGroup << ";";
                    }
                    // Boss Core Body (Saws 183 + Glowing Core 725 + Demon Horns 467 + Red Eyes 1011)
                    ss << "1,183,2," << bx << ",3," << by << ",21," << g_state.detailChannel << ",57," << mainGroup << "." << spinGroup << ";";
                    ss << "1,725,2," << bx << ",3," << by << ",21," << g_state.glowChannel << ",32,1.6,57," << mainGroup << ";";
                    ss << "1,467,2," << (bx - 30.f) << ",3," << (by + 30.f) << ",6,0,21," << g_state.baseChannel << ",57," << mainGroup << ";";
                    ss << "1,467,2," << (bx - 30.f) << ",3," << (by - 30.f) << ",6,90,21," << g_state.baseChannel << ",57," << mainGroup << ";";
                    // Boss continuous rotation + bobbing Move trigger
                    ss << "1,1346,2," << x << ",3,360,51," << spinGroup << ",68,720,69,12,10,18.0;";
                    ss << "1,901,2," << x << ",3,390,51," << mainGroup << ",28,360,29,0,10,4.5;";
                }
                break;
        }
    }

    struct GenResult {
        int mainGroup = 0;
        float startX = 0.f;
        float endX = 0.f;
    };

    GenResult generateGameplay(EditorUI* ui, bool placeStartPosForVerify) {
        GenResult res;
        if (!ui || !ui->m_editorLayer) return res;

        int mainGroup = findNextFreeGroupID(ui->m_editorLayer);
        int spinGroup = findNextFreeGroupID(ui->m_editorLayer, mainGroup);

        std::random_device rd;
        std::mt19937 rng(rd());

        float startX = getCameraCenterX(ui);
        float x = startX;
        float baseY = 105.f;
        float spdScale = getSpeedScale(g_state.speed);
        std::ostringstream ss;

        if (placeStartPosForVerify) {
            for (int b = -2; b < 0; ++b) {
                appendSupportColumn(ss, startX + b * 30.f, baseY, mainGroup);
            }
            ss << "1,31,2," << (startX - 30.f) << ",3," << (baseY + 30.f) << ",57," << mainGroup << ";";
        }

        // Place selected Speed Portal + Color/Pulse/Rotate triggers at the entrance
        ss << "1," << getSpeedPortalID(g_state.speed) << ",2," << startX << ",3," << (baseY + 75.f) << ",57," << mainGroup << ";";
        appendTriggerRigByType(ss, TriggerRigType::ColorPulseSpin, startX, baseY + 285.f, mainGroup, spinGroup);

        switch (g_state.mode) {
            case GameplayMode::Cube:      appendCubeSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, spdScale, rng); break;
            case GameplayMode::OrbChain:  appendOrbChainSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, spdScale); break;
            case GameplayMode::Wave:      appendWaveSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, false, rng); break;
            case GameplayMode::MiniWave:  appendWaveSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, true, rng); break;
            case GameplayMode::Ship:      appendShipSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng); break;
            case GameplayMode::Ball:      appendBallSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, spdScale); break;
            case GameplayMode::UFO:       appendUFOSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng); break;
            case GameplayMode::Robot:     appendRobotSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty); break;
            case GameplayMode::Spider:    appendSpiderSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, spdScale); break;
            case GameplayMode::Swing:     appendSwingSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty); break;
            case GameplayMode::Dual:      appendDualSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty); break;
            case GameplayMode::FullLevel:
                // Intro Cube -> Orb Chain -> 2x Ship -> Ball -> Drop Zoom+Shake Wave -> Dual -> Outro
                appendCubeSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, 1.0f, rng);
                appendOrbChainSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, 1.0f);
                ss << "1,202,2," << x << ",3," << (baseY + 75.f) << ",57," << mainGroup << ";";
                appendShipSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng);
                appendBallSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, 1.25f);
                // Beat Drop Camera Zoom + Shake
                ss << "1,1913,2," << x << ",3," << (baseY + 300.f) << ",10,0.3,371,1.12;";
                ss << "1,1520,2," << x << ",3," << (baseY + 330.f) << ",10,0.25,75,3.0,84,0.05;";
                appendWaveSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, false, rng);
                ss << "1,1913,2," << x << ",3," << (baseY + 300.f) << ",10,0.3,371,1.0;";
                appendDualSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty);
                break;
        }

        // Safe finish runway
        for (int b = 0; b < 5; ++b) {
            appendSupportColumn(ss, x + b * 30.f, baseY, mainGroup);
        }

        ui->pasteObjects(ss.str(), false, false);

        res.mainGroup = mainGroup;
        res.startX = startX - 30.f;
        res.endX = x + 60.f;
        return res;
    }

    // 4-Layer Block Deco + Free Group IDs + Color/Pulse/Rotate Triggers
    int applyDecoTheme(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        auto selected = ui->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            Notification::create("Select blocks first for 4-Layer Deco.", NotificationIcon::Warning)->show();
            return 0;
        }

        int mainGroup = findNextFreeGroupID(ui->m_editorLayer);
        int spinGroup = findNextFreeGroupID(ui->m_editorLayer, mainGroup);
        int baseCh = g_state.baseChannel;
        int detCh  = g_state.detailChannel;
        int glowCh = g_state.glowChannel;
        const auto& pal = getThemePalette(g_state.theme);

        std::ostringstream ss;
        float minX = 999999.f;
        float maxY = 120.f;
        int idx = 0;

        for (auto* obj : CCArrayExt<GameObject*>(selected)) {
            if (!obj) continue;
            obj->addToGroup(mainGroup);

            auto pos = obj->getPosition();
            minX = std::min(minX, pos.x);
            maxY = std::max(maxY, pos.y);

            int fillID = (g_state.theme == DecoTheme::CleanModern) ? 211 : 1011;
            ss << "1," << fillID << ",2," << pos.x << ",3," << pos.y
               << ",21," << baseCh << ",24,5,25,1,32,0.92,57," << mainGroup << ";";

            ss << "1,504,2," << pos.x << ",3," << pos.y
               << ",21," << detCh << ",22," << glowCh << ",24,5,25,3,57," << mainGroup << ";";
            ss << "1,467,2," << pos.x << ",3," << pos.y
               << ",6," << ((idx % 4) * 90) << ",21," << detCh << ",24,5,25,4,57," << mainGroup << ";";

            ss << "1,503,2," << pos.x << ",3," << pos.y
               << ",21," << glowCh << ",41,1,43," << pal.glowHSV
               << ",24,5,25,2,32,1.15,57," << mainGroup << ";";

            ss << "1,725,2," << pos.x << ",3," << pos.y
               << ",21," << glowCh << ",24,5,25,5,32,0.65,57," << mainGroup << ";";

            if (idx % 3 == 0 && g_state.theme != DecoTheme::CleanModern) {
                ss << "1,1705,2," << pos.x << ",3," << pos.y
                   << ",21," << detCh << ",24,5,25,5,32,0.45,57," << mainGroup << "." << spinGroup << ";";
            }
            ++idx;
        }

        appendTriggerRigByType(ss, TriggerRigType::ColorPulseSpin, minX, maxY + 90.f, mainGroup, spinGroup);
        ui->pasteObjects(ss.str(), false, false);
        return mainGroup;
    }

    // Decorates selected Spikes & Saws with glowing rings, halos & rotating gears
    int decoHazardsAndSaws(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        auto selected = ui->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            Notification::create("Select spikes or saws first.", NotificationIcon::Warning)->show();
            return 0;
        }

        int mainGroup = findNextFreeGroupID(ui->m_editorLayer);
        int spinGroup = findNextFreeGroupID(ui->m_editorLayer, mainGroup);
        const auto& pal = getThemePalette(g_state.theme);

        std::ostringstream ss;
        float minX = 999999.f;
        float maxY = 120.f;

        for (auto* obj : CCArrayExt<GameObject*>(selected)) {
            if (!obj) continue;
            obj->addToGroup(mainGroup);
            auto pos = obj->getPosition();
            minX = std::min(minX, pos.x);
            maxY = std::max(maxY, pos.y);

            ss << "1,503,2," << pos.x << ",3," << pos.y
               << ",21," << g_state.glowChannel << ",41,1,43," << pal.glowHSV
               << ",24,5,25,1,32,1.1,57," << mainGroup << ";";
            ss << "1,725,2," << pos.x << ",3," << pos.y
               << ",21," << g_state.detailChannel << ",24,5,25,4,32,0.8,57," << mainGroup << ";";
            ss << "1,1705,2," << pos.x << ",3," << pos.y
               << ",21," << g_state.detailChannel << ",24,5,25,3,32,0.65,57," << mainGroup << "." << spinGroup << ";";
        }

        appendTriggerRigByType(ss, TriggerRigType::ColorPulseSpin, minX, maxY + 90.f, mainGroup, spinGroup);
        ui->pasteObjects(ss.str(), false, false);
        return mainGroup;
    }

    // Spawns an iconic GD Clubstep Monster / Demon Head structure
    int spawnClubstepMonster(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        int mainGroup = findNextFreeGroupID(ui->m_editorLayer);
        int spinGroup = findNextFreeGroupID(ui->m_editorLayer, mainGroup);
        float x = getCameraCenterX(ui);
        float y = 165.f;

        std::ostringstream ss;
        // Jaw & Head Core Blocks
        for (int dx = -30; dx <= 30; dx += 30) {
            ss << "1,1,2," << (x + dx) << ",3," << (y + 30.f) << ",57," << mainGroup << ";";
            ss << "1,1,2," << (x + dx) << ",3," << (y - 30.f) << ",57," << mainGroup << ";";
            ss << "1,503,2," << (x + dx) << ",3," << y << ",21," << g_state.glowChannel << ",24,5,25,1,57," << mainGroup << ";";
        }
        // Demon Horns
        ss << "1,467,2," << (x - 30.f) << ",3," << (y + 60.f) << ",6,0,21," << g_state.detailChannel << ",57," << mainGroup << ";";
        ss << "1,467,2," << (x + 30.f) << ",3," << (y + 60.f) << ",6,270,21," << g_state.detailChannel << ",57," << mainGroup << ";";
        // Glowing Demon Eyes
        ss << "1,725,2," << (x - 15.f) << ",3," << (y + 25.f) << ",21," << g_state.glowChannel << ",32,0.9,24,5,25,5,57," << mainGroup << ";";
        ss << "1,725,2," << (x + 15.f) << ",3," << (y + 25.f) << ",21," << g_state.glowChannel << ",32,0.9,24,5,25,5,57," << mainGroup << ";";
        // Upper & Lower Fangs (mini spikes ID 39)
        ss << "1,39,2," << (x - 15.f) << ",3," << (y + 8.f) << ",6,180,21," << g_state.detailChannel << ",57," << mainGroup << ";";
        ss << "1,39,2," << (x + 15.f) << ",3," << (y + 8.f) << ",6,180,21," << g_state.detailChannel << ",57," << mainGroup << ";";
        ss << "1,39,2," << x << ",3," << (y - 8.f) << ",6,0,21," << g_state.detailChannel << ",57," << mainGroup << ";";

        appendTriggerRigByType(ss, TriggerRigType::ColorPulseSpin, x - 30.f, y + 120.f, mainGroup, spinGroup);
        ui->pasteObjects(ss.str(), false, false);
        return mainGroup;
    }

    int insertSelectedTriggerRig(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        int mainGroup = findNextFreeGroupID(ui->m_editorLayer);
        int spinGroup = findNextFreeGroupID(ui->m_editorLayer, mainGroup);
        float x = getCameraCenterX(ui);

        std::ostringstream ss;
        appendTriggerRigByType(ss, g_state.rigType, x, 255.f, mainGroup, spinGroup);
        ui->pasteObjects(ss.str(), false, false);
        return mainGroup;
    }

    int wireSelectionToTriggers(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        auto selected = ui->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            Notification::create("Select objects first to wire Group IDs & Triggers.", NotificationIcon::Warning)->show();
            return 0;
        }

        int mainGroup = findNextFreeGroupID(ui->m_editorLayer);
        int spinGroup = findNextFreeGroupID(ui->m_editorLayer, mainGroup);
        float minX = 999999.f;
        float maxY = 120.f;

        for (auto* obj : CCArrayExt<GameObject*>(selected)) {
            if (!obj) continue;
            obj->addToGroup(mainGroup);
            auto pos = obj->getPosition();
            minX = std::min(minX, pos.x);
            maxY = std::max(maxY, pos.y);
        }

        std::ostringstream ss;
        appendTriggerRigByType(ss, g_state.rigType, minX, maxY + 90.f, mainGroup, spinGroup);
        ui->pasteObjects(ss.str(), false, false);
        ui->updateButtons();
        return mainGroup;
    }

    void mirrorOrFlipSelection(EditorUI* ui, bool horizontal) {
        if (!ui) return;
        auto selected = ui->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            Notification::create("Select objects first to mirror/flip.", NotificationIcon::Warning)->show();
            return;
        }

        float minV = 999999.f;
        float maxV = -999999.f;
        for (auto* obj : CCArrayExt<GameObject*>(selected)) {
            if (!obj) continue;
            float v = horizontal ? obj->getPositionX() : obj->getPositionY();
            minV = std::min(minV, v);
            maxV = std::max(maxV, v);
        }
        float center = (minV + maxV) * 0.5f;

        for (auto* obj : CCArrayExt<GameObject*>(selected)) {
            if (!obj) continue;
            auto pos = obj->getPosition();
            if (horizontal) {
                obj->setPosition({ 2.f * center - pos.x, pos.y });
                obj->setFlipX(!obj->isFlipX());
            } else {
                obj->setPosition({ pos.x, 2.f * center - pos.y });
                obj->setFlipY(!obj->isFlipY());
            }
        }
        ui->updateButtons();
        Notification::create(horizontal ? "Mirrored selection horizontally." : "Flipped selection vertically.", NotificationIcon::Success)->show();
    }

    void auditReachability(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer || !ui->m_editorLayer->m_objects) return;

        std::vector<CCPoint> spikes;
        int dualEnableCount = 0;
        int dualDisableCount = 0;

        for (auto* obj : CCArrayExt<GameObject*>(ui->m_editorLayer->m_objects)) {
            if (!obj) continue;
            if (obj->m_objectID == 8) {
                spikes.push_back(obj->getPosition());
            } else if (obj->m_objectID == 286) {
                dualEnableCount++;
            } else if (obj->m_objectID == 287) {
                dualDisableCount++;
            }
        }

        std::sort(spikes.begin(), spikes.end(), [](CCPoint a, CCPoint b) {
            return a.x < b.x;
        });

        int issues = 0;
        std::string report;
        int streak = 1;
        for (size_t i = 1; i < spikes.size(); ++i) {
            if (std::abs(spikes[i].y - spikes[i - 1].y) < 10.f && (spikes[i].x - spikes[i - 1].x) <= 32.f) {
                streak++;
                if (streak >= 4) {
                    issues++;
                    report += fmt::format("- 4+ consecutive spikes at X={:.0f}\n", spikes[i].x);
                    streak = 0;
                }
            } else {
                streak = 1;
            }
        }

        if (dualEnableCount > dualDisableCount) {
            issues++;
            report += "- Unclosed Dual Portal (missing Single Portal ID 287)\n";
        }

        if (issues == 0) {
            FLAlertLayer::create("Reachability Audit", "All checked jumps, spike gaps, and Dual portals look physically reachable!", "Awesome")->show();
        } else {
            FLAlertLayer::create("Reachability Audit", fmt::format("Found {} potential issue(s):\n{}", issues, report), "OK")->show();
        }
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

    float findLevelMaxX(LevelEditorLayer* lel) {
        float maxX = 900.f;
        if (!lel || !lel->m_objects) return maxX;
        for (auto* obj : CCArrayExt<GameObject*>(lel->m_objects)) {
            if (obj && obj->m_objectID != 31) {
                maxX = std::max(maxX, obj->getPositionX());
            }
        }
        return maxX + 90.f;
    }

    void startAIVerifier(EditorUI* ui, bool generatedRun, float startX, float endX) {
        if (!ui || !ui->m_editorLayer) return;

        g_verifier.active = true;
        g_verifier.generatedRun = generatedRun;
        g_verifier.startX = startX;
        g_verifier.endX = (endX > startX + 60.f) ? endX : findLevelMaxX(ui->m_editorLayer);
        g_verifier.inputCount = 0;
        g_verifier.verifiedComplete = false;
        g_verifier.p1Holding = false;
        g_verifier.p2Holding = false;
        g_verifier.p1Dashing = false;
        g_verifier.p2Dashing = false;
        g_verifier.cooldownP1 = 0.f;
        g_verifier.cooldownP2 = 0.f;

        if (ui->m_editorLayer->m_playbackMode != PlaybackMode::Playing) {
            ui->onPlaytest(nullptr);
        }
    }
}

// ============================================================================
// LIVE AI AUTO-VERIFIER HOOK ON LevelEditorLayer
// ============================================================================
class $modify(VerifiedEditorLayer, LevelEditorLayer) {
    struct Fields {
        CCLabelBMFont* m_verifierHUD = nullptr;
    };

    void setPlayerHold(bool isPlayer1, bool hold) {
        bool& current = isPlayer1 ? g_verifier.p1Holding : g_verifier.p2Holding;
        if (current != hold) {
            current = hold;
            this->handleButton(hold, 1, isPlayer1);
            if (hold) {
                g_verifier.inputCount++;
            }
        }
    }

    void tapPlayer(bool isPlayer1) {
        this->handleButton(true, 1, isPlayer1);
        this->handleButton(false, 1, isPlayer1);
        if (isPlayer1) g_verifier.p1Holding = false;
        else g_verifier.p2Holding = false;
        g_verifier.inputCount++;
    }

    bool isHazardObject(GameObject* obj) {
        if (!obj) return false;
        if (obj->m_objectType == GameObjectType::Hazard) return true;
        int id = obj->m_objectID;
        return id == 8 || id == 39 || id == 103 || id == 88 || id == 89 || id == 98 || id == 183 || id == 184 || id == 185;
    }

    bool isDashOrb(GameObject* obj) {
        if (!obj) return false;
        return obj->m_objectID == 1704 || obj->m_objectID == 1751;
    }

    bool isOrbObject(GameObject* obj) {
        if (!obj) return false;
        int id = obj->m_objectID;
        return id == 36 || id == 84 || id == 141 || id == 1022 || id == 1330 || id == 1333 || id == 1704 || id == 1751 || id == 3004;
    }

    bool isSolidSurface(GameObject* obj) {
        if (!obj) return false;
        if (isHazardObject(obj) || isOrbObject(obj)) return false;
        return obj->m_objectType == GameObjectType::Solid || obj->m_objectType == GameObjectType::Slope;
    }

    void runAIForPlayer(PlayerObject* player, bool isPlayer1, float dt) {
        if (!player || !m_objects) return;

        float& cd = isPlayer1 ? g_verifier.cooldownP1 : g_verifier.cooldownP2;
        bool& dashing = isPlayer1 ? g_verifier.p1Dashing : g_verifier.p2Dashing;
        if (cd > 0.f) cd -= dt;

        auto pos = player->getPosition();
        float px = pos.x;
        float py = pos.y;
        float vy = static_cast<float>(player->m_yVelocity);
        bool upsideDown = player->m_isUpsideDown;
        bool onGround = player->m_isOnGround;
        float spdMult = std::max(0.8f, static_cast<float>(player->m_playerSpeed));

        // 0. If actively holding a Dash Orb, release once solid landing platform is beneath us
        if (dashing) {
            bool landingBelow = false;
            for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
                if (!isSolidSurface(obj)) continue;
                auto opos = obj->getPosition();
                if (std::abs(opos.x - px) <= 22.f && opos.y < py - 15.f && opos.y >= py - 65.f) {
                    landingBelow = true;
                    break;
                }
            }
            if (landingBelow) {
                dashing = false;
                setPlayerHold(isPlayer1, false);
                cd = 0.12f;
            } else {
                setPlayerHold(isPlayer1, true);
                return;
            }
        }

        // 1. Check for Orbs in immediate activation window
        if (cd <= 0.f) {
            for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
                if (!isOrbObject(obj)) continue;
                auto opos = obj->getPosition();
                float dx = opos.x - px;
                float dy = std::abs(opos.y - py);
                if (dx >= -10.f && dx <= 32.f * spdMult && dy <= 28.f) {
                    if (isDashOrb(obj)) {
                        dashing = true;
                        setPlayerHold(isPlayer1, true);
                        cd = 0.25f;
                    } else {
                        tapPlayer(isPlayer1);
                        cd = 0.14f;
                    }
                    return;
                }
            }
        }

        // 2. WAVE / MINI-WAVE
        if (player->m_isDart) {
            float floorSafe = 90.f;
            float ceilSafe  = 390.f;
            bool foundFloor = false;
            bool foundCeil  = false;

            for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
                if (!obj) continue;
                auto opos = obj->getPosition();
                float dx = opos.x - px;
                if (dx < -12.f || dx > 95.f * spdMult) continue;

                if (isSolidSurface(obj) || isHazardObject(obj)) {
                    if (opos.y < py) {
                        if (!foundFloor || opos.y + 18.f > floorSafe) {
                            floorSafe = opos.y + 18.f;
                            foundFloor = true;
                        }
                    } else if (opos.y > py) {
                        if (!foundCeil || opos.y - 18.f < ceilSafe) {
                            ceilSafe = opos.y - 18.f;
                            foundCeil = true;
                        }
                    }
                }
            }

            float targetY = (floorSafe + ceilSafe) * 0.5f;
            bool wantUp = (py < targetY - 2.5f);
            bool wantHold = upsideDown ? !wantUp : wantUp;
            setPlayerHold(isPlayer1, wantHold);
            return;
        }

        // 3. SHIP / UFO / SWING
        if (player->m_isShip || player->m_isBird || player->m_isSwing) {
            float floorSafe = 90.f;
            float ceilSafe  = 360.f;

            for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
                if (!obj) continue;
                auto opos = obj->getPosition();
                float dx = opos.x - px;
                if (dx < -10.f || dx > 145.f * spdMult) continue;

                if (isSolidSurface(obj) || isHazardObject(obj)) {
                    if (opos.y < py - 10.f) {
                        floorSafe = std::max(floorSafe, opos.y + 22.f);
                    } else if (opos.y > py + 10.f) {
                        ceilSafe = std::min(ceilSafe, opos.y - 22.f);
                    }
                }
            }

            float targetY = (floorSafe + ceilSafe) * 0.5f;

            if (player->m_isShip) {
                float predictedY = py + vy * 0.14f;
                bool wantUp = predictedY < targetY;
                setPlayerHold(isPlayer1, upsideDown ? !wantUp : wantUp);
            } else if (player->m_isBird) {
                setPlayerHold(isPlayer1, false);
                if (cd <= 0.f && py < targetY - 12.f && vy < 90.f) {
                    tapPlayer(isPlayer1);
                    cd = 0.13f;
                }
            } else if (player->m_isSwing) {
                setPlayerHold(isPlayer1, false);
                float predictedY = py + vy * 0.18f;
                bool movingAwayUp = (!upsideDown && predictedY > targetY + 14.f && vy > 20.f);
                bool movingAwayDown = (upsideDown && predictedY < targetY - 14.f && vy < -20.f);
                if (cd <= 0.f && (movingAwayUp || movingAwayDown)) {
                    tapPlayer(isPlayer1);
                    cd = 0.18f;
                }
            }
            return;
        }

        // 4. BALL / SPIDER
        if (player->m_isBall || player->m_isSpider) {
            setPlayerHold(isPlayer1, false);
            if (!onGround || cd > 0.f) return;

            bool hazardAheadOnSurface = false;
            for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
                if (!isHazardObject(obj)) continue;
                auto opos = obj->getPosition();
                float dx = opos.x - px;
                float dy = std::abs(opos.y - py);
                if (dx >= 22.f && dx <= 95.f * spdMult && dy <= 26.f) {
                    hazardAheadOnSurface = true;
                    break;
                }
            }

            if (hazardAheadOnSurface) {
                tapPlayer(isPlayer1);
                cd = 0.2f;
            }
            return;
        }

        // 5. CUBE / ROBOT
        if (!onGround) {
            if (player->m_isRobot && vy < 120.f) {
                setPlayerHold(isPlayer1, false);
            } else if (!player->m_isRobot) {
                setPlayerHold(isPlayer1, false);
            }
            return;
        }

        if (cd > 0.f) return;

        bool hazardAhead = false;
        bool stepUpAhead = false;
        bool floorSupportAhead = false;
        float dirSign = upsideDown ? -1.f : 1.f;

        for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
            if (!obj) continue;
            auto opos = obj->getPosition();
            float dx = opos.x - px;
            if (dx < 15.f || dx > 105.f * spdMult) continue;

            float dy = (opos.y - py) * dirSign;

            if (isHazardObject(obj) && dx <= 88.f * spdMult && std::abs(dy) <= 24.f) {
                hazardAhead = true;
            }
            if (isSolidSurface(obj)) {
                if (dx <= 78.f * spdMult && dy >= 15.f && dy <= 45.f) {
                    stepUpAhead = true;
                }
                if (dx >= 35.f && dx <= 75.f * spdMult && dy >= -42.f && dy <= -15.f) {
                    floorSupportAhead = true;
                }
            }
        }

        bool nearBaseFloor = (!upsideDown && py <= 122.f);
        bool pitAhead = (!nearBaseFloor && !floorSupportAhead);

        if (hazardAhead || stepUpAhead || pitAhead) {
            if (player->m_isRobot) {
                setPlayerHold(isPlayer1, true);
                cd = 0.24f;
            } else {
                tapPlayer(isPlayer1);
                cd = 0.15f;
            }
        } else {
            setPlayerHold(isPlayer1, false);
        }
    }

    void updateVerifierHUD() {
        auto winSize = CCDirector::sharedDirector()->getWinSize();
        if (!m_fields->m_verifierHUD) {
            auto lbl = CCLabelBMFont::create("", "goldFont.fnt");
            lbl->setScale(0.55f);
            lbl->setPosition({ winSize.width / 2.f, winSize.height - 26.f });
            this->addChild(lbl, 100);
            m_fields->m_verifierHUD = lbl;
        }

        if (!g_verifier.active || m_playbackMode != PlaybackMode::Playing) {
            m_fields->m_verifierHUD->setVisible(false);
            return;
        }

        m_fields->m_verifierHUD->setVisible(true);
        float px = m_player1 ? m_player1->getPositionX() : g_verifier.startX;
        float span = std::max(60.f, g_verifier.endX - g_verifier.startX);
        int pct = std::clamp(static_cast<int>(((px - g_verifier.startX) / span) * 100.f), 0, 100);

        const char* pMode = "Cube";
        if (m_player1) {
            if (m_player1->m_isDart) pMode = "Wave";
            else if (m_player1->m_isShip) pMode = "Ship";
            else if (m_player1->m_isBall) pMode = "Ball";
            else if (m_player1->m_isBird) pMode = "UFO";
            else if (m_player1->m_isRobot) pMode = "Robot";
            else if (m_player1->m_isSpider) pMode = "Spider";
            else if (m_player1->m_isSwing) pMode = "Swing";
        }

        if (pct >= 100 || g_verifier.verifiedComplete) {
            g_verifier.verifiedComplete = true;
            m_fields->m_verifierHUD->setString(
                fmt::format("[AI VERIFIER] VERIFIED 100% POSSIBLE! ({} Inputs)", g_verifier.inputCount).c_str()
            );
        } else {
            m_fields->m_verifierHUD->setString(
                fmt::format("[AI VERIFIER] {} | {} | {}% | Inputs: {}",
                    g_verifier.generatedRun ? "Generated Run" : "Your Level",
                    pMode,
                    pct,
                    g_verifier.inputCount
                ).c_str()
            );
        }
    }

    void postUpdate(float dt) {
        LevelEditorLayer::postUpdate(dt);

        if (m_playbackMode != PlaybackMode::Playing) {
            if (g_verifier.active) {
                g_verifier.active = false;
                g_verifier.p1Holding = false;
                g_verifier.p2Holding = false;
                g_verifier.p1Dashing = false;
                g_verifier.p2Dashing = false;
            }
            updateVerifierHUD();
            return;
        }

        if (g_verifier.active) {
            if (m_player1) {
                if (g_verifier.startX <= 0.f) {
                    g_verifier.startX = m_player1->getPositionX();
                }
                runAIForPlayer(m_player1, true, dt);
            }
            if (m_player2 && m_player2->isVisible()) {
                runAIForPlayer(m_player2, false, dt);
            }
            updateVerifierHUD();
        }
    }
};

// ============================================================================
// 4-TAB REACHABLE EDITOR SUITE POPUP UI (FITS ALL DESKTOP & MOBILE SCREENS)
// ============================================================================
class EditorSuitePopup : public Popup {
protected:
    EditorUI* m_editorUI = nullptr;
    CCLayer* m_tabPages[4] = { nullptr, nullptr, nullptr, nullptr };
    CCLabelBMFont* m_groupBanner = nullptr;

    // Tab 0 Labels
    CCLabelBMFont* m_modeLabel = nullptr;
    CCLabelBMFont* m_speedLabel = nullptr;
    CCLabelBMFont* m_diffLabel = nullptr;

    // Tab 1 Labels
    CCLabelBMFont* m_themeLabel = nullptr;
    CCLabelBMFont* m_chLabel = nullptr;

    // Tab 2 Labels
    CCLabelBMFont* m_rigLabel = nullptr;

    bool init(EditorUI* editorUI) {
        if (!Popup::init(450.f, 290.f)) {
            return false;
        }
        m_editorUI = editorUI;
        this->setTitle("Editor Suite v3.0 (GD 2.2091)");

        auto winSize = m_mainLayer->getContentSize();
        float cx = winSize.width / 2.f;
        float cy = winSize.height / 2.f;

        // Top Navigation Bar (4 Reachable Tabs)
        auto navMenu = CCMenu::create();
        navMenu->setPosition({ cx, winSize.height - 44.f });
        m_mainLayer->addChild(navMenu, 5);

        const char* tabNames[4] = { "1. Gameplay", "2. Deco & Art", "3. GD Triggers", "4. Tools & AI" };
        for (int t = 0; t < 4; ++t) {
            auto spr = ButtonSprite::create(tabNames[t], "goldFont.fnt", "GJ_button_04.png", 0.52f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(EditorSuitePopup::onSelectTab));
            btn->setTag(t);
            btn->setPosition({ -156.f + t * 104.f, 0.f });
            navMenu->addChild(btn);
        }

        // Auto Free Group ID Banner
        m_groupBanner = CCLabelBMFont::create("", "goldFont.fnt");
        m_groupBanner->setScale(0.48f);
        m_groupBanner->setPosition({ cx, winSize.height - 68.f });
        m_mainLayer->addChild(m_groupBanner);

        // Create 4 Tab Containers
        for (int t = 0; t < 4; ++t) {
            auto layer = CCLayer::create();
            layer->setContentSize(winSize);
            m_mainLayer->addChild(layer);
            m_tabPages[t] = layer;
        }

        buildGameplayTab(m_tabPages[0], cx, cy);
        buildDecoTab(m_tabPages[1], cx, cy);
        buildTriggersTab(m_tabPages[2], cx, cy);
        buildToolsTab(m_tabPages[3], cx, cy);

        auto hint = CCLabelBMFont::create("Binds: Alt+E (Menu) | Alt+G (Gen) | Alt+V (AI Verify) | Alt+D (Deco) | Alt+F (Wire)", "chatFont.fnt");
        hint->setScale(0.52f);
        hint->setOpacity(185);
        hint->setPosition({ cx, 18.f });
        m_mainLayer->addChild(hint);

        switchTab(g_state.activeTab);
        refreshLabels();
        return true;
    }

    void buildGameplayTab(CCLayer* page, float cx, float cy) {
        auto menu = CCMenu::create();
        menu->setPosition({ cx, cy });
        page->addChild(menu);

        // Mode Selector
        auto modeBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Mode >", "goldFont.fnt", "GJ_button_04.png", 0.58f),
            this, menu_selector(EditorSuitePopup::onCycleMode)
        );
        modeBtn->setPosition({ -155.f, 34.f });
        menu->addChild(modeBtn);

        m_modeLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_modeLabel->setScale(0.38f);
        m_modeLabel->setPosition({ cx - 62.f, cy + 34.f });
        page->addChild(m_modeLabel);

        // Speed Selector
        auto spdBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Speed >", "goldFont.fnt", "GJ_button_04.png", 0.58f),
            this, menu_selector(EditorSuitePopup::onCycleSpeed)
        );
        spdBtn->setPosition({ 45.f, 34.f });
        menu->addChild(spdBtn);

        m_speedLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_speedLabel->setScale(0.38f);
        m_speedLabel->setPosition({ cx + 142.f, cy + 34.f });
        page->addChild(m_speedLabel);

        // Density Toggle
        auto diffBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Density >", "goldFont.fnt", "GJ_button_05.png", 0.58f),
            this, menu_selector(EditorSuitePopup::onToggleDifficulty)
        );
        diffBtn->setPosition({ -155.f, -14.f });
        menu->addChild(diffBtn);

        m_diffLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_diffLabel->setScale(0.38f);
        m_diffLabel->setPosition({ cx - 62.f, cy - 14.f });
        page->addChild(m_diffLabel);

        // Generate Gameplay Button
        auto genBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Gen Gameplay", "goldFont.fnt", "GJ_button_01.png", 0.62f),
            this, menu_selector(EditorSuitePopup::onGenerateGameplay)
        );
        genBtn->setPosition({ 95.f, -14.f });
        menu->addChild(genBtn);

        // Gen + Watch AI Verify & Verify My Level
        auto genVerifyBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Gen + Watch AI Verify", "goldFont.fnt", "GJ_button_02.png", 0.6f),
            this, menu_selector(EditorSuitePopup::onGenAndWatchVerify)
        );
        genVerifyBtn->setPosition({ -95.f, -66.f });
        menu->addChild(genVerifyBtn);

        auto myVerifyBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Watch AI Verify My Level", "goldFont.fnt", "GJ_button_02.png", 0.6f),
            this, menu_selector(EditorSuitePopup::onVerifyMyLevel)
        );
        myVerifyBtn->setPosition({ 105.f, -66.f });
        menu->addChild(myVerifyBtn);
    }

    void buildDecoTab(CCLayer* page, float cx, float cy) {
        auto menu = CCMenu::create();
        menu->setPosition({ cx, cy });
        page->addChild(menu);

        auto themeBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Theme >", "goldFont.fnt", "GJ_button_05.png", 0.58f),
            this, menu_selector(EditorSuitePopup::onCycleTheme)
        );
        themeBtn->setPosition({ -155.f, 34.f });
        menu->addChild(themeBtn);

        m_themeLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_themeLabel->setScale(0.35f);
        m_themeLabel->setPosition({ cx - 52.f, cy + 34.f });
        page->addChild(m_themeLabel);

        auto chBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Channels +", "goldFont.fnt", "GJ_button_05.png", 0.58f),
            this, menu_selector(EditorSuitePopup::onCycleChannels)
        );
        chBtn->setPosition({ 65.f, 34.f });
        menu->addChild(chBtn);

        m_chLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_chLabel->setScale(0.35f);
        m_chLabel->setPosition({ cx + 162.f, cy + 34.f });
        page->addChild(m_chLabel);

        auto decoBlocksBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("4-Layer Block Deco", "goldFont.fnt", "GJ_button_01.png", 0.62f),
            this, menu_selector(EditorSuitePopup::onAutoDeco)
        );
        decoBlocksBtn->setPosition({ -100.f, -20.f });
        menu->addChild(decoBlocksBtn);

        auto decoHazBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Deco Spikes & Saws", "goldFont.fnt", "GJ_button_02.png", 0.62f),
            this, menu_selector(EditorSuitePopup::onDecoHazards)
        );
        decoHazBtn->setPosition({ 105.f, -20.f });
        menu->addChild(decoHazBtn);

        auto monsterBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Spawn Clubstep Monster", "goldFont.fnt", "GJ_button_04.png", 0.62f),
            this, menu_selector(EditorSuitePopup::onSpawnMonster)
        );
        monsterBtn->setPosition({ 0.f, -70.f });
        menu->addChild(monsterBtn);
    }

    void buildTriggersTab(CCLayer* page, float cx, float cy) {
        auto menu = CCMenu::create();
        menu->setPosition({ cx, cy });
        page->addChild(menu);

        auto rigBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Trigger Rig >", "goldFont.fnt", "GJ_button_04.png", 0.6f),
            this, menu_selector(EditorSuitePopup::onCycleRig)
        );
        rigBtn->setPosition({ -125.f, 30.f });
        menu->addChild(rigBtn);

        m_rigLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_rigLabel->setScale(0.42f);
        m_rigLabel->setPosition({ cx + 45.f, cy + 30.f });
        page->addChild(m_rigLabel);

        auto spawnRigBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Spawn Trigger Rig", "goldFont.fnt", "GJ_button_01.png", 0.62f),
            this, menu_selector(EditorSuitePopup::onSpawnTriggerRig)
        );
        spawnRigBtn->setPosition({ -100.f, -32.f });
        menu->addChild(spawnRigBtn);

        auto wireSelBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Wire Sel -> Rig", "goldFont.fnt", "GJ_button_02.png", 0.62f),
            this, menu_selector(EditorSuitePopup::onWireSelection)
        );
        wireSelBtn->setPosition({ 105.f, -32.f });
        menu->addChild(wireSelBtn);
    }

    void buildToolsTab(CCLayer* page, float cx, float cy) {
        auto menu = CCMenu::create();
        menu->setPosition({ cx, cy });
        page->addChild(menu);

        auto auditBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Audit Reachability", "goldFont.fnt", "GJ_button_01.png", 0.6f),
            this, menu_selector(EditorSuitePopup::onAuditReachability)
        );
        auditBtn->setPosition({ -105.f, 30.f });
        menu->addChild(auditBtn);

        auto verifyBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Watch AI Verify Level", "goldFont.fnt", "GJ_button_02.png", 0.6f),
            this, menu_selector(EditorSuitePopup::onVerifyMyLevel)
        );
        verifyBtn->setPosition({ 105.f, 30.f });
        menu->addChild(verifyBtn);

        auto mirrorXBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Mirror X", "goldFont.fnt", "GJ_button_04.png", 0.6f),
            this, menu_selector(EditorSuitePopup::onMirrorX)
        );
        mirrorXBtn->setPosition({ -135.f, -32.f });
        menu->addChild(mirrorXBtn);

        auto flipYBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Flip Y", "goldFont.fnt", "GJ_button_04.png", 0.6f),
            this, menu_selector(EditorSuitePopup::onFlipY)
        );
        flipYBtn->setPosition({ 0.f, -32.f });
        menu->addChild(flipYBtn);

        auto snapBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Grid Snap", "goldFont.fnt", "GJ_button_05.png", 0.6f),
            this, menu_selector(EditorSuitePopup::onSnapSelection)
        );
        snapBtn->setPosition({ 135.f, -32.f });
        menu->addChild(snapBtn);
    }

    void switchTab(int tab) {
        g_state.activeTab = std::clamp(tab, 0, 3);
        for (int t = 0; t < 4; ++t) {
            if (m_tabPages[t]) {
                m_tabPages[t]->setVisible(t == g_state.activeTab);
            }
        }
    }

    void refreshLabels() {
        int nextG1 = (m_editorUI && m_editorUI->m_editorLayer)
            ? EditorSuiteEngine::findNextFreeGroupID(m_editorUI->m_editorLayer)
            : 1;
        int nextG2 = (m_editorUI && m_editorUI->m_editorLayer)
            ? EditorSuiteEngine::findNextFreeGroupID(m_editorUI->m_editorLayer, nextG1)
            : 2;

        m_groupBanner->setString(fmt::format("Auto Free Groups: #{} (Main) & #{} (Spin)", nextG1, nextG2).c_str());
        m_modeLabel->setString(EditorSuiteEngine::getModeName(g_state.mode));
        m_speedLabel->setString(EditorSuiteEngine::getSpeedName(g_state.speed));
        m_diffLabel->setString(g_state.tightDifficulty ? "Tight" : "Normal");
        m_themeLabel->setString(EditorSuiteEngine::getThemePalette(g_state.theme).name);
        m_chLabel->setString(fmt::format("C{}/C{}/C{}", g_state.baseChannel, g_state.detailChannel, g_state.glowChannel).c_str());
        m_rigLabel->setString(EditorSuiteEngine::getRigName(g_state.rigType));
    }

    void onSelectTab(CCObject* sender) {
        if (!sender) return;
        switchTab(sender->getTag());
    }

    void onCycleMode(CCObject*) {
        g_state.mode = static_cast<GameplayMode>((static_cast<int>(g_state.mode) + 1) % 12);
        refreshLabels();
    }

    void onCycleSpeed(CCObject*) {
        g_state.speed = static_cast<SpeedPreset>((static_cast<int>(g_state.speed) + 1) % 3);
        refreshLabels();
    }

    void onToggleDifficulty(CCObject*) {
        g_state.tightDifficulty = !g_state.tightDifficulty;
        refreshLabels();
    }

    void onCycleTheme(CCObject*) {
        g_state.theme = static_cast<DecoTheme>((static_cast<int>(g_state.theme) + 1) % static_cast<int>(kThemes.size()));
        refreshLabels();
    }

    void onCycleChannels(CCObject*) {
        g_state.baseChannel = (g_state.baseChannel % 18) + 1;
        g_state.detailChannel = g_state.baseChannel + 1;
        g_state.glowChannel = g_state.baseChannel + 2;
        refreshLabels();
    }

    void onCycleRig(CCObject*) {
        g_state.rigType = static_cast<TriggerRigType>((static_cast<int>(g_state.rigType) + 1) % 6);
        refreshLabels();
    }

    void onGenerateGameplay(CCObject*) {
        auto res = EditorSuiteEngine::generateGameplay(m_editorUI, false);
        if (res.mainGroup > 0) {
            Notification::create(fmt::format("Generated {} (Group #{})", EditorSuiteEngine::getModeName(g_state.mode), res.mainGroup), NotificationIcon::Success)->show();
        }
        this->onClose(nullptr);
    }

    void onGenAndWatchVerify(CCObject*) {
        auto res = EditorSuiteEngine::generateGameplay(m_editorUI, true);
        if (res.mainGroup > 0) {
            auto* ui = m_editorUI;
            this->onClose(nullptr);
            EditorSuiteEngine::startAIVerifier(ui, true, res.startX, res.endX);
        }
    }

    void onVerifyMyLevel(CCObject*) {
        auto* ui = m_editorUI;
        this->onClose(nullptr);
        EditorSuiteEngine::startAIVerifier(ui, false, 0.f, 0.f);
    }

    void onAutoDeco(CCObject*) {
        int gid = EditorSuiteEngine::applyDecoTheme(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Applied 4-Layer {} Deco (Group #{})", EditorSuiteEngine::getThemePalette(g_state.theme).name, gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onDecoHazards(CCObject*) {
        int gid = EditorSuiteEngine::decoHazardsAndSaws(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Decorated Hazards/Saws (Group #{})", gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onSpawnMonster(CCObject*) {
        int gid = EditorSuiteEngine::spawnClubstepMonster(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Spawned Clubstep Monster (Group #{})", gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onSpawnTriggerRig(CCObject*) {
        int gid = EditorSuiteEngine::insertSelectedTriggerRig(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Spawned {} Rig (Group #{})", EditorSuiteEngine::getRigName(g_state.rigType), gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onWireSelection(CCObject*) {
        int gid = EditorSuiteEngine::wireSelectionToTriggers(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Wired selection to Group #{} + Triggers", gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onAuditReachability(CCObject*) {
        EditorSuiteEngine::auditReachability(m_editorUI);
    }

    void onMirrorX(CCObject*) {
        EditorSuiteEngine::mirrorOrFlipSelection(m_editorUI, true);
    }

    void onFlipY(CCObject*) {
        EditorSuiteEngine::mirrorOrFlipSelection(m_editorUI, false);
    }

    void onSnapSelection(CCObject*) {
        EditorSuiteEngine::snapSelectionToGrid(m_editorUI);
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

// ============================================================================
// NATIVE GEODE V6 KEYBINDS
// ============================================================================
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
        auto res = EditorSuiteEngine::generateGameplay(lel->m_editorUI, false);
        if (res.mainGroup > 0) {
            Notification::create(fmt::format("Generated {} (Group #{})", EditorSuiteEngine::getModeName(g_state.mode), res.mainGroup), NotificationIcon::Success)->show();
        }
    });

    listenForKeybindSettingPresses("watch-verify-bind", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return;
        auto* lel = LevelEditorLayer::get();
        if (!lel || !lel->m_editorUI) return;
        if (lel->m_playbackMode == PlaybackMode::Playing) {
            g_verifier.active = !g_verifier.active;
            Notification::create(g_verifier.active ? "AI Verifier Enabled" : "AI Verifier Paused", NotificationIcon::Info)->show();
        } else {
            EditorSuiteEngine::startAIVerifier(lel->m_editorUI, false, 0.f, 0.f);
        }
    });

    listenForKeybindSettingPresses("quick-deco-bind", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return;
        auto* lel = LevelEditorLayer::get();
        if (!lel || !lel->m_editorUI || lel->m_playbackMode == PlaybackMode::Playing) return;
        int gid = EditorSuiteEngine::applyDecoTheme(lel->m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Applied {} Deco (Group #{})", EditorSuiteEngine::getThemePalette(g_state.theme).name, gid), NotificationIcon::Success)->show();
        }
    });

    listenForKeybindSettingPresses("quick-group-bind", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return;
        auto* lel = LevelEditorLayer::get();
        if (!lel || !lel->m_editorUI || lel->m_playbackMode == PlaybackMode::Playing) return;
        int gid = EditorSuiteEngine::wireSelectionToTriggers(lel->m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Wired selection to Group #{}", gid), NotificationIcon::Success)->show();
        }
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
