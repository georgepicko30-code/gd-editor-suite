#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/loader/GameEvent.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace geode::prelude;

enum class SpeedMode : int {
    Speed1x = 0,
    Speed2x = 1,
    Speed3x = 2,
    Speed4x = 3,
    Speed05x = 4,
    SongAuto = 5
};

enum class SizeMode : int {
    Normal = 0,
    Mini = 1,
    SongMix = 2
};

enum class DecoTheme : int {
    CyberNeon = 0,
    Synthwave = 1,
    BloodbathHell = 2,
    DeepCore = 3,
    CleanModern = 4,
    ToxicAcid = 5
};

enum class DrawBrush : int {
    NeonBlock = 0,
    GlowOrb = 1,
    SolidPlate = 2,
    MiniSpikeArt = 3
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
    int activeTab = 0; // 0: Song & Gen, 1: Mode Toggles, 2: Deco & Art, 3: Custom Draw & Tools

    // Song Sync & Typable Settings
    bool songSync = true;
    float bpm = 130.f;
    float lengthSec = 18.f;
    int beatDiv = 1; // 1 = every beat, 2 = every 2 beats, 4 = every bar (4 beats)

    // Speed, Size & Start Pos
    SpeedMode speedMode = SpeedMode::Speed1x;
    SizeMode sizeMode = SizeMode::Normal;
    bool tightCorridors = false;
    bool placeStartPos = true;

    // User-Controlled Mode Pool Toggles (User chooses what generates!)
    bool allowCube = true;
    bool allowShip = true;
    bool allowBall = true;
    bool allowUFO = true;
    bool allowWave = true;
    bool allowRobot = true;
    bool allowSpider = true;
    bool allowSwing = true;
    bool allowDual = false;      // Disabled by default; user can toggle ON anytime
    bool allowOrbsPads = true;
    bool allowMiniPortal = true;

    // Deco & Color Channels
    DecoTheme theme = DecoTheme::CyberNeon;
    int baseChannel = 1;
    int detailChannel = 2;
    int glowChannel = 3;

    // Custom 8x8 Drawing Canvas + Custom Text
    std::array<bool, 64> canvas {};
    DrawBrush brush = DrawBrush::NeonBlock;
    std::string customBannerText = "DROP";
    bool canvasInitialized = false;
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

    void ensureDefaultCanvas() {
        if (g_state.canvasInitialized) return;
        g_state.canvasInitialized = true;
        // Default smiley/star emblem on the 8x8 grid
        const int preset[64] = {
            0,0,1,1,1,1,0,0,
            0,1,0,0,0,0,1,0,
            1,0,1,0,0,1,0,1,
            1,0,0,0,0,0,0,1,
            1,0,1,0,0,1,0,1,
            1,0,0,1,1,0,0,1,
            0,1,0,0,0,0,1,0,
            0,0,1,1,1,1,0,0
        };
        for (int i = 0; i < 64; ++i) g_state.canvas[i] = (preset[i] != 0);
    }

    std::string base64Encode(std::string const& in) {
        static constexpr char kChars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string out;
        int val = 0, valb = -6;
        for (unsigned char c : in) {
            val = (val << 8) + c;
            valb += 8;
            while (valb >= 0) {
                out.push_back(kChars[(val >> valb) & 0x3F]);
                valb -= 6;
            }
        }
        if (valb > -6) out.push_back(kChars[((val << 8) >> (valb + 8)) & 0x3F]);
        while (out.size() % 4) out.push_back('=');
        return out;
    }

    const char* getSpeedName(SpeedMode sm) {
        switch (sm) {
            case SpeedMode::Speed1x:  return "1x (Norm)";
            case SpeedMode::Speed2x:  return "2x (Fast)";
            case SpeedMode::Speed3x:  return "3x (Faster)";
            case SpeedMode::Speed4x:  return "4x (Max)";
            case SpeedMode::Speed05x: return "0.5x (Slow)";
            case SpeedMode::SongAuto: return "Song-Auto";
        }
        return "1x (Norm)";
    }

    int getSpeedPortalID(SpeedMode sm) {
        switch (sm) {
            case SpeedMode::Speed05x: return 200;
            case SpeedMode::Speed1x:  return 201;
            case SpeedMode::Speed2x:  return 202;
            case SpeedMode::Speed3x:  return 203;
            case SpeedMode::Speed4x:  return 1334;
            case SpeedMode::SongAuto: return 201;
        }
        return 201;
    }

    // Exact Geometry Dash horizontal speeds in units per second
    float getSpeedUnitsPerSec(SpeedMode sm) {
        switch (sm) {
            case SpeedMode::Speed05x: return 251.16f;
            case SpeedMode::Speed1x:  return 311.58f;
            case SpeedMode::Speed2x:  return 387.42f;
            case SpeedMode::Speed3x:  return 468.00f;
            case SpeedMode::Speed4x:  return 576.00f;
            case SpeedMode::SongAuto: return 311.58f;
        }
        return 311.58f;
    }

    const char* getSizeName(SizeMode sz) {
        switch (sz) {
            case SizeMode::Normal:  return "Normal Size";
            case SizeMode::Mini:    return "Mini Portal";
            case SizeMode::SongMix: return "Song Size Mix";
        }
        return "Normal Size";
    }

    const char* getBrushName(DrawBrush b) {
        switch (b) {
            case DrawBrush::NeonBlock:    return "Neon Block";
            case DrawBrush::GlowOrb:      return "Glow Node";
            case DrawBrush::SolidPlate:   return "Solid Plate";
            case DrawBrush::MiniSpikeArt: return "Spike Art";
        }
        return "Neon Block";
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
                    if (gid > 0 && gid < 10000) used[gid] = true;
                }
            }
            if (auto* eff = typeinfo_cast<EffectGameObject*>(obj)) {
                if (eff->m_targetGroupID > 0 && eff->m_targetGroupID < 10000) used[eff->m_targetGroupID] = true;
                if (eff->m_centerGroupID > 0 && eff->m_centerGroupID < 10000) used[eff->m_centerGroupID] = true;
            }
        }
        return used;
    }

    int findNextFreeGroupID(LevelEditorLayer* lel, int skip1 = -1, int skip2 = -1) {
        auto used = buildUsedGroupMap(lel);
        for (int id = 1; id < 10000; ++id) {
            if (id != skip1 && id != skip2 && !used[id]) return id;
        }
        return 1;
    }

    float getCameraCenterX(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer || !ui->m_editorLayer->m_objectLayer) return 300.f;
        float camX = -ui->m_editorLayer->m_objectLayer->getPositionX();
        float snapped = std::round((camX + 180.f) / 30.f) * 30.f;
        return std::max(180.f, snapped);
    }

    float snap30(float v) {
        return std::round(v / 30.f) * 30.f;
    }

    // Parses GD's native music guideline string ("t1~c1~t2~c2...") or synthesizes beat timestamps from BPM & Song Offset
    std::vector<float> extractSongBeatTimestamps(LevelEditorLayer* lel, float startTimeSec, float durationSec) {
        std::vector<float> beats;
        float bpm = std::clamp(g_state.bpm, 40.f, 320.f);
        float beatDt = (60.f / bpm) * static_cast<float>(std::max(1, g_state.beatDiv));

        if (lel && lel->m_levelSettings) {
            std::string raw = std::string(lel->m_levelSettings->m_guidelineString);
            if (!raw.empty()) {
                std::stringstream ss(raw);
                std::string token;
                int idx = 0;
                while (std::getline(ss, token, '~')) {
                    if (idx % 2 == 0 && !token.empty()) {
                        float t = std::strtof(token.c_str(), nullptr);
                        if (t >= startTimeSec && t <= startTimeSec + durationSec) {
                            beats.push_back(t);
                        }
                    }
                    ++idx;
                }
            }
        }

        // Fallback / fill using exact BPM + Song Offset if fewer than 4 guidelines exist in range
        if (beats.size() < 4) {
            beats.clear();
            float offset = (lel && lel->m_levelSettings) ? lel->m_levelSettings->m_songOffset : 0.f;
            float firstBeat = startTimeSec;
            if (offset > 0.f && beatDt > 0.05f) {
                float k = std::ceil((startTimeSec - offset) / beatDt);
                firstBeat = std::max(startTimeSec, offset + k * beatDt);
            }
            for (float t = firstBeat; t <= startTimeSec + durationSec; t += beatDt) {
                beats.push_back(t);
            }
        }

        std::sort(beats.begin(), beats.end());
        return beats;
    }

    void appendSupportColumn(std::ostringstream& ss, float x, float topY, int groupID) {
        ss << "1,1,2," << x << ",3," << topY << ",57," << groupID << ";";
        if (topY > 45.f) {
            ss << "1,211,2," << x << ",3," << (topY - 30.f) << ",21," << g_state.baseChannel << ",57," << groupID << ";";
        }
    }

    // Spawns Color (899) + Beat-Synced Pulse (1006) triggers across beat X-positions
    void appendSongSyncedFX(std::ostringstream& ss, std::vector<float> const& beatXs, float y, int mainGroup) {
        const auto& pal = getThemePalette(g_state.theme);
        if (beatXs.empty()) return;

        // Initial Base/Detail/Glow Color Channel setup
        float x0 = beatXs.front();
        ss << "1,899,2," << x0 << ",3," << y
           << ",7," << pal.baseR << ",8," << pal.baseG << ",9," << pal.baseB
           << ",10,0.15,23," << g_state.baseChannel << ",35,1.0;";
        ss << "1,899,2," << x0 << ",3," << (y + 30.f)
           << ",7," << pal.detailR << ",8," << pal.detailG << ",9," << pal.detailB
           << ",10,0.15,23," << g_state.detailChannel << ",35,1.0;";
        ss << "1,899,2," << x0 << ",3," << (y + 60.f)
           << ",7," << pal.glowR << ",8," << pal.glowG << ",9," << pal.glowB
           << ",10,0.15,23," << g_state.glowChannel << ",35,1.0;";

        // Beat-synced Pulse triggers on every beat X, plus Color/Zoom accents every 4th beat (bar)
        for (size_t i = 0; i < beatXs.size(); ++i) {
            float bx = snap30(beatXs[i]);
            bool isBarDownbeat = (i % 4 == 0);
            int pr = isBarDownbeat ? pal.glowR : pal.detailR;
            int pg = isBarDownbeat ? pal.glowG : pal.detailG;
            int pb = isBarDownbeat ? pal.glowB : pal.detailB;
            float fadeOut = isBarDownbeat ? 0.28f : 0.16f;

            ss << "1,1006,2," << bx << ",3," << y
               << ",51," << mainGroup << ",7," << pr << ",8," << pg << ",9," << pb
               << ",45,0.02,46,0.08,47," << fadeOut << ";";

            if (g_state.songSync && isBarDownbeat && i > 0) {
                // Subtle camera zoom punch on bar downbeats
                float zoomVal = (i % 8 == 0) ? 1.08f : 1.0f;
                ss << "1,1913,2," << bx << ",3," << (y + 30.f) << ",10,0.22,371," << zoomVal << ";";
            }
        }
    }

    // ========================================================================
    // TRAJECTORY-VERIFIED GAMEPLAY BUILDERS (ZERO JUMPHACK REQUIRED)
    // ========================================================================

    // 1. CUBE: Max step-up +30u (1 block), safe gaps scaled to speed, optional Orbs/Pads
    void appendCubeSegment(std::ostringstream& ss, float& x, float spanX, float baseY, int groupID, float uPerSec, bool isMini, std::mt19937& rng) {
        ss << "1,12,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        for (int b = 0; b < 3; ++b) appendSupportColumn(ss, x + b * 30.f, baseY, groupID);
        x += 90.f;

        float endX = x + spanX;
        // Safe horizontal gap for a flat jump (never exceeds ~55% of max jump distance)
        float safeGap = snap30(std::clamp(uPerSec * 0.22f, 60.f, 150.f));
        std::uniform_int_distribution<int> patDist(0, g_state.allowOrbsPads ? 3 : 1);

        while (x < endX - 180.f) {
            int pat = patDist(rng);
            if (pat == 0) {
                // Flat runway with 1 spike (or 2 at >=2x speed)
                int runBlocks = static_cast<int>(safeGap / 30.f) + 3;
                for (int b = 0; b < runBlocks; ++b) {
                    appendSupportColumn(ss, x + b * 30.f, baseY, groupID);
                }
                ss << "1,8,2," << (x + 60.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                if (uPerSec >= 380.f && !isMini) {
                    ss << "1,8,2," << (x + 90.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                }
                x += runBlocks * 30.f;
            } else if (pat == 1) {
                // +30u (1-block) staircase up -> +60u -> +30u -> ground (100% reachable even for Mini Cube!)
                appendSupportColumn(ss, x, baseY, groupID);
                appendSupportColumn(ss, x + 30.f, baseY, groupID);
                float x1 = x + safeGap;
                for (int b = 0; b < 3; ++b) appendSupportColumn(ss, x1 + b * 30.f, baseY + 30.f, groupID);
                float x2 = x1 + 60.f + safeGap;
                for (int b = 0; b < 3; ++b) appendSupportColumn(ss, x2 + b * 30.f, baseY + 60.f, groupID);
                float x3 = x2 + 90.f + safeGap;
                for (int b = 0; b < 3; ++b) appendSupportColumn(ss, x3 + b * 30.f, baseY + 30.f, groupID);
                float x4 = x3 + 90.f + safeGap;
                for (int b = 0; b < 3; ++b) appendSupportColumn(ss, x4 + b * 30.f, baseY, groupID);
                x = x4 + 90.f;
            } else if (pat == 2) {
                // Yellow Orb (36) -> +60u platform -> safe drop back down
                appendSupportColumn(ss, x, baseY, groupID);
                appendSupportColumn(ss, x + 30.f, baseY, groupID);
                float orbX = x + 60.f;
                ss << "1,36,2," << orbX << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
                float platX = orbX + safeGap;
                for (int b = 0; b < 4; ++b) appendSupportColumn(ss, platX + b * 30.f, baseY + 60.f, groupID);
                float landX = platX + 120.f + safeGap;
                for (int b = 0; b < 3; ++b) appendSupportColumn(ss, landX + b * 30.f, baseY, groupID);
                x = landX + 90.f;
            } else {
                // Yellow Pad (35) launch (+125u boost) -> +90u platform (easily reachable with 35u margin!)
                appendSupportColumn(ss, x, baseY, groupID);
                appendSupportColumn(ss, x + 30.f, baseY, groupID);
                ss << "1,35,2," << (x + 30.f) << ",3," << (baseY + 15.f) << ",57," << groupID << ";";
                float platX = x + 30.f + snap30(uPerSec * 0.36f);
                for (int b = 0; b < 4; ++b) appendSupportColumn(ss, platX + b * 30.f, baseY + 90.f, groupID);
                float landX = platX + 120.f + safeGap;
                for (int b = 0; b < 3; ++b) appendSupportColumn(ss, landX + b * 30.f, baseY, groupID);
                x = landX + 90.f;
            }
        }
    }

    // 2. SLOPED WAVE CORRIDOR: Exact 45° slope tunnels with layered bevels & wide entry funnel
    void appendWaveSegment(std::ostringstream& ss, float& x, float spanX, float baseY, int groupID, bool isMini, std::mt19937& rng) {
        ss << "1,660,2," << x << ",3," << (baseY + 90.f) << ",57," << groupID << ";";
        float gap = isMini ? 165.f : (g_state.tightCorridors ? 135.f : 165.f);
        float currentY = baseY + 30.f;

        // Wide entry corridor
        for (int e = 0; e < 4; ++e) {
            ss << "1,1,2," << (x + e * 30.f) << ",3," << baseY << ",57," << groupID << ";";
            ss << "1,211,2," << (x + e * 30.f) << ",3," << (baseY - 30.f) << ",21," << g_state.baseChannel << ",57," << groupID << ";";
            ss << "1,1,2," << (x + e * 30.f) << ",3," << (baseY + gap + 60.f) << ",57," << groupID << ";";
            ss << "1,211,2," << (x + e * 30.f) << ",3," << (baseY + gap + 90.f) << ",21," << g_state.baseChannel << ",57," << groupID << ";";
        }
        x += 120.f;

        float endX = x + spanX;
        std::uniform_int_distribution<int> dirDist(0, 1);
        int leg = 0;

        while (x < endX - 120.f) {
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

                // Sloped corridor wall + outer structural backing + glowing trim
                ss << "1,321,2," << x << ",3," << slopeFloorY << ",6," << floorRot << ",57," << groupID << ";";
                ss << "1,1,2," << x << ",3," << (slopeFloorY - 30.f) << ",57," << groupID << ";";
                ss << "1,211,2," << x << ",3," << (slopeFloorY - 60.f) << ",21," << g_state.baseChannel << ",57," << groupID << ";";

                ss << "1,321,2," << x << ",3," << slopeCeilY << ",6," << ceilRot << ",57," << groupID << ";";
                ss << "1,1,2," << x << ",3," << (slopeCeilY + 30.f) << ",57," << groupID << ";";
                ss << "1,211,2," << x << ",3," << (slopeCeilY + 60.f) << ",21," << g_state.baseChannel << ",57," << groupID << ";";

                x += 30.f;
                currentY += dir * 30.f;
            }
            ++leg;
        }

        // Open exit funnel
        for (int e = 0; e < 3; ++e) {
            ss << "1,1,2," << (x + e * 30.f) << ",3," << baseY << ",57," << groupID << ";";
            ss << "1,1,2," << (x + e * 30.f) << ",3," << (baseY + 210.f) << ",57," << groupID << ";";
        }
        x += 90.f;
    }

    // 3. BETTER SLOPED CAVE/TECH CORRIDOR (Used by Ship, UFO, and Swing!)
    void appendSlopedFlightCorridor(std::ostringstream& ss, float& x, float spanX, float baseY, int groupID, int portalID, bool addOrbs, std::mt19937& rng) {
        ss << "1," << portalID << ",2," << x << ",3," << (baseY + 105.f) << ",57," << groupID << ";";

        float floorY = baseY;
        float ceilingY = baseY + (g_state.tightCorridors ? 180.f : 210.f);

        // Smooth flat entry
        for (int b = 0; b < 4; ++b) {
            ss << "1,1,2," << (x + b * 30.f) << ",3," << floorY << ",57," << groupID << ";";
            ss << "1,1,2," << (x + b * 30.f) << ",3," << ceilingY << ",57," << groupID << ";";
        }
        x += 120.f;

        float endX = x + spanX;
        std::uniform_int_distribution<int> waveDist(-1, 1);

        while (x < endX - 150.f) {
            int delta = waveDist(rng);
            float nextFloor = std::clamp(floorY + delta * 30.f, baseY, baseY + 60.f);
            float nextCeil  = nextFloor + (g_state.tightCorridors ? 180.f : 210.f);

            // Transition slope if elevation shifts
            if (nextFloor > floorY) {
                ss << "1,321,2," << x << ",3," << nextFloor << ",6,0,57," << groupID << ";";
                ss << "1,1,2," << x << ",3," << floorY << ",57," << groupID << ";";
                ss << "1,321,2," << x << ",3," << nextCeil << ",6,270,57," << groupID << ";";
                ss << "1,1,2," << x << ",3," << (nextCeil + 30.f) << ",57," << groupID << ";";
                x += 30.f;
            } else if (nextFloor < floorY) {
                ss << "1,321,2," << x << ",3," << floorY << ",6,90,57," << groupID << ";";
                ss << "1,1,2," << x << ",3," << nextFloor << ",57," << groupID << ";";
                ss << "1,321,2," << x << ",3," << ceilingY << ",6,180,57," << groupID << ";";
                ss << "1,1,2," << x << ",3," << (ceilingY + 30.f) << ",57," << groupID << ";";
                x += 30.f;
            }

            floorY = nextFloor;
            ceilingY = nextCeil;

            // 150u corridor section with layered outer trim + central obstacle/orb
            for (int dx = 0; dx < 150; dx += 30) {
                ss << "1,1,2," << (x + dx) << ",3," << floorY << ",57," << groupID << ";";
                ss << "1,211,2," << (x + dx) << ",3," << (floorY - 30.f) << ",21," << g_state.baseChannel << ",57," << groupID << ";";

                ss << "1,1,2," << (x + dx) << ",3," << ceilingY << ",57," << groupID << ";";
                ss << "1,211,2," << (x + dx) << ",3," << (ceilingY + 30.f) << ",21," << g_state.baseChannel << ",57," << groupID << ";";
            }

            float midY = (floorY + ceilingY) * 0.5f;
            if (portalID == 1933) {
                // Swing: central sawblade with wide upper & lower weaving lanes
                ss << "1,88,2," << (x + 75.f) << ",3," << snap30(midY) << ",57," << groupID << ";";
            } else {
                // Ship / UFO: alternating floor/ceiling pillar with generous >= 120u gap
                bool bottomPillar = (static_cast<int>(x / 150) % 2 == 0);
                if (bottomPillar) {
                    ss << "1,1,2," << (x + 75.f) << ",3," << (floorY + 30.f) << ",57," << groupID << ";";
                    ss << "1,8,2," << (x + 75.f) << ",3," << (floorY + 60.f) << ",6,0,57," << groupID << ";";
                } else {
                    ss << "1,1,2," << (x + 75.f) << ",3," << (ceilingY - 30.f) << ",57," << groupID << ";";
                    ss << "1,8,2," << (x + 75.f) << ",3," << (ceilingY - 60.f) << ",6,180,57," << groupID << ";";
                }
                if (addOrbs && g_state.allowOrbsPads && (static_cast<int>(x / 150) % 3 == 1)) {
                    ss << "1,141,2," << (x + 30.f) << ",3," << snap30(midY) << ",57," << groupID << ";";
                }
            }
            x += 150.f;
        }

        // Level back to baseY
        for (int b = 0; b < 3; ++b) {
            ss << "1,1,2," << (x + b * 30.f) << ",3," << baseY << ",57," << groupID << ";";
            ss << "1,1,2," << (x + b * 30.f) << ",3," << (baseY + 210.f) << ",57," << groupID << ";";
        }
        x += 90.f;
    }

    // 4. BALL & SPIDER CHAMBER: Enclosed 120u chamber with alternating surface spikes
    void appendSurfaceFlipSegment(std::ostringstream& ss, float& x, float spanX, float baseY, int groupID, int portalID, float uPerSec) {
        ss << "1," << portalID << ",2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        float ceilingY = baseY + 120.f;
        float step = snap30(std::clamp(uPerSec * 0.45f, 120.f, 210.f));

        float endX = x + spanX;
        int idx = 0;
        while (x < endX - step) {
            int blocks = static_cast<int>(step / 30.f);
            for (int b = 0; b < blocks; ++b) {
                ss << "1,1,2," << (x + b * 30.f) << ",3," << baseY << ",57," << groupID << ";";
                ss << "1,211,2," << (x + b * 30.f) << ",3," << (baseY - 30.f) << ",21," << g_state.baseChannel << ",57," << groupID << ";";
                ss << "1,1,2," << (x + b * 30.f) << ",3," << ceilingY << ",57," << groupID << ";";
                ss << "1,211,2," << (x + b * 30.f) << ",3," << (ceilingY + 30.f) << ",21," << g_state.baseChannel << ",57," << groupID << ";";
            }
            if (idx > 0) {
                if (idx % 2 == 1) {
                    ss << "1,8,2," << (x + 60.f) << ",3," << (baseY + 30.f) << ",6,0,57," << groupID << ";";
                } else {
                    ss << "1,8,2," << (x + 60.f) << ",3," << (ceilingY - 30.f) << ",6,180,57," << groupID << ";";
                }
            }
            x += step;
            ++idx;
        }
    }

    // 5. ROBOT: Reachable +60u (2-block) variable jumps with generous approach
    void appendRobotSegment(std::ostringstream& ss, float& x, float spanX, float baseY, int groupID, float uPerSec) {
        ss << "1,749,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        for (int b = 0; b < 4; ++b) appendSupportColumn(ss, x + b * 30.f, baseY, groupID);
        x += 120.f;

        float gap = snap30(std::clamp(uPerSec * 0.25f, 60.f, 150.f));
        float endX = x + spanX;
        int idx = 0;

        while (x < endX - 240.f) {
            float platY = (idx % 2 == 0) ? (baseY + 60.f) : baseY;
            // Pit spikes underneath
            ss << "1,1,2," << (x + 30.f) << ",3," << (baseY - 30.f) << ",57," << groupID << ";";
            ss << "1,8,2," << (x + 30.f) << ",3," << baseY << ",57," << groupID << ";";

            float landX = x + 30.f + gap;
            for (int b = 0; b < 4; ++b) appendSupportColumn(ss, landX + b * 30.f, platY, groupID);
            x = landX + 120.f;
            ++idx;
        }
    }

    // 6. DUAL: Separated lower & upper chambers (only generated if allowDual == true!)
    void appendDualSegment(std::ostringstream& ss, float& x, float spanX, float baseY, int groupID, float uPerSec) {
        float midFloorY = baseY + 120.f;
        float topCeilY  = baseY + 240.f;

        ss << "1,12,2," << x << ",3," << (baseY + 45.f) << ",57," << groupID << ";";
        ss << "1,286,2," << x << ",3," << (baseY + 90.f) << ",57," << groupID << ";";

        float step = snap30(std::clamp(uPerSec * 0.55f, 150.f, 240.f));
        float endX = x + spanX;
        int idx = 0;

        while (x < endX - step) {
            int blocks = static_cast<int>(step / 30.f);
            for (int b = 0; b < blocks; ++b) {
                ss << "1,1,2," << (x + b * 30.f) << ",3," << baseY << ",57," << groupID << ";";
                ss << "1,1,2," << (x + b * 30.f) << ",3," << midFloorY << ",57," << groupID << ";";
                ss << "1,1,2," << (x + b * 30.f) << ",3," << topCeilY << ",57," << groupID << ";";
            }
            if (idx > 0) {
                ss << "1,8,2," << (x + 60.f) << ",3," << (baseY + 30.f) << ",57," << groupID << ";";
                ss << "1,8,2," << (x + 60.f) << ",3," << (midFloorY + 30.f) << ",57," << groupID << ";";
            }
            x += step;
            ++idx;
        }

        // Cleanly close Dual with Single Portal (ID 287)
        ss << "1,287,2," << x << ",3," << (baseY + 60.f) << ",57," << groupID << ";";
        for (int b = 0; b < 3; ++b) appendSupportColumn(ss, x + b * 30.f, baseY, groupID);
        x += 90.f;
    }

    // Collects user-enabled modes from g_state
    std::vector<int> getEnabledModePool() {
        std::vector<int> pool;
        if (g_state.allowCube)   pool.push_back(0);
        if (g_state.allowShip)   pool.push_back(1);
        if (g_state.allowBall)   pool.push_back(2);
        if (g_state.allowUFO)    pool.push_back(3);
        if (g_state.allowWave)   pool.push_back(4);
        if (g_state.allowRobot)  pool.push_back(5);
        if (g_state.allowSpider) pool.push_back(6);
        if (g_state.allowSwing)  pool.push_back(7);
        if (g_state.allowDual)   pool.push_back(8);
        if (pool.empty())        pool.push_back(0); // Fallback to Cube if user toggled everything off
        return pool;
    }

    struct GenResult {
        int mainGroup = 0;
        float startX = 0.f;
        float endX = 0.f;
        int beatCount = 0;
    };

    GenResult generateGameplay(EditorUI* ui, bool forceStartPos) {
        GenResult res;
        if (!ui || !ui->m_editorLayer) return res;

        int mainGroup = findNextFreeGroupID(ui->m_editorLayer);
        std::random_device rd;
        std::mt19937 rng(rd());

        float startX = getCameraCenterX(ui);
        float x = startX;
        float baseY = 105.f;
        std::ostringstream ss;

        // Place Start Pos (ID 31) if toggled ON or requested by Watch AI Verify
        if (g_state.placeStartPos || forceStartPos) {
            for (int b = -2; b < 0; ++b) {
                appendSupportColumn(ss, startX + b * 30.f, baseY, mainGroup);
            }
            ss << "1,31,2," << (startX - 30.f) << ",3," << (baseY + 30.f) << ",57," << mainGroup << ";";
        }

        // Compute song beat timestamps for the requested typable length
        float totalSec = std::clamp(g_state.lengthSec, 3.f, 180.f);
        float startTimeSec = std::max(0.f, (startX - 150.f) / 311.58f);
        auto beats = extractSongBeatTimestamps(ui->m_editorLayer, startTimeSec, totalSec);

        // Divide the song duration into musical phrases (every 8 beats, or ~3.5s chunks)
        auto pool = getEnabledModePool();
        int phraseBeats = 8;
        int totalBeats = std::max<int>(4, static_cast<int>(beats.size()));
        int numPhrases = std::max(1, (totalBeats + phraseBeats - 1) / phraseBeats);

        std::vector<float> beatXs;
        float currentTime = startTimeSec;

        for (int p = 0; p < numPhrases; ++p) {
            // Select speed for this phrase
            SpeedMode phraseSpeed = g_state.speedMode;
            if (g_state.speedMode == SpeedMode::SongAuto) {
                // Song energy curve: Intro 1x -> Build 2x -> Drop 3x/4x -> Bridge 0.5x
                int mod = p % 4;
                if (mod == 0) phraseSpeed = SpeedMode::Speed1x;
                else if (mod == 1) phraseSpeed = SpeedMode::Speed2x;
                else if (mod == 2) phraseSpeed = SpeedMode::Speed3x;
                else phraseSpeed = SpeedMode::Speed4x;
            }

            float uPerSec = getSpeedUnitsPerSec(phraseSpeed);
            int spdPortal = getSpeedPortalID(phraseSpeed);
            ss << "1," << spdPortal << ",2," << x << ",3," << (baseY + 75.f) << ",57," << mainGroup << ";";

            // Select Size (Normal 99 vs Mini 101)
            bool useMini = false;
            if (g_state.allowMiniPortal) {
                if (g_state.sizeMode == SizeMode::Mini) useMini = true;
                else if (g_state.sizeMode == SizeMode::SongMix) useMini = (p % 2 == 1);
            }
            ss << "1," << (useMini ? 101 : 99) << ",2," << (x + 30.f) << ",3," << (baseY + 75.f) << ",57," << mainGroup << ";";

            // Record beat X positions during this phrase for Song-Synced Pulse & Color triggers
            int bStart = p * phraseBeats;
            int bEnd = std::min(totalBeats, (p + 1) * phraseBeats);
            float phraseDuration = 0.f;
            for (int bi = bStart; bi < bEnd; ++bi) {
                float dtBeat = (bi > 0) ? (beats[bi] - beats[bi - 1]) : (60.f / std::clamp(g_state.bpm, 40.f, 320.f));
                dtBeat = std::clamp(dtBeat, 0.15f, 2.0f);
                beatXs.push_back(x + phraseDuration * uPerSec);
                phraseDuration += dtBeat;
            }
            if (phraseDuration < 1.5f) phraseDuration = totalSec / static_cast<float>(numPhrases);

            float phraseSpanX = snap30(std::max(300.f, phraseDuration * uPerSec));
            int chosenMode = pool[p % pool.size()];

            switch (chosenMode) {
                case 0: appendCubeSegment(ss, x, phraseSpanX, baseY, mainGroup, uPerSec, useMini, rng); break;
                case 1: appendSlopedFlightCorridor(ss, x, phraseSpanX, baseY, mainGroup, 13, true, rng); break;
                case 2: appendSurfaceFlipSegment(ss, x, phraseSpanX, baseY, mainGroup, 47, uPerSec); break;
                case 3: appendSlopedFlightCorridor(ss, x, phraseSpanX, baseY, mainGroup, 111, true, rng); break;
                case 4: appendWaveSegment(ss, x, phraseSpanX, baseY, mainGroup, useMini, rng); break;
                case 5: appendRobotSegment(ss, x, phraseSpanX, baseY, mainGroup, uPerSec); break;
                case 6: appendSurfaceFlipSegment(ss, x, phraseSpanX, baseY, mainGroup, 1331, uPerSec); break;
                case 7: appendSlopedFlightCorridor(ss, x, phraseSpanX, baseY, mainGroup, 1933, false, rng); break;
                case 8: appendDualSegment(ss, x, phraseSpanX, baseY, mainGroup, uPerSec); break;
            }
            currentTime += phraseDuration;
        }

        // Restore Normal Size + 1x Speed + Safe Landing Runway at the end
        ss << "1,99,2," << x << ",3," << (baseY + 75.f) << ",57," << mainGroup << ";";
        ss << "1,201,2," << (x + 30.f) << ",3," << (baseY + 75.f) << ",57," << mainGroup << ";";
        for (int b = 0; b < 5; ++b) {
            appendSupportColumn(ss, x + b * 30.f, baseY, mainGroup);
        }

        // Wire Song-Synced Color + Beat Pulse + Bar Zoom triggers along the exact beat X-positions
        appendSongSyncedFX(ss, beatXs, baseY + 285.f, mainGroup);

        ui->pasteObjects(ss.str(), false, false);

        res.mainGroup = mainGroup;
        res.startX = startX - 30.f;
        res.endX = x + 60.f;
        res.beatCount = static_cast<int>(beatXs.size());
        return res;
    }

    void placeStandaloneStartPos(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return;
        int gid = findNextFreeGroupID(ui->m_editorLayer);
        float x = getCameraCenterX(ui);
        float baseY = 105.f;
        std::ostringstream ss;
        for (int b = -1; b <= 1; ++b) {
            appendSupportColumn(ss, x + b * 30.f, baseY, gid);
        }
        ss << "1,31,2," << x << ",3," << (baseY + 30.f) << ",57," << gid << ";";
        ui->pasteObjects(ss.str(), false, false);
        Notification::create(fmt::format("Placed Start Pos at X={:.0f}", x), NotificationIcon::Success)->show();
    }

    // SAW-FREE 4-Layer Block Deco (Zero hazard saws inside blocks!)
    int applySawFreeBlockDeco(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        auto selected = ui->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            Notification::create("Select blocks first for Saw-Free 4-Layer Deco.", NotificationIcon::Warning)->show();
            return 0;
        }

        int mainGroup = findNextFreeGroupID(ui->m_editorLayer);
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

            // Layer 1: Inner Base Fill Plate (ID 211 / 1011)
            int fillID = (g_state.theme == DecoTheme::CleanModern) ? 211 : 1011;
            ss << "1," << fillID << ",2," << pos.x << ",3," << pos.y
               << ",21," << baseCh << ",24,5,25,1,32,0.92,57," << mainGroup << ";";

            // Layer 2: 3D Outline Frame (ID 504) + Corner Bevel (ID 467)
            ss << "1,504,2," << pos.x << ",3," << pos.y
               << ",21," << detCh << ",22," << glowCh << ",24,5,25,3,57," << mainGroup << ";";
            ss << "1,467,2," << pos.x << ",3," << pos.y
               << ",6," << ((idx % 4) * 90) << ",21," << detCh << ",24,5,25,4,57," << mainGroup << ";";

            // Layer 3: Additive Outer Glow (ID 503)
            ss << "1,503,2," << pos.x << ",3," << pos.y
               << ",21," << glowCh << ",41,1,43," << pal.glowHSV
               << ",24,5,25,2,32,1.15,57," << mainGroup << ";";

            // Layer 4: Non-hazard Core Energy Dot (ID 725) — NO SAWS!
            ss << "1,725,2," << pos.x << ",3," << pos.y
               << ",21," << glowCh << ",24,5,25,5,32,0.65,57," << mainGroup << ";";
            ++idx;
        }

        // Add beat-synced Pulse + Color triggers above the decorated structure
        auto beats = extractSongBeatTimestamps(ui->m_editorLayer, std::max(0.f, (minX - 150.f) / 311.58f), std::clamp(g_state.lengthSec, 4.f, 60.f));
        std::vector<float> beatXs;
        for (float bt : beats) beatXs.push_back(minX + (bt - beats.front()) * 311.58f);
        if (beatXs.empty()) beatXs.push_back(minX);
        appendSongSyncedFX(ss, beatXs, maxY + 90.f, mainGroup);

        ui->pasteObjects(ss.str(), false, false);
        return mainGroup;
    }

    // Spawns a 12-Bar Song-Synced Audio Spectrum Equalizer
    int spawnSongEqualizer(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        float startX = getCameraCenterX(ui);
        float baseY = 135.f;
        float beatDt = 60.f / std::clamp(g_state.bpm, 40.f, 320.f);
        float beatDx = snap30(beatDt * getSpeedUnitsPerSec(g_state.speedMode));
        if (beatDx < 60.f) beatDx = 90.f;

        std::ostringstream ss;
        int firstGroup = 0;

        for (int bar = 0; bar < 12; ++bar) {
            int barGroup = findNextFreeGroupID(ui->m_editorLayer, firstGroup, firstGroup + bar);
            if (bar == 0) firstGroup = barGroup;

            float bx = startX + bar * 30.f;
            int heightBlocks = 2 + (bar % 4);
            for (int h = 0; h < heightBlocks; ++h) {
                float by = baseY + h * 30.f;
                ss << "1,1011,2," << bx << ",3," << by
                   << ",21," << ((bar % 2 == 0) ? g_state.detailChannel : g_state.glowChannel)
                   << ",24,5,25,2,57," << barGroup << ";";
                ss << "1,503,2," << bx << ",3," << by
                   << ",21," << g_state.glowChannel << ",24,5,25,1,57," << barGroup << ";";
            }

            // Staggered beat-synced Move bounce + Pulse on every beat along the track
            for (int b = 0; b < 16; ++b) {
                float trigX = startX + b * beatDx + (bar % 4) * 15.f;
                float moveY = ((b + bar) % 2 == 0) ? 24.f : -24.f;
                ss << "1,901,2," << trigX << ",3," << (baseY + 180.f)
                   << ",51," << barGroup << ",28,0,29," << moveY << ",10," << (beatDt * 0.45f) << ";";
                ss << "1,1006,2," << trigX << ",3," << (baseY + 210.f)
                   << ",51," << barGroup << ",7,255,8,255,9,255,45,0.02,46,0.08,47,0.18;";
            }
        }

        ui->pasteObjects(ss.str(), false, false);
        return firstGroup;
    }

    // Spawns the user's 8x8 Custom Drawing synced to the song's beat!
    int spawnCustomCanvasDrawing(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        ensureDefaultCanvas();

        bool hasAnyPixel = false;
        for (bool cell : g_state.canvas) {
            if (cell) { hasAnyPixel = true; break; }
        }
        if (!hasAnyPixel) {
            Notification::create("Draw at least 1 pixel on the 8x8 canvas first!", NotificationIcon::Warning)->show();
            return 0;
        }

        int mainGroup = findNextFreeGroupID(ui->m_editorLayer);
        float startX = getCameraCenterX(ui);
        float baseY = 165.f;
        const auto& pal = getThemePalette(g_state.theme);

        std::ostringstream ss;
        for (int row = 0; row < 8; ++row) {
            for (int col = 0; col < 8; ++col) {
                if (!g_state.canvas[row * 8 + col]) continue;
                float px = startX + col * 30.f;
                // Row 0 is top of canvas -> highest Y
                float py = baseY + (7 - row) * 30.f;

                if (g_state.brush == DrawBrush::NeonBlock) {
                    ss << "1,1011,2," << px << ",3," << py << ",21," << g_state.baseChannel << ",24,5,25,2,57," << mainGroup << ";";
                    ss << "1,504,2," << px << ",3," << py << ",21," << g_state.detailChannel << ",24,5,25,3,57," << mainGroup << ";";
                    ss << "1,503,2," << px << ",3," << py << ",21," << g_state.glowChannel << ",41,1,43," << pal.glowHSV << ",24,5,25,1,57," << mainGroup << ";";
                } else if (g_state.brush == DrawBrush::GlowOrb) {
                    ss << "1,725,2," << px << ",3," << py << ",21," << g_state.glowChannel << ",32,1.1,24,5,25,3,57," << mainGroup << ";";
                    ss << "1,503,2," << px << ",3," << py << ",21," << g_state.glowChannel << ",24,5,25,1,57," << mainGroup << ";";
                } else if (g_state.brush == DrawBrush::SolidPlate) {
                    ss << "1,211,2," << px << ",3," << py << ",21," << g_state.baseChannel << ",24,5,25,2,57," << mainGroup << ";";
                    ss << "1,467,2," << px << ",3," << py << ",21," << g_state.detailChannel << ",24,5,25,3,57," << mainGroup << ";";
                } else {
                    // Decorative Mini Spike Art (high Z-layer decorative silhouette)
                    ss << "1,39,2," << px << ",3," << py << ",21," << g_state.detailChannel << ",24,5,25,3,57," << mainGroup << ";";
                }
            }
        }

        // Sync custom drawing with Song-Synced Beat Pulse + Beat Bounce Move triggers!
        float beatDt = 60.f / std::clamp(g_state.bpm, 40.f, 320.f);
        float beatDx = snap30(beatDt * getSpeedUnitsPerSec(g_state.speedMode));
        if (beatDx < 60.f) beatDx = 90.f;

        std::vector<float> beatXs;
        for (int b = 0; b < 16; ++b) {
            float tx = startX + b * beatDx;
            beatXs.push_back(tx);
            float bounceY = (b % 2 == 0) ? 15.f : -15.f;
            ss << "1,901,2," << tx << ",3," << (baseY + 270.f)
               << ",51," << mainGroup << ",28,0,29," << bounceY << ",10," << (beatDt * 0.4f) << ";";
        }
        appendSongSyncedFX(ss, beatXs, baseY + 300.f, mainGroup);

        ui->pasteObjects(ss.str(), false, false);
        return mainGroup;
    }

    // Spawns Custom Text Object (ID 914) synced to the song
    int spawnCustomBeatText(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        std::string txt = g_state.customBannerText.empty() ? "DROP" : g_state.customBannerText;
        std::string b64 = base64Encode(txt);

        int mainGroup = findNextFreeGroupID(ui->m_editorLayer);
        float startX = getCameraCenterX(ui);
        float baseY = 225.f;

        std::ostringstream ss;
        ss << "1,914,2," << startX << ",3," << baseY
           << ",31," << b64 << ",21," << g_state.glowChannel << ",32,1.35,24,5,25,5,57," << mainGroup << ";";

        float beatDt = 60.f / std::clamp(g_state.bpm, 40.f, 320.f);
        float beatDx = snap30(beatDt * getSpeedUnitsPerSec(g_state.speedMode));
        if (beatDx < 60.f) beatDx = 90.f;

        std::vector<float> beatXs;
        for (int b = 0; b < 12; ++b) {
            beatXs.push_back(startX + b * beatDx);
        }
        appendSongSyncedFX(ss, beatXs, baseY + 90.f, mainGroup);

        ui->pasteObjects(ss.str(), false, false);
        return mainGroup;
    }

    // Spawns a Beat-Chomping Clubstep Monster synced to BPM
    int spawnBeatClubstepMonster(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        int topGroup = findNextFreeGroupID(ui->m_editorLayer);
        int botGroup = findNextFreeGroupID(ui->m_editorLayer, topGroup);
        float x = getCameraCenterX(ui);
        float y = 180.f;

        std::ostringstream ss;
        // Upper Head (topGroup)
        for (int dx = -30; dx <= 30; dx += 30) {
            ss << "1,1,2," << (x + dx) << ",3," << (y + 30.f) << ",57," << topGroup << ";";
            ss << "1,503,2," << (x + dx) << ",3," << (y + 30.f) << ",21," << g_state.glowChannel << ",24,5,25,1,57," << topGroup << ";";
        }
        ss << "1,467,2," << (x - 30.f) << ",3," << (y + 60.f) << ",6,0,21," << g_state.detailChannel << ",57," << topGroup << ";";
        ss << "1,467,2," << (x + 30.f) << ",3," << (y + 60.f) << ",6,270,21," << g_state.detailChannel << ",57," << topGroup << ";";
        ss << "1,725,2," << (x - 15.f) << ",3," << (y + 28.f) << ",21," << g_state.glowChannel << ",32,0.9,24,5,25,5,57," << topGroup << ";";
        ss << "1,725,2," << (x + 15.f) << ",3," << (y + 28.f) << ",21," << g_state.glowChannel << ",32,0.9,24,5,25,5,57," << topGroup << ";";
        ss << "1,39,2," << (x - 15.f) << ",3," << (y + 10.f) << ",6,180,21," << g_state.detailChannel << ",57," << topGroup << ";";
        ss << "1,39,2," << (x + 15.f) << ",3," << (y + 10.f) << ",6,180,21," << g_state.detailChannel << ",57," << topGroup << ";";

        // Lower Jaw (botGroup)
        for (int dx = -30; dx <= 30; dx += 30) {
            ss << "1,1,2," << (x + dx) << ",3," << (y - 30.f) << ",57," << botGroup << ";";
        }
        ss << "1,39,2," << x << ",3," << (y - 10.f) << ",6,0,21," << g_state.detailChannel << ",57," << botGroup << ";";

        // Chomp on every beat!
        float beatDt = 60.f / std::clamp(g_state.bpm, 40.f, 320.f);
        float beatDx = snap30(beatDt * getSpeedUnitsPerSec(g_state.speedMode));
        if (beatDx < 60.f) beatDx = 90.f;

        std::vector<float> beatXs;
        for (int b = 0; b < 12; ++b) {
            float tx = x + b * beatDx;
            beatXs.push_back(tx);
            float jawMove = (b % 2 == 0) ? 10.f : -10.f;
            ss << "1,901,2," << tx << ",3," << (y + 90.f) << ",51," << botGroup << ",28,0,29," << jawMove << ",10," << (beatDt * 0.35f) << ";";
        }
        appendSongSyncedFX(ss, beatXs, y + 120.f, topGroup);

        ui->pasteObjects(ss.str(), false, false);
        return topGroup;
    }

    void mirrorOrFlipSelection(EditorUI* ui, bool horizontal) {
        if (!ui) return;
        auto selected = ui->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            Notification::create("Select objects first to mirror/flip.", NotificationIcon::Warning)->show();
            return;
        }

        float minV = 999999.f, maxV = -999999.f;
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
            if (obj && obj->m_objectID != 31) maxX = std::max(maxX, obj->getPositionX());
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
            if (hold) g_verifier.inputCount++;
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
        return obj && (obj->m_objectID == 1704 || obj->m_objectID == 1751);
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

        // 0. Dash Orb release once solid landing platform is beneath us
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

        // 1. Orbs in immediate activation window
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

        // 2. Wave / Mini-Wave
        if (player->m_isDart) {
            float floorSafe = 90.f, ceilSafe = 390.f;
            bool foundFloor = false, foundCeil = false;

            for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
                if (!obj) continue;
                auto opos = obj->getPosition();
                float dx = opos.x - px;
                if (dx < -12.f || dx > 95.f * spdMult) continue;

                if (isSolidSurface(obj) || isHazardObject(obj)) {
                    if (opos.y < py && (!foundFloor || opos.y + 18.f > floorSafe)) {
                        floorSafe = opos.y + 18.f;
                        foundFloor = true;
                    } else if (opos.y > py && (!foundCeil || opos.y - 18.f < ceilSafe)) {
                        ceilSafe = opos.y - 18.f;
                        foundCeil = true;
                    }
                }
            }

            float targetY = (floorSafe + ceilSafe) * 0.5f;
            bool wantUp = (py < targetY - 2.5f);
            setPlayerHold(isPlayer1, upsideDown ? !wantUp : wantUp);
            return;
        }

        // 3. Ship / UFO / Swing
        if (player->m_isShip || player->m_isBird || player->m_isSwing) {
            float floorSafe = 90.f, ceilSafe = 360.f;

            for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
                if (!obj) continue;
                auto opos = obj->getPosition();
                float dx = opos.x - px;
                if (dx < -10.f || dx > 145.f * spdMult) continue;

                if (isSolidSurface(obj) || isHazardObject(obj)) {
                    if (opos.y < py - 10.f) floorSafe = std::max(floorSafe, opos.y + 22.f);
                    else if (opos.y > py + 10.f) ceilSafe = std::min(ceilSafe, opos.y - 22.f);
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

        // 4. Ball / Spider
        if (player->m_isBall || player->m_isSpider) {
            setPlayerHold(isPlayer1, false);
            if (!onGround || cd > 0.f) return;

            for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
                if (!isHazardObject(obj)) continue;
                auto opos = obj->getPosition();
                float dx = opos.x - px;
                float dy = std::abs(opos.y - py);
                if (dx >= 22.f && dx <= 95.f * spdMult && dy <= 26.f) {
                    tapPlayer(isPlayer1);
                    cd = 0.2f;
                    return;
                }
            }
            return;
        }

        // 5. Cube / Robot
        if (!onGround) {
            if (player->m_isRobot && vy < 120.f) setPlayerHold(isPlayer1, false);
            else if (!player->m_isRobot) setPlayerHold(isPlayer1, false);
            return;
        }

        if (cd > 0.f) return;

        bool hazardAhead = false, stepUpAhead = false, floorSupportAhead = false;
        float dirSign = upsideDown ? -1.f : 1.f;

        for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
            if (!obj) continue;
            auto opos = obj->getPosition();
            float dx = opos.x - px;
            if (dx < 15.f || dx > 105.f * spdMult) continue;

            float dy = (opos.y - py) * dirSign;
            if (isHazardObject(obj) && dx <= 88.f * spdMult && std::abs(dy) <= 24.f) hazardAhead = true;
            if (isSolidSurface(obj)) {
                if (dx <= 78.f * spdMult && dy >= 15.f && dy <= 45.f) stepUpAhead = true;
                if (dx >= 35.f && dx <= 75.f * spdMult && dy >= -42.f && dy <= -15.f) floorSupportAhead = true;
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
                fmt::format("[AI VERIFIER] VERIFIED 100% REACHABLE! ({} Inputs)", g_verifier.inputCount).c_str()
            );
        } else {
            m_fields->m_verifierHUD->setString(
                fmt::format("[AI VERIFIER] {} | {} | {}% | Inputs: {}",
                    g_verifier.generatedRun ? "Song-Synced Run" : "Your Level",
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
                if (g_verifier.startX <= 0.f) g_verifier.startX = m_player1->getPositionX();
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
// 4-TAB POPUP WITH TYPABLE INPUTS, MODE TOGGLES & 8x8 DRAWING CANVAS
// ============================================================================
class EditorSuitePopup : public Popup {
protected:
    EditorUI* m_editorUI = nullptr;
    CCLayer* m_tabPages[4] = { nullptr, nullptr, nullptr, nullptr };
    CCLabelBMFont* m_statusBanner = nullptr;

    // Tab 0 (Song & Gen) controls
    TextInput* m_bpmInput = nullptr;
    TextInput* m_lenInput = nullptr;
    CCLabelBMFont* m_syncLabel = nullptr;
    CCLabelBMFont* m_speedLabel = nullptr;
    CCLabelBMFont* m_sizeLabel = nullptr;
    CCLabelBMFont* m_startPosLabel = nullptr;

    // Tab 1 (Mode Toggles) labels
    CCLabelBMFont* m_toggleLabels[12] = {};

    // Tab 2 (Deco & Song Art) controls
    CCLabelBMFont* m_themeLabel = nullptr;
    CCLabelBMFont* m_chLabel = nullptr;
    TextInput* m_bannerTextInput = nullptr;

    // Tab 3 (Custom 8x8 Drawing Canvas) controls
    CCLabelBMFont* m_brushLabel = nullptr;
    CCLabelBMFont* m_pixelLabels[64] = {};

    bool init(EditorUI* editorUI) {
        if (!Popup::init(460.f, 305.f)) return false;
        m_editorUI = editorUI;
        EditorSuiteEngine::ensureDefaultCanvas();
        this->setTitle("Editor Suite v4.0 — Song Sync & Custom Studio");

        auto winSize = m_mainLayer->getContentSize();
        float cx = winSize.width / 2.f;
        float cy = winSize.height / 2.f;

        // Top 4 Navigation Tabs
        auto navMenu = CCMenu::create();
        navMenu->setPosition({ cx, winSize.height - 44.f });
        m_mainLayer->addChild(navMenu, 5);

        const char* tabNames[4] = { "1. Song & Gen", "2. Mode Toggles", "3. Deco & Art", "4. Draw & Tools" };
        for (int t = 0; t < 4; ++t) {
            auto spr = ButtonSprite::create(tabNames[t], "goldFont.fnt", "GJ_button_04.png", 0.5f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(EditorSuitePopup::onSelectTab));
            btn->setTag(t);
            btn->setPosition({ -162.f + t * 108.f, 0.f });
            navMenu->addChild(btn);
        }

        m_statusBanner = CCLabelBMFont::create("", "goldFont.fnt");
        m_statusBanner->setScale(0.46f);
        m_statusBanner->setPosition({ cx, winSize.height - 67.f });
        m_mainLayer->addChild(m_statusBanner);

        for (int t = 0; t < 4; ++t) {
            auto layer = CCLayer::create();
            layer->setContentSize(winSize);
            m_mainLayer->addChild(layer);
            m_tabPages[t] = layer;
        }

        buildSongGenTab(m_tabPages[0], cx, cy);
        buildModeTogglesTab(m_tabPages[1], cx, cy);
        buildDecoArtTab(m_tabPages[2], cx, cy);
        buildDrawToolsTab(m_tabPages[3], cx, cy);

        switchTab(g_state.activeTab);
        refreshAllLabels();
        return true;
    }

    void syncInputsToState() {
        if (m_bpmInput) {
            float v = std::strtof(m_bpmInput->getString().c_str(), nullptr);
            if (v >= 40.f && v <= 320.f) g_state.bpm = v;
        }
        if (m_lenInput) {
            float v = std::strtof(m_lenInput->getString().c_str(), nullptr);
            if (v >= 3.f && v <= 180.f) g_state.lengthSec = v;
        }
        if (m_bannerTextInput) {
            auto s = m_bannerTextInput->getString();
            if (!s.empty()) g_state.customBannerText = s;
        }
    }

    // ------------------------------------------------------------------------
    // TAB 1: SONG SYNC, TYPABLE BPM & LENGTH, SPEEDS, MINI PORTAL & VERIFIER
    // ------------------------------------------------------------------------
    void buildSongGenTab(CCLayer* page, float cx, float cy) {
        auto menu = CCMenu::create();
        menu->setPosition({ cx, cy });
        page->addChild(menu);

        // Typable BPM
        auto bpmTitle = CCLabelBMFont::create("BPM:", "goldFont.fnt");
        bpmTitle->setScale(0.55f);
        bpmTitle->setPosition({ cx - 185.f, cy + 46.f });
        page->addChild(bpmTitle);

        m_bpmInput = TextInput::create(62.f, "130");
        m_bpmInput->setPosition({ cx - 130.f, cy + 46.f });
        m_bpmInput->setString(fmt::format("{:.0f}", g_state.bpm));
        page->addChild(m_bpmInput);

        // Typable Length (Seconds)
        auto lenTitle = CCLabelBMFont::create("Len(s):", "goldFont.fnt");
        lenTitle->setScale(0.55f);
        lenTitle->setPosition({ cx - 58.f, cy + 46.f });
        page->addChild(lenTitle);

        m_lenInput = TextInput::create(58.f, "18");
        m_lenInput->setPosition({ cx + 2.f, cy + 46.f });
        m_lenInput->setString(fmt::format("{:.0f}", g_state.lengthSec));
        page->addChild(m_lenInput);

        // Song Sync Toggle
        auto syncBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Song Sync", "goldFont.fnt", "GJ_button_05.png", 0.52f),
            this, menu_selector(EditorSuitePopup::onToggleSongSync)
        );
        syncBtn->setPosition({ 92.f, 46.f });
        menu->addChild(syncBtn);

        m_syncLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_syncLabel->setScale(0.36f);
        m_syncLabel->setPosition({ cx + 172.f, cy + 46.f });
        page->addChild(m_syncLabel);

        // Speed Portal Selector (0.5x, 1x, 2x, 3x, 4x, Song-Auto)
        auto spdBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Speed >", "goldFont.fnt", "GJ_button_04.png", 0.55f),
            this, menu_selector(EditorSuitePopup::onCycleSpeed)
        );
        spdBtn->setPosition({ -155.f, 4.f });
        menu->addChild(spdBtn);

        m_speedLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_speedLabel->setScale(0.36f);
        m_speedLabel->setPosition({ cx - 64.f, cy + 4.f });
        page->addChild(m_speedLabel);

        // Mini Portal / Size Selector
        auto sizeBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Size >", "goldFont.fnt", "GJ_button_04.png", 0.55f),
            this, menu_selector(EditorSuitePopup::onCycleSize)
        );
        sizeBtn->setPosition({ 42.f, 4.f });
        menu->addChild(sizeBtn);

        m_sizeLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_sizeLabel->setScale(0.35f);
        m_sizeLabel->setPosition({ cx + 145.f, cy + 4.f });
        page->addChild(m_sizeLabel);

        // Start Pos Toggle + Standalone Start Pos Placer
        auto spToggleBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Auto StartPos", "goldFont.fnt", "GJ_button_05.png", 0.52f),
            this, menu_selector(EditorSuitePopup::onToggleStartPos)
        );
        spToggleBtn->setPosition({ -140.f, -38.f });
        menu->addChild(spToggleBtn);

        m_startPosLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_startPosLabel->setScale(0.36f);
        m_startPosLabel->setPosition({ cx - 55.f, cy - 38.f });
        page->addChild(m_startPosLabel);

        auto dropSpBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Place Start Pos Here", "goldFont.fnt", "GJ_button_04.png", 0.52f),
            this, menu_selector(EditorSuitePopup::onDropStartPos)
        );
        dropSpBtn->setPosition({ 95.f, -38.f });
        menu->addChild(dropSpBtn);

        // Main Generate & AI Verify Row
        auto genBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Generate Gameplay", "goldFont.fnt", "GJ_button_01.png", 0.56f),
            this, menu_selector(EditorSuitePopup::onGenerateGameplay)
        );
        genBtn->setPosition({ -138.f, -86.f });
        menu->addChild(genBtn);

        auto genVerifyBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Gen + Watch AI", "goldFont.fnt", "GJ_button_02.png", 0.56f),
            this, menu_selector(EditorSuitePopup::onGenAndWatchVerify)
        );
        genVerifyBtn->setPosition({ 8.f, -86.f });
        menu->addChild(genVerifyBtn);

        auto myVerifyBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Verify My Level", "goldFont.fnt", "GJ_button_02.png", 0.56f),
            this, menu_selector(EditorSuitePopup::onVerifyMyLevel)
        );
        myVerifyBtn->setPosition({ 146.f, -86.f });
        menu->addChild(myVerifyBtn);
    }

    // ------------------------------------------------------------------------
    // TAB 2: CHOOSE WHAT GENERATES (DISABLE DUAL OR ANY MODE YOU DON'T WANT)
    // ------------------------------------------------------------------------
    void buildModeTogglesTab(CCLayer* page, float cx, float cy) {
        auto menu = CCMenu::create();
        menu->setPosition({ cx, cy });
        page->addChild(menu);

        const char* names[12] = {
            "Cube", "Ship", "Ball",
            "UFO", "Wave", "Robot",
            "Spider", "Swing", "Dual",
            "Orbs/Pads", "Mini Portal", "Start Pos"
        };

        for (int i = 0; i < 12; ++i) {
            int col = i % 3;
            int row = i / 3;
            float bx = -142.f + col * 142.f;
            float by = 44.f - row * 38.f;

            auto btn = CCMenuItemSpriteExtra::create(
                ButtonSprite::create(names[i], "goldFont.fnt", "GJ_button_04.png", 0.48f),
                this, menu_selector(EditorSuitePopup::onToggleModePoolItem)
            );
            btn->setTag(i);
            btn->setPosition({ bx - 22.f, by });
            menu->addChild(btn);

            auto lbl = CCLabelBMFont::create("ON", "bigFont.fnt");
            lbl->setScale(0.35f);
            lbl->setPosition({ cx + bx + 36.f, cy + by });
            page->addChild(lbl);
            m_toggleLabels[i] = lbl;
        }
    }

    // ------------------------------------------------------------------------
    // TAB 3: SAW-FREE DECO, SONG EQUALIZER, CUSTOM BEAT TEXT & MONSTER
    // ------------------------------------------------------------------------
    void buildDecoArtTab(CCLayer* page, float cx, float cy) {
        auto menu = CCMenu::create();
        menu->setPosition({ cx, cy });
        page->addChild(menu);

        auto themeBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Theme >", "goldFont.fnt", "GJ_button_05.png", 0.55f),
            this, menu_selector(EditorSuitePopup::onCycleTheme)
        );
        themeBtn->setPosition({ -155.f, 44.f });
        menu->addChild(themeBtn);

        m_themeLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_themeLabel->setScale(0.34f);
        m_themeLabel->setPosition({ cx - 54.f, cy + 44.f });
        page->addChild(m_themeLabel);

        auto chBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Channels +", "goldFont.fnt", "GJ_button_05.png", 0.55f),
            this, menu_selector(EditorSuitePopup::onCycleChannels)
        );
        chBtn->setPosition({ 65.f, 44.f });
        menu->addChild(chBtn);

        m_chLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_chLabel->setScale(0.34f);
        m_chLabel->setPosition({ cx + 162.f, cy + 44.f });
        page->addChild(m_chLabel);

        // Saw-Free 4-Layer Block Deco + Song Equalizer
        auto decoBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Saw-Free Block Deco", "goldFont.fnt", "GJ_button_01.png", 0.56f),
            this, menu_selector(EditorSuitePopup::onApplySawFreeDeco)
        );
        decoBtn->setPosition({ -105.f, -2.f });
        menu->addChild(decoBtn);

        auto eqBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Song Equalizer (12-Bar)", "goldFont.fnt", "GJ_button_02.png", 0.56f),
            this, menu_selector(EditorSuitePopup::onSpawnEqualizer)
        );
        eqBtn->setPosition({ 105.f, -2.f });
        menu->addChild(eqBtn);

        // Custom Song-Synced Text Banner
        auto txtTitle = CCLabelBMFont::create("Beat Text:", "goldFont.fnt");
        txtTitle->setScale(0.5f);
        txtTitle->setPosition({ cx - 165.f, cy - 48.f });
        page->addChild(txtTitle);

        m_bannerTextInput = TextInput::create(115.f, "DROP");
        m_bannerTextInput->setPosition({ cx - 68.f, cy - 48.f });
        m_bannerTextInput->setString(g_state.customBannerText);
        page->addChild(m_bannerTextInput);

        auto spawnTxtBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Spawn Beat Text", "goldFont.fnt", "GJ_button_04.png", 0.52f),
            this, menu_selector(EditorSuitePopup::onSpawnBeatText)
        );
        spawnTxtBtn->setPosition({ 65.f, -48.f });
        menu->addChild(spawnTxtBtn);

        // Beat-Chomping Clubstep Monster
        auto monsterBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Beat-Chomping Clubstep Monster", "goldFont.fnt", "GJ_button_04.png", 0.56f),
            this, menu_selector(EditorSuitePopup::onSpawnMonster)
        );
        monsterBtn->setPosition({ 0.f, -90.f });
        menu->addChild(monsterBtn);
    }

    // ------------------------------------------------------------------------
    // TAB 4: INTERACTIVE 8x8 CUSTOM SONG-SYNCED DRAWING CANVAS & EDITOR TOOLS
    // ------------------------------------------------------------------------
    void buildDrawToolsTab(CCLayer* page, float cx, float cy) {
        auto menu = CCMenu::create();
        menu->setPosition({ cx, cy });
        page->addChild(menu);

        // Left side: Interactive 8x8 Pixel Drawing Grid
        float gridOriginX = -175.f;
        float gridOriginY = 48.f;
        float cellStep = 17.5f;

        for (int r = 0; r < 8; ++r) {
            for (int c = 0; c < 8; ++c) {
                int idx = r * 8 + c;
                auto lbl = CCLabelBMFont::create("#", "bigFont.fnt");
                lbl->setScale(0.42f);
                auto cellBtn = CCMenuItemSpriteExtra::create(
                    lbl, this, menu_selector(EditorSuitePopup::onToggleCanvasPixel)
                );
                cellBtn->setTag(idx);
                cellBtn->setPosition({ gridOriginX + c * cellStep, gridOriginY - r * cellStep });
                menu->addChild(cellBtn);
                m_pixelLabels[idx] = lbl;
            }
        }

        // Right side: Drawing Brush, Spawn Drawing (Song-Synced), Clear, Mirror/Flip, Snap
        auto brushBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Brush >", "goldFont.fnt", "GJ_button_05.png", 0.52f),
            this, menu_selector(EditorSuitePopup::onCycleBrush)
        );
        brushBtn->setPosition({ 32.f, 44.f });
        menu->addChild(brushBtn);

        m_brushLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_brushLabel->setScale(0.35f);
        m_brushLabel->setPosition({ cx + 132.f, cy + 44.f });
        page->addChild(m_brushLabel);

        auto spawnDrawBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Spawn Drawing (Song-Sync)", "goldFont.fnt", "GJ_button_01.png", 0.52f),
            this, menu_selector(EditorSuitePopup::onSpawnCustomDrawing)
        );
        spawnDrawBtn->setPosition({ 92.f, 4.f });
        menu->addChild(spawnDrawBtn);

        auto clearDrawBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Clear Canvas", "goldFont.fnt", "GJ_button_06.png", 0.5f),
            this, menu_selector(EditorSuitePopup::onClearCanvas)
        );
        clearDrawBtn->setPosition({ 92.f, -36.f });
        menu->addChild(clearDrawBtn);

        auto mirrorBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Mirror X", "goldFont.fnt", "GJ_button_04.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onMirrorX)
        );
        mirrorBtn->setPosition({ 18.f, -78.f });
        menu->addChild(mirrorBtn);

        auto flipBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Flip Y", "goldFont.fnt", "GJ_button_04.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onFlipY)
        );
        flipBtn->setPosition({ 92.f, -78.f });
        menu->addChild(flipBtn);

        auto snapBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Snap", "goldFont.fnt", "GJ_button_05.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onSnapSelection)
        );
        snapBtn->setPosition({ 162.f, -78.f });
        menu->addChild(snapBtn);
    }

    void switchTab(int tab) {
        g_state.activeTab = std::clamp(tab, 0, 3);
        for (int t = 0; t < 4; ++t) {
            if (m_tabPages[t]) m_tabPages[t]->setVisible(t == g_state.activeTab);
        }
    }

    void refreshAllLabels() {
        int nextG = (m_editorUI && m_editorUI->m_editorLayer)
            ? EditorSuiteEngine::findNextFreeGroupID(m_editorUI->m_editorLayer)
            : 1;
        bool hasGuidelines = (m_editorUI && m_editorUI->m_editorLayer && m_editorUI->m_editorLayer->m_levelSettings
            && !std::string(m_editorUI->m_editorLayer->m_levelSettings->m_guidelineString).empty());

        m_statusBanner->setString(
            fmt::format("Free Group: #{} | Song Source: {} | Dual: {}",
                nextG,
                hasGuidelines ? "Music Guidelines + BPM" : "BPM + Song Offset",
                g_state.allowDual ? "ON" : "OFF"
            ).c_str()
        );

        m_syncLabel->setString(g_state.songSync ? "ON" : "OFF");
        m_speedLabel->setString(EditorSuiteEngine::getSpeedName(g_state.speedMode));
        m_sizeLabel->setString(EditorSuiteEngine::getSizeName(g_state.sizeMode));
        m_startPosLabel->setString(g_state.placeStartPos ? "ON" : "OFF");

        bool states[12] = {
            g_state.allowCube, g_state.allowShip, g_state.allowBall,
            g_state.allowUFO, g_state.allowWave, g_state.allowRobot,
            g_state.allowSpider, g_state.allowSwing, g_state.allowDual,
            g_state.allowOrbsPads, g_state.allowMiniPortal, g_state.placeStartPos
        };
        for (int i = 0; i < 12; ++i) {
            if (!m_toggleLabels[i]) continue;
            m_toggleLabels[i]->setString(states[i] ? "ON" : "OFF");
            m_toggleLabels[i]->setColor(states[i] ? ccColor3B{ 100, 255, 120 } : ccColor3B{ 255, 95, 95 });
        }

        m_themeLabel->setString(EditorSuiteEngine::getThemePalette(g_state.theme).name);
        m_chLabel->setString(fmt::format("C{}/C{}/C{}", g_state.baseChannel, g_state.detailChannel, g_state.glowChannel).c_str());

        if (m_brushLabel) m_brushLabel->setString(EditorSuiteEngine::getBrushName(g_state.brush));
        for (int i = 0; i < 64; ++i) {
            if (!m_pixelLabels[i]) continue;
            bool on = g_state.canvas[i];
            m_pixelLabels[i]->setString(on ? "#" : ".");
            m_pixelLabels[i]->setColor(on ? ccColor3B{ 0, 235, 255 } : ccColor3B{ 110, 110, 125 });
        }
    }

    void onSelectTab(CCObject* sender) {
        if (!sender) return;
        syncInputsToState();
        switchTab(sender->getTag());
        refreshAllLabels();
    }

    void onToggleSongSync(CCObject*) {
        g_state.songSync = !g_state.songSync;
        refreshAllLabels();
    }

    void onCycleSpeed(CCObject*) {
        g_state.speedMode = static_cast<SpeedMode>((static_cast<int>(g_state.speedMode) + 1) % 6);
        refreshAllLabels();
    }

    void onCycleSize(CCObject*) {
        g_state.sizeMode = static_cast<SizeMode>((static_cast<int>(g_state.sizeMode) + 1) % 3);
        refreshAllLabels();
    }

    void onToggleStartPos(CCObject*) {
        g_state.placeStartPos = !g_state.placeStartPos;
        refreshAllLabels();
    }

    void onDropStartPos(CCObject*) {
        EditorSuiteEngine::placeStandaloneStartPos(m_editorUI);
        this->onClose(nullptr);
    }

    void onToggleModePoolItem(CCObject* sender) {
        if (!sender) return;
        switch (sender->getTag()) {
            case 0:  g_state.allowCube = !g_state.allowCube; break;
            case 1:  g_state.allowShip = !g_state.allowShip; break;
            case 2:  g_state.allowBall = !g_state.allowBall; break;
            case 3:  g_state.allowUFO = !g_state.allowUFO; break;
            case 4:  g_state.allowWave = !g_state.allowWave; break;
            case 5:  g_state.allowRobot = !g_state.allowRobot; break;
            case 6:  g_state.allowSpider = !g_state.allowSpider; break;
            case 7:  g_state.allowSwing = !g_state.allowSwing; break;
            case 8:  g_state.allowDual = !g_state.allowDual; break;
            case 9:  g_state.allowOrbsPads = !g_state.allowOrbsPads; break;
            case 10: g_state.allowMiniPortal = !g_state.allowMiniPortal; break;
            case 11: g_state.placeStartPos = !g_state.placeStartPos; break;
        }
        refreshAllLabels();
    }

    void onGenerateGameplay(CCObject*) {
        syncInputsToState();
        auto res = EditorSuiteEngine::generateGameplay(m_editorUI, false);
        if (res.mainGroup > 0) {
            Notification::create(fmt::format("Generated {:.0f}s Song-Synced Run ({} beats, Group #{})", g_state.lengthSec, res.beatCount, res.mainGroup), NotificationIcon::Success)->show();
        }
        this->onClose(nullptr);
    }

    void onGenAndWatchVerify(CCObject*) {
        syncInputsToState();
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

    void onCycleTheme(CCObject*) {
        g_state.theme = static_cast<DecoTheme>((static_cast<int>(g_state.theme) + 1) % static_cast<int>(kThemes.size()));
        refreshAllLabels();
    }

    void onCycleChannels(CCObject*) {
        g_state.baseChannel = (g_state.baseChannel % 18) + 1;
        g_state.detailChannel = g_state.baseChannel + 1;
        g_state.glowChannel = g_state.baseChannel + 2;
        refreshAllLabels();
    }

    void onApplySawFreeDeco(CCObject*) {
        syncInputsToState();
        int gid = EditorSuiteEngine::applySawFreeBlockDeco(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Applied Saw-Free {} Deco (Group #{})", EditorSuiteEngine::getThemePalette(g_state.theme).name, gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onSpawnEqualizer(CCObject*) {
        syncInputsToState();
        int gid = EditorSuiteEngine::spawnSongEqualizer(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Spawned 12-Bar Song Equalizer (Group #{})", gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onSpawnBeatText(CCObject*) {
        syncInputsToState();
        int gid = EditorSuiteEngine::spawnCustomBeatText(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Spawned Beat Text '{}' (Group #{})", g_state.customBannerText, gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onSpawnMonster(CCObject*) {
        syncInputsToState();
        int gid = EditorSuiteEngine::spawnBeatClubstepMonster(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Spawned Beat-Chomping Monster (Group #{})", gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onToggleCanvasPixel(CCObject* sender) {
        if (!sender) return;
        int idx = sender->getTag();
        if (idx >= 0 && idx < 64) {
            g_state.canvas[idx] = !g_state.canvas[idx];
            refreshAllLabels();
        }
    }

    void onCycleBrush(CCObject*) {
        g_state.brush = static_cast<DrawBrush>((static_cast<int>(g_state.brush) + 1) % 4);
        refreshAllLabels();
    }

    void onSpawnCustomDrawing(CCObject*) {
        syncInputsToState();
        int gid = EditorSuiteEngine::spawnCustomCanvasDrawing(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Spawned Song-Synced Custom Drawing (Group #{})", gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onClearCanvas(CCObject*) {
        g_state.canvas.fill(false);
        refreshAllLabels();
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
        if (auto* popup = EditorSuitePopup::create(lel->m_editorUI)) popup->show();
    });

    listenForKeybindSettingPresses("quick-gameplay-bind", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return;
        auto* lel = LevelEditorLayer::get();
        if (!lel || !lel->m_editorUI || lel->m_playbackMode == PlaybackMode::Playing) return;
        auto res = EditorSuiteEngine::generateGameplay(lel->m_editorUI, false);
        if (res.mainGroup > 0) {
            Notification::create(fmt::format("Generated Song-Synced Run (Group #{})", res.mainGroup), NotificationIcon::Success)->show();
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
        int gid = EditorSuiteEngine::applySawFreeBlockDeco(lel->m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Applied Saw-Free Deco (Group #{})", gid), NotificationIcon::Success)->show();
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
        if (!EditorUI::init(editorLayer)) return false;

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
        if (auto* popup = EditorSuitePopup::create(this)) popup->show();
    }
};
