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
    FlowMix = 9
};

enum class DecoTheme : int {
    CyberNeon = 0,
    Synthwave = 1,
    DeepCore = 2,
    CleanModern = 3,
    ToxicAcid = 4
};

struct ThemePalette {
    const char* name;
    int baseR, baseG, baseB;
    int detailR, detailG, detailB;
    int glowR, glowG, glowB;
    const char* glowHSV;
};

static constexpr std::array<ThemePalette, 5> kThemes {{
    { "Cyber Neon",   15,  30,  65,   0,  220, 255,  255, 40,  190, "0a1.15a1.1a0a0" },
    { "Synthwave",    45,  15,  70,   255, 110, 40,  255, 50,  150, "12a1.15a1.05a0a0" },
    { "Deep Core",    35,  12,  16,   255, 55,  55,  255, 200, 180, "-6a1.2a1.1a0a0" },
    { "Clean Modern", 235, 242, 250,  60,  155, 255, 110, 205, 255, "0a0.85a1.05a0a0" },
    { "Toxic Acid",   14,  38,  20,   140, 255, 40,  50,  255, 130, "8a1.2a1.1a0a0" }
}};

struct SuiteState {
    GameplayMode mode = GameplayMode::FlowMix;
    bool tightDifficulty = false;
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
    CCLabelBMFont* hudLabel = nullptr;
};

static SuiteState g_state;
static AIVerifierState g_verifier;

namespace EditorSuiteEngine {

    const char* getModeName(GameplayMode mode) {
        switch (mode) {
            case GameplayMode::Cube:    return "Cube";
            case GameplayMode::Wave:    return "Wave";
            case GameplayMode::Ship:    return "Ship";
            case GameplayMode::Ball:    return "Ball";
            case GameplayMode::UFO:     return "UFO";
            case GameplayMode::Robot:   return "Robot";
            case GameplayMode::Spider:  return "Spider";
            case GameplayMode::Swing:   return "Swing";
            case GameplayMode::Dual:    return "Dual";
            case GameplayMode::FlowMix: return "Flow Mix";
        }
        return "Cube";
    }

    const ThemePalette& getThemePalette(DecoTheme theme) {
        int idx = std::clamp(static_cast<int>(theme), 0, static_cast<int>(kThemes.size()) - 1);
        return kThemes[idx];
    }

    // Scans all level objects and trigger targets to find the lowest unused Group IDs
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

    // Helper: builds a solid ground column from baseY down to y=15 so structures look grounded
    void appendSupportColumn(std::ostringstream& ss, float x, float topY, int groupID) {
        ss << "1,1,2," << x << ",3," << topY << ",57," << groupID << ";";
        if (topY > 45.f) {
            ss << "1,211,2," << x << ",3," << (topY - 30.f) << ",21," << g_state.baseChannel << ",57," << groupID << ";";
        }
    }

    // 1. CUBE: Exact 1x speed (311.58 u/s) trajectory-verified platforms, orbs, pads & gravity flips
    void appendCubeSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, std::mt19937& rng) {
        // Entry flat runway + Cube Portal (ID 12)
        for (int i = 0; i < 4; ++i) {
            appendSupportColumn(ss, x + i * 30.f, baseY, groupID);
        }
        ss << "1,12,2," << (x + 30.f) << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        x += 120.f;

        std::uniform_int_distribution<int> dist(0, 3);
        int patterns = tight ? 5 : 4;

        for (int i = 0; i < patterns; ++i) {
            int p = dist(rng);
            if (p == 0) {
                // Ground runway + spike jump + 4-block landing runway
                for (int b = 0; b < 5; ++b) {
                    appendSupportColumn(ss, x + b * 30.f, baseY, groupID);
                }
                ss << "1,8,2," << (x + 60.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                if (tight) {
                    ss << "1,8,2," << (x + 90.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                }
                x += 150.f;
            } else if (p == 1) {
                // Step-up (+30) -> Step-up (+60) -> Step-down (+30) -> Ground (0)
                // Peak jump height = 58.9u, lands on +30u at dx = 109u (3.6 blocks)
                appendSupportColumn(ss, x, baseY, groupID);
                appendSupportColumn(ss, x + 30.f, baseY, groupID);
                // +30 platform (3 blocks wide)
                for (int b = 0; b < 3; ++b) {
                    appendSupportColumn(ss, x + 90.f + b * 30.f, baseY + 30.f, groupID);
                }
                // +60 platform (3 blocks wide)
                for (int b = 0; b < 3; ++b) {
                    appendSupportColumn(ss, x + 210.f + b * 30.f, baseY + 60.f, groupID);
                }
                // Safe drop back to baseY (4 blocks wide)
                for (int b = 0; b < 4; ++b) {
                    appendSupportColumn(ss, x + 360.f + b * 30.f, baseY, groupID);
                }
                x += 480.f;
            } else if (p == 2) {
                // Runway -> Yellow Orb (ID 36) -> Elevated +60 platform -> Drop back to baseY
                appendSupportColumn(ss, x, baseY, groupID);
                appendSupportColumn(ss, x + 30.f, baseY, groupID);
                // Yellow Orb placed 60u past edge at baseY + 45u
                ss << "1,36,2," << (x + 90.f) << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
                // Elevated platform 120u after orb at baseY + 60u
                for (int b = 0; b < 4; ++b) {
                    appendSupportColumn(ss, x + 180.f + b * 30.f, baseY + 60.f, groupID);
                }
                for (int b = 0; b < 4; ++b) {
                    appendSupportColumn(ss, x + 360.f + b * 30.f, baseY, groupID);
                }
                x += 480.f;
            } else {
                // Yellow Pad (ID 35) launch onto +90u high platform (peak = +126u at dx = 94u)
                appendSupportColumn(ss, x, baseY, groupID);
                appendSupportColumn(ss, x + 30.f, baseY, groupID);
                ss << "1,35,2," << (x + 30.f) << ",3," << (baseY + 15.f) << ",57," << groupID << ";";
                for (int b = 0; b < 4; ++b) {
                    appendSupportColumn(ss, x + 150.f + b * 30.f, baseY + 90.f, groupID);
                }
                for (int b = 0; b < 4; ++b) {
                    appendSupportColumn(ss, x + 330.f + b * 30.f, baseY, groupID);
                }
                x += 450.f;
            }
        }
    }

    // 2. WAVE: Exact 45-degree slope corridors (|dy/dx| = 1.0) with generous entry funnel
    void appendWaveSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, std::mt19937& rng) {
        // Wave Portal (ID 660) + 120u open entry corridor
        ss << "1,660,2," << x << ",3," << (baseY + 90.f) << ",57," << groupID << ";";
        float gap = tight ? 120.f : 150.f;
        float currentY = baseY + 30.f;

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

            // Keep wave within safe vertical bounds [baseY + 30, baseY + 150]
            if (currentY >= baseY + 120.f) dir = -1;
            if (currentY <= baseY + 30.f)  dir = 1;

            int steps = 3; // 3 blocks = 90u horizontal, 90u vertical at exact 45 degrees
            for (int s = 0; s < steps; ++s) {
                float slopeFloorY = (dir > 0) ? currentY : (currentY - 30.f);
                float slopeCeilY  = slopeFloorY + gap;

                // GD Solid Slope ID 321: rot 0 = up-right (/), rot 90 = down-right (\)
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

        // Flat exit buffer
        for (int e = 0; e < 3; ++e) {
            ss << "1,1,2," << (x + e * 30.f) << ",3," << baseY << ",57," << groupID << ";";
            ss << "1,1,2," << (x + e * 30.f) << ",3," << (baseY + 210.f) << ",57," << groupID << ";";
        }
        x += 90.f;
    }

    // 3. SHIP: Smooth swooping flight gates with continuous floor/ceiling
    void appendShipSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, std::mt19937& rng) {
        ss << "1,13,2," << x << ",3," << (baseY + 90.f) << ",57," << groupID << ";";
        float ceilingY = baseY + 210.f;
        float opening = tight ? 90.f : 120.f;

        // Open entry buffer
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

            // Build lower and upper gate pillars at dx = 90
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

    // 4. BALL: Enclosed 120u chamber with rhythmic alternating floor/ceiling spikes
    void appendBallSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, std::mt19937& rng) {
        ss << "1,47,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        float ceilingY = baseY + 120.f;
        int spacing = tight ? 120 : 150;

        for (int i = 0; i < 6; ++i) {
            for (int dx = 0; dx < spacing; dx += 30) {
                ss << "1,1,2," << (x + dx) << ",3," << baseY << ",57," << groupID << ";";
                ss << "1,1,2," << (x + dx) << ",3," << ceilingY << ",57," << groupID << ";";
            }
            if (i > 0) {
                if (i % 2 == 1) {
                    // Floor spike -> forces flip to ceiling
                    ss << "1,8,2," << (x + 60.f) << ",3," << (baseY + 30.f) << ",6,0,57," << groupID << ";";
                } else {
                    // Ceiling spike -> forces flip to floor
                    ss << "1,8,2," << (x + 60.f) << ",3," << (ceilingY - 30.f) << ",6,180,57," << groupID << ";";
                }
            }
            x += static_cast<float>(spacing);
        }
    }

    // 5. UFO: Rhythmic jump-flap gates inside a 210u corridor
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

    // 6. ROBOT: Variable-height staircase jumps with ground spikes
    void appendRobotSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, std::mt19937& rng) {
        ss << "1,749,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        for (int b = 0; b < 4; ++b) {
            appendSupportColumn(ss, x + b * 30.f, baseY, groupID);
        }
        x += 120.f;

        float heights[4] = { 60.f, 90.f, 60.f, 0.f };
        for (int i = 0; i < 4; ++i) {
            float platY = baseY + heights[i];
            // Floor spikes in the pit underneath
            ss << "1,1,2," << (x + 30.f) << ",3," << (baseY - 30.f) << ",57," << groupID << ";";
            ss << "1,8,2," << (x + 30.f) << ",3," << baseY << ",57," << groupID << ";";
            if (tight) {
                ss << "1,1,2," << (x + 60.f) << ",3," << (baseY - 30.f) << ",57," << groupID << ";";
                ss << "1,8,2," << (x + 60.f) << ",3," << baseY << ",57," << groupID << ";";
            }
            // Target landing platform
            for (int b = 0; b < 4; ++b) {
                appendSupportColumn(ss, x + 90.f + b * 30.f, platY, groupID);
            }
            x += 210.f;
        }
    }

    // 7. SPIDER: Instant floor-to-ceiling teleport barriers
    void appendSpiderSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, std::mt19937& rng) {
        ss << "1,1331,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        float ceilingY = baseY + 120.f;
        int spacing = tight ? 120 : 150;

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

    // 8. SWING (GD 2.2): Smooth dual-gravity weaving past floating sawblades
    void appendSwingSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, std::mt19937& rng) {
        ss << "1,1933,2," << x << ",3," << (baseY + 90.f) << ",57," << groupID << ";";
        float ceilingY = baseY + 210.f;

        for (int i = 0; i < 5; ++i) {
            for (int dx = 0; dx < 180; dx += 30) {
                ss << "1,1,2," << (x + dx) << ",3," << baseY << ",57," << groupID << ";";
                ss << "1,1,2," << (x + dx) << ",3," << ceilingY << ",57," << groupID << ";";
            }
            if (i > 0) {
                float sawY = (i % 2 == 1) ? (baseY + 60.f) : (ceilingY - 60.f);
                // Small Sawblade (ID 88)
                ss << "1,88,2," << (x + 90.f) << ",3," << sawY << ",57," << groupID << ";";
                if (tight) {
                    ss << "1,8,2," << (x + 90.f) << ",3," << ((i % 2 == 1) ? (ceilingY - 30.f) : (baseY + 30.f))
                       << ",6," << ((i % 2 == 1) ? 180 : 0) << ",57," << groupID << ";";
                }
            }
            x += 180.f;
        }
    }

    // 9. DUAL: True separated lower & upper chambers so both players have solid floors & ceilings
    void appendDualSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, std::mt19937& rng) {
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
                // Synchronized jumps in both lower and upper chambers
                ss << "1,8,2," << (x + 90.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                ss << "1,8,2," << (x + 90.f) << ",3," << (midFloorY + 30.f) << ",57," << groupID << ";";
                if (tight) {
                    ss << "1,8,2," << (x + 120.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                    ss << "1,8,2," << (x + 120.f) << ",3," << (midFloorY + 30.f) << ",57," << groupID << ";";
                }
            }
            x += 180.f;
        }

        // Disable Dual Portal (ID 287) + flat exit runway
        ss << "1,287,2," << x << ",3," << (baseY + 60.f) << ",57," << groupID << ";";
        for (int dx = 0; dx < 90; dx += 30) {
            ss << "1,1,2," << (x + dx) << ",3," << baseY << ",57," << groupID << ";";
        }
        x += 90.f;
    }

    // Spawns configured Color Triggers (ID 899) + Pulse (1006) + Move (901) + Rotate (1346)
    void appendConfiguredTriggerRig(std::ostringstream& ss, float x, float y, int mainGroup, int spinGroup) {
        const auto& pal = getThemePalette(g_state.theme);

        // 1. Color Trigger (ID 899) for Base Color Channel
        ss << "1,899,2," << x << ",3," << y
           << ",7," << pal.baseR << ",8," << pal.baseG << ",9," << pal.baseB
           << ",10,0.2,23," << g_state.baseChannel << ",35,1.0;";

        // 2. Color Trigger (ID 899) for Detail Color Channel
        ss << "1,899,2," << x << ",3," << (y + 30.f)
           << ",7," << pal.detailR << ",8," << pal.detailG << ",9," << pal.detailB
           << ",10,0.2,23," << g_state.detailChannel << ",35,1.0;";

        // 3. Color Trigger (ID 899) for Glow Color Channel
        ss << "1,899,2," << x << ",3," << (y + 60.f)
           << ",7," << pal.glowR << ",8," << pal.glowG << ",9," << pal.glowB
           << ",10,0.2,23," << g_state.glowChannel << ",35,1.0;";

        // 4. Pulse Trigger (ID 1006) targeting Main Group
        ss << "1,1006,2," << (x + 30.f) << ",3," << y
           << ",51," << mainGroup << ",7," << pal.glowR << ",8," << pal.glowG << ",9," << pal.glowB
           << ",45,0.05,46,0.15,47,0.35;";

        // 5. Move Trigger (ID 901) subtle intro ease targeting Main Group
        ss << "1,901,2," << (x + 30.f) << ",3," << (y + 30.f)
           << ",51," << mainGroup << ",28,0,29,0,10,0.4;";

        // 6. Rotate Trigger (ID 1346) continuous spin targeting Spin Group
        if (spinGroup > 0) {
            ss << "1,1346,2," << (x + 30.f) << ",3," << (y + 60.f)
               << ",51," << spinGroup << ",68,360,69,12,10,24.0;";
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
        std::ostringstream ss;

        // Place Start Pos (ID 31) right before the generated section if Watch AI Verify is requested
        if (placeStartPosForVerify) {
            for (int b = -2; b < 0; ++b) {
                appendSupportColumn(ss, startX + b * 30.f, baseY, mainGroup);
            }
            ss << "1,31,2," << (startX - 30.f) << ",3," << (baseY + 30.f) << ",57," << mainGroup << ";";
        }

        // Pre-wire Color + Pulse + Rotate triggers at the start of the section
        appendConfiguredTriggerRig(ss, startX, baseY + 285.f, mainGroup, spinGroup);

        switch (g_state.mode) {
            case GameplayMode::Cube:    appendCubeSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng); break;
            case GameplayMode::Wave:    appendWaveSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng); break;
            case GameplayMode::Ship:    appendShipSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng); break;
            case GameplayMode::Ball:    appendBallSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng); break;
            case GameplayMode::UFO:     appendUFOSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng); break;
            case GameplayMode::Robot:   appendRobotSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng); break;
            case GameplayMode::Spider:  appendSpiderSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng); break;
            case GameplayMode::Swing:   appendSwingSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng); break;
            case GameplayMode::Dual:    appendDualSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng); break;
            case GameplayMode::FlowMix:
                appendCubeSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng);
                appendWaveSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng);
                appendShipSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng);
                appendBallSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng);
                appendSpiderSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng);
                appendSwingSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng);
                appendDualSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, rng);
                break;
        }

        // Safe finish runway
        for (int b = 0; b < 4; ++b) {
            appendSupportColumn(ss, x + b * 30.f, baseY, mainGroup);
        }

        ui->pasteObjects(ss.str(), false, false);

        res.mainGroup = mainGroup;
        res.startX = startX - 30.f;
        res.endX = x + 60.f;
        return res;
    }

    // 4-Layer 2.2 Deco + Automatic Group ID Assignment + Configured Color/Pulse/Rotate Triggers
    int applyDecoTheme(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        auto selected = ui->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            Notification::create("Select blocks first for 4-Layer Auto-Deco.", NotificationIcon::Warning)->show();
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
            // Assign the free Main Group directly onto the selected base block!
            obj->addToGroup(mainGroup);

            auto pos = obj->getPosition();
            minX = std::min(minX, pos.x);
            maxY = std::max(maxY, pos.y);

            // Layer 1: Inner Base Fill Plate (ID 211 / 1011) -> Base Channel
            int fillID = (g_state.theme == DecoTheme::CleanModern) ? 211 : 1011;
            ss << "1," << fillID << ",2," << pos.x << ",3," << pos.y
               << ",21," << baseCh << ",24,5,25,1,32,0.92,57," << mainGroup << ";";

            // Layer 2: 3D Structural Bevel / Frame (ID 504 + Corner 467) -> Detail Channel
            ss << "1,504,2," << pos.x << ",3," << pos.y
               << ",21," << detCh << ",22," << glowCh << ",24,5,25,3,57," << mainGroup << ";";
            ss << "1,467,2," << pos.x << ",3," << pos.y
               << ",6," << ((idx % 4) * 90) << ",21," << detCh << ",24,5,25,4,57," << mainGroup << ";";

            // Layer 3: Additive Outer Atmospheric Glow (ID 503) -> Glow Channel
            ss << "1,503,2," << pos.x << ",3," << pos.y
               << ",21," << glowCh << ",41,1,43," << pal.glowHSV
               << ",24,5,25,2,32,1.15,57," << mainGroup << ";";

            // Layer 4: Core Energy Node (ID 725) + Spinning Gear Accent every 3rd block (ID 1705)
            ss << "1,725,2," << pos.x << ",3," << pos.y
               << ",21," << glowCh << ",24,5,25,5,32,0.65,57," << mainGroup << ";";

            if (idx % 3 == 0 && g_state.theme != DecoTheme::CleanModern) {
                ss << "1,1705,2," << pos.x << ",3," << pos.y
                   << ",21," << detCh << ",24,5,25,5,32,0.45,57," << mainGroup << "." << spinGroup << ";";
            }
            ++idx;
        }

        // Spawn Color + Pulse + Rotate triggers above the decorated structure wired to Main & Spin Groups
        appendConfiguredTriggerRig(ss, minX, maxY + 90.f, mainGroup, spinGroup);

        ui->pasteObjects(ss.str(), false, false);
        return mainGroup;
    }

    // Wires currently selected objects to a new free Group ID and spawns configured Color + Pulse + Move triggers
    int wireSelectionToTriggers(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        auto selected = ui->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            Notification::create("Select objects first to wire Group IDs & Triggers.", NotificationIcon::Warning)->show();
            return 0;
        }

        int mainGroup = findNextFreeGroupID(ui->m_editorLayer);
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
        appendConfiguredTriggerRig(ss, minX, maxY + 90.f, mainGroup, 0);
        ui->pasteObjects(ss.str(), false, false);
        ui->updateButtons();
        return mainGroup;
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

    bool isOrbObject(GameObject* obj) {
        if (!obj) return false;
        int id = obj->m_objectID;
        return id == 36 || id == 84 || id == 141 || id == 1022 || id == 1330 || id == 1333 || id == 1704 || id == 1751;
    }

    bool isSolidSurface(GameObject* obj) {
        if (!obj) return false;
        if (isHazardObject(obj) || isOrbObject(obj)) return false;
        return obj->m_objectType == GameObjectType::Solid || obj->m_objectType == GameObjectType::Slope;
    }

    void runAIForPlayer(PlayerObject* player, bool isPlayer1, float dt) {
        if (!player || !m_objects) return;

        float& cd = isPlayer1 ? g_verifier.cooldownP1 : g_verifier.cooldownP2;
        if (cd > 0.f) cd -= dt;

        auto pos = player->getPosition();
        float px = pos.x;
        float py = pos.y;
        float vy = static_cast<float>(player->m_yVelocity);
        bool upsideDown = player->m_isUpsideDown;
        bool onGround = player->m_isOnGround;

        // 1. Check for interactive Orbs in immediate activation window
        if (cd <= 0.f) {
            for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
                if (!isOrbObject(obj)) continue;
                auto opos = obj->getPosition();
                float dx = opos.x - px;
                float dy = std::abs(opos.y - py);
                if (dx >= -10.f && dx <= 30.f && dy <= 28.f) {
                    tapPlayer(isPlayer1);
                    cd = 0.14f;
                    return;
                }
            }
        }

        // 2. WAVE MODE (45-degree precision corridor centering)
        if (player->m_isDart) {
            float floorSafe = 90.f;
            float ceilSafe  = 390.f;
            bool foundFloor = false;
            bool foundCeil  = false;

            for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
                if (!obj) continue;
                auto opos = obj->getPosition();
                float dx = opos.x - px;
                if (dx < -15.f || dx > 95.f) continue;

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
            bool wantUp = (py < targetY - 3.f);
            bool wantHold = upsideDown ? !wantUp : wantUp;
            setPlayerHold(isPlayer1, wantHold);
            return;
        }

        // 3. SHIP / UFO / SWING (Corridor gap tracking)
        if (player->m_isShip || player->m_isBird || player->m_isSwing) {
            float floorSafe = 90.f;
            float ceilSafe  = 360.f;

            for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
                if (!obj) continue;
                auto opos = obj->getPosition();
                float dx = opos.x - px;
                if (dx < -10.f || dx > 140.f) continue;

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

        // 4. BALL / SPIDER (Surface hazard flip detection)
        if (player->m_isBall || player->m_isSpider) {
            setPlayerHold(isPlayer1, false);
            if (!onGround || cd > 0.f) return;

            bool hazardAheadOnSurface = false;
            for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
                if (!isHazardObject(obj)) continue;
                auto opos = obj->getPosition();
                float dx = opos.x - px;
                float dy = std::abs(opos.y - py);
                if (dx >= 25.f && dx <= 95.f && dy <= 26.f) {
                    hazardAheadOnSurface = true;
                    break;
                }
            }

            if (hazardAheadOnSurface) {
                tapPlayer(isPlayer1);
                cd = 0.22f;
            }
            return;
        }

        // 5. CUBE / ROBOT (Hazard, pit & step-up jump detection)
        if (!onGround) {
            // Release robot hold once safely above upcoming obstacle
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
            if (dx < 15.f || dx > 105.f) continue;

            float dy = (opos.y - py) * dirSign;

            if (isHazardObject(obj) && dx <= 88.f && std::abs(dy) <= 24.f) {
                hazardAhead = true;
            }
            if (isSolidSurface(obj)) {
                // Step-up wall directly in front
                if (dx <= 78.f && dy >= 15.f && dy <= 45.f) {
                    stepUpAhead = true;
                }
                // Ground support just ahead of player
                if (dx >= 35.f && dx <= 75.f && dy >= -42.f && dy <= -15.f) {
                    floorSupportAhead = true;
                }
            }
        }

        // Pit detection if we are above ground level and floor ends ahead
        bool nearBaseFloor = (!upsideDown && py <= 122.f);
        bool pitAhead = (!nearBaseFloor && !floorSupportAhead);

        if (hazardAhead || stepUpAhead || pitAhead) {
            if (player->m_isRobot) {
                setPlayerHold(isPlayer1, true);
                cd = 0.24f;
            } else {
                tapPlayer(isPlayer1);
                cd = 0.16f;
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
// EDITOR SUITE POPUP UI
// ============================================================================
class EditorSuitePopup : public Popup {
protected:
    EditorUI* m_editorUI = nullptr;
    CCLabelBMFont* m_groupBanner = nullptr;
    CCLabelBMFont* m_modeLabel = nullptr;
    CCLabelBMFont* m_diffLabel = nullptr;
    CCLabelBMFont* m_themeLabel = nullptr;
    CCLabelBMFont* m_chLabel = nullptr;

    bool init(EditorUI* editorUI) {
        if (!Popup::init(450.f, 315.f)) {
            return false;
        }
        m_editorUI = editorUI;
        this->setTitle("Editor Suite v2.0 (GD 2.2091)");

        auto winSize = m_mainLayer->getContentSize();
        auto menu = CCMenu::create();
        menu->setPosition({ winSize.width / 2.f, winSize.height / 2.f });
        m_mainLayer->addChild(menu);

        // Live Free Group IDs & Channels Banner
        m_groupBanner = CCLabelBMFont::create("", "goldFont.fnt");
        m_groupBanner->setScale(0.52f);
        m_groupBanner->setPosition({ winSize.width / 2.f, winSize.height - 46.f });
        m_mainLayer->addChild(m_groupBanner);

        // --- Row 1: Gameplay Mode & Density ---
        auto modeBtnSpr = ButtonSprite::create("Mode >", "goldFont.fnt", "GJ_button_04.png", 0.62f);
        auto modeBtn = CCMenuItemSpriteExtra::create(modeBtnSpr, this, menu_selector(EditorSuitePopup::onCycleMode));
        modeBtn->setPosition({ -155.f, 74.f });
        menu->addChild(modeBtn);

        m_modeLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_modeLabel->setScale(0.42f);
        m_modeLabel->setPosition({ winSize.width / 2.f - 58.f, winSize.height / 2.f + 74.f });
        m_mainLayer->addChild(m_modeLabel);

        auto diffBtnSpr = ButtonSprite::create("Density >", "goldFont.fnt", "GJ_button_04.png", 0.62f);
        auto diffBtn = CCMenuItemSpriteExtra::create(diffBtnSpr, this, menu_selector(EditorSuitePopup::onToggleDifficulty));
        diffBtn->setPosition({ 55.f, 74.f });
        menu->addChild(diffBtn);

        m_diffLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_diffLabel->setScale(0.42f);
        m_diffLabel->setPosition({ winSize.width / 2.f + 150.f, winSize.height / 2.f + 74.f });
        m_mainLayer->addChild(m_diffLabel);

        // --- Row 2: Deco Theme & Base/Detail/Glow Color Channels ---
        auto themeBtnSpr = ButtonSprite::create("Theme >", "goldFont.fnt", "GJ_button_05.png", 0.62f);
        auto themeBtn = CCMenuItemSpriteExtra::create(themeBtnSpr, this, menu_selector(EditorSuitePopup::onCycleTheme));
        themeBtn->setPosition({ -155.f, 30.f });
        menu->addChild(themeBtn);

        m_themeLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_themeLabel->setScale(0.38f);
        m_themeLabel->setPosition({ winSize.width / 2.f - 52.f, winSize.height / 2.f + 30.f });
        m_mainLayer->addChild(m_themeLabel);

        auto chBtnSpr = ButtonSprite::create("Channels +", "goldFont.fnt", "GJ_button_05.png", 0.6f);
        auto chBtn = CCMenuItemSpriteExtra::create(chBtnSpr, this, menu_selector(EditorSuitePopup::onCycleChannels));
        chBtn->setPosition({ 65.f, 30.f });
        menu->addChild(chBtn);

        m_chLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_chLabel->setScale(0.36f);
        m_chLabel->setPosition({ winSize.width / 2.f + 162.f, winSize.height / 2.f + 30.f });
        m_mainLayer->addChild(m_chLabel);

        // --- Row 3: Gameplay Generation + Watch AI Verify ---
        auto genSpr = ButtonSprite::create("Gen Gameplay", "goldFont.fnt", "GJ_button_01.png", 0.62f);
        auto genBtn = CCMenuItemSpriteExtra::create(genSpr, this, menu_selector(EditorSuitePopup::onGenerateGameplay));
        genBtn->setPosition({ -142.f, -24.f });
        menu->addChild(genBtn);

        auto genVerifySpr = ButtonSprite::create("Gen + Watch AI", "goldFont.fnt", "GJ_button_02.png", 0.62f);
        auto genVerifyBtn = CCMenuItemSpriteExtra::create(genVerifySpr, this, menu_selector(EditorSuitePopup::onGenAndWatchVerify));
        genVerifyBtn->setPosition({ 0.f, -24.f });
        menu->addChild(genVerifyBtn);

        auto myVerifySpr = ButtonSprite::create("Verify My Level", "goldFont.fnt", "GJ_button_02.png", 0.62f);
        auto myVerifyBtn = CCMenuItemSpriteExtra::create(myVerifySpr, this, menu_selector(EditorSuitePopup::onVerifyMyLevel));
        myVerifyBtn->setPosition({ 142.f, -24.f });
        menu->addChild(myVerifyBtn);

        // --- Row 4: 4-Layer Deco + Trigger/Group Wiring + Grid Snap ---
        auto decoSpr = ButtonSprite::create("4-Layer Deco", "goldFont.fnt", "GJ_button_01.png", 0.62f);
        auto decoBtn = CCMenuItemSpriteExtra::create(decoSpr, this, menu_selector(EditorSuitePopup::onAutoDeco));
        decoBtn->setPosition({ -142.f, -76.f });
        menu->addChild(decoBtn);

        auto wireSpr = ButtonSprite::create("Wire Sel -> Rig", "goldFont.fnt", "GJ_button_04.png", 0.62f);
        auto wireBtn = CCMenuItemSpriteExtra::create(wireSpr, this, menu_selector(EditorSuitePopup::onWireSelection));
        wireBtn->setPosition({ 0.f, -76.f });
        menu->addChild(wireBtn);

        auto snapSpr = ButtonSprite::create("Grid Snap", "goldFont.fnt", "GJ_button_05.png", 0.62f);
        auto snapBtn = CCMenuItemSpriteExtra::create(snapSpr, this, menu_selector(EditorSuitePopup::onSnapSelection));
        snapBtn->setPosition({ 142.f, -76.f });
        menu->addChild(snapBtn);

        auto hint = CCLabelBMFont::create("Binds: Alt+E (Menu) | Alt+G (Gen) | Alt+V (AI Verify) | Alt+D (Deco) | Alt+F (Wire)", "chatFont.fnt");
        hint->setScale(0.54f);
        hint->setOpacity(185);
        hint->setPosition({ winSize.width / 2.f, 20.f });
        m_mainLayer->addChild(hint);

        this->refreshLabels();
        return true;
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
        m_diffLabel->setString(g_state.tightDifficulty ? "Tight" : "Normal");
        m_themeLabel->setString(EditorSuiteEngine::getThemePalette(g_state.theme).name);
        m_chLabel->setString(fmt::format("C{}/C{}/C{}", g_state.baseChannel, g_state.detailChannel, g_state.glowChannel).c_str());
    }

    void onCycleMode(CCObject*) {
        int next = (static_cast<int>(g_state.mode) + 1) % 10;
        g_state.mode = static_cast<GameplayMode>(next);
        this->refreshLabels();
    }

    void onToggleDifficulty(CCObject*) {
        g_state.tightDifficulty = !g_state.tightDifficulty;
        this->refreshLabels();
    }

    void onCycleTheme(CCObject*) {
        int next = (static_cast<int>(g_state.theme) + 1) % static_cast<int>(kThemes.size());
        g_state.theme = static_cast<DecoTheme>(next);
        this->refreshLabels();
    }

    void onCycleChannels(CCObject*) {
        g_state.baseChannel = (g_state.baseChannel % 18) + 1;
        g_state.detailChannel = g_state.baseChannel + 1;
        g_state.glowChannel = g_state.baseChannel + 2;
        this->refreshLabels();
    }

    void onGenerateGameplay(CCObject*) {
        auto res = EditorSuiteEngine::generateGameplay(m_editorUI, false);
        if (res.mainGroup > 0) {
            Notification::create(fmt::format("Generated {} + Triggers (Group #{})", EditorSuiteEngine::getModeName(g_state.mode), res.mainGroup), NotificationIcon::Success)->show();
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
            Notification::create(fmt::format("Applied 4-Layer {} Deco + Color Triggers (Group #{})", EditorSuiteEngine::getThemePalette(g_state.theme).name, gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onWireSelection(CCObject*) {
        int gid = EditorSuiteEngine::wireSelectionToTriggers(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Wired selection to Group #{} + Color/Pulse Triggers", gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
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
