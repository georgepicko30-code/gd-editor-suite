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

enum class SpeedSetting : int {
    Slow05x = 0,
    Normal1x = 1,
    Fast2x = 2,
    Faster3x = 3,
    DynamicMix = 4
};

enum class DecoTheme : int {
    CyberNeon = 0,
    Synthwave = 1,
    DeepCore = 2,
    CleanModern = 3,
    ToxicAcid = 4,
    BloodbathHell = 5,
    NineCircles = 6,
    GoldenTemple = 7
};

struct ThemePalette {
    const char* name;
    int baseR, baseG, baseB;
    int detailR, detailG, detailB;
    int glowR, glowG, glowB;
    int bgR, bgG, bgB;
    const char* glowHSV;
};

static constexpr std::array<ThemePalette, 8> kThemes {{
    { "Cyber Neon",     15,  30,  65,    0,  225, 255,   255, 45,  195,   8,  14, 34,  "0a1.15a1.1a0a0" },
    { "Synthwave",      48,  14,  75,    255, 115, 40,   255, 50,  155,   24, 8,  42,  "12a1.15a1.05a0a0" },
    { "Deep Core",      38,  12,  16,    255, 60,  60,   255, 200, 175,   18, 5,  8,   "-6a1.2a1.1a0a0" },
    { "Clean Modern",   238, 244, 252,   55,  155, 255,  115, 210, 255,   22, 32, 52,  "0a0.85a1.05a0a0" },
    { "Toxic Acid",     14,  40,  20,    145, 255, 40,   55,  255, 130,   8,  22, 12,  "8a1.2a1.1a0a0" },
    { "Bloodbath Hell", 45,  6,   6,     220, 20,  20,   255, 95,  35,    22, 3,  3,   "-10a1.25a1.1a0a0" },
    { "Nine Circles",   20,  20,  28,    0,   255, 210,  255, 255, 255,   10, 10, 16,  "0a1.2a1.2a0a0" },
    { "Golden Temple",  58,  42,  14,    255, 200, 55,   255, 235, 130,   28, 20, 8,   "15a1.15a1.1a0a0" }
}};

struct SuiteState {
    GameplayMode mode = GameplayMode::FlowMix;
    SpeedSetting speed = SpeedSetting::Normal1x;
    bool tightDifficulty = false;
    bool includeCoins = true;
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
    float dashHoldP1 = 0.f;
    float dashHoldP2 = 0.f;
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

    const char* getSpeedName(SpeedSetting spd) {
        switch (spd) {
            case SpeedSetting::Slow05x:   return "0.5x";
            case SpeedSetting::Normal1x:  return "1x";
            case SpeedSetting::Fast2x:    return "2x";
            case SpeedSetting::Faster3x:  return "3x";
            case SpeedSetting::DynamicMix:return "Dyn Speed";
        }
        return "1x";
    }

    float getSpeedScale(SpeedSetting spd) {
        switch (spd) {
            case SpeedSetting::Slow05x:   return 1.0f;
            case SpeedSetting::Normal1x:  return 1.0f;
            case SpeedSetting::Fast2x:    return 1.25f;
            case SpeedSetting::Faster3x:  return 1.5f;
            case SpeedSetting::DynamicMix:return 1.25f;
        }
        return 1.0f;
    }

    int getSpeedPortalID(SpeedSetting spd) {
        switch (spd) {
            case SpeedSetting::Slow05x:   return 200;
            case SpeedSetting::Normal1x:  return 201;
            case SpeedSetting::Fast2x:    return 202;
            case SpeedSetting::Faster3x:  return 203;
            case SpeedSetting::DynamicMix:return 202;
        }
        return 201;
    }

    float snapGrid(float val) {
        return std::round(val / 30.f) * 30.f;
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

    int findNextFreeGroupID(LevelEditorLayer* lel, int skipGroup1 = -1, int skipGroup2 = -1) {
        auto used = buildUsedGroupMap(lel);
        for (int id = 1; id < 10000; ++id) {
            if (id != skipGroup1 && id != skipGroup2 && !used[id]) return id;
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

    void appendStyledColumn(std::ostringstream& ss, float x, float topY, int groupID) {
        ss << "1,1,2," << x << ",3," << topY << ",57," << groupID << ";";
        ss << "1,504,2," << x << ",3," << topY << ",21," << g_state.detailChannel << ",24,5,25,3,57," << groupID << ";";
        for (float y = topY - 30.f; y >= 45.f; y -= 30.f) {
            ss << "1,211,2," << x << ",3," << y << ",21," << g_state.baseChannel << ",24,3,25,1,57," << groupID << ";";
        }
    }

    void appendFloatingDeck(std::ostringstream& ss, float startX, int blocks, float y, int groupID) {
        for (int b = 0; b < blocks; ++b) {
            float bx = startX + b * 30.f;
            ss << "1,1,2," << bx << ",3," << y << ",57," << groupID << ";";
            ss << "1,504,2," << bx << ",3," << y << ",21," << g_state.detailChannel << ",24,5,25,3,57," << groupID << ";";
            ss << "1,503,2," << bx << ",3," << y << ",21," << g_state.glowChannel << ",24,5,25,2,57," << groupID << ";";
            if ((b == 0 || b == blocks - 1) && y >= 165.f) {
                ss << "1,1031,2," << bx << ",3," << (y - 30.f) << ",21," << g_state.detailChannel << ",24,3,25,1,57," << groupID << ";";
            }
        }
    }

    void appendCubeSegment(std::ostringstream& ss, float& x, float baseY, int groupID, float scale, bool tight, bool coins, std::mt19937& rng) {
        for (int i = 0; i < 4; ++i) {
            appendStyledColumn(ss, x + i * 30.f, baseY, groupID);
        }
        ss << "1,12,2," << (x + 30.f) << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        x += 120.f;

        std::uniform_int_distribution<int> dist(0, 5);
        int patterns = tight ? 5 : 4;

        for (int i = 0; i < patterns; ++i) {
            int p = dist(rng);
            if (p == 0) {
                int blocks = static_cast<int>(std::round(5 * scale));
                for (int b = 0; b < blocks; ++b) {
                    appendStyledColumn(ss, x + b * 30.f, baseY, groupID);
                }
                float spikeX = x + snapGrid(60.f * scale);
                ss << "1,8,2," << spikeX << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                if (tight) {
                    ss << "1,39,2," << (spikeX + 30.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                }
                if (coins && i == 1) {
                    ss << "1,1329,2," << (spikeX + 15.f) << ",3," << (baseY + 75.f) << ",57," << groupID << ";";
                }
                x += blocks * 30.f;
            } else if (p == 1) {
                float stepDx = snapGrid(90.f * scale);
                appendStyledColumn(ss, x, baseY, groupID);
                appendStyledColumn(ss, x + 30.f, baseY, groupID);

                appendFloatingDeck(ss, x + stepDx, 3, baseY + 30.f, groupID);
                float x2 = x + stepDx + 60.f + stepDx;
                appendFloatingDeck(ss, x2, 3, baseY + 60.f, groupID);
                if (coins && i == 2) {
                    ss << "1,1329,2," << (x2 + 30.f) << ",3," << (baseY + 105.f) << ",57," << groupID << ";";
                }
                float x3 = x2 + 90.f + stepDx;
                for (int b = 0; b < 4; ++b) {
                    appendStyledColumn(ss, x3 + b * 30.f, baseY, groupID);
                }
                x = x3 + 120.f;
            } else if (p == 2) {
                appendStyledColumn(ss, x, baseY, groupID);
                appendStyledColumn(ss, x + 30.f, baseY, groupID);

                float orb1X = x + snapGrid(90.f * scale);
                ss << "1,36,2," << orb1X << ",3," << (baseY + 45.f) << ",57," << groupID << ";";

                float deckX = orb1X + snapGrid(90.f * scale);
                appendFloatingDeck(ss, deckX, 4, baseY + 60.f, groupID);

                float blackOrbX = deckX + 90.f + snapGrid(60.f * scale);
                ss << "1,1330,2," << blackOrbX << ",3," << (baseY + 75.f) << ",57," << groupID << ";";

                for (int b = -1; b < 4; ++b) {
                    appendStyledColumn(ss, blackOrbX + b * 30.f, baseY, groupID);
                }
                x = blackOrbX + 120.f;
            } else if (p == 3) {
                appendStyledColumn(ss, x, baseY, groupID);
                appendStyledColumn(ss, x + 30.f, baseY, groupID);
                ss << "1,140,2," << (x + 30.f) << ",3," << (baseY + 15.f) << ",57," << groupID << ";";

                float midDeckX = x + 30.f + snapGrid(120.f * scale);
                appendFloatingDeck(ss, midDeckX, 3, baseY + 60.f, groupID);
                ss << "1,35,2," << (midDeckX + 60.f) << ",3," << (baseY + 75.f) << ",57," << groupID << ";";

                float highDeckX = midDeckX + 60.f + snapGrid(120.f * scale);
                appendFloatingDeck(ss, highDeckX, 4, baseY + 150.f, groupID);
                if (coins) {
                    ss << "1,1329,2," << (highDeckX + 45.f) << ",3," << (baseY + 195.f) << ",57," << groupID << ";";
                }

                float landX = highDeckX + 120.f + snapGrid(120.f * scale);
                for (int b = 0; b < 4; ++b) {
                    appendStyledColumn(ss, landX + b * 30.f, baseY, groupID);
                }
                x = landX + 120.f;
            } else if (p == 4) {
                appendStyledColumn(ss, x, baseY, groupID);
                appendStyledColumn(ss, x + 30.f, baseY, groupID);
                float dashX = x + snapGrid(90.f * scale);
                ss << "1,1704,2," << dashX << ",3," << (baseY + 45.f) << ",57," << groupID << ";";

                float landX = dashX + snapGrid(180.f * scale);
                appendFloatingDeck(ss, landX, 4, baseY + 45.f, groupID);
                float groundX = landX + 120.f + snapGrid(90.f * scale);
                for (int b = 0; b < 4; ++b) {
                    appendStyledColumn(ss, groundX + b * 30.f, baseY, groupID);
                }
                x = groundX + 120.f;
            } else {
                float totalW = snapGrid(420.f * scale);
                int cols = static_cast<int>(totalW / 30.f);
                for (int b = 0; b < cols; ++b) {
                    appendStyledColumn(ss, x + b * 30.f, baseY, groupID);
                    ss << "1,1,2," << (x + b * 30.f) << ",3," << (baseY + 150.f) << ",57," << groupID << ";";
                    ss << "1,504,2," << (x + b * 30.f) << ",3," << (baseY + 150.f) << ",21," << g_state.detailChannel << ",24,5,25,3,57," << groupID << ";";
                }
                ss << "1,67,2," << (x + 60.f) << ",3," << (baseY + 15.f) << ",57," << groupID << ";";
                float ceilSpikeX = x + snapGrid(210.f * scale);
                ss << "1,8,2," << ceilSpikeX << ",3," << (baseY + 120.f) << ",6,180,57," << groupID << ";";
                float returnX = x + totalW - 90.f;
                ss << "1,10,2," << returnX << ",3," << (baseY + 75.f) << ",57," << groupID << ";";
                x += totalW;
            }
        }
    }

    void appendWaveSegment(std::ostringstream& ss, float& x, float baseY, int groupID, bool tight, bool coins, std::mt19937& rng) {
        ss << "1,660,2," << x << ",3," << (baseY + 90.f) << ",57," << groupID << ";";
        float gap = tight ? 120.f : 150.f;
        float currentY = baseY + 30.f;

        for (int e = 0; e < 5; ++e) {
            appendStyledColumn(ss, x + e * 30.f, baseY, groupID);
            ss << "1,1,2," << (x + e * 30.f) << ",3," << (baseY + gap + 60.f) << ",57," << groupID << ";";
            ss << "1,504,2," << (x + e * 30.f) << ",3," << (baseY + gap + 60.f) << ",21," << g_state.detailChannel << ",24,5,25,3,57," << groupID << ";";
        }
        x += 150.f;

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

                if (coins && leg == 3 && s == 1) {
                    ss << "1,1329,2," << x << ",3," << ((slopeFloorY + slopeCeilY) * 0.5f) << ",57," << groupID << ";";
                }

                x += 30.f;
                currentY += dir * 30.f;
            }
        }

        for (int e = 0; e < 4; ++e) {
            appendStyledColumn(ss, x + e * 30.f, baseY, groupID);
            ss << "1,1,2," << (x + e * 30.f) << ",3," << (baseY + 210.f) << ",57," << groupID << ";";
        }
        x += 120.f;
    }

    void appendShipSegment(std::ostringstream& ss, float& x, float baseY, int groupID, float scale, bool tight, bool coins, std::mt19937& rng) {
        ss << "1,13,2," << x << ",3," << (baseY + 90.f) << ",57," << groupID << ";";
        float ceilingY = baseY + 240.f;
        float opening = tight ? 120.f : 150.f;

        for (int b = 0; b < 4; ++b) {
            appendStyledColumn(ss, x + b * 30.f, baseY, groupID);
            ss << "1,1,2," << (x + b * 30.f) << ",3," << ceilingY << ",57," << groupID << ";";
        }
        x += 120.f;

        std::uniform_int_distribution<int> shiftDist(-1, 1);
        float gapBottom = baseY + 45.f;
        float gateSpan = snapGrid(210.f * scale);
        int colsPerGate = static_cast<int>(gateSpan / 30.f);

        for (int g = 0; g < 5; ++g) {
            gapBottom = std::clamp(gapBottom + shiftDist(rng) * 30.f, baseY + 30.f, ceilingY - opening - 30.f);
            float gapTop = gapBottom + opening;

            for (int c = 0; c < colsPerGate; ++c) {
                appendStyledColumn(ss, x + c * 30.f, baseY, groupID);
                ss << "1,1,2," << (x + c * 30.f) << ",3," << ceilingY << ",57," << groupID << ";";
            }

            float pillarX = x + snapGrid(gateSpan * 0.5f);
            for (float py = baseY + 30.f; py <= gapBottom - 30.f; py += 30.f) {
                ss << "1,1,2," << pillarX << ",3," << py << ",57," << groupID << ";";
            }
            ss << "1,8,2," << pillarX << ",3," << gapBottom << ",6,0,57," << groupID << ";";

            for (float py = ceilingY - 30.f; py >= gapTop + 30.f; py -= 30.f) {
                ss << "1,1,2," << pillarX << ",3," << py << ",57," << groupID << ";";
            }
            ss << "1,8,2," << pillarX << ",3," << gapTop << ",6,180,57," << groupID << ";";

            if (coins && g == 2) {
                ss << "1,1329,2," << pillarX << ",3," << ((gapBottom + gapTop) * 0.5f) << ",57," << groupID << ";";
            }

            x += gateSpan;
        }
    }

    void appendBallSegment(std::ostringstream& ss, float& x, float baseY, int groupID, float scale, bool tight, bool coins, std::mt19937& rng) {
        ss << "1,47,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        float ceilingY = baseY + 150.f;
        float spacing = snapGrid((tight ? 150.f : 180.f) * scale);
        int cols = static_cast<int>(spacing / 30.f);

        for (int i = 0; i < 6; ++i) {
            for (int c = 0; c < cols; ++c) {
                appendStyledColumn(ss, x + c * 30.f, baseY, groupID);
                ss << "1,1,2," << (x + c * 30.f) << ",3," << ceilingY << ",57," << groupID << ";";
            }
            if (i > 0) {
                float hazX = x + snapGrid(spacing * 0.5f);
                if (i % 2 == 1) {
                    ss << "1,8,2," << hazX << ",3," << (baseY + 30.f) << ",6,0,57," << groupID << ";";
                    if (coins && i == 3) {
                        ss << "1,1329,2," << hazX << ",3," << (ceilingY - 30.f) << ",57," << groupID << ";";
                    }
                } else {
                    ss << "1,8,2," << hazX << ",3," << (ceilingY - 30.f) << ",6,180,57," << groupID << ";";
                }
            }
            x += spacing;
        }
    }

    void appendUFOSegment(std::ostringstream& ss, float& x, float baseY, int groupID, float scale, bool tight, bool coins, std::mt19937& rng) {
        ss << "1,111,2," << x << ",3," << (baseY + 75.f) << ",57," << groupID << ";";
        float ceilingY = baseY + 240.f;
        std::uniform_int_distribution<int> hDist(0, 2);
        float span = snapGrid(210.f * scale);
        int cols = static_cast<int>(span / 30.f);

        for (int g = 0; g < 5; ++g) {
            for (int c = 0; c < cols; ++c) {
                appendStyledColumn(ss, x + c * 30.f, baseY, groupID);
                ss << "1,1,2," << (x + c * 30.f) << ",3," << ceilingY << ",57," << groupID << ";";
            }
            if (g > 0) {
                int variant = hDist(rng);
                float holeBottom = baseY + 60.f + variant * 30.f;
                float holeTop = holeBottom + (tight ? 120.f : 150.f);
                float px = x + snapGrid(span * 0.5f);

                for (float py = baseY + 30.f; py < holeBottom; py += 30.f) {
                    ss << "1,1,2," << px << ",3," << py << ",57," << groupID << ";";
                }
                for (float py = ceilingY - 30.f; py > holeTop; py -= 30.f) {
                    ss << "1,1,2," << px << ",3," << py << ",57," << groupID << ";";
                }
                if (coins && g == 3) {
                    ss << "1,1329,2," << px << ",3," << ((holeBottom + holeTop) * 0.5f) << ",57," << groupID << ";";
                }
            }
            x += span;
        }
    }

    void appendRobotSegment(std::ostringstream& ss, float& x, float baseY, int groupID, float scale, bool tight, bool coins, std::mt19937& rng) {
        ss << "1,749,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        for (int b = 0; b < 4; ++b) {
            appendStyledColumn(ss, x + b * 30.f, baseY, groupID);
        }
        x += 120.f;

        float heights[4] = { 60.f, 90.f, 60.f, 0.f };
        for (int i = 0; i < 4; ++i) {
            float platY = baseY + heights[i];
            float gapW = snapGrid(90.f * scale);
            for (float gx = 0.f; gx < gapW; gx += 30.f) {
                ss << "1,1,2," << (x + gx) << ",3," << (baseY - 30.f) << ",57," << groupID << ";";
                ss << "1,8,2," << (x + gx) << ",3," << baseY << ",57," << groupID << ";";
            }
            float deckX = x + gapW;
            for (int b = 0; b < 4; ++b) {
                appendStyledColumn(ss, deckX + b * 30.f, platY, groupID);
            }
            if (coins && i == 1) {
                ss << "1,1329,2," << (deckX + 45.f) << ",3," << (platY + 45.f) << ",57," << groupID << ";";
            }
            x = deckX + 120.f;
        }
    }

    void appendSpiderSegment(std::ostringstream& ss, float& x, float baseY, int groupID, float scale, bool tight, bool coins, std::mt19937& rng) {
        ss << "1,1331,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        float ceilingY = baseY + 150.f;
        float spacing = snapGrid((tight ? 150.f : 180.f) * scale);
        int cols = static_cast<int>(spacing / 30.f);

        for (int i = 0; i < 6; ++i) {
            for (int c = 0; c < cols; ++c) {
                appendStyledColumn(ss, x + c * 30.f, baseY, groupID);
                ss << "1,1,2," << (x + c * 30.f) << ",3," << ceilingY << ",57," << groupID << ";";
            }
            if (i > 0) {
                float hazX = x + snapGrid(spacing * 0.5f);
                if (i % 2 == 1) {
                    ss << "1,8,2," << hazX << ",3," << (baseY + 30.f) << ",6,0,57," << groupID << ";";
                } else {
                    ss << "1,8,2," << hazX << ",3," << (ceilingY - 30.f) << ",6,180,57," << groupID << ";";
                    if (coins && i == 4) {
                        ss << "1,1329,2," << hazX << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                    }
                }
            }
            x += spacing;
        }
    }

    void appendSwingSegment(std::ostringstream& ss, float& x, float baseY, int groupID, float scale, bool tight, bool coins, std::mt19937& rng) {
        ss << "1,1933,2," << x << ",3," << (baseY + 90.f) << ",57," << groupID << ";";
        float ceilingY = baseY + 240.f;
        float span = snapGrid(210.f * scale);
        int cols = static_cast<int>(span / 30.f);

        for (int i = 0; i < 5; ++i) {
            for (int c = 0; c < cols; ++c) {
                appendStyledColumn(ss, x + c * 30.f, baseY, groupID);
                ss << "1,1,2," << (x + c * 30.f) << ",3," << ceilingY << ",57," << groupID << ";";
            }
            if (i > 0) {
                float sx = x + snapGrid(span * 0.5f);
                float sawY = (i % 2 == 1) ? (baseY + 60.f) : (ceilingY - 60.f);
                ss << "1,88,2," << sx << ",3," << sawY << ",57," << groupID << ";";
                if (coins && i == 2) {
                    ss << "1,1329,2," << sx << ",3," << ((i % 2 == 1) ? (ceilingY - 45.f) : (baseY + 45.f)) << ",57," << groupID << ";";
                }
            }
            x += span;
        }
    }

    void appendDualSegment(std::ostringstream& ss, float& x, float baseY, int groupID, float scale, bool tight, bool coins, std::mt19937& rng) {
        float midFloorY = baseY + 120.f;
        float topCeilY  = baseY + 240.f;

        ss << "1,12,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        ss << "1,286,2," << x << ",3," << (baseY + 90.f) << ",57," << groupID << ";";

        float span = snapGrid(210.f * scale);
        int cols = static_cast<int>(span / 30.f);

        for (int i = 0; i < 5; ++i) {
            for (int c = 0; c < cols; ++c) {
                appendStyledColumn(ss, x + c * 30.f, baseY, groupID);
                ss << "1,1,2," << (x + c * 30.f) << ",3," << midFloorY << ",57," << groupID << ";";
                ss << "1,1,2," << (x + c * 30.f) << ",3," << topCeilY << ",57," << groupID << ";";
            }
            if (i > 0) {
                float sx = x + snapGrid(span * 0.5f);
                ss << "1,8,2," << sx << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                ss << "1,8,2," << sx << ",3," << (midFloorY + 30.f) << ",57," << groupID << ";";
                if (coins && i == 3) {
                    ss << "1,1329,2," << sx << ",3," << (midFloorY + 75.f) << ",57," << groupID << ";";
                }
            }
            x += span;
        }

        ss << "1,287,2," << x << ",3," << (baseY + 60.f) << ",57," << groupID << ";";
        for (int dx = 0; dx < 90; dx += 30) {
            appendStyledColumn(ss, x + dx, baseY, groupID);
        }
        x += 90.f;
    }

    void appendConfiguredTriggerRig(std::ostringstream& ss, float x, float y, int mainGroup, int spinGroup, bool includeBG) {
        const auto& pal = getThemePalette(g_state.theme);

        ss << "1,899,2," << x << ",3," << y
           << ",7," << pal.baseR << ",8," << pal.baseG << ",9," << pal.baseB
           << ",10,0.2,23," << g_state.baseChannel << ",35,1.0;";

        ss << "1,899,2," << x << ",3," << (y + 30.f)
           << ",7," << pal.detailR << ",8," << pal.detailG << ",9," << pal.detailB
           << ",10,0.2,23," << g_state.detailChannel << ",35,1.0;";

        ss << "1,899,2," << x << ",3," << (y + 60.f)
           << ",7," << pal.glowR << ",8," << pal.glowG << ",9," << pal.glowB
           << ",10,0.2,23," << g_state.glowChannel << ",35,1.0;";

        if (includeBG) {
            ss << "1,899,2," << (x + 60.f) << ",3," << y
               << ",7," << pal.bgR << ",8," << pal.bgG << ",9," << pal.bgB
               << ",10,0.3,23,1000,35,1.0;";
            ss << "1,899,2," << (x + 60.f) << ",3," << (y + 30.f)
               << ",7," << pal.baseR << ",8," << pal.baseG << ",9," << pal.baseB
               << ",10,0.3,23,1001,35,1.0;";
        }

        ss << "1,1006,2," << (x + 30.f) << ",3," << y
           << ",51," << mainGroup << ",7," << pal.glowR << ",8," << pal.glowG << ",9," << pal.glowB
           << ",45,0.05,46,0.15,47,0.35;";

        ss << "1,901,2," << (x + 30.f) << ",3," << (y + 30.f)
           << ",51," << mainGroup << ",28,0,29,0,10,0.4;";

        if (spinGroup > 0) {
            ss << "1,1346,2," << (x + 30.f) << ",3," << (y + 60.f)
               << ",51," << spinGroup << ",68,360,69,16,10,32.0;";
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
        float scale = getSpeedScale(g_state.speed);
        std::ostringstream ss;

        if (placeStartPosForVerify) {
            for (int b = -2; b < 0; ++b) {
                appendStyledColumn(ss, startX + b * 30.f, baseY, mainGroup);
            }
            ss << "1,31,2," << (startX - 30.f) << ",3," << (baseY + 30.f) << ",57," << mainGroup << ";";
        }

        ss << "1," << getSpeedPortalID(g_state.speed) << ",2," << startX << ",3," << (baseY + 75.f) << ",57," << mainGroup << ";";
        appendConfiguredTriggerRig(ss, startX, baseY + 300.f, mainGroup, spinGroup, true);

        switch (g_state.mode) {
            case GameplayMode::Cube:    appendCubeSegment(ss, x, baseY, mainGroup, scale, g_state.tightDifficulty, g_state.includeCoins, rng); break;
            case GameplayMode::Wave:    appendWaveSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, g_state.includeCoins, rng); break;
            case GameplayMode::Ship:    appendShipSegment(ss, x, baseY, mainGroup, scale, g_state.tightDifficulty, g_state.includeCoins, rng); break;
            case GameplayMode::Ball:    appendBallSegment(ss, x, baseY, mainGroup, scale, g_state.tightDifficulty, g_state.includeCoins, rng); break;
            case GameplayMode::UFO:     appendUFOSegment(ss, x, baseY, mainGroup, scale, g_state.tightDifficulty, g_state.includeCoins, rng); break;
            case GameplayMode::Robot:   appendRobotSegment(ss, x, baseY, mainGroup, scale, g_state.tightDifficulty, g_state.includeCoins, rng); break;
            case GameplayMode::Spider:  appendSpiderSegment(ss, x, baseY, mainGroup, scale, g_state.tightDifficulty, g_state.includeCoins, rng); break;
            case GameplayMode::Swing:   appendSwingSegment(ss, x, baseY, mainGroup, scale, g_state.tightDifficulty, g_state.includeCoins, rng); break;
            case GameplayMode::Dual:    appendDualSegment(ss, x, baseY, mainGroup, scale, g_state.tightDifficulty, g_state.includeCoins, rng); break;
            case GameplayMode::FlowMix:
                if (g_state.speed == SpeedSetting::DynamicMix) {
                    ss << "1,201,2," << x << ",3," << (baseY + 75.f) << ",57," << mainGroup << ";";
                }
                appendCubeSegment(ss, x, baseY, mainGroup, 1.0f, g_state.tightDifficulty, g_state.includeCoins, rng);

                if (g_state.speed == SpeedSetting::DynamicMix) {
                    ss << "1,202,2," << x << ",3," << (baseY + 75.f) << ",57," << mainGroup << ";";
                }
                appendWaveSegment(ss, x, baseY, mainGroup, g_state.tightDifficulty, g_state.includeCoins, rng);

                appendShipSegment(ss, x, baseY, mainGroup, scale, g_state.tightDifficulty, g_state.includeCoins, rng);
                appendBallSegment(ss, x, baseY, mainGroup, scale, g_state.tightDifficulty, g_state.includeCoins, rng);
                appendSpiderSegment(ss, x, baseY, mainGroup, scale, g_state.tightDifficulty, g_state.includeCoins, rng);
                appendSwingSegment(ss, x, baseY, mainGroup, scale, g_state.tightDifficulty, g_state.includeCoins, rng);

                if (g_state.speed == SpeedSetting::DynamicMix) {
                    ss << "1,201,2," << x << ",3," << (baseY + 75.f) << ",57," << mainGroup << ";";
                }
                appendDualSegment(ss, x, baseY, mainGroup, 1.0f, g_state.tightDifficulty, g_state.includeCoins, rng);
                break;
        }

        for (int b = 0; b < 4; ++b) {
            appendStyledColumn(ss, x + b * 30.f, baseY, mainGroup);
        }

        ui->pasteObjects(ss.str(), false, false);

        res.mainGroup = mainGroup;
        res.startX = startX - 30.f;
        res.endX = x + 60.f;
        return res;
    }

    int applyDecoTheme(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        auto selected = ui->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            Notification::create("Select blocks or spikes first for 6-Layer Auto-Deco.", NotificationIcon::Warning)->show();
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

            bool isSpike = (obj->m_objectType == GameObjectType::Hazard || obj->m_objectID == 8 || obj->m_objectID == 39);
            if (isSpike) {
                ss << "1,503,2," << pos.x << ",3," << (pos.y - 4.f)
                   << ",21," << glowCh << ",41,1,43," << pal.glowHSV
                   << ",24,5,25,2,32,0.85,57," << mainGroup << ";";
                ss << "1,725,2," << pos.x << ",3," << (pos.y - 6.f)
                   << ",21," << detCh << ",24,5,25,4,32,0.55,57," << mainGroup << ";";
                ++idx;
                continue;
            }

            int fillID = (g_state.theme == DecoTheme::CleanModern) ? 211 : 1011;
            ss << "1," << fillID << ",2," << pos.x << ",3," << pos.y
               << ",21," << baseCh << ",24,5,25,1,32,0.92,57," << mainGroup << ";";

            ss << "1,504,2," << pos.x << ",3," << pos.y
               << ",21," << detCh << ",22," << glowCh << ",24,5,25,3,57," << mainGroup << ";";

            ss << "1,467,2," << pos.x << ",3," << pos.y
               << ",6," << ((idx % 4) * 90) << ",21," << detCh << ",24,5,25,4,57," << mainGroup << ";";

            if (idx % 2 == 0) {
                ss << "1,1008,2," << pos.x << ",3," << pos.y
                   << ",21," << glowCh << ",24,5,25,5,32,0.7,57," << mainGroup << ";";
            }

            ss << "1,503,2," << pos.x << ",3," << pos.y
               << ",21," << glowCh << ",41,1,43," << pal.glowHSV
               << ",24,5,25,2,32,1.15,57," << mainGroup << ";";

            if (idx % 3 == 0 && g_state.theme != DecoTheme::CleanModern) {
                ss << "1,1705,2," << pos.x << ",3," << pos.y
                   << ",21," << detCh << ",24,5,25,6,32,0.45,57," << mainGroup << "." << spinGroup << ";";
            }
            ++idx;
        }

        appendConfiguredTriggerRig(ss, minX, maxY + 90.f, mainGroup, spinGroup, true);
        ui->pasteObjects(ss.str(), false, false);
        return mainGroup;
    }

    int spawnBossLaserRig(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;

        int warnGroup = findNextFreeGroupID(ui->m_editorLayer);
        int beamGroup = findNextFreeGroupID(ui->m_editorLayer, warnGroup);
        float x = getCameraCenterX(ui);
        float baseY = 135.f;
        const auto& pal = getThemePalette(g_state.theme);

        std::ostringstream ss;
        ss << "1,1705,2," << (x + 120.f) << ",3," << (baseY + 180.f)
           << ",21," << g_state.detailChannel << ",24,5,25,5,32,1.2,57," << warnGroup << ";";

        for (int s = 0; s < 6; ++s) {
            float sy = baseY + s * 30.f;
            ss << "1,503,2," << (x + 120.f) << ",3," << sy
               << ",21," << g_state.glowChannel << ",41,1,43," << pal.glowHSV
               << ",24,5,25,3,32,1.3,57," << beamGroup << ";";
            ss << "1,1011,2," << (x + 120.f) << ",3," << sy
               << ",21," << g_state.detailChannel << ",24,5,25,4,32,0.65,57," << beamGroup << ";";
            ss << "1,8,2," << (x + 120.f) << ",3," << sy
               << ",35,0.0,57," << beamGroup << ";";
        }

        ss << "1,1049,2," << (x - 30.f) << ",3," << (baseY + 240.f) << ",51," << beamGroup << ",56,0;";
        ss << "1,1006,2," << x << ",3," << (baseY + 240.f) << ",51," << warnGroup
           << ",7,255,8,40,9,40,45,0.05,46,0.25,47,0.1;";
        ss << "1,1049,2," << (x + 90.f) << ",3," << (baseY + 240.f) << ",51," << beamGroup << ",56,1;";
        ss << "1,1520,2," << (x + 90.f) << ",3," << (baseY + 270.f) << ",84,2.5,85,0.08,10,0.25;";
        ss << "1,1049,2," << (x + 180.f) << ",3," << (baseY + 240.f) << ",51," << beamGroup << ",56,0;";

        ui->pasteObjects(ss.str(), false, false);
        return beamGroup;
    }

    void spawnCoinBonus(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return;
        int gid = findNextFreeGroupID(ui->m_editorLayer);
        float x = getCameraCenterX(ui);
        float baseY = 105.f;

        std::ostringstream ss;
        appendStyledColumn(ss, x, baseY, gid);
        appendStyledColumn(ss, x + 30.f, baseY, gid);
        ss << "1,141,2," << (x + 90.f) << ",3," << (baseY + 45.f) << ",57," << gid << ";";
        appendFloatingDeck(ss, x + 150.f, 3, baseY + 60.f, gid);
        ss << "1,1329,2," << (x + 180.f) << ",3," << (baseY + 105.f) << ",57," << gid << ";";
        ss << "1,503,2," << (x + 180.f) << ",3," << (baseY + 105.f)
           << ",21," << g_state.glowChannel << ",24,5,25,2,32,1.2,57," << gid << ";";

        ui->pasteObjects(ss.str(), false, false);
    }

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
        appendConfiguredTriggerRig(ss, minX, maxY + 90.f, mainGroup, 0, true);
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
        g_verifier.dashHoldP1 = 0.f;
        g_verifier.dashHoldP2 = 0.f;

        if (ui->m_editorLayer->m_playbackMode != PlaybackMode::Playing) {
            ui->onPlaytest(nullptr);
        }
    }
}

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
        return id == 8 || id == 39 || id == 103 || id == 88 || id == 89 || id == 186 || id == 183 || id == 184 || id == 185;
    }

    bool isOrbObject(GameObject* obj) {
        if (!obj) return false;
        int id = obj->m_objectID;
        return id == 36 || id == 84 || id == 141 || id == 1022 || id == 1330 || id == 1333 || id == 1704 || id == 1751;
    }

    bool isDashOrb(GameObject* obj) {
        if (!obj) return false;
        return obj->m_objectID == 1704 || obj
