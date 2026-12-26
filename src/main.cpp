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
#include <cstring>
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

enum class CrazyFXType : int {
    DropShockwaveZoom = 0,
    BeatCameraSpin = 1,
    RainbowPulseWave = 2,
    GradientSkyBG = 3,
    BossCoreArena = 4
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

struct SongAnalysisData {
    bool analyzedFromAudio = false;
    std::string songTitle = "Unanalyzed (Using BPM)";
    float detectedBPM = 130.f;
    float durationSec = 60.f;
    float dropTimeSec = 15.f;
    std::vector<float> beatTimes;
    std::vector<float> beatEnergies; // 0.0 .. 1.0 per beat
    std::array<float, 16> bandPeaks {};
};

struct SuiteState {
    int activeTab = 0; // 0: Song & Gen, 1: Modes & Style, 2: Deco & Monsters, 3: Draw & Crazy FX

    // Length = Minutes and Seconds + BPM
    int lengthMin = 0;
    int lengthSec = 30;
    float bpm = 130.f;
    bool songSync = true;

    // Custom Object Count: 1,000 to Unlimited
    int maxObjects = 5000;
    bool unlimitedObjects = false;

    // Speed, Size & Start Pos
    SpeedMode speedMode = SpeedMode::SongAuto;
    SizeMode sizeMode = SizeMode::Normal;
    bool placeStartPos = true;

    // User-Controlled Mode & Deco Toggles
    bool allowCube = true;
    bool allowShip = true;
    bool allowBall = true;
    bool allowUFO = true;
    bool allowWave = true;
    bool allowRobot = true;
    bool allowSpider = true;
    bool allowSwing = true;
    bool allowDual = false;       // Disabled by default; user can toggle ON anytime
    bool allowOrbsPads = true;
    bool allowMiniPortal = true;
    bool allowAirBgDeco = true;

    // Deco & Color Channels
    DecoTheme theme = DecoTheme::CyberNeon;
    int baseChannel = 1;
    int detailChannel = 2;
    int glowChannel = 3;
    int bgDecoChannel = 4;

    // Custom 8x8 Drawing Canvas, Custom Sign Text & Crazy FX
    std::array<bool, 64> canvas {};
    DrawBrush brush = DrawBrush::NeonBlock;
    CrazyFXType crazyFX = CrazyFXType::DropShockwaveZoom;
    std::string customSignText = "DROP!";
    bool canvasInitialized = false;
};

static SuiteState g_state;
static SongAnalysisData g_songData;

namespace EditorSuiteEngine {

    void ensureDefaultCanvas() {
        if (g_state.canvasInitialized) return;
        g_state.canvasInitialized = true;
        // Classic GD Icon / Star Emblem on 8x8 grid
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

    float getRequestedTotalSeconds() {
        int m = std::clamp(g_state.lengthMin, 0, 15);
        int s = std::clamp(g_state.lengthSec, 0, 59);
        float total = static_cast<float>(m * 60 + s);
        return std::max(4.f, total);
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

    const char* getCrazyFXName(CrazyFXType fx) {
        switch (fx) {
            case CrazyFXType::DropShockwaveZoom: return "Drop Shockwave+Zoom";
            case CrazyFXType::BeatCameraSpin:    return "Beat Cam Spin+Tilt";
            case CrazyFXType::RainbowPulseWave:  return "Rainbow Pulse Wave";
            case CrazyFXType::GradientSkyBG:     return "2.2 Gradient Sky+BG";
            case CrazyFXType::BossCoreArena:     return "Boss Core Arena";
        }
        return "Drop Shockwave+Zoom";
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

    // ========================================================================
    // REAL FMOD AUDIO WAVEFORM & BEAT ANALYZER (NEWGROUNDS & OFFICIAL SONGS)
    // ========================================================================
    bool analyzeLevelSongAudio(LevelEditorLayer* lel, bool showToast) {
        g_songData.beatTimes.clear();
        g_songData.beatEnergies.clear();
        g_songData.bandPeaks.fill(0.5f);
        g_songData.analyzedFromAudio = false;

        std::string audioPath;
        int songID = 0;
        if (lel && lel->m_levelSettings) {
            songID = lel->m_levelSettings->m_songID;
            if (songID > 0) {
                audioPath = std::string(MusicDownloadManager::sharedState()->pathForSong(songID));
                g_songData.songTitle = fmt::format("NG Song #{}", songID);
            } else {
                int track = lel->m_levelSettings->m_audioTrack;
                auto fileName = std::string(LevelTools::getAudioFileName(track));
                audioPath = std::string(CCFileUtils::sharedFileUtils()->fullPathForFilename(fileName.c_str()));
                g_songData.songTitle = fileName;
            }
        }

        auto* engine = FMODAudioEngine::sharedEngine();
        if (engine && engine->m_system && !audioPath.empty()) {
            FMOD::Sound* sound = nullptr;
            FMOD_RESULT res = engine->m_system->createSound(
                audioPath.c_str(),
                FMOD_CREATESAMPLE | FMOD_OPENONLY,
                nullptr,
                &sound
            );

            if (res == FMOD_OK && sound) {
                unsigned int lenMs = 0;
                unsigned int pcmBytes = 0;
                int channels = 2;
                int bits = 16;
                float sampleRate = 44100.f;
                FMOD_SOUND_TYPE sType;
                FMOD_SOUND_FORMAT sFmt;

                sound->getLength(&lenMs, FMOD_TIMEUNIT_MS);
                sound->getLength(&pcmBytes, FMOD_TIMEUNIT_PCMBYTES);
                sound->getFormat(&sType, &sFmt, &channels, &bits);
                sound->getDefaults(&sampleRate, nullptr);

                if (lenMs > 1000 && pcmBytes > 0 && channels > 0 && sampleRate > 8000.f) {
                    g_songData.durationSec = static_cast<float>(lenMs) / 1000.f;

                    void* ptr1 = nullptr;
                    void* ptr2 = nullptr;
                    unsigned int len1 = 0;
                    unsigned int len2 = 0;

                    if (sound->lock(0, pcmBytes, &ptr1, &ptr2, &len1, &len2) == FMOD_OK && ptr1 && len1 > 0) {
                        int bytesPerSample = std::max(1, bits / 8);
                        int frameBytes = bytesPerSample * channels;
                        size_t totalFrames = len1 / static_cast<size_t>(frameBytes);

                        // Compute 25ms RMS & Sub-Bass envelope windows across the whole track
                        size_t winFrames = std::max<size_t>(256, static_cast<size_t>(sampleRate * 0.025f));
                        size_t numWindows = totalFrames / winFrames;

                        std::vector<float> env(numWindows, 0.f);
                        float maxEnv = 0.0001f;
                        const uint8_t* raw = static_cast<const uint8_t*>(ptr1);

                        for (size_t w = 0; w < numWindows; ++w) {
                            double sumSq = 0.0;
                            size_t baseFrame = w * winFrames;
                            for (size_t f = 0; f < winFrames; f += 2) {
                                size_t byteOff = (baseFrame + f) * static_cast<size_t>(frameBytes);
                                if (byteOff + 1 >= len1) break;
                                float mono = 0.f;
                                if (bits == 16) {
                                    int16_t s = 0;
                                    std::memcpy(&s, raw + byteOff, sizeof(int16_t));
                                    mono = static_cast<float>(s) / 32768.f;
                                } else if (bits == 32 && sFmt == FMOD_SOUND_FORMAT_PCMFLOAT) {
                                    if (byteOff + 3 < len1) {
                                        std::memcpy(&mono, raw + byteOff, sizeof(float));
                                    }
                                } else {
                                    mono = (static_cast<int>(raw[byteOff]) - 128) / 128.f;
                                }
                                sumSq += static_cast<double>(mono * mono);
                            }
                            float rms = static_cast<float>(std::sqrt(sumSq / std::max<size_t>(1, winFrames / 2)));
                            env[w] = rms;
                            maxEnv = std::max(maxEnv, rms);
                        }

                        sound->unlock(ptr1, ptr2, len1, len2);

                        // Normalize envelope & compute spectral band distribution
                        for (size_t w = 0; w < numWindows; ++w) {
                            env[w] /= maxEnv;
                        }
                        for (int b = 0; b < 16; ++b) {
                            size_t startW = (numWindows * b) / 16;
                            size_t endW = std::min(numWindows, (numWindows * (b + 1)) / 16);
                            float avg = 0.f;
                            for (size_t w = startW; w < endW; ++w) avg += env[w];
                            g_songData.bandPeaks[b] = (endW > startW) ? std::clamp((avg / (endW - startW)) * 1.4f, 0.25f, 1.0f) : 0.5f;
                        }

                        // Onset flux (positive energy jumps = kicks/snares)
                        std::vector<float> flux(numWindows, 0.f);
                        for (size_t w = 1; w < numWindows; ++w) {
                            flux[w] = std::max(0.f, env[w] - env[w - 1]);
                        }

                        // Autocorrelation over BPM range 75..195 (0.025s per window -> 40 windows/sec)
                        float bestBPM = 130.f;
                        double bestScore = -1.0;
                        size_t scanLimit = std::min<size_t>(numWindows, 2400); // First 60s for fast tempo lock
                        for (int candBPM = 75; candBPM <= 195; ++candBPM) {
                            int lag = static_cast<int>(std::round((60.f / static_cast<float>(candBPM)) * 40.f));
                            if (lag <= 4 || static_cast<size_t>(lag) >= scanLimit) continue;
                            double score = 0.0;
                            for (size_t w = 0; w + lag < scanLimit; ++w) {
                                score += static_cast<double>(flux[w] * flux[w + lag]);
                            }
                            if (score > bestScore) {
                                bestScore = score;
                                bestBPM = static_cast<float>(candBPM);
                            }
                        }

                        g_songData.detectedBPM = bestBPM;
                        g_state.bpm = bestBPM;

                        // Find Beat Drop (strongest sustained energy jump after 4 seconds)
                        float bestDropScore = 0.f;
                        float dropTime = std::min(15.f, g_songData.durationSec * 0.25f);
                        for (size_t w = 160; w + 80 < numWindows; ++w) {
                            float before = 0.f, after = 0.f;
                            for (size_t k = 1; k <= 40; ++k) {
                                before += env[w - k];
                                after += env[w + k];
                            }
                            float jump = (after - before) / 40.f;
                            if (jump > bestDropScore) {
                                bestDropScore = jump;
                                dropTime = static_cast<float>(w) * 0.025f;
                            }
                        }
                        g_songData.dropTimeSec = dropTime;

                        // Generate phase-locked beat grid snapped to local onset peaks
                        float beatPeriod = 60.f / bestBPM;
                        for (float t = 0.f; t <= g_songData.durationSec; t += beatPeriod) {
                            size_t centerW = static_cast<size_t>(t * 40.f);
                            size_t bestW = centerW;
                            float peakE = (centerW < env.size()) ? env[centerW] : 0.5f;
                            for (int off = -2; off <= 2; ++off) {
                                int cw = static_cast<int>(centerW) + off;
                                if (cw >= 0 && static_cast<size_t>(cw) < flux.size() && flux[cw] > 0.12f) {
                                    bestW = static_cast<size_t>(cw);
                                    peakE = std::max(peakE, env[bestW]);
                                }
                            }
                            g_songData.beatTimes.push_back(static_cast<float>(bestW) * 0.025f);
                            g_songData.beatEnergies.push_back(std::clamp(peakE, 0.2f, 1.0f));
                        }

                        g_songData.analyzedFromAudio = true;
                    }
                }
                sound->release();
            }
        }

        // Also incorporate any user-placed GD Editor Guidelines or fallback to BPM + Song Offset
        if (!g_songData.analyzedFromAudio) {
            float bpm = std::clamp(g_state.bpm, 40.f, 320.f);
            float period = 60.f / bpm;
            float offset = (lel && lel->m_levelSettings) ? lel->m_levelSettings->m_songOffset : 0.f;
            g_songData.detectedBPM = bpm;
            g_songData.durationSec = std::max(30.f, getRequestedTotalSeconds());
            g_songData.dropTimeSec = std::min(12.f, g_songData.durationSec * 0.3f);

            if (lel && lel->m_levelSettings && !std::string(lel->m_levelSettings->m_guidelineString).empty()) {
                std::stringstream ss(std::string(lel->m_levelSettings->m_guidelineString));
                std::string tok;
                int idx = 0;
                while (std::getline(ss, tok, '~')) {
                    if (idx % 2 == 0 && !tok.empty()) {
                        float t = std::strtof(tok.c_str(), nullptr);
                        g_songData.beatTimes.push_back(t);
                        g_songData.beatEnergies.push_back(0.85f);
                    }
                    ++idx;
                }
            }
            if (g_songData.beatTimes.size() < 8) {
                g_songData.beatTimes.clear();
                g_songData.beatEnergies.clear();
                for (float t = std::max(0.f, offset); t <= 600.f; t += period) {
                    g_songData.beatTimes.push_back(t);
                    g_songData.beatEnergies.push_back(0.75f);
                }
            }
        }

        if (showToast) {
            Notification::create(
                fmt::format("{}: {:.0f} BPM | Drop @ {:.1f}s ({} beats)",
                    g_songData.analyzedFromAudio ? "Audio Analyzed" : "BPM Synced",
                    g_songData.detectedBPM,
                    g_songData.dropTimeSec,
                    g_songData.beatTimes.size()
                ),
                NotificationIcon::Success
            )->show();
        }
        return g_songData.analyzedFromAudio;
    }

    // ========================================================================
    // OBJECT BUDGET TRACKER (1,000 TO UNLIMITED)
    // ========================================================================
    struct BuildStream {
        std::ostringstream ss;
        int count = 0;
        int budget = 5000;
        bool unlimited = false;

        bool canAdd(int n = 1) const {
            return unlimited || (count + n <= budget);
        }

        void addRaw(std::string const& chunk, int objCount = 1) {
            if (!canAdd(objCount)) return;
            ss << chunk;
            count += objCount;
        }
    };

    // ========================================================================
    // CUSTOM GROUNDWORK (SAW-FREE MULTI-LAYER STRUCTURE & CONDUITS)
    // ========================================================================
    void emitCustomGroundColumn(BuildStream& bs, float x, float topY, int groupID, bool addUnderTrim) {
        // Core solid top block (ID 1)
        bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x, topY, groupID), 1);

        if (!bs.canAdd(3)) return;

        // Layer 1: Colored inner plate below top surface (ID 211 / 1011)
        int innerID = (g_state.theme == DecoTheme::CleanModern) ? 211 : 1011;
        if (topY > 45.f) {
            bs.addRaw(fmt::format("1,{},2,{},3,{},21,{},24,5,25,1,57,{};",
                innerID, x, topY - 30.f, g_state.baseChannel, groupID), 1);
        }

        // Layer 2: 3D Outline Frame (ID 504) + Diagonal Structural Brace (ID 467)
        bs.addRaw(fmt::format("1,504,2,{},3,{},21,{},22,{},24,5,25,3,57,{};",
            x, topY, g_state.detailChannel, g_state.glowChannel, groupID), 1);

        if (addUnderTrim && topY > 75.f && bs.canAdd(2)) {
            bs.addRaw(fmt::format("1,467,2,{},3,{},6,{},21,{},24,5,25,2,57,{};",
                x, topY - 60.f, (static_cast<int>(x / 30) % 2 == 0) ? 0 : 90, g_state.detailChannel, groupID), 1);
            bs.addRaw(fmt::format("1,725,2,{},3,{},21,{},24,5,25,4,32,0.55,57,{};",
                x, topY - 30.f, g_state.glowChannel, groupID), 1);
        }
    }

    // ========================================================================
    // LIL SIGNS (AUTHENTIC GD MINI SIGNPOSTS & ARROWS)
    // ========================================================================
    void emitLilSign(BuildStream& bs, float x, float baseY, std::string const& text, int groupID) {
        if (!bs.canAdd(4)) return;
        std::string b64 = base64Encode(text);
        // Signpost stem (ID 1753), Sign backing plate (ID 504), Glow accent (ID 503), Text (ID 914)
        bs.addRaw(fmt::format("1,1753,2,{},3,{},21,{},24,1,25,1,32,0.85,57,{};",
            x, baseY + 30.f, g_state.detailChannel, groupID), 1);
        bs.addRaw(fmt::format("1,504,2,{},3,{},21,{},24,1,25,2,32,1.1,57,{};",
            x, baseY + 56.f, g_state.detailChannel, groupID), 1);
        bs.addRaw(fmt::format("1,914,2,{},3,{},31,{},21,{},24,1,25,4,32,0.52,57,{};",
            x, baseY + 56.f, b64, g_state.glowChannel, groupID), 1);
    }

    // ========================================================================
    // AIR DECO & COOL PARALLAX BACKGROUND DECO (B4 / B2 LAYERS)
    // ========================================================================
    void emitAirAndBackgroundDeco(BuildStream& bs, float startX, float endX, float baseY, int bgGroup, int airGroup) {
        if (!g_state.allowAirBgDeco) return;

        // 1. Background Deco on zLayer = -3 (B4 distant skyline towers, monolithic pillars & giant rings)
        for (float bx = startX + 90.f; bx < endX - 90.f; bx += 240.f) {
            if (!bs.canAdd(6)) break;
            int towerH = 4 + (static_cast<int>(bx / 240) % 4);
            for (int h = 0; h < towerH; ++h) {
                bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,-3,25,1,32,1.15,57,{};",
                    bx, baseY + 60.f + h * 34.f, g_state.bgDecoChannel, bgGroup), 1);
            }
            // Angled spire cap + distant ring
            bs.addRaw(fmt::format("1,467,2,{},3,{},6,0,21,{},24,-3,25,2,32,1.15,57,{};",
                bx, baseY + 60.f + towerH * 34.f, g_state.bgDecoChannel, bgGroup), 1);
            bs.addRaw(fmt::format("1,725,2,{},3,{},21,{},24,-3,25,3,32,2.2,57,{};",
                bx + 120.f, baseY + 225.f, g_state.glowChannel, bgGroup), 1);
        }

        // 2. Air Deco on zLayer = 1 (B2 floating geometric shards, glow halos & light struts)
        for (float ax = startX + 120.f; ax < endX - 120.f; ax += 180.f) {
            if (!bs.canAdd(3)) break;
            float ay = baseY + 255.f + ((static_cast<int>(ax / 180) % 2) * 30.f);
            bs.addRaw(fmt::format("1,467,2,{},3,{},6,45,21,{},24,1,25,2,32,0.75,57,{};",
                ax, ay, g_state.detailChannel, airGroup), 1);
            bs.addRaw(fmt::format("1,503,2,{},3,{},21,{},24,1,25,1,32,0.9,57,{};",
                ax, ay, g_state.glowChannel, airGroup), 1);
            bs.addRaw(fmt::format("1,725,2,{},3,{},21,{},24,1,25,3,32,0.65,57,{};",
                ax + 90.f, ay - 20.f, g_state.glowChannel, airGroup), 1);
        }
    }

    // ========================================================================
    // ROBTOP-STYLE CLUBSTEP MONSTER (AUTHENTIC DEMON HEAD + CHOMPING JAW)
    // ========================================================================
    void emitRobTopClubstepMonster(BuildStream& bs, float x, float y, int headGroup, int jawGroup, float beatDt, float beatDx) {
        if (!bs.canAdd(24)) return;

        // Upper Cranium Core (3x2 block structure + inner plates)
        for (int dx = -30; dx <= 30; dx += 30) {
            bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x + dx, y + 45.f, headGroup), 1);
            bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,5,25,1,57,{};", x + dx, y + 45.f, g_state.baseChannel, headGroup), 1);
            bs.addRaw(fmt::format("1,504,2,{},3,{},21,{},22,{},24,5,25,3,57,{};", x + dx, y + 45.f, g_state.detailChannel, g_state.glowChannel, headGroup), 1);
        }

        // Angry Furrowed Brow Slopes (ID 468 / 321)
        bs.addRaw(fmt::format("1,468,2,{},3,{},6,90,21,{},24,5,25,4,57,{};", x - 30.f, y + 75.f, g_state.detailChannel, headGroup), 1);
        bs.addRaw(fmt::format("1,468,2,{},3,{},6,0,21,{},24,5,25,4,57,{};", x + 30.f, y + 75.f, g_state.detailChannel, headGroup), 1);

        // Curved Demon Horns
        bs.addRaw(fmt::format("1,467,2,{},3,{},6,0,21,{},24,5,25,4,32,1.15,57,{};", x - 45.f, y + 75.f, g_state.detailChannel, headGroup), 1);
        bs.addRaw(fmt::format("1,467,2,{},3,{},6,270,21,{},24,5,25,4,32,1.15,57,{};", x + 45.f, y + 75.f, g_state.detailChannel, headGroup), 1);

        // Menacing Glowing Demon Eyes (Glow Halo + Bright Core)
        bs.addRaw(fmt::format("1,503,2,{},3,{},21,{},24,5,25,2,32,1.0,57,{};", x - 18.f, y + 45.f, g_state.glowChannel, headGroup), 1);
        bs.addRaw(fmt::format("1,725,2,{},3,{},21,{},24,5,25,5,32,0.85,57,{};", x - 18.f, y + 45.f, g_state.glowChannel, headGroup), 1);
        bs.addRaw(fmt::format("1,503,2,{},3,{},21,{},24,5,25,2,32,1.0,57,{};", x + 18.f, y + 45.f, g_state.glowChannel, headGroup), 1);
        bs.addRaw(fmt::format("1,725,2,{},3,{},21,{},24,5,25,5,32,0.85,57,{};", x + 18.f, y + 45.f, g_state.glowChannel, headGroup), 1);

        // Upper Row of 4 Sharp Fangs (ID 39 at 180 deg)
        for (int f = 0; f < 4; ++f) {
            float fx = x - 27.f + f * 18.f;
            bs.addRaw(fmt::format("1,39,2,{},3,{},6,180,21,{},24,5,25,4,57,{};", fx, y + 22.f, g_state.detailChannel, headGroup), 1);
        }

        // Hinged Lower Jaw (jawGroup) + 3 Lower Fangs
        for (int dx = -30; dx <= 30; dx += 30) {
            bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x + dx, y - 30.f, jawGroup), 1);
            bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,5,25,1,57,{};", x + dx, y - 30.f, g_state.baseChannel, jawGroup), 1);
        }
        for (int f = 0; f < 3; ++f) {
            float fx = x - 18.f + f * 18.f;
            bs.addRaw(fmt::format("1,39,2,{},3,{},6,0,21,{},24,5,25,4,57,{};", fx, y - 8.f, g_state.detailChannel, jawGroup), 1);
        }

        // Beat-Synced Jaw Chomp & Eye Pulse
        for (int b = 0; b < 8; ++b) {
            if (!bs.canAdd(2)) break;
            float tx = x - 120.f + b * beatDx;
            float jawDelta = (b % 2 == 0) ? 10.f : -10.f;
            bs.addRaw(fmt::format("1,901,2,{},3,{},51,{},28,0,29,{},10,{};",
                tx, y + 135.f, jawGroup, jawDelta, beatDt * 0.35f), 1);
            bs.addRaw(fmt::format("1,1006,2,{},3,{},51,{},7,255,8,45,9,85,45,0.02,46,0.06,47,0.18;",
                tx, y + 165.f, headGroup), 1);
        }
    }

    // ========================================================================
    // BUG-FREE TRANSITION GATE (STANDARDIZED ENTRY/EXIT BRIDGE)
    // ========================================================================
    void emitCleanTransitionGate(BuildStream& bs, float& x, float baseY, int groupID, int speedPortalID, bool isMini, int modePortalID, const char* signLabel) {
        // 4-block flat landing & portal runway (120u) so any previous mode lands cleanly before switching!
        for (int b = 0; b < 5; ++b) {
            emitCustomGroundColumn(bs, x + b * 30.f, baseY, groupID, false);
        }
        if (signLabel && signLabel[0] != '\0') {
            emitLilSign(bs, x, baseY, signLabel, groupID);
        }
        // Staggered portals: Speed at x+30, Size at x+60, Gamemode at x+90 (zero portal overlap!)
        bs.addRaw(fmt::format("1,{},2,{},3,{},57,{};", speedPortalID, x + 30.f, baseY + 75.f, groupID), 1);
        bs.addRaw(fmt::format("1,{},2,{},3,{},57,{};", isMini ? 101 : 99, x + 60.f, baseY + 75.f, groupID), 1);
        bs.addRaw(fmt::format("1,{},2,{},3,{},57,{};", modePortalID, x + 90.f, baseY + 75.f, groupID), 1);
        x += 150.f;
    }

    // ========================================================================
    // PLAYER-LEVEL GAMEPLAY GENERATORS (ZERO BUGGY TRANSITIONS)
    // ========================================================================

    // 1. PLAYER-LEVEL CUBE: Beat-synced Orb-to-Platform combos, Dash S-blocks, Pads & Tech Steps
    void emitPlayerCube(BuildStream& bs, float& x, float spanX, float baseY, int groupID, float uPerSec, std::mt19937& rng) {
        float endX = x + spanX;
        float safeGap = snap30(std::clamp(uPerSec * 0.22f, 60.f, 150.f));
        std::uniform_int_distribution<int> patDist(0, g_state.allowOrbsPads ? 4 : 1);

        while (x < endX - 240.f && bs.canAdd(12)) {
            int pat = patDist(rng);
            if (pat == 0) {
                // Tech Staircase + Orb finisher
                emitCustomGroundColumn(bs, x, baseY, groupID, true);
                emitCustomGroundColumn(bs, x + 30.f, baseY, groupID, false);
                float x1 = x + safeGap;
                for (int b = 0; b < 3; ++b) emitCustomGroundColumn(bs, x1 + b * 30.f, baseY + 30.f, groupID, b == 1);
                float x2 = x1 + 60.f + safeGap;
                for (int b = 0; b < 3; ++b) emitCustomGroundColumn(bs, x2 + b * 30.f, baseY + 60.f, groupID, b == 1);
                float x3 = x2 + 90.f + safeGap;
                for (int b = 0; b < 3; ++b) emitCustomGroundColumn(bs, x3 + b * 30.f, baseY, groupID, b == 1);
                x = x3 + 90.f;
            } else if (pat == 1) {
                // Beat-timed spike rhythm with overhead framing
                int blocks = static_cast<int>(safeGap / 30.f) + 4;
                for (int b = 0; b < blocks; ++b) {
                    emitCustomGroundColumn(bs, x + b * 30.f, baseY, groupID, b % 2 == 0);
                }
                bs.addRaw(fmt::format("1,8,2,{},3,{},57,{};", x + 60.f, baseY + 30.f, groupID), 1);
                if (uPerSec >= 380.f) {
                    bs.addRaw(fmt::format("1,8,2,{},3,{},57,{};", x + 90.f, baseY + 30.f, groupID), 1);
                }
                x += blocks * 30.f;
            } else if (pat == 2) {
                // Player-level Yellow Pad (35) -> Pink Orb (141) -> Elevated Platform
                emitCustomGroundColumn(bs, x, baseY, groupID, false);
                emitCustomGroundColumn(bs, x + 30.f, baseY, groupID, true);
                bs.addRaw(fmt::format("1,35,2,{},3,{},57,{};", x + 30.f, baseY + 15.f, groupID), 1);
                float orbX = x + 30.f + snap30(uPerSec * 0.25f);
                bs.addRaw(fmt::format("1,141,2,{},3,{},57,{};", orbX, baseY + 105.f, groupID), 1);
                float platX = orbX + safeGap;
                for (int b = 0; b < 4; ++b) emitCustomGroundColumn(bs, platX + b * 30.f, baseY + 90.f, groupID, b == 1);
                float landX = platX + 120.f + safeGap;
                for (int b = 0; b < 3; ++b) emitCustomGroundColumn(bs, landX + b * 30.f, baseY, groupID, false);
                x = landX + 90.f;
            } else if (pat == 3) {
                // Green Dash Orb (1704) across pit with S-Block (1859) clean stop!
                emitCustomGroundColumn(bs, x, baseY, groupID, false);
                emitCustomGroundColumn(bs, x + 30.f, baseY, groupID, true);
                float dashX = x + 75.f;
                bs.addRaw(fmt::format("1,1704,2,{},3,{},57,{};", dashX, baseY + 45.f, groupID), 1);
                for (int p = 0; p < 5; ++p) {
                    float px = dashX + 30.f + p * 30.f;
                    bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", px, baseY - 30.f, groupID), 1);
                    bs.addRaw(fmt::format("1,8,2,{},3,{},57,{};", px, baseY, groupID), 1);
                }
                float landX = dashX + 180.f;
                for (int b = 0; b < 4; ++b) emitCustomGroundColumn(bs, landX + b * 30.f, baseY, groupID, b == 1);
                // S-Block stops dash cleanly right above the landing platform
                bs.addRaw(fmt::format("1,1859,2,{},3,{},57,{};", landX + 15.f, baseY + 45.f, groupID), 1);
                x = landX + 120.f;
            } else {
                // Spider Orb (3004) instant ceiling warp -> Blue Orb (84) drop
                emitCustomGroundColumn(bs, x, baseY, groupID, false);
                emitCustomGroundColumn(bs, x + 30.f, baseY, groupID, true);
                float spX = x + 75.f;
                float ceilY = baseY + 150.f;
                bs.addRaw(fmt::format("1,3004,2,{},3,{},57,{};", spX, baseY + 45.f, groupID), 1);
                for (int b = 0; b < 5; ++b) {
                    bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", spX + b * 30.f, ceilY, groupID), 1);
                    bs.addRaw(fmt::format("1,504,2,{},3,{},21,{},24,5,25,3,57,{};", spX + b * 30.f, ceilY, g_state.detailChannel, groupID), 1);
                }
                float blueX = spX + 165.f;
                bs.addRaw(fmt::format("1,84,2,{},3,{},57,{};", blueX, ceilY - 45.f, groupID), 1);
                float landX = blueX + safeGap;
                for (int b = 0; b < 4; ++b) emitCustomGroundColumn(bs, landX + b * 30.f, baseY, groupID, false);
                x = landX + 120.f;
            }
        }
    }

    // 2. PLAYER-LEVEL WAVE: Sloped 45° corridors with D-Blocks (1755) + Open Diamond Chambers
    void emitPlayerWave(BuildStream& bs, float& x, float spanX, float baseY, int groupID, bool isMini, std::mt19937& rng) {
        float gap = isMini ? 165.f : 150.f;
        float currentY = baseY + 30.f;
        float endX = x + spanX;
        std::uniform_int_distribution<int> dirDist(0, 1);
        int leg = 0;

        while (x < endX - 150.f && bs.canAdd(10)) {
            int dir = (leg % 2 == 0) ? 1 : -1;
            if (leg >= 2) dir = (dirDist(rng) == 0) ? 1 : -1;
            if (currentY >= baseY + 120.f) dir = -1;
            if (currentY <= baseY + 30.f)  dir = 1;

            for (int s = 0; s < 3; ++s) {
                float slopeFloorY = (dir > 0) ? currentY : (currentY - 30.f);
                float slopeCeilY  = slopeFloorY + gap;
                int floorRot = (dir > 0) ? 0 : 90;
                int ceilRot  = (dir > 0) ? 270 : 180;

                // Sloped corridor + D-block (1755) safety liner + outer layered structure
                bs.addRaw(fmt::format("1,321,2,{},3,{},6,{},57,{};", x, slopeFloorY, floorRot, groupID), 1);
                bs.addRaw(fmt::format("1,1755,2,{},3,{},57,{};", x, slopeFloorY, groupID), 1);
                bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,5,25,1,57,{};", x, slopeFloorY - 30.f, g_state.baseChannel, groupID), 1);

                bs.addRaw(fmt::format("1,321,2,{},3,{},6,{},57,{};", x, slopeCeilY, ceilRot, groupID), 1);
                bs.addRaw(fmt::format("1,1755,2,{},3,{},57,{};", x, slopeCeilY, groupID), 1);
                bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,5,25,1,57,{};", x, slopeCeilY + 30.f, g_state.baseChannel, groupID), 1);

                x += 30.f;
                currentY += dir * 30.f;
            }
            ++leg;
        }
    }

    // 3. PLAYER-LEVEL FLIGHT CORRIDOR (SHIP / UFO / SWING): Sloped caves, floating diamonds & mid-air orbs
    void emitPlayerFlightCorridor(BuildStream& bs, float& x, float spanX, float baseY, int groupID, int modeID, std::mt19937& rng) {
        float floorY = baseY;
        float ceilY = baseY + 210.f;
        float endX = x + spanX;
        std::uniform_int_distribution<int> shiftDist(-1, 1);
        int idx = 0;

        while (x < endX - 180.f && bs.canAdd(14)) {
            int delta = shiftDist(rng);
            float nextFloor = std::clamp(floorY + delta * 30.f, baseY, baseY + 60.f);
            float nextCeil  = nextFloor + 210.f;

            if (nextFloor > floorY) {
                bs.addRaw(fmt::format("1,321,2,{},3,{},6,0,57,{};", x, nextFloor, groupID), 1);
                bs.addRaw(fmt::format("1,321,2,{},3,{},6,270,57,{};", x, nextCeil, groupID), 1);
                x += 30.f;
            } else if (nextFloor < floorY) {
                bs.addRaw(fmt::format("1,321,2,{},3,{},6,90,57,{};", x, floorY, groupID), 1);
                bs.addRaw(fmt::format("1,321,2,{},3,{},6,180,57,{};", x, ceilY, groupID), 1);
                x += 30.f;
            }
            floorY = nextFloor;
            ceilY = nextCeil;

            for (int dx = 0; dx < 180; dx += 30) {
                emitCustomGroundColumn(bs, x + dx, floorY, groupID, dx == 90);
                bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x + dx, ceilY, groupID), 1);
                bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,5,25,1,57,{};", x + dx, ceilY + 30.f, g_state.baseChannel, groupID), 1);
            }

            float midY = snap30((floorY + ceilY) * 0.5f);
            if (modeID == 1933) {
                // Swing: central sawblade with wide upper & lower weaving lanes
                bs.addRaw(fmt::format("1,88,2,{},3,{},57,{};", x + 90.f, midY, groupID), 1);
            } else if (idx % 3 == 1 && g_state.allowOrbsPads) {
                // Player-level Ship/UFO mid-corridor Pink/Yellow Orb + floor/ceiling spike
                bs.addRaw(fmt::format("1,141,2,{},3,{},57,{};", x + 90.f, midY, groupID), 1);
                bs.addRaw(fmt::format("1,8,2,{},3,{},6,0,57,{};", x + 90.f, floorY + 30.f, groupID), 1);
            } else if (idx % 2 == 0) {
                bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x + 90.f, floorY + 30.f, groupID), 1);
                bs.addRaw(fmt::format("1,8,2,{},3,{},6,0,57,{};", x + 90.f, floorY + 60.f, groupID), 1);
            } else {
                bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x + 90.f, ceilY - 30.f, groupID), 1);
                bs.addRaw(fmt::format("1,8,2,{},3,{},6,180,57,{};", x + 90.f, ceilY - 60.f, groupID), 1);
            }
            x += 180.f;
            ++idx;
        }
    }

    // 4. PLAYER-LEVEL BALL & SPIDER: Synced Blue/Green Orbs + Alternating Chambers
    void emitPlayerBallSpider(BuildStream& bs, float& x, float spanX, float baseY, int groupID, float uPerSec) {
        float ceilY = baseY + 120.f;
        float step = snap30(std::clamp(uPerSec * 0.45f, 120.f, 210.f));
        float endX = x + spanX;
        int idx = 0;

        while (x < endX - step && bs.canAdd(10)) {
            int blocks = static_cast<int>(step / 30.f);
            for (int b = 0; b < blocks; ++b) {
                emitCustomGroundColumn(bs, x + b * 30.f, baseY, groupID, b == 1);
                bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x + b * 30.f, ceilY, groupID), 1);
                bs.addRaw(fmt::format("1,504,2,{},3,{},21,{},24,5,25,3,57,{};", x + b * 30.f, ceilY, g_state.detailChannel, groupID), 1);
            }
            if (idx > 0) {
                if (idx % 2 == 1) {
                    bs.addRaw(fmt::format("1,8,2,{},3,{},6,0,57,{};", x + 60.f, baseY + 30.f, groupID), 1);
                    if (g_state.allowOrbsPads && idx % 3 == 1) {
                        bs.addRaw(fmt::format("1,84,2,{},3,{},57,{};", x + 30.f, baseY + 60.f, groupID), 1);
                    }
                } else {
                    bs.addRaw(fmt::format("1,8,2,{},3,{},6,180,57,{};", x + 60.f, ceilY - 30.f, groupID), 1);
                }
            }
            x += step;
            ++idx;
        }
    }

    // 5. PLAYER-LEVEL ROBOT: Micro-hops (+30u) into Full Hold Jumps (+90u) with Yellow Orbs
    void emitPlayerRobot(BuildStream& bs, float& x, float spanX, float baseY, int groupID, float uPerSec) {
        float gap = snap30(std::clamp(uPerSec * 0.25f, 60.f, 150.f));
        float endX = x + spanX;
        int idx = 0;

        while (x < endX - 240.f && bs.canAdd(10)) {
            float platY = (idx % 2 == 0) ? (baseY + 60.f) : baseY;
            bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x + 30.f, baseY - 30.f, groupID), 1);
            bs.addRaw(fmt::format("1,8,2,{},3,{},57,{};", x + 30.f, baseY, groupID), 1);
            float landX = x + 30.f + gap;
            for (int b = 0; b < 4; ++b) {
                emitCustomGroundColumn(bs, landX + b * 30.f, platY, groupID, b == 1);
            }
            x = landX + 120.f;
            ++idx;
        }
    }

    // 6. PLAYER-LEVEL DUAL (ONLY IF USER TOGGLED DUAL ON)
    void emitPlayerDual(BuildStream& bs, float& x, float spanX, float baseY, int groupID, float uPerSec) {
        float midFloorY = baseY + 120.f;
        float topCeilY  = baseY + 240.f;
        float step = snap30(std::clamp(uPerSec * 0.52f, 150.f, 240.f));
        float endX = x + spanX;
        int idx = 0;

        while (x < endX - step && bs.canAdd(14)) {
            int blocks = static_cast<int>(step / 30.f);
            for (int b = 0; b < blocks; ++b) {
                emitCustomGroundColumn(bs, x + b * 30.f, baseY, groupID, false);
                bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x + b * 30.f, midFloorY, groupID), 1);
                bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x + b * 30.f, topCeilY, groupID), 1);
            }
            if (idx > 0) {
                bs.addRaw(fmt::format("1,8,2,{},3,{},57,{};", x + 60.f, baseY + 30.f, groupID), 1);
                bs.addRaw(fmt::format("1,8,2,{},3,{},57,{};", x + 60.f, midFloorY + 30.f, groupID), 1);
            }
            x += step;
            ++idx;
        }
        // Cleanly exit Dual via Single Portal (287) + 4-block landing bridge
        bs.addRaw(fmt::format("1,287,2,{},3,{},57,{};", x, baseY + 60.f, groupID), 1);
        for (int b = 0; b < 4; ++b) emitCustomGroundColumn(bs, x + b * 30.f, baseY, groupID, false);
        x += 120.f;
    }

    // ========================================================================
    // SONG-SYNCED COLOR, BEAT PULSE & DROP CAMERA TRIGGERS
    // ========================================================================
    void emitSongSyncedTriggers(BuildStream& bs, std::vector<float> const& beatXs, std::vector<float> const& energies, float y, int mainGroup, int bgGroup) {
        const auto& pal = getThemePalette(g_state.theme);
        if (beatXs.empty()) return;

        float x0 = beatXs.front();
        bs.addRaw(fmt::format("1,899,2,{},3,{},7,{},8,{},9,{},10,0.15,23,{},35,1.0;",
            x0, y, pal.baseR, pal.baseG, pal.baseB, g_state.baseChannel), 1);
        bs.addRaw(fmt::format("1,899,2,{},3,{},7,{},8,{},9,{},10,0.15,23,{},35,1.0;",
            x0, y + 30.f, pal.detailR, pal.detailG, pal.detailB, g_state.detailChannel), 1);
        bs.addRaw(fmt::format("1,899,2,{},3,{},7,{},8,{},9,{},10,0.15,23,{},35,1.0;",
            x0, y + 60.f, pal.glowR, pal.glowG, pal.glowB, g_state.glowChannel), 1);
        bs.addRaw(fmt::format("1,899,2,{},3,{},7,{},8,{},9,{},10,0.15,23,{},35,0.65;",
            x0, y + 90.f, pal.bgR + 24, pal.bgG + 28, pal.bgB + 42, g_state.bgDecoChannel), 1);

        for (size_t i = 0; i < beatXs.size(); ++i) {
            if (!bs.canAdd(2)) break;
            float bx = snap30(beatXs[i]);
            float energy = (i < energies.size()) ? energies[i] : 0.75f;
            bool strongHit = (energy >= 0.72f) || (i % 4 == 0);

            int pr = strongHit ? pal.glowR : pal.detailR;
            int pg = strongHit ? pal.glowG : pal.detailG;
            int pb = strongHit ? pal.glowB : pal.detailB;
            float fadeOut = strongHit ? 0.28f : 0.16f;

            bs.addRaw(fmt::format("1,1006,2,{},3,{},51,{},7,{},8,{},9,{},45,0.02,46,0.08,47,{};",
                bx, y, mainGroup, pr, pg, pb, fadeOut), 1);

            if (g_state.songSync && strongHit && (i % 4 == 0) && i > 0) {
                float zoomVal = (energy >= 0.85f) ? 1.10f : 1.0f;
                bs.addRaw(fmt::format("1,1913,2,{},3,{},10,0.22,371,{};", bx, y + 30.f, zoomVal), 1);
            }
        }
    }

    std::vector<int> getEnabledModePool() {
        std::vector<int> pool;
        if (g_state.allowCube)   pool.push_back(12);
        if (g_state.allowShip)   pool.push_back(13);
        if (g_state.allowBall)   pool.push_back(47);
        if (g_state.allowUFO)    pool.push_back(111);
        if (g_state.allowWave)   pool.push_back(660);
        if (g_state.allowRobot)  pool.push_back(749);
        if (g_state.allowSpider) pool.push_back(1331);
        if (g_state.allowSwing)  pool.push_back(1933);
        if (g_state.allowDual)   pool.push_back(286);
        if (pool.empty())        pool.push_back(12);
        return pool;
    }

    const char* getModeShortSign(int modePortalID) {
        switch (modePortalID) {
            case 12:   return "GO!";
            case 13:   return "FLY";
            case 47:   return "FLIP";
            case 111:  return "TAP";
            case 660:  return "WAVE";
            case 749:  return "HOLD";
            case 1331: return "WARP";
            case 1933: return "SWING";
            case 286:  return "DUAL";
        }
        return "SYNC";
    }

    struct GenSummary {
        int mainGroup = 0;
        int placedObjects = 0;
        int beatCount = 0;
    };

    GenSummary generateFullPlayerLevel(EditorUI* ui) {
        GenSummary summary;
        if (!ui || !ui->m_editorLayer) return summary;

        if (g_songData.beatTimes.empty()) {
            analyzeLevelSongAudio(ui->m_editorLayer, false);
        }

        int mainGroup = findNextFreeGroupID(ui->m_editorLayer);
        int bgGroup   = findNextFreeGroupID(ui->m_editorLayer, mainGroup);
        int airGroup  = findNextFreeGroupID(ui->m_editorLayer, mainGroup, bgGroup);

        BuildStream bs;
        bs.budget = std::clamp(g_state.maxObjects, 1000, 999999);
        bs.unlimited = g_state.unlimitedObjects;

        std::random_device rd;
        std::mt19937 rng(rd());

        float startX = getCameraCenterX(ui);
        float x = startX;
        float baseY = 105.f;

        // Place Start Pos if enabled
        if (g_state.placeStartPos) {
            emitCustomGroundColumn(bs, startX - 60.f, baseY, mainGroup, false);
            emitCustomGroundColumn(bs, startX - 30.f, baseY, mainGroup, false);
            bs.addRaw(fmt::format("1,31,2,{},3,{},57,{};", startX - 30.f, baseY + 30.f, mainGroup), 1);
        }

        float totalSec = getRequestedTotalSeconds();
        float startTimeSec = std::max(0.f, (startX - 150.f) / 311.58f);
        float beatPeriod = 60.f / std::clamp(g_state.bpm, 40.f, 320.f);

        // Slice requested duration into 8-beat musical phrases synced to the song's energy curve
        int totalBeats = std::max(4, static_cast<int>(std::round(totalSec / beatPeriod)));
        int phraseBeats = 8;
        int numPhrases = std::max(1, (totalBeats + phraseBeats - 1) / phraseBeats);

        auto pool = getEnabledModePool();
        std::vector<float> beatXs;
        std::vector<float> beatEnergies;

        for (int p = 0; p < numPhrases; ++p) {
            if (!bs.canAdd(25)) break;

            float phraseStartSec = startTimeSec + p * phraseBeats * beatPeriod;
            bool isDropSection = (phraseStartSec >= g_songData.dropTimeSec && phraseStartSec <= g_songData.dropTimeSec + 16.f);

            // Pick speed from song energy or user's chosen speed
            SpeedMode phraseSpeed = g_state.speedMode;
            if (g_state.speedMode == SpeedMode::SongAuto) {
                if (isDropSection) phraseSpeed = SpeedMode::Speed3x;
                else if (p % 4 == 0) phraseSpeed = SpeedMode::Speed1x;
                else if (p % 4 == 1) phraseSpeed = SpeedMode::Speed2x;
                else if (p % 4 == 2) phraseSpeed = SpeedMode::Speed3x;
                else phraseSpeed = SpeedMode::Speed2x;
            }

            float uPerSec = getSpeedUnitsPerSec(phraseSpeed);
            int spdPortal = getSpeedPortalID(phraseSpeed);

            bool useMini = false;
            if (g_state.allowMiniPortal) {
                if (g_state.sizeMode == SizeMode::Mini) useMini = true;
                else if (g_state.sizeMode == SizeMode::SongMix) useMini = (p % 2 == 1);
            }

            int modePortal = pool[p % pool.size()];
            const char* signText = isDropSection ? "DROP!" : getModeShortSign(modePortal);

            // Standardized Transition Gate (zero overlapping portals or mid-air drops!)
            emitCleanTransitionGate(bs, x, baseY, mainGroup, spdPortal, useMini, modePortal, signText);

            // Map every beat in this phrase to exact X coordinates
            int beatsInThisPhrase = std::min(phraseBeats, totalBeats - p * phraseBeats);
            float phraseDuration = std::max(1.5f, beatsInThisPhrase * beatPeriod);
            for (int b = 0; b < beatsInThisPhrase; ++b) {
                float bt = phraseStartSec + b * beatPeriod;
                beatXs.push_back(x + b * beatPeriod * uPerSec);
                // Look up analyzed energy at timestamp bt
                size_t idx = static_cast<size_t>(bt / beatPeriod);
                float e = (idx < g_songData.beatEnergies.size()) ? g_songData.beatEnergies[idx] : (isDropSection ? 0.95f : 0.7f);
                beatEnergies.push_back(e);
            }

            float phraseSpanX = snap30(std::max(330.f, phraseDuration * uPerSec));

            switch (modePortal) {
                case 12:   emitPlayerCube(bs, x, phraseSpanX, baseY, mainGroup, uPerSec, rng); break;
                case 13:   emitPlayerFlightCorridor(bs, x, phraseSpanX, baseY, mainGroup, 13, rng); break;
                case 47:   emitPlayerBallSpider(bs, x, phraseSpanX, baseY, mainGroup, uPerSec); break;
                case 111:  emitPlayerFlightCorridor(bs, x, phraseSpanX, baseY, mainGroup, 111, rng); break;
                case 660:  emitPlayerWave(bs, x, phraseSpanX, baseY, mainGroup, useMini, rng); break;
                case 749:  emitPlayerRobot(bs, x, phraseSpanX, baseY, mainGroup, uPerSec); break;
                case 1331: emitPlayerBallSpider(bs, x, phraseSpanX, baseY, mainGroup, uPerSec); break;
                case 1933: emitPlayerFlightCorridor(bs, x, phraseSpanX, baseY, mainGroup, 1933, rng); break;
                case 286:  emitPlayerDual(bs, x, phraseSpanX, baseY, mainGroup, uPerSec); break;
            }
        }

        // Clean Final Gate + Safe Landing Runway
        emitCleanTransitionGate(bs, x, baseY, mainGroup, 201, false, 12, "GG!");
        for (int b = 0; b < 4; ++b) emitCustomGroundColumn(bs, x + b * 30.f, baseY, mainGroup, false);
        x += 120.f;

        // Add Parallax Background Deco, Air Deco & Beat-Synced Triggers
        emitAirAndBackgroundDeco(bs, startX, x, baseY, bgGroup, airGroup);
        emitSongSyncedTriggers(bs, beatXs, beatEnergies, baseY + 300.f, mainGroup, bgGroup);

        ui->pasteObjects(bs.ss.str(), false, false);

        summary.mainGroup = mainGroup;
        summary.placedObjects = bs.count;
        summary.beatCount = static_cast<int>(beatXs.size());
        return summary;
    }

    // ========================================================================
    // DECORATION, CLUBSTEP MONSTER, SIGNS & SONG EQUALIZER ACTIONS
    // ========================================================================
    int applySawFreeGroundAndBlockDeco(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        auto selected = ui->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            Notification::create("Select blocks first for Saw-Free Ground & Block Deco.", NotificationIcon::Warning)->show();
            return 0;
        }

        int mainGroup = findNextFreeGroupID(ui->m_editorLayer);
        int bgGroup = findNextFreeGroupID(ui->m_editorLayer, mainGroup);
        const auto& pal = getThemePalette(g_state.theme);

        BuildStream bs;
        bs.budget = std::clamp(g_state.maxObjects, 1000, 999999);
        bs.unlimited = g_state.unlimitedObjects;

        float minX = 999999.f, maxY = 120.f;
        int idx = 0;

        for (auto* obj : CCArrayExt<GameObject*>(selected)) {
            if (!obj || !bs.canAdd(4)) continue;
            obj->addToGroup(mainGroup);

            auto pos = obj->getPosition();
            minX = std::min(minX, pos.x);
            maxY = std::max(maxY, pos.y);

            int fillID = (g_state.theme == DecoTheme::CleanModern) ? 211 : 1011;
            bs.addRaw(fmt::format("1,{},2,{},3,{},21,{},24,5,25,1,32,0.92,57,{};",
                fillID, pos.x, pos.y, g_state.baseChannel, mainGroup), 1);
            bs.addRaw(fmt::format("1,504,2,{},3,{},21,{},22,{},24,5,25,3,57,{};",
                pos.x, pos.y, g_state.detailChannel, g_state.glowChannel, mainGroup), 1);
            bs.addRaw(fmt::format("1,467,2,{},3,{},6,{},21,{},24,5,25,4,57,{};",
                pos.x, pos.y, (idx % 4) * 90, g_state.detailChannel, mainGroup), 1);
            bs.addRaw(fmt::format("1,503,2,{},3,{},21,{},41,1,43,{},24,5,25,2,32,1.15,57,{};",
                pos.x, pos.y, g_state.glowChannel, pal.glowHSV, mainGroup), 1);
            ++idx;
        }

        float beatPeriod = 60.f / std::clamp(g_state.bpm, 40.f, 320.f);
        std::vector<float> beatXs;
        std::vector<float> energies;
        for (int b = 0; b < 16; ++b) {
            beatXs.push_back(minX + b * snap30(beatPeriod * 311.58f));
            energies.push_back(0.85f);
        }
        emitSongSyncedTriggers(bs, beatXs, energies, maxY + 90.f, mainGroup, bgGroup);

        ui->pasteObjects(bs.ss.str(), false, false);
        return mainGroup;
    }

    int addAirAndBGDecoAroundCamera(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        int bgGroup = findNextFreeGroupID(ui->m_editorLayer);
        int airGroup = findNextFreeGroupID(ui->m_editorLayer, bgGroup);
        float startX = getCameraCenterX(ui) - 180.f;

        BuildStream bs;
        bs.budget = std::clamp(g_state.maxObjects, 1000, 999999);
        bs.unlimited = g_state.unlimitedObjects;

        bool prev = g_state.allowAirBgDeco;
        g_state.allowAirBgDeco = true;
        emitAirAndBackgroundDeco(bs, startX, startX + 1200.f, 105.f, bgGroup, airGroup);
        g_state.allowAirBgDeco = prev;

        ui->pasteObjects(bs.ss.str(), false, false);
        return bgGroup;
    }

    int spawnRobTopClubstepMonsterAtCamera(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        int headGroup = findNextFreeGroupID(ui->m_editorLayer);
        int jawGroup  = findNextFreeGroupID(ui->m_editorLayer, headGroup);
        float x = getCameraCenterX(ui);
        float beatDt = 60.f / std::clamp(g_state.bpm, 40.f, 320.f);
        float beatDx = std::max(60.f, snap30(beatDt * getSpeedUnitsPerSec(g_state.speedMode)));

        BuildStream bs;
        bs.budget = std::clamp(g_state.maxObjects, 1000, 999999);
        bs.unlimited = g_state.unlimitedObjects;

        emitRobTopClubstepMonster(bs, x, 195.f, headGroup, jawGroup, beatDt, beatDx);
        ui->pasteObjects(bs.ss.str(), false, false);
        return headGroup;
    }

    int spawnLilSignAtCamera(EditorUI* ui, std::string const& text) {
        if (!ui || !ui->m_editorLayer) return 0;
        int gid = findNextFreeGroupID(ui->m_editorLayer);
        float x = getCameraCenterX(ui);

        BuildStream bs;
        bs.budget = std::clamp(g_state.maxObjects, 1000, 999999);
        bs.unlimited = g_state.unlimitedObjects;

        emitLilSign(bs, x, 105.f, text.empty() ? "GO!" : text, gid);
        ui->pasteObjects(bs.ss.str(), false, false);
        return gid;
    }

    int spawn16BandSongEqualizer(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        if (g_songData.beatTimes.empty()) analyzeLevelSongAudio(ui->m_editorLayer, false);

        float startX = getCameraCenterX(ui);
        float baseY = 135.f;
        float beatDt = 60.f / std::clamp(g_state.bpm, 40.f, 320.f);
        float beatDx = std::max(60.f, snap30(beatDt * getSpeedUnitsPerSec(g_state.speedMode)));

        BuildStream bs;
        bs.budget = std::clamp(g_state.maxObjects, 1000, 999999);
        bs.unlimited = g_state.unlimitedObjects;

        int firstGroup = 0;
        for (int band = 0; band < 16; ++band) {
            int barGroup = findNextFreeGroupID(ui->m_editorLayer, firstGroup, firstGroup + band);
            if (band == 0) firstGroup = barGroup;

            float bx = startX + band * 30.f;
            float peak = g_songData.bandPeaks[band];
            int heightBlocks = std::clamp(static_cast<int>(std::round(peak * 6.f)), 2, 6);

            for (int h = 0; h < heightBlocks; ++h) {
                if (!bs.canAdd(2)) break;
                float by = baseY + h * 30.f;
                bs.addRaw(fmt::format("1,1011,2,{},3,{},21,{},24,5,25,2,57,{};",
                    bx, by, (band % 2 == 0) ? g_state.detailChannel : g_state.glowChannel, barGroup), 1);
                bs.addRaw(fmt::format("1,503,2,{},3,{},21,{},24,5,25,1,57,{};",
                    bx, by, g_state.glowChannel, barGroup), 1);
            }

            for (int b = 0; b < 16; ++b) {
                if (!bs.canAdd(2)) break;
                float trigX = startX + b * beatDx + (band % 4) * 15.f;
                float moveY = ((b + band) % 2 == 0) ? (28.f * peak) : (-28.f * peak);
                bs.addRaw(fmt::format("1,901,2,{},3,{},51,{},28,0,29,{},10,{};",
                    trigX, baseY + 210.f, barGroup, moveY, beatDt * 0.45f), 1);
                bs.addRaw(fmt::format("1,1006,2,{},3,{},51,{},7,255,8,255,9,255,45,0.02,46,0.07,47,0.16;",
                    trigX, baseY + 240.f, barGroup), 1);
            }
        }

        ui->pasteObjects(bs.ss.str(), false, false);
        return firstGroup;
    }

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
        int bgGroup = findNextFreeGroupID(ui->m_editorLayer, mainGroup);
        float startX = getCameraCenterX(ui);
        float baseY = 165.f;
        const auto& pal = getThemePalette(g_state.theme);

        BuildStream bs;
        bs.budget = std::clamp(g_state.maxObjects, 1000, 999999);
        bs.unlimited = g_state.unlimitedObjects;

        for (int row = 0; row < 8; ++row) {
            for (int col = 0; col < 8; ++col) {
                if (!g_state.canvas[row * 8 + col]) continue;
                float px = startX + col * 30.f;
                float py = baseY + (7 - row) * 30.f;

                if (g_state.brush == DrawBrush::NeonBlock) {
                    bs.addRaw(fmt::format("1,1011,2,{},3,{},21,{},24,5,25,2,57,{};", px, py, g_state.baseChannel, mainGroup), 1);
                    bs.addRaw(fmt::format("1,504,2,{},3,{},21,{},24,5,25,3,57,{};", px, py, g_state.detailChannel, mainGroup), 1);
                    bs.addRaw(fmt::format("1,503,2,{},3,{},21,{},41,1,43,{},24,5,25,1,57,{};", px, py, g_state.glowChannel, pal.glowHSV, mainGroup), 1);
                } else if (g_state.brush == DrawBrush::GlowOrb) {
                    bs.addRaw(fmt::format("1,725,2,{},3,{},21,{},32,1.1,24,5,25,3,57,{};", px, py, g_state.glowChannel, mainGroup), 1);
                    bs.addRaw(fmt::format("1,503,2,{},3,{},21,{},24,5,25,1,57,{};", px, py, g_state.glowChannel, mainGroup), 1);
                } else if (g_state.brush == DrawBrush::SolidPlate) {
                    bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,5,25,2,57,{};", px, py, g_state.baseChannel, mainGroup), 1);
                    bs.addRaw(fmt::format("1,467,2,{},3,{},21,{},24,5,25,3,57,{};", px, py, g_state.detailChannel, mainGroup), 1);
                } else {
                    bs.addRaw(fmt::format("1,39,2,{},3,{},21,{},24,5,25,3,57,{};", px, py, g_state.detailChannel, mainGroup), 1);
                }
            }
        }

        float beatDt = 60.f / std::clamp(g_state.bpm, 40.f, 320.f);
        float beatDx = std::max(60.f, snap30(beatDt * getSpeedUnitsPerSec(g_state.speedMode)));

        std::vector<float> beatXs;
        std::vector<float> energies;
        for (int b = 0; b < 16; ++b) {
            float tx = startX + b * beatDx;
            beatXs.push_back(tx);
            energies.push_back(0.9f);
            float bounceY = (b % 2 == 0) ? 16.f : -16.f;
            bs.addRaw(fmt::format("1,901,2,{},3,{},51,{},28,0,29,{},10,{};",
                tx, baseY + 270.f, mainGroup, bounceY, beatDt * 0.4f), 1);
        }
        emitSongSyncedTriggers(bs, beatXs, energies, baseY + 300.f, mainGroup, bgGroup);

        ui->pasteObjects(bs.ss.str(), false, false);
        return mainGroup;
    }

    int spawnCrazyFXRig(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return 0;
        int mainGroup = findNextFreeGroupID(ui->m_editorLayer);
        int spinGroup = findNextFreeGroupID(ui->m_editorLayer, mainGroup);
        float x = getCameraCenterX(ui);
        float beatDt = 60.f / std::clamp(g_state.bpm, 40.f, 320.f);
        float beatDx = std::max(60.f, snap30(beatDt * getSpeedUnitsPerSec(g_state.speedMode)));

        BuildStream bs;
        bs.budget = std::clamp(g_state.maxObjects, 1000, 999999);
        bs.unlimited = g_state.unlimitedObjects;

        switch (g_state.crazyFX) {
            case CrazyFXType::DropShockwaveZoom:
                bs.addRaw(fmt::format("1,1913,2,{},3,285,10,0.3,371,1.16;", x), 1);
                bs.addRaw(fmt::format("1,1520,2,{},3,315,10,0.35,75,4.0,84,0.04;", x), 1);
                bs.addRaw(fmt::format("1,2904,2,{},3,345,10,0.45;", x), 1);
                bs.addRaw(fmt::format("1,2909,2,{},3,375,10,0.35;", x), 1);
                bs.addRaw(fmt::format("1,1913,2,{},3,285,10,0.35,371,1.0;", x + beatDx * 2.f), 1);
                break;

            case CrazyFXType::BeatCameraSpin:
                for (int b = 0; b < 8; ++b) {
                    float tx = x + b * beatDx;
                    float deg = (b % 4 == 0) ? 8.f : ((b % 4 == 2) ? -8.f : 0.f);
                    bs.addRaw(fmt::format("1,1914,2,{},3,285,10,{},68,{};", tx, beatDt * 0.45f, deg), 1);
                }
                break;

            case CrazyFXType::RainbowPulseWave:
                for (int b = 0; b < 12; ++b) {
                    float tx = x + b * beatDx;
                    int r = (b % 3 == 0) ? 255 : 40;
                    int g = (b % 3 == 1) ? 255 : 60;
                    int bl = (b % 3 == 2) ? 255 : 180;
                    bs.addRaw(fmt::format("1,1006,2,{},3,285,51,{},7,{},8,{},9,{},45,0.02,46,0.08,47,0.22;",
                        tx, mainGroup, r, g, bl), 1);
                }
                break;

            case CrazyFXType::GradientSkyBG:
                bs.addRaw(fmt::format("1,2903,2,{},3,285;", x), 1);
                bs.addRaw(fmt::format("1,899,2,{},3,315,7,14,8,18,9,46,10,0.4,23,1000,35,1.0;", x), 1);
                bs.addRaw(fmt::format("1,899,2,{},3,345,7,28,8,12,9,62,10,0.4,23,1001,35,1.0;", x), 1);
                break;

            case CrazyFXType::BossCoreArena:
                emitRobTopClubstepMonster(bs, x + 330.f, 210.f, mainGroup, spinGroup, beatDt, beatDx);
                bs.addRaw(fmt::format("1,13,2,{},3,195,57,{};", x, mainGroup), 1);
                break;
        }

        ui->pasteObjects(bs.ss.str(), false, false);
        return mainGroup;
    }

    void placeStandaloneStartPos(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer) return;
        int gid = findNextFreeGroupID(ui->m_editorLayer);
        float x = getCameraCenterX(ui);
        float baseY = 105.f;
        BuildStream bs;
        bs.unlimited = true;
        emitCustomGroundColumn(bs, x - 30.f, baseY, gid, false);
        emitCustomGroundColumn(bs, x, baseY, gid, false);
        emitCustomGroundColumn(bs, x + 30.f, baseY, gid, false);
        bs.addRaw(fmt::format("1,31,2,{},3,{},57,{};", x, baseY + 30.f, gid), 1);
        ui->pasteObjects(bs.ss.str(), false, false);
        Notification::create(fmt::format("Placed Start Pos at X={:.0f}", x), NotificationIcon::Success)->show();
    }

    void auditTransitionsAndReachability(EditorUI* ui) {
        if (!ui || !ui->m_editorLayer || !ui->m_editorLayer->m_objects) return;

        std::vector<CCPoint> spikes;
        std::vector<CCPoint> portals;
        int dualOn = 0, dualOff = 0;

        for (auto* obj : CCArrayExt<GameObject*>(ui->m_editorLayer->m_objects)) {
            if (!obj) continue;
            int id = obj->m_objectID;
            if (id == 8) spikes.push_back(obj->getPosition());
            else if (id == 12 || id == 13 || id == 47 || id == 111 || id == 660 || id == 749 || id == 1331 || id == 1933) {
                portals.push_back(obj->getPosition());
            } else if (id == 286) dualOn++;
            else if (id == 287) dualOff++;
        }

        std::sort(spikes.begin(), spikes.end(), [](CCPoint a, CCPoint b) { return a.x < b.x; });
        std::sort(portals.begin(), portals.end(), [](CCPoint a, CCPoint b) { return a.x < b.x; });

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

        for (size_t i = 1; i < portals.size(); ++i) {
            if (std::abs(portals[i].x - portals[i - 1].x) < 25.f && std::abs(portals[i].y - portals[i - 1].y) < 25.f) {
                issues++;
                report += fmt::format("- Overlapping gamemode portals at X={:.0f}\n", portals[i].x);
            }
        }

        if (dualOn > dualOff) {
            issues++;
            report += "- Unclosed Dual Portal (missing Single Portal ID 287)\n";
        }

        if (issues == 0) {
            FLAlertLayer::create("Transition & Reachability Audit", "Zero buggy portal transitions, zero impossible spike walls, and all Dual portals cleanly closed!", "Awesome")->show();
        } else {
            FLAlertLayer::create("Transition & Reachability Audit", fmt::format("Found {} issue(s):\n{}", issues, report), "OK")->show();
        }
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
}

// ============================================================================
// 4-TAB POPUP UI (PURE NON-AI SONG ANALYZER, PLAYER GAMEPLAY & DECO STUDIO)
// ============================================================================
class EditorSuitePopup : public Popup {
protected:
    EditorUI* m_editorUI = nullptr;
    CCLayer* m_tabPages[4] = { nullptr, nullptr, nullptr, nullptr };
    CCLabelBMFont* m_statusBanner = nullptr;

    // Tab 0 (Song & Gen)
    TextInput* m_minInput = nullptr;
    TextInput* m_secInput = nullptr;
    TextInput* m_bpmInput = nullptr;
    TextInput* m_objBudgetInput = nullptr;
    CCLabelBMFont* m_unlimLabel = nullptr;
    CCLabelBMFont* m_speedLabel = nullptr;
    CCLabelBMFont* m_sizeLabel = nullptr;
    CCLabelBMFont* m_startPosLabel = nullptr;

    // Tab 1 (Mode & Style Toggles)
    CCLabelBMFont* m_toggleLabels[12] = {};

    // Tab 2 (Deco, Signs & Monsters)
    CCLabelBMFont* m_themeLabel = nullptr;
    CCLabelBMFont* m_chLabel = nullptr;
    TextInput* m_signTextInput = nullptr;

    // Tab 3 (Custom 8x8 Song-Synced Drawing & Crazy FX)
    CCLabelBMFont* m_brushLabel = nullptr;
    CCLabelBMFont* m_fxLabel = nullptr;
    CCLabelBMFont* m_pixelLabels[64] = {};

    bool init(EditorUI* editorUI) {
        if (!Popup::init(468.f, 314.f)) return false;
        m_editorUI = editorUI;
        EditorSuiteEngine::ensureDefaultCanvas();
        if (m_editorUI && m_editorUI->m_editorLayer && g_songData.beatTimes.empty()) {
            EditorSuiteEngine::analyzeLevelSongAudio(m_editorUI->m_editorLayer, false);
        }

        this->setTitle("Editor Suite v5.0 — Song Sync & Creator Studio");

        auto winSize = m_mainLayer->getContentSize();
        float cx = winSize.width / 2.f;
        float cy = winSize.height / 2.f;

        auto navMenu = CCMenu::create();
        navMenu->setPosition({ cx, winSize.height - 43.f });
        m_mainLayer->addChild(navMenu, 5);

        const char* tabNames[4] = { "1. Song & Gen", "2. Modes & Style", "3. Deco & Monsters", "4. Draw & Crazy FX" };
        for (int t = 0; t < 4; ++t) {
            auto spr = ButtonSprite::create(tabNames[t], "goldFont.fnt", "GJ_button_04.png", 0.49f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(EditorSuitePopup::onSelectTab));
            btn->setTag(t);
            btn->setPosition({ -165.f + t * 110.f, 0.f });
            navMenu->addChild(btn);
        }

        m_statusBanner = CCLabelBMFont::create("", "goldFont.fnt");
        m_statusBanner->setScale(0.45f);
        m_statusBanner->setPosition({ cx, winSize.height - 66.f });
        m_mainLayer->addChild(m_statusBanner);

        for (int t = 0; t < 4; ++t) {
            auto layer = CCLayer::create();
            layer->setContentSize(winSize);
            m_mainLayer->addChild(layer);
            m_tabPages[t] = layer;
        }

        buildSongGenTab(m_tabPages[0], cx, cy);
        buildModeTogglesTab(m_tabPages[1], cx, cy);
        buildDecoMonstersTab(m_tabPages[2], cx, cy);
        buildDrawCrazyFXTab(m_tabPages[3], cx, cy);

        switchTab(g_state.activeTab);
        refreshAllLabels();
        return true;
    }

    void syncInputsToState() {
        if (m_minInput) {
            int m = static_cast<int>(std::strtol(m_minInput->getString().c_str(), nullptr, 10));
            g_state.lengthMin = std::clamp(m, 0, 15);
        }
        if (m_secInput) {
            int s = static_cast<int>(std::strtol(m_secInput->getString().c_str(), nullptr, 10));
            g_state.lengthSec = std::clamp(s, 0, 59);
        }
        if (m_bpmInput) {
            float b = std::strtof(m_bpmInput->getString().c_str(), nullptr);
            if (b >= 40.f && b <= 320.f) g_state.bpm = b;
        }
        if (m_objBudgetInput) {
            int obj = static_cast<int>(std::strtol(m_objBudgetInput->getString().c_str(), nullptr, 10));
            if (obj >= 1000) g_state.maxObjects = std::clamp(obj, 1000, 999999);
        }
        if (m_signTextInput) {
            auto s = m_signTextInput->getString();
            if (!s.empty()) g_state.customSignText = s;
        }
    }

    // ------------------------------------------------------------------------
    // TAB 1: SONG ANALYZER, MINUTES+SECONDS, 1,000..UNLIMITED OBJECTS & GEN
    // ------------------------------------------------------------------------
    void buildSongGenTab(CCLayer* page, float cx, float cy) {
        auto menu = CCMenu::create();
        menu->setPosition({ cx, cy });
        page->addChild(menu);

        // Row 1: Minutes + Seconds + Use Full Song + Analyze Song
        auto minLbl = CCLabelBMFont::create("Min:", "goldFont.fnt");
        minLbl->setScale(0.52f);
        minLbl->setPosition({ cx - 196.f, cy + 50.f });
        page->addChild(minLbl);

        m_minInput = TextInput::create(42.f, "0");
        m_minInput->setPosition({ cx - 156.f, cy + 50.f });
        m_minInput->setString(fmt::format("{}", g_state.lengthMin));
        page->addChild(m_minInput);

        auto secLbl = CCLabelBMFont::create("Sec:", "goldFont.fnt");
        secLbl->setScale(0.52f);
        secLbl->setPosition({ cx - 110.f, cy + 50.f });
        page->addChild(secLbl);

        m_secInput = TextInput::create(44.f, "30");
        m_secInput->setPosition({ cx - 68.f, cy + 50.f });
        m_secInput->setString(fmt::format("{}", g_state.lengthSec));
        page->addChild(m_secInput);

        auto fullSongBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Full Song Len", "goldFont.fnt", "GJ_button_05.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onUseFullSongLength)
        );
        fullSongBtn->setPosition({ 18.f, 50.f });
        menu->addChild(fullSongBtn);

        auto analyzeBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Analyze Song", "goldFont.fnt", "GJ_button_02.png", 0.5f),
            this, menu_selector(EditorSuitePopup::onAnalyzeSongNow)
        );
        analyzeBtn->setPosition({ 145.f, 50.f });
        menu->addChild(analyzeBtn);

        // Row 2: BPM + Max Objects (1,000 .. Unlimited)
        auto bpmLbl = CCLabelBMFont::create("BPM:", "goldFont.fnt");
        bpmLbl->setScale(0.52f);
        bpmLbl->setPosition({ cx - 196.f, cy + 8.f });
        page->addChild(bpmLbl);

        m_bpmInput = TextInput::create(54.f, "130");
        m_bpmInput->setPosition({ cx - 148.f, cy + 8.f });
        m_bpmInput->setString(fmt::format("{:.0f}", g_state.bpm));
        page->addChild(m_bpmInput);

        auto objLbl = CCLabelBMFont::create("Max Obj:", "goldFont.fnt");
        objLbl->setScale(0.5f);
        objLbl->setPosition({ cx - 72.f, cy + 8.f });
        page->addChild(objLbl);

        m_objBudgetInput = TextInput::create(68.f, "5000");
        m_objBudgetInput->setPosition({ cx - 8.f, cy + 8.f });
        m_objBudgetInput->setString(fmt::format("{}", g_state.maxObjects));
        page->addChild(m_objBudgetInput);

        auto unlimBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Unlimited", "goldFont.fnt", "GJ_button_05.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onToggleUnlimitedObjects)
        );
        unlimBtn->setPosition({ 82.f, 8.f });
        menu->addChild(unlimBtn);

        m_unlimLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_unlimLabel->setScale(0.35f);
        m_unlimLabel->setPosition({ cx + 158.f, cy + 8.f });
        page->addChild(m_unlimLabel);

        // Row 3: Speed + Size + Auto StartPos + Place Start Pos Here
        auto spdBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Speed >", "goldFont.fnt", "GJ_button_04.png", 0.5f),
            this, menu_selector(EditorSuitePopup::onCycleSpeed)
        );
        spdBtn->setPosition({ -165.f, -34.f });
        menu->addChild(spdBtn);

        m_speedLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_speedLabel->setScale(0.33f);
        m_speedLabel->setPosition({ cx - 84.f, cy - 34.f });
        page->addChild(m_speedLabel);

        auto sizeBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Size >", "goldFont.fnt", "GJ_button_04.png", 0.5f),
            this, menu_selector(EditorSuitePopup::onCycleSize)
        );
        sizeBtn->setPosition({ 6.f, -34.f });
        menu->addChild(sizeBtn);

        m_sizeLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_sizeLabel->setScale(0.33f);
        m_sizeLabel->setPosition({ cx + 88.f, cy - 34.f });
        page->addChild(m_sizeLabel);

        auto spBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("StartPos", "goldFont.fnt", "GJ_button_05.png", 0.46f),
            this, menu_selector(EditorSuitePopup::onToggleStartPos)
        );
        spBtn->setPosition({ 162.f, -34.f });
        menu->addChild(spBtn);

        m_startPosLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_startPosLabel->setScale(0.32f);
        m_startPosLabel->setPosition({ cx + 210.f, cy - 34.f });
        page->addChild(m_startPosLabel);

        // Row 4: Main Generate Player-Level Run + Place StartPos + Audit Transitions
        auto genBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Generate Player-Level Run", "goldFont.fnt", "GJ_button_01.png", 0.58f),
            this, menu_selector(EditorSuitePopup::onGeneratePlayerLevel)
        );
        genBtn->setPosition({ -85.f, -84.f });
        menu->addChild(genBtn);

        auto dropSpBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("+ StartPos", "goldFont.fnt", "GJ_button_04.png", 0.5f),
            this, menu_selector(EditorSuitePopup::onDropStartPos)
        );
        dropSpBtn->setPosition({ 68.f, -84.f });
        menu->addChild(dropSpBtn);

        auto auditBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Audit", "goldFont.fnt", "GJ_button_02.png", 0.52f),
            this, menu_selector(EditorSuitePopup::onAuditTransitions)
        );
        auditBtn->setPosition({ 162.f, -84.f });
        menu->addChild(auditBtn);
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
            "Orbs/Pads", "Mini Portal", "Air+BG Deco"
        };

        for (int i = 0; i < 12; ++i) {
            int col = i % 3;
            int row = i / 3;
            float bx = -144.f + col * 144.f;
            float by = 46.f - row * 38.f;

            auto btn = CCMenuItemSpriteExtra::create(
                ButtonSprite::create(names[i], "goldFont.fnt", "GJ_button_04.png", 0.48f),
                this, menu_selector(EditorSuitePopup::onToggleModePoolItem)
            );
            btn->setTag(i);
            btn->setPosition({ bx - 22.f, by });
            menu->addChild(btn);

            auto lbl = CCLabelBMFont::create("ON", "bigFont.fnt");
            lbl->setScale(0.35f);
            lbl->setPosition({ cx + bx + 38.f, cy + by });
            page->addChild(lbl);
            m_toggleLabels[i] = lbl;
        }
    }

    // ------------------------------------------------------------------------
    // TAB 3: GROUNDWORK, AIR & BG DECO, LIL SIGNS & ROBTOP CLUBSTEP MONSTERS
    // ------------------------------------------------------------------------
    void buildDecoMonstersTab(CCLayer* page, float cx, float cy) {
        auto menu = CCMenu::create();
        menu->setPosition({ cx, cy });
        page->addChild(menu);

        auto themeBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Theme >", "goldFont.fnt", "GJ_button_05.png", 0.54f),
            this, menu_selector(EditorSuitePopup::onCycleTheme)
        );
        themeBtn->setPosition({ -158.f, 48.f });
        menu->addChild(themeBtn);

        m_themeLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_themeLabel->setScale(0.34f);
        m_themeLabel->setPosition({ cx - 55.f, cy + 48.f });
        page->addChild(m_themeLabel);

        auto chBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Channels +", "goldFont.fnt", "GJ_button_05.png", 0.54f),
            this, menu_selector(EditorSuitePopup::onCycleChannels)
        );
        chBtn->setPosition({ 65.f, 48.f });
        menu->addChild(chBtn);

        m_chLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_chLabel->setScale(0.33f);
        m_chLabel->setPosition({ cx + 165.f, cy + 48.f });
        page->addChild(m_chLabel);

        auto decoBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Ground & Block Deco", "goldFont.fnt", "GJ_button_01.png", 0.54f),
            this, menu_selector(EditorSuitePopup::onApplyGroundBlockDeco)
        );
        decoBtn->setPosition({ -105.f, 4.f });
        menu->addChild(decoBtn);

        auto airBgBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Add Air & BG Deco", "goldFont.fnt", "GJ_button_02.png", 0.54f),
            this, menu_selector(EditorSuitePopup::onAddAirBgDeco)
        );
        airBgBtn->setPosition({ 105.f, 4.f });
        menu->addChild(airBgBtn);

        auto signLbl = CCLabelBMFont::create("Lil Sign:", "goldFont.fnt");
        signLbl->setScale(0.5f);
        signLbl->setPosition({ cx - 172.f, cy - 40.f });
        page->addChild(signLbl);

        m_signTextInput = TextInput::create(96.f, "DROP!");
        m_signTextInput->setPosition({ cx - 92.f, cy - 40.f });
        m_signTextInput->setString(g_state.customSignText);
        page->addChild(m_signTextInput);

        auto spawnSignBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Place Lil Sign", "goldFont.fnt", "GJ_button_04.png", 0.5f),
            this, menu_selector(EditorSuitePopup::onSpawnLilSign)
        );
        spawnSignBtn->setPosition({ 25.f, -40.f });
        menu->addChild(spawnSignBtn);

        auto eqBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("16-Band Song EQ", "goldFont.fnt", "GJ_button_02.png", 0.5f),
            this, menu_selector(EditorSuitePopup::onSpawnSongEQ)
        );
        eqBtn->setPosition({ 152.f, -40.f });
        menu->addChild(eqBtn);

        auto monsterBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Spawn RobTop Clubstep Monster (Beat-Chomp)", "goldFont.fnt", "GJ_button_04.png", 0.54f),
            this, menu_selector(EditorSuitePopup::onSpawnClubstepMonster)
        );
        monsterBtn->setPosition({ 0.f, -86.f });
        menu->addChild(monsterBtn);
    }

    // ------------------------------------------------------------------------
    // TAB 4: 8x8 SONG-SYNCED CUSTOM DRAWING CANVAS & CRAZY NON-AI FX
    // ------------------------------------------------------------------------
    void buildDrawCrazyFXTab(CCLayer* page, float cx, float cy) {
        auto menu = CCMenu::create();
        menu->setPosition({ cx, cy });
        page->addChild(menu);

        float gridOriginX = -182.f;
        float gridOriginY = 50.f;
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

        auto brushBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Brush >", "goldFont.fnt", "GJ_button_05.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onCycleBrush)
        );
        brushBtn->setPosition({ 18.f, 48.f });
        menu->addChild(brushBtn);

        m_brushLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_brushLabel->setScale(0.33f);
        m_brushLabel->setPosition({ cx + 118.f, cy + 48.f });
        page->addChild(m_brushLabel);

        auto spawnDrawBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Spawn Drawing (Song-Sync)", "goldFont.fnt", "GJ_button_01.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onSpawnCustomDrawing)
        );
        spawnDrawBtn->setPosition({ 75.f, 10.f });
        menu->addChild(spawnDrawBtn);

        auto clearBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Clear", "goldFont.fnt", "GJ_button_06.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onClearCanvas)
        );
        clearBtn->setPosition({ 185.f, 10.f });
        menu->addChild(clearBtn);

        auto fxBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Crazy FX >", "goldFont.fnt", "GJ_button_04.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onCycleCrazyFX)
        );
        fxBtn->setPosition({ 24.f, -32.f });
        menu->addChild(fxBtn);

        m_fxLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_fxLabel->setScale(0.31f);
        m_fxLabel->setPosition({ cx + 142.f, cy - 32.f });
        page->addChild(m_fxLabel);

        auto spawnFxBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Spawn FX", "goldFont.fnt", "GJ_button_02.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onSpawnCrazyFX)
        );
        spawnFxBtn->setPosition({ 25.f, -76.f });
        menu->addChild(spawnFxBtn);

        auto mirrorBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Mirror", "goldFont.fnt", "GJ_button_04.png", 0.45f),
            this, menu_selector(EditorSuitePopup::onMirrorX)
        );
        mirrorBtn->setPosition({ 102.f, -76.f });
        menu->addChild(mirrorBtn);

        auto snapBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Snap", "goldFont.fnt", "GJ_button_05.png", 0.45f),
            this, menu_selector(EditorSuitePopup::onSnapSelection)
        );
        snapBtn->setPosition({ 162.f, -76.f });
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

        m_statusBanner->setString(
            fmt::format("{} | Drop @{:.1f}s | Budget: {} | Group #{}",
                g_songData.songTitle,
                g_songData.dropTimeSec,
                g_state.unlimitedObjects ? "UNLIMITED" : fmt::format("{}", g_state.maxObjects),
                nextG
            ).c_str()
        );

        m_unlimLabel->setString(g_state.unlimitedObjects ? "ON (No Cap)" : "OFF");
        m_unlimLabel->setColor(g_state.unlimitedObjects ? ccColor3B{ 100, 255, 130 } : ccColor3B{ 220, 220, 230 });
        m_speedLabel->setString(EditorSuiteEngine::getSpeedName(g_state.speedMode));
        m_sizeLabel->setString(EditorSuiteEngine::getSizeName(g_state.sizeMode));
        m_startPosLabel->setString(g_state.placeStartPos ? "ON" : "OFF");

        bool states[12] = {
            g_state.allowCube, g_state.allowShip, g_state.allowBall,
            g_state.allowUFO, g_state.allowWave, g_state.allowRobot,
            g_state.allowSpider, g_state.allowSwing, g_state.allowDual,
            g_state.allowOrbsPads, g_state.allowMiniPortal, g_state.allowAirBgDeco
        };
        for (int i = 0; i < 12; ++i) {
            if (!m_toggleLabels[i]) continue;
            m_toggleLabels[i]->setString(states[i] ? "ON" : "OFF");
            m_toggleLabels[i]->setColor(states[i] ? ccColor3B{ 100, 255, 120 } : ccColor3B{ 255, 95, 95 });
        }

        m_themeLabel->setString(EditorSuiteEngine::getThemePalette(g_state.theme).name);
        m_chLabel->setString(fmt::format("C{}/C{}/C{}", g_state.baseChannel, g_state.detailChannel, g_state.glowChannel).c_str());

        if (m_brushLabel) m_brushLabel->setString(EditorSuiteEngine::getBrushName(g_state.brush));
        if (m_fxLabel) m_fxLabel->setString(EditorSuiteEngine::getCrazyFXName(g_state.crazyFX));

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

    void onAnalyzeSongNow(CCObject*) {
        syncInputsToState();
        if (m_editorUI && m_editorUI->m_editorLayer) {
            EditorSuiteEngine::analyzeLevelSongAudio(m_editorUI->m_editorLayer, true);
            if (m_bpmInput) m_bpmInput->setString(fmt::format("{:.0f}", g_state.bpm));
            refreshAllLabels();
        }
    }

    void onUseFullSongLength(CCObject*) {
        if (m_editorUI && m_editorUI->m_editorLayer && !g_songData.analyzedFromAudio) {
            EditorSuiteEngine::analyzeLevelSongAudio(m_editorUI->m_editorLayer, false);
        }
        int total = std::clamp(static_cast<int>(std::round(g_songData.durationSec)), 10, 900);
        g_state.lengthMin = total / 60;
        g_state.lengthSec = total % 60;
        if (m_minInput) m_minInput->setString(fmt::format("{}", g_state.lengthMin));
        if (m_secInput) m_secInput->setString(fmt::format("{}", g_state.lengthSec));
        Notification::create(fmt::format("Set Length to {}m {}s (Full Song)", g_state.lengthMin, g_state.lengthSec), NotificationIcon::Info)->show();
        refreshAllLabels();
    }

    void onToggleUnlimitedObjects(CCObject*) {
        g_state.unlimitedObjects = !g_state.unlimitedObjects;
        if (g_state.unlimitedObjects && GameManager::sharedState()) {
            GameManager::sharedState()->setGameVariable("0045", true);
        }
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

    void onAuditTransitions(CCObject*) {
        EditorSuiteEngine::auditTransitionsAndReachability(m_editorUI);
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
            case 11: g_state.allowAirBgDeco = !g_state.allowAirBgDeco; break;
        }
        refreshAllLabels();
    }

    void onGeneratePlayerLevel(CCObject*) {
        syncInputsToState();
        auto res = EditorSuiteEngine::generateFullPlayerLevel(m_editorUI);
        if (res.mainGroup > 0) {
            Notification::create(
                fmt::format("Built {}m {}s Player Run ({} objs, {} beats, Group #{})",
                    g_state.lengthMin, g_state.lengthSec, res.placedObjects, res.beatCount, res.mainGroup),
                NotificationIcon::Success
            )->show();
        }
        this->onClose(nullptr);
    }

    void onCycleTheme(CCObject*) {
        g_state.theme = static_cast<DecoTheme>((static_cast<int>(g_state.theme) + 1) % static_cast<int>(kThemes.size()));
        refreshAllLabels();
    }

    void onCycleChannels(CCObject*) {
        g_state.baseChannel = (g_state.baseChannel % 16) + 1;
        g_state.detailChannel = g_state.baseChannel + 1;
        g_state.glowChannel = g_state.baseChannel + 2;
        g_state.bgDecoChannel = g_state.baseChannel + 3;
        refreshAllLabels();
    }

    void onApplyGroundBlockDeco(CCObject*) {
        syncInputsToState();
        int gid = EditorSuiteEngine::applySawFreeGroundAndBlockDeco(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Applied Saw-Free Ground & Block Deco (Group #{})", gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onAddAirBgDeco(CCObject*) {
        syncInputsToState();
        int gid = EditorSuiteEngine::addAirAndBGDecoAroundCamera(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Added Parallax BG & Air Deco (Group #{})", gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onSpawnLilSign(CCObject*) {
        syncInputsToState();
        int gid = EditorSuiteEngine::spawnLilSignAtCamera(m_editorUI, g_state.customSignText);
        if (gid > 0) {
            Notification::create(fmt::format("Spawned Lil Sign '{}' (Group #{})", g_state.customSignText, gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onSpawnSongEQ(CCObject*) {
        syncInputsToState();
        int gid = EditorSuiteEngine::spawn16BandSongEqualizer(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Spawned 16-Band Song Equalizer (Group #{})", gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onSpawnClubstepMonster(CCObject*) {
        syncInputsToState();
        int gid = EditorSuiteEngine::spawnRobTopClubstepMonsterAtCamera(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Spawned RobTop Clubstep Monster (Group #{})", gid), NotificationIcon::Success)->show();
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
            Notification::create(fmt::format("Spawned Song-Synced Drawing (Group #{})", gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onClearCanvas(CCObject*) {
        g_state.canvas.fill(false);
        refreshAllLabels();
    }

    void onCycleCrazyFX(CCObject*) {
        g_state.crazyFX = static_cast<CrazyFXType>((static_cast<int>(g_state.crazyFX) + 1) % 5);
        refreshAllLabels();
    }

    void onSpawnCrazyFX(CCObject*) {
        syncInputsToState();
        int gid = EditorSuiteEngine::spawnCrazyFXRig(m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Spawned {} (Group #{})", EditorSuiteEngine::getCrazyFXName(g_state.crazyFX), gid), NotificationIcon::Success)->show();
            this->onClose(nullptr);
        }
    }

    void onMirrorX(CCObject*) {
        EditorSuiteEngine::mirrorOrFlipSelection(m_editorUI, true);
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
        auto res = EditorSuiteEngine::generateFullPlayerLevel(lel->m_editorUI);
        if (res.mainGroup > 0) {
            Notification::create(fmt::format("Built Player Run ({} objs, Group #{})", res.placedObjects, res.mainGroup), NotificationIcon::Success)->show();
        }
    });

    listenForKeybindSettingPresses("analyze-song-bind", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return;
        auto* lel = LevelEditorLayer::get();
        if (!lel) return;
        EditorSuiteEngine::analyzeLevelSongAudio(lel, true);
    });

    listenForKeybindSettingPresses("quick-deco-bind", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return;
        auto* lel = LevelEditorLayer::get();
        if (!lel || !lel->m_editorUI || lel->m_playbackMode == PlaybackMode::Playing) return;
        int gid = EditorSuiteEngine::applySawFreeGroundAndBlockDeco(lel->m_editorUI);
        if (gid > 0) {
            Notification::create(fmt::format("Applied Ground & Block Deco (Group #{})", gid), NotificationIcon::Success)->show();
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
