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
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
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
    double durationSec = 60.0;
    float dropTimeSec = 15.f;
    std::vector<float> beatTimes;
    std::vector<float> beatEnergies;
    std::array<float, 16> bandPeaks {};
};

struct SuiteState {
    int activeTab = 0;

    int lengthMin = 0;
    int lengthSec = 30;
    float bpm = 130.f;
    bool songSync = true;
    std::string customMp3Path = "";
    int scannedMp3Index = 0;

    int maxObjects = 25000;
    bool unlimitedObjects = false;

    SpeedMode speedMode = SpeedMode::SongAuto;
    SizeMode sizeMode = SizeMode::Normal;
    bool placeStartPos = true;

    bool allowCube = true;
    bool allowShip = true;
    bool allowBall = true;
    bool allowUFO = true;
    bool allowWave = true;
    bool allowRobot = true;
    bool allowSpider = true;
    bool allowSwing = true;
    bool allowDual = false;
    bool allowOrbsPads = true;
    bool allowMiniPortal = true;
    bool allowAirBgDeco = true;

    DecoTheme theme = DecoTheme::CyberNeon;
    int baseChannel = 1;
    int detailChannel = 2;
    int glowChannel = 3;
    int bgDecoChannel = 4;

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

    std::string trimString(std::string s) {
        while (!s.empty() && (s.front() == ' ' || s.front() == '"' || s.front() == '\'' || s.front() == '\t')) s.erase(s.begin());
        while (!s.empty() && (s.back() == ' ' || s.back() == '"' || s.back() == '\'' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.pop_back();
        return s;
    }

    std::string toLowerAscii(std::string s) {
        for (char& c : s) {
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        return s;
    }

    double getRequestedTotalSeconds() {
        int m = std::clamp(g_state.lengthMin, 0, 30);
        int s = std::clamp(g_state.lengthSec, 0, 59);
        double total = static_cast<double>(m * 60 + s);
        return std::max(1.0, total);
    }

    std::string formatMinutesSeconds(double totalSec) {
        int rounded = std::max(0, static_cast<int>(std::round(totalSec)));
        return fmt::format("{}:{:02d}", rounded / 60, rounded % 60);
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

    double getSpeedUnitsPerSec(SpeedMode sm) {
        switch (sm) {
            case SpeedMode::Speed05x: return 251.16;
            case SpeedMode::Speed1x:  return 311.58;
            case SpeedMode::Speed2x:  return 387.42;
            case SpeedMode::Speed3x:  return 468.00;
            case SpeedMode::Speed4x:  return 576.00;
            case SpeedMode::SongAuto: return 311.58;
        }
        return 311.58;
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
    // MP3 FILE DISCOVERY & MPEG FRAME + ID3V2 AUDIO ANALYZER
    // ========================================================================
    std::vector<std::filesystem::path> getCommonSearchDirs() {
        std::vector<std::filesystem::path> dirs;
        auto addUnique = [&](std::filesystem::path const& p) {
            if (p.empty()) return;
            std::error_code ec;
            if (std::filesystem::exists(p, ec) && std::filesystem::is_directory(p, ec)) {
                for (auto const& existing : dirs) {
                    if (existing == p) return;
                }
                dirs.push_back(p);
            }
        };

        if (auto* fu = CCFileUtils::sharedFileUtils()) {
            std::filesystem::path wDir(std::string(fu->getWritablePath()));
            addUnique(wDir);
            addUnique(wDir / "songs");
        }
        addUnique(geode::dirs::getSaveDir());
        addUnique(geode::dirs::getSaveDir() / "songs");
        addUnique(geode::dirs::getGameDir());
        addUnique(geode::dirs::getGameDir() / "Resources");
        addUnique(geode::dirs::getGameDir() / "songs");

#ifdef _WIN32
        if (const char* userProf = std::getenv("USERPROFILE")) {
            std::filesystem::path home(userProf);
            addUnique(home / "Downloads");
            addUnique(home / "Music");
            addUnique(home / "Desktop");
        }
#else
        addUnique("/sdcard/Download");
        addUnique("/sdcard/Downloads");
        addUnique("/sdcard/Music");
        addUnique("/storage/emulated/0/Download");
        addUnique("/storage/emulated/0/Music");
#endif
        return dirs;
    }

    std::vector<std::filesystem::path> findAvailableMp3Files() {
        std::vector<std::filesystem::path> found;
        std::error_code ec;
        for (auto const& dir : getCommonSearchDirs()) {
            for (auto const& entry : std::filesystem::directory_iterator(dir, ec)) {
                if (ec) break;
                if (!entry.is_regular_file(ec)) continue;
                std::string ext = toLowerAscii(entry.path().extension().string());
                if (ext == ".mp3" || ext == ".ogg") {
                    found.push_back(entry.path());
                    if (found.size() >= 64) return found;
                }
            }
        }
        return found;
    }

    bool resolveMp3InputPath(std::string const& rawInput, std::filesystem::path& outPath) {
        std::string cleaned = trimString(rawInput);
        if (cleaned.empty()) return false;

        std::error_code ec;
        std::filesystem::path direct(cleaned);
        if (std::filesystem::exists(direct, ec) && std::filesystem::is_regular_file(direct, ec)) {
            outPath = direct;
            return true;
        }

        std::vector<std::string> names = { cleaned };
        if (toLowerAscii(direct.extension().string()) != ".mp3") {
            names.push_back(cleaned + ".mp3");
        }

        for (auto const& dir : getCommonSearchDirs()) {
            for (auto const& nm : names) {
                std::filesystem::path cand = dir / nm;
                if (std::filesystem::exists(cand, ec) && std::filesystem::is_regular_file(cand, ec)) {
                    outPath = cand;
                    return true;
                }
            }
        }
        return false;
    }

    bool readFileBytes(std::filesystem::path const& path, std::vector<uint8_t>& outBytes) {
        std::ifstream ifs(path, std::ios::binary | std::ios::ate);
        if (!ifs.is_open()) return false;
        auto sz = ifs.tellg();
        if (sz <= 1024) return false;
        outBytes.resize(static_cast<size_t>(sz));
        ifs.seekg(0, std::ios::beg);
        ifs.read(reinterpret_cast<char*>(outBytes.data()), sz);
        return true;
    }

    // Parse MPEG Audio (MP3) frames to get exact duration (seconds) + frame-level energy envelope
    bool parseMp3FramesAndEnvelope(
        std::vector<uint8_t> const& data,
        double& outDurationSec,
        std::string& outEmbeddedTitle,
        std::vector<float>& outEnv40Hz
    ) {
        size_t pos = 0;
        size_t n = data.size();

        // Parse ID3v2 header & optional TIT2 title
        if (n >= 10 && data[0] == 'I' && data[1] == 'D' && data[2] == '3') {
            uint32_t tagSize =
                ((static_cast<uint32_t>(data[6] & 0x7F)) << 21) |
                ((static_cast<uint32_t>(data[7] & 0x7F)) << 14) |
                ((static_cast<uint32_t>(data[8] & 0x7F)) << 7) |
                (static_cast<uint32_t>(data[9] & 0x7F));
            size_t tagEnd = std::min<size_t>(n, 10 + static_cast<size_t>(tagSize));

            size_t fpos = 10;
            while (fpos + 10 < tagEnd) {
                if (data[fpos] == 0) break;
                std::string frameId(reinterpret_cast<const char*>(&data[fpos]), 4);
                uint32_t fsize =
                    (static_cast<uint32_t>(data[fpos + 4]) << 24) |
                    (static_cast<uint32_t>(data[fpos + 5]) << 16) |
                    (static_cast<uint32_t>(data[fpos + 6]) << 8) |
                    static_cast<uint32_t>(data[fpos + 7]);
                if (fsize == 0 || fpos + 10 + fsize > tagEnd) break;
                if (frameId == "TIT2" && fsize > 1) {
                    uint8_t enc = data[fpos + 10];
                    if (enc == 0 || enc == 3) {
                        std::string t(reinterpret_cast<const char*>(&data[fpos + 11]), fsize - 1);
                        t = trimString(t);
                        if (!t.empty()) outEmbeddedTitle = t;
                    }
                }
                fpos += 10 + static_cast<size_t>(fsize);
            }
            pos = tagEnd;
        }

        static constexpr int kBitratesV1L3[16] = {
            0, 32000, 40000, 48000, 56000, 64000, 80000, 96000,
            112000, 128000, 160000, 192000, 224000, 256000, 320000, 0
        };
        static constexpr int kBitratesV2L3[16] = {
            0, 8000, 16000, 24000, 32000, 40000, 48000, 56000,
            64000, 80000, 96000, 112000, 128000, 144000, 160000, 0
        };
        static constexpr int kSampleRates[4][4] = {
            { 11025, 12000, 8000,  0 }, // MPEG 2.5
            { 0,     0,     0,     0 }, // reserved
            { 22050, 24000, 16000, 0 }, // MPEG 2
            { 44100, 48000, 32000, 0 }  // MPEG 1
        };

        double totalSec = 0.0;
        int validFrames = 0;

        struct RawFrameSample {
            double timeSec;
            float energy;
        };
        std::vector<RawFrameSample> frameSamples;
        frameSamples.reserve(16000);

        while (pos + 4 <= n) {
            if (data[pos] != 0xFF || (data[pos + 1] & 0xE0) != 0xE0) {
                ++pos;
                continue;
            }

            int versionBits = (data[pos + 1] >> 3) & 0x03;
            int layerBits   = (data[pos + 1] >> 1) & 0x03;
            int bitrateIdx  = (data[pos + 2] >> 4) & 0x0F;
            int srIdx       = (data[pos + 2] >> 2) & 0x03;
            int padding     = (data[pos + 2] >> 1) & 0x01;
            int channelMode = (data[pos + 3] >> 6) & 0x03;

            if (versionBits == 1 || layerBits == 0 || bitrateIdx == 0 || bitrateIdx == 15 || srIdx == 3) {
                ++pos;
                continue;
            }

            int sampleRate = kSampleRates[versionBits][srIdx];
            int bitrate = (versionBits == 3) ? kBitratesV1L3[bitrateIdx] : kBitratesV2L3[bitrateIdx];
            if (sampleRate <= 0 || bitrate <= 0) {
                ++pos;
                continue;
            }

            int samplesPerFrame = (layerBits == 3) ? 384 : ((versionBits == 3) ? 1152 : 576);
            size_t frameLen = (layerBits == 3)
                ? static_cast<size_t>((12 * bitrate / sampleRate + padding) * 4)
                : static_cast<size_t>((samplesPerFrame / 8) * bitrate / sampleRate + padding);

            if (frameLen < 8 || pos + frameLen > n) {
                ++pos;
                continue;
            }

            // Skip Xing / Info VBR metadata header frame so it isn't counted as audio
            bool isVbrHeader = false;
            size_t sideInfoOffset = (versionBits == 3)
                ? ((channelMode == 3) ? 21 : 36)
                : ((channelMode == 3) ? 13 : 21);
            if (pos + sideInfoOffset + 4 <= pos + frameLen) {
                const uint8_t* tag = &data[pos + sideInfoOffset];
                if ((tag[0] == 'X' && tag[1] == 'i' && tag[2] == 'n' && tag[3] == 'g') ||
                    (tag[0] == 'I' && tag[1] == 'n' && tag[2] == 'f' && tag[3] == 'o')) {
                    isVbrHeader = true;
                }
            }

            if (!isVbrHeader) {
                double frameDur = static_cast<double>(samplesPerFrame) / static_cast<double>(sampleRate);

                // Extract perceptual energy from MP3 Layer III side-info global_gain + payload variance
                float gainEnergy = 0.5f;
                size_t hdrEnd = pos + 4 + ((data[pos + 1] & 0x01) == 0 ? 2 : 0);
                if (layerBits == 1 && hdrEnd + 6 < pos + frameLen) {
                    // Read global_gain bits from Layer III side info (logarithmic dB loudness)
                    uint32_t bits =
                        (static_cast<uint32_t>(data[hdrEnd + 2]) << 16) |
                        (static_cast<uint32_t>(data[hdrEnd + 3]) << 8) |
                        static_cast<uint32_t>(data[hdrEnd + 4]);
                    int globalGain = (versionBits == 3) ? ((bits >> 13) & 0xFF) : ((bits >> 15) & 0xFF);
                    gainEnergy = static_cast<float>(globalGain) / 255.f;
                }

                double diffAcc = 0.0;
                size_t count = 0;
                for (size_t b = hdrEnd + 1; b < pos + frameLen; b += 2) {
                    int d = std::abs(static_cast<int>(data[b]) - static_cast<int>(data[b - 1]));
                    float fn = static_cast<float>(d) / 255.f;
                    diffAcc += static_cast<double>(fn * fn);
                    ++count;
                }
                float rms = (count > 0) ? static_cast<float>(std::sqrt(diffAcc / count)) : 0.f;
                float combinedEnergy = gainEnergy * 0.65f + rms * 0.35f;

                frameSamples.push_back({ totalSec, combinedEnergy });
                totalSec += frameDur;
                ++validFrames;
            }

            pos += frameLen;
        }

        if (validFrames < 20 || totalSec < 2.0) return false;

        outDurationSec = totalSec;

        // Resample frame energies onto a uniform 40 Hz (25ms) timeline
        size_t numWin = std::clamp<size_t>(static_cast<size_t>(std::ceil(totalSec * 40.0)), 80, 48000);
        outEnv40Hz.assign(numWin, 0.f);
        std::vector<int> winCounts(numWin, 0);

        for (auto const& fs : frameSamples) {
            size_t w = std::min<size_t>(numWin - 1, static_cast<size_t>(fs.timeSec * 40.0));
            outEnv40Hz[w] += fs.energy;
            winCounts[w] += 1;
        }

        float minE = 999.f, maxE = 0.0001f;
        for (size_t w = 0; w < numWin; ++w) {
            if (winCounts[w] > 0) outEnv40Hz[w] /= static_cast<float>(winCounts[w]);
            else if (w > 0) outEnv40Hz[w] = outEnv40Hz[w - 1];
            minE = std::min(minE, outEnv40Hz[w]);
            maxE = std::max(maxE, outEnv40Hz[w]);
        }

        float spanE = std::max(0.01f, maxE - minE);
        for (size_t w = 0; w < numWin; ++w) {
            outEnv40Hz[w] = std::clamp((outEnv40Hz[w] - minE) / spanE, 0.f, 1.f);
        }
        return true;
    }

    bool analyzeLevelSongAudio(LevelEditorLayer* lel, bool showToast, bool forceCustomMp3 = false) {
        g_songData.beatTimes.clear();
        g_songData.beatEnergies.clear();
        g_songData.bandPeaks.fill(0.5f);
        g_songData.analyzedFromAudio = false;

        std::vector<uint8_t> audioBytes;
        std::string sourceLabel;
        int songID = 0;
        int audioTrack = 0;

        if (lel && lel->m_level) {
            songID = lel->m_level->m_songID;
            audioTrack = lel->m_level->m_audioTrack;
        }

        // 1. If user explicitly requested custom MP3, try that first
        std::filesystem::path resolvedCustom;
        if (forceCustomMp3 && resolveMp3InputPath(g_state.customMp3Path, resolvedCustom)) {
            if (readFileBytes(resolvedCustom, audioBytes)) {
                sourceLabel = resolvedCustom.filename().string();
            }
        }

        // 2. Otherwise try Newgrounds songID across all GD & Geode storage directories
        if (audioBytes.empty() && !forceCustomMp3 && songID > 0) {
            sourceLabel = fmt::format("NG Song #{}", songID);
            for (auto const& dir : getCommonSearchDirs()) {
                std::error_code ec;
                std::array<std::filesystem::path, 2> cands = {
                    dir / fmt::format("{}.mp3", songID),
                    dir / fmt::format("{}.ogg", songID)
                };
                for (auto const& c : cands) {
                    if (std::filesystem::exists(c, ec) && readFileBytes(c, audioBytes)) {
                        break;
                    }
                }
                if (!audioBytes.empty()) break;
            }
        }

        // 3. If NG song isn't downloaded / unavailable, fall back to custom MP3 file if set!
        if (audioBytes.empty() && resolveMp3InputPath(g_state.customMp3Path, resolvedCustom)) {
            if (readFileBytes(resolvedCustom, audioBytes)) {
                sourceLabel = resolvedCustom.filename().string();
            }
        }

        // 4. Otherwise try official level audio track from APK/Resources
        if (audioBytes.empty() && songID <= 0) {
            if (auto* fu = CCFileUtils::sharedFileUtils()) {
                std::string fileName = std::string(LevelTools::getAudioFileName(audioTrack));
                sourceLabel = fileName.empty() ? fmt::format("Track #{}", audioTrack) : fileName;
                if (!fileName.empty()) {
                    unsigned long fileSize = 0;
                    unsigned char* rawPtr = fu->getFileData(fileName.c_str(), "rb", &fileSize);
                    if (rawPtr && fileSize > 4096) {
                        audioBytes.assign(rawPtr, rawPtr + fileSize);
                    }
                    if (rawPtr) delete[] rawPtr;
                }
            }
        }

        if (!sourceLabel.empty()) {
            g_songData.songTitle = sourceLabel;
        }

        if (audioBytes.size() > 4096) {
            double exactDurSec = 0.0;
            std::string embeddedTitle;
            std::vector<float> env;

            bool parsedMp3 = parseMp3FramesAndEnvelope(audioBytes, exactDurSec, embeddedTitle, env);
            if (parsedMp3) {
                g_songData.durationSec = exactDurSec;
                if (!embeddedTitle.empty()) {
                    g_songData.songTitle = embeddedTitle;
                }
            } else {
                // Fallback for OGG / non-MP3 streams
                g_songData.durationSec = std::clamp(static_cast<double>(audioBytes.size()) / 20000.0, 15.0, 600.0);
                size_t numWindows = std::clamp<size_t>(static_cast<size_t>(g_songData.durationSec * 40.0), 160, 24000);
                size_t bytesPerWin = std::max<size_t>(16, audioBytes.size() / numWindows);
                env.assign(numWindows, 0.f);
                float maxEnv = 0.0001f;
                for (size_t w = 0; w < numWindows; ++w) {
                    size_t startB = w * bytesPerWin;
                    size_t endB = std::min<size_t>(audioBytes.size(), startB + bytesPerWin);
                    double acc = 0.0;
                    size_t count = 0;
                    for (size_t b = startB + 1; b < endB; b += 2) {
                        int diff = std::abs(static_cast<int>(audioBytes[b]) - static_cast<int>(audioBytes[b - 1]));
                        float norm = static_cast<float>(diff) / 255.f;
                        acc += static_cast<double>(norm * norm);
                        ++count;
                    }
                    env[w] = (count > 0) ? static_cast<float>(std::sqrt(acc / count)) : 0.f;
                    maxEnv = std::max(maxEnv, env[w]);
                }
                for (size_t w = 0; w < numWindows; ++w) env[w] /= maxEnv;
            }

            size_t numWindows = env.size();

            // 16-Band Equalizer peaks
            for (int b = 0; b < 16; ++b) {
                size_t startW = (numWindows * b) / 16;
                size_t endW = std::min(numWindows, (numWindows * (b + 1)) / 16);
                float avg = 0.f;
                for (size_t w = startW; w < endW; ++w) avg += env[w];
                g_songData.bandPeaks[b] = (endW > startW)
                    ? std::clamp((avg / (endW - startW)) * 1.45f, 0.25f, 1.0f)
                    : 0.5f;
            }

            // Positive onset flux
            std::vector<float> flux(numWindows, 0.f);
            for (size_t w = 1; w < numWindows; ++w) {
                flux[w] = std::max(0.f, env[w] - env[w - 1]);
            }

            // Autocorrelation BPM detector (75..195 BPM)
            float bestBPM = 130.f;
            double bestScore = -1.0;
            size_t scanLimit = std::min<size_t>(numWindows, 3200);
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

            // Beat Drop detector
            float bestDropScore = 0.f;
            float dropTime = std::min(15.f, static_cast<float>(g_songData.durationSec) * 0.25f);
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

            float beatPeriod = 60.f / bestBPM;
            for (double t = 0.0; t <= g_songData.durationSec; t += beatPeriod) {
                size_t centerW = static_cast<size_t>(t * 40.0);
                size_t bestW = std::min(numWindows - 1, centerW);
                float peakE = env[bestW];
                for (int off = -2; off <= 2; ++off) {
                    int cw = static_cast<int>(centerW) + off;
                    if (cw >= 0 && static_cast<size_t>(cw) < flux.size() && flux[cw] > 0.08f) {
                        bestW = static_cast<size_t>(cw);
                        peakE = std::max(peakE, env[bestW]);
                    }
                }
                g_songData.beatTimes.push_back(static_cast<float>(bestW) * 0.025f);
                g_songData.beatEnergies.push_back(std::clamp(peakE, 0.25f, 1.0f));
            }

            g_songData.analyzedFromAudio = true;
        }

        if (!g_songData.analyzedFromAudio) {
            float bpm = std::clamp(g_state.bpm, 40.f, 320.f);
            float period = 60.f / bpm;
            float offset = (lel && lel->m_levelSettings) ? lel->m_levelSettings->m_songOffset : 0.f;
            g_songData.detectedBPM = bpm;
            g_songData.durationSec = getRequestedTotalSeconds();
            g_songData.dropTimeSec = std::min(12.f, static_cast<float>(g_songData.durationSec) * 0.3f);

            if (lel && lel->m_levelSettings && !std::string(lel->m_levelSettings->m_guidelineString).empty()) {
                std::stringstream ss(std::string(lel->m_levelSettings->m_guidelineString));
                std::string tok;
                int idx = 0;
                while (std::getline(ss, tok, '~')) {
                    if (idx % 2 == 0 && !tok.empty()) {
                        float t = geode::utils::numFromString<float>(tok).unwrapOr(0.f);
                        g_songData.beatTimes.push_back(t);
                        g_songData.beatEnergies.push_back(0.85f);
                    }
                    ++idx;
                }
            }
            if (g_songData.beatTimes.size() < 8) {
                g_songData.beatTimes.clear();
                g_songData.beatEnergies.clear();
                for (float t = std::max(0.f, offset); t <= 900.f; t += period) {
                    g_songData.beatTimes.push_back(t);
                    g_songData.beatEnergies.push_back(0.75f);
                }
            }
        }

        if (showToast) {
            Notification::create(
                fmt::format("{} ({}): {:.0f} BPM | Drop @ {:.1f}s",
                    g_songData.analyzedFromAudio ? "Analyzed" : "BPM Sync",
                    formatMinutesSeconds(g_songData.durationSec),
                    g_songData.detectedBPM,
                    g_songData.dropTimeSec
                ),
                NotificationIcon::Success
            )->show();
        }
        return g_songData.analyzedFromAudio;
    }

    struct BuildStream {
        std::ostringstream ss;
        int count = 0;
        int budget = 25000;
        bool unlimited = false;
        bool compactMode = false;

        bool canAdd(int n = 1) const {
            return unlimited || (count + n <= budget);
        }

        void addRaw(std::string const& chunk, int objCount = 1) {
            if (!canAdd(objCount)) return;
            ss << chunk;
            count += objCount;
        }
    };

    void emitCustomGroundColumn(BuildStream& bs, float x, float topY, int groupID, bool addUnderTrim) {
        bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x, topY, groupID), 1);

        if (bs.compactMode || !bs.canAdd(3)) return;

        int innerID = (g_state.theme == DecoTheme::CleanModern) ? 211 : 1011;
        if (topY > 45.f) {
            bs.addRaw(fmt::format("1,{},2,{},3,{},21,{},24,5,25,1,57,{};",
                innerID, x, topY - 30.f, g_state.baseChannel, groupID), 1);
        }

        bs.addRaw(fmt::format("1,504,2,{},3,{},21,{},22,{},24,5,25,3,57,{};",
            x, topY, g_state.detailChannel, g_state.glowChannel, groupID), 1);

        if (addUnderTrim && topY > 75.f && bs.canAdd(2)) {
            bs.addRaw(fmt::format("1,467,2,{},3,{},6,{},21,{},24,5,25,2,57,{};",
                x, topY - 60.f, (static_cast<int>(x / 30) % 2 == 0) ? 0 : 90, g_state.detailChannel, groupID), 1);
            bs.addRaw(fmt::format("1,725,2,{},3,{},21,{},24,5,25,4,32,0.55,57,{};",
                x, topY - 30.f, g_state.glowChannel, groupID), 1);
        }
    }

    void emitLilSign(BuildStream& bs, float x, float baseY, std::string const& text, int groupID) {
        if (!bs.canAdd(4)) return;
        std::string b64 = base64Encode(text);
        bs.addRaw(fmt::format("1,1753,2,{},3,{},21,{},24,1,25,1,32,0.85,57,{};",
            x, baseY + 30.f, g_state.detailChannel, groupID), 1);
        bs.addRaw(fmt::format("1,504,2,{},3,{},21,{},24,1,25,2,32,1.1,57,{};",
            x, baseY + 56.f, g_state.detailChannel, groupID), 1);
        bs.addRaw(fmt::format("1,914,2,{},3,{},31,{},21,{},24,1,25,4,32,0.52,57,{};",
            x, baseY + 56.f, b64, g_state.glowChannel, groupID), 1);
    }

    void emitAirAndBackgroundDeco(BuildStream& bs, float startX, float endX, float baseY, int bgGroup, int airGroup) {
        if (!g_state.allowAirBgDeco || bs.compactMode) return;

        for (float bx = startX + 90.f; bx < endX - 90.f; bx += 240.f) {
            if (!bs.canAdd(6)) break;
            int towerH = 4 + (static_cast<int>(bx / 240) % 4);
            for (int h = 0; h < towerH; ++h) {
                bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,-3,25,1,32,1.15,57,{};",
                    bx, baseY + 60.f + h * 34.f, g_state.bgDecoChannel, bgGroup), 1);
            }
            bs.addRaw(fmt::format("1,467,2,{},3,{},6,0,21,{},24,-3,25,2,32,1.15,57,{};",
                bx, baseY + 60.f + towerH * 34.f, g_state.bgDecoChannel, bgGroup), 1);
            bs.addRaw(fmt::format("1,725,2,{},3,{},21,{},24,-3,25,3,32,2.2,57,{};",
                bx + 120.f, baseY + 225.f, g_state.glowChannel, bgGroup), 1);
        }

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

    void emitRobTopClubstepMonster(BuildStream& bs, float x, float y, int headGroup, int jawGroup, float beatDt, float beatDx) {
        if (!bs.canAdd(24)) return;

        for (int dx = -30; dx <= 30; dx += 30) {
            bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x + dx, y + 45.f, headGroup), 1);
            bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,5,25,1,57,{};", x + dx, y + 45.f, g_state.baseChannel, headGroup), 1);
            bs.addRaw(fmt::format("1,504,2,{},3,{},21,{},22,{},24,5,25,3,57,{};", x + dx, y + 45.f, g_state.detailChannel, g_state.glowChannel, headGroup), 1);
        }

        bs.addRaw(fmt::format("1,468,2,{},3,{},6,90,21,{},24,5,25,4,57,{};", x - 30.f, y + 75.f, g_state.detailChannel, headGroup), 1);
        bs.addRaw(fmt::format("1,468,2,{},3,{},6,0,21,{},24,5,25,4,57,{};", x + 30.f, y + 75.f, g_state.detailChannel, headGroup), 1);

        bs.addRaw(fmt::format("1,467,2,{},3,{},6,0,21,{},24,5,25,4,32,1.15,57,{};", x - 45.f, y + 75.f, g_state.detailChannel, headGroup), 1);
        bs.addRaw(fmt::format("1,467,2,{},3,{},6,270,21,{},24,5,25,4,32,1.15,57,{};", x + 45.f, y + 75.f, g_state.detailChannel, headGroup), 1);

        bs.addRaw(fmt::format("1,503,2,{},3,{},21,{},24,5,25,2,32,1.0,57,{};", x - 18.f, y + 45.f, g_state.glowChannel, headGroup), 1);
        bs.addRaw(fmt::format("1,725,2,{},3,{},21,{},24,5,25,5,32,0.85,57,{};", x - 18.f, y + 45.f, g_state.glowChannel, headGroup), 1);
        bs.addRaw(fmt::format("1,503,2,{},3,{},21,{},24,5,25,2,32,1.0,57,{};", x + 18.f, y + 45.f, g_state.glowChannel, headGroup), 1);
        bs.addRaw(fmt::format("1,725,2,{},3,{},21,{},24,5,25,5,32,0.85,57,{};", x + 18.f, y + 45.f, g_state.glowChannel, headGroup), 1);

        for (int f = 0; f < 4; ++f) {
            float fx = x - 27.f + f * 18.f;
            bs.addRaw(fmt::format("1,39,2,{},3,{},6,180,21,{},24,5,25,4,57,{};", fx, y + 22.f, g_state.detailChannel, headGroup), 1);
        }

        for (int dx = -30; dx <= 30; dx += 30) {
            bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x + dx, y - 30.f, jawGroup), 1);
            bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,5,25,1,57,{};", x + dx, y - 30.f, g_state.baseChannel, jawGroup), 1);
        }
        for (int f = 0; f < 3; ++f) {
            float fx = x - 18.f + f * 18.f;
            bs.addRaw(fmt::format("1,39,2,{},3,{},6,0,21,{},24,5,25,4,57,{};", fx, y - 8.f, g_state.detailChannel, jawGroup), 1);
        }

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

    void emitCleanTransitionGate(BuildStream& bs, float& x, float baseY, int groupID, int speedPortalID, bool isMini, int modePortalID, const char* signLabel) {
        for (int b = 0; b < 5; ++b) {
            emitCustomGroundColumn(bs, x + b * 30.f, baseY, groupID, false);
        }
        if (signLabel && signLabel[0] != '\0' && !bs.compactMode) {
            emitLilSign(bs, x, baseY, signLabel, groupID);
        }
        bs.addRaw(fmt::format("1,{},2,{},3,{},57,{};", speedPortalID, x + 30.f, baseY + 75.f, groupID), 1);
        bs.addRaw(fmt::format("1,{},2,{},3,{},57,{};", isMini ? 101 : 99, x + 60.f, baseY + 75.f, groupID), 1);
        bs.addRaw(fmt::format("1,{},2,{},3,{},57,{};", modePortalID, x + 90.f, baseY + 75.f, groupID), 1);
        x += 150.f;
    }

    // All emitters advance `x` all the way to `targetEndX` so total duration is exact!
    void emitPlayerCube(BuildStream& bs, float& x, float targetEndX, float baseY, int groupID, float uPerSec, std::mt19937& rng) {
        float safeGap = snap30(std::clamp(uPerSec * 0.22f, 60.f, 150.f));
        std::uniform_int_distribution<int> patDist(0, g_state.allowOrbsPads ? 4 : 1);

        while (x + 240.f <= targetEndX && bs.canAdd(8)) {
            int pat = patDist(rng);
            if (pat == 0 && x + safeGap * 3.f + 330.f <= targetEndX) {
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
                int blocks = static_cast<int>(safeGap / 30.f) + 4;
                if (x + blocks * 30.f > targetEndX) break;
                for (int b = 0; b < blocks; ++b) {
                    emitCustomGroundColumn(bs, x + b * 30.f, baseY, groupID, b % 2 == 0);
                }
                bs.addRaw(fmt::format("1,8,2,{},3,{},57,{};", x + 60.f, baseY + 30.f, groupID), 1);
                if (uPerSec >= 380.f) {
                    bs.addRaw(fmt::format("1,8,2,{},3,{},57,{};", x + 90.f, baseY + 30.f, groupID), 1);
                }
                x += blocks * 30.f;
            } else if (pat == 2 && x + safeGap * 2.f + 330.f <= targetEndX) {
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
            } else if (pat == 3 && x + 390.f <= targetEndX) {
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
                bs.addRaw(fmt::format("1,1859,2,{},3,{},57,{};", landX + 15.f, baseY + 45.f, groupID), 1);
                x = landX + 120.f;
            } else if (x + safeGap + 390.f <= targetEndX) {
                emitCustomGroundColumn(bs, x, baseY, groupID, false);
                emitCustomGroundColumn(bs, x + 30.f, baseY, groupID, true);
                float spX = x + 75.f;
                float ceilY = baseY + 150.f;
                bs.addRaw(fmt::format("1,3004,2,{},3,{},57,{};", spX, baseY + 45.f, groupID), 1);
                for (int b = 0; b < 5; ++b) {
                    bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", spX + b * 30.f, ceilY, groupID), 1);
                    if (!bs.compactMode) {
                        bs.addRaw(fmt::format("1,504,2,{},3,{},21,{},24,5,25,3,57,{};", spX + b * 30.f, ceilY, g_state.detailChannel, groupID), 1);
                    }
                }
                float blueX = spX + 165.f;
                bs.addRaw(fmt::format("1,84,2,{},3,{},57,{};", blueX, ceilY - 45.f, groupID), 1);
                float landX = blueX + safeGap;
                for (int b = 0; b < 4; ++b) emitCustomGroundColumn(bs, landX + b * 30.f, baseY, groupID, false);
                x = landX + 120.f;
            } else {
                break;
            }
        }
        // Pad cleanly to exact targetEndX
        while (x < targetEndX - 1.f && bs.canAdd(1)) {
            emitCustomGroundColumn(bs, x, baseY, groupID, false);
            x += 30.f;
        }
    }

    void emitPlayerWave(BuildStream& bs, float& x, float targetEndX, float baseY, int groupID, bool isMini, std::mt19937& rng) {
        float gap = isMini ? 165.f : 150.f;
        float currentY = baseY + 30.f;
        std::uniform_int_distribution<int> dirDist(0, 1);
        int leg = 0;

        while (x + 90.f <= targetEndX && bs.canAdd(6)) {
            int dir = (leg % 2 == 0) ? 1 : -1;
            if (leg >= 2) dir = (dirDist(rng) == 0) ? 1 : -1;
            if (currentY >= baseY + 120.f) dir = -1;
            if (currentY <= baseY + 30.f)  dir = 1;

            for (int s = 0; s < 3; ++s) {
                float slopeFloorY = (dir > 0) ? currentY : (currentY - 30.f);
                float slopeCeilY  = slopeFloorY + gap;
                int floorRot = (dir > 0) ? 0 : 90;
                int ceilRot  = (dir > 0) ? 270 : 180;

                bs.addRaw(fmt::format("1,321,2,{},3,{},6,{},57,{};", x, slopeFloorY, floorRot, groupID), 1);
                bs.addRaw(fmt::format("1,1755,2,{},3,{},57,{};", x, slopeFloorY, groupID), 1);
                if (!bs.compactMode) {
                    bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,5,25,1,57,{};", x, slopeFloorY - 30.f, g_state.baseChannel, groupID), 1);
                }

                bs.addRaw(fmt::format("1,321,2,{},3,{},6,{},57,{};", x, slopeCeilY, ceilRot, groupID), 1);
                bs.addRaw(fmt::format("1,1755,2,{},3,{},57,{};", x, slopeCeilY, groupID), 1);
                if (!bs.compactMode) {
                    bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,5,25,1,57,{};", x, slopeCeilY + 30.f, g_state.baseChannel, groupID), 1);
                }

                x += 30.f;
                currentY += dir * 30.f;
            }
            ++leg;
        }
        // Pad corridor cleanly to exact targetEndX
        while (x < targetEndX - 1.f && bs.canAdd(2)) {
            emitCustomGroundColumn(bs, x, baseY, groupID, false);
            bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x, baseY + gap + 30.f, groupID), 1);
            x += 30.f;
        }
    }

    void emitPlayerFlightCorridor(BuildStream& bs, float& x, float targetEndX, float baseY, int groupID, int modeID, std::mt19937& rng) {
        float floorY = baseY;
        float ceilY = baseY + 210.f;
        std::uniform_int_distribution<int> shiftDist(-1, 1);
        int idx = 0;

        while (x + 210.f <= targetEndX && bs.canAdd(8)) {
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
                if (!bs.compactMode) {
                    bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,5,25,1,57,{};", x + dx, ceilY + 30.f, g_state.baseChannel, groupID), 1);
                }
            }

            float midY = snap30((floorY + ceilY) * 0.5f);
            if (modeID == 1933) {
                bs.addRaw(fmt::format("1,88,2,{},3,{},57,{};", x + 90.f, midY, groupID), 1);
            } else if (idx % 3 == 1 && g_state.allowOrbsPads) {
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
        while (x < targetEndX - 1.f && bs.canAdd(2)) {
            emitCustomGroundColumn(bs, x, baseY, groupID, false);
            bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x, ceilY, groupID), 1);
            x += 30.f;
        }
    }

    void emitPlayerBallSpider(BuildStream& bs, float& x, float targetEndX, float baseY, int groupID, float uPerSec) {
        float ceilY = baseY + 120.f;
        float step = snap30(std::clamp(uPerSec * 0.45f, 120.f, 210.f));
        int idx = 0;

        while (x + step <= targetEndX && bs.canAdd(6)) {
            int blocks = static_cast<int>(step / 30.f);
            for (int b = 0; b < blocks; ++b) {
                emitCustomGroundColumn(bs, x + b * 30.f, baseY, groupID, b == 1);
                bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x + b * 30.f, ceilY, groupID), 1);
                if (!bs.compactMode) {
                    bs.addRaw(fmt::format("1,504,2,{},3,{},21,{},24,5,25,3,57,{};", x + b * 30.f, ceilY, g_state.detailChannel, groupID), 1);
                }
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
        while (x < targetEndX - 1.f && bs.canAdd(2)) {
            emitCustomGroundColumn(bs, x, baseY, groupID, false);
            bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x, ceilY, groupID), 1);
            x += 30.f;
        }
    }

    void emitPlayerRobot(BuildStream& bs, float& x, float targetEndX, float baseY, int groupID, float uPerSec) {
        float gap = snap30(std::clamp(uPerSec * 0.25f, 60.f, 150.f));
        int idx = 0;

        while (x + 150.f + gap <= targetEndX && bs.canAdd(6)) {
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
        while (x < targetEndX - 1.f && bs.canAdd(1)) {
            emitCustomGroundColumn(bs, x, baseY, groupID, false);
            x += 30.f;
        }
    }

    void emitPlayerDual(BuildStream& bs, float& x, float targetEndX, float baseY, int groupID, float uPerSec) {
        float midFloorY = baseY + 120.f;
        float topCeilY  = baseY + 240.f;
        float step = snap30(std::clamp(uPerSec * 0.52f, 150.f, 240.f));
        int idx = 0;

        while (x + step + 120.f <= targetEndX && bs.canAdd(8)) {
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
        bs.addRaw(fmt::format("1,287,2,{},3,{},57,{};", x, baseY + 60.f, groupID), 1);
        while (x < targetEndX - 1.f && bs.canAdd(1)) {
            emitCustomGroundColumn(bs, x, baseY, groupID, false);
            x += 30.f;
        }
    }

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
        double builtSeconds = 0.0;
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

        double targetTotalSec = getRequestedTotalSeconds();

        BuildStream bs;
        bs.budget = std::clamp(g_state.maxObjects, 1000, 999999);
        bs.unlimited = g_state.unlimitedObjects;
        // Enable compact mode automatically if full deco would exceed object budget for long runs (e.g. 4:11)
        if (!bs.unlimited && bs.budget < static_cast<int>(targetTotalSec * 65.0)) {
            bs.compactMode = true;
        }

        std::random_device rd;
        std::mt19937 rng(rd());

        float startX = getCameraCenterX(ui);
        float x = startX;
        float baseY = 105.f;

        if (g_state.placeStartPos) {
            emitCustomGroundColumn(bs, startX - 60.f, baseY, mainGroup, false);
            emitCustomGroundColumn(bs, startX - 30.f, baseY, mainGroup, false);
            bs.addRaw(fmt::format("1,31,2,{},3,{},57,{};", startX, baseY + 30.f, mainGroup), 1);
        }

        double startTimeOffset = std::max(0.0, (startX - 150.0) / 311.58);
        double beatPeriod = 60.0 / std::clamp(static_cast<double>(g_state.bpm), 40.0, 320.0);
        double phraseTargetSec = 8.0 * beatPeriod;

        auto pool = getEnabledModePool();
        std::vector<float> beatXs;
        std::vector<float> beatEnergies;

        double elapsedSec = 0.0;
        double currentUPerSec = 311.58;
        int p = 0;

        while (elapsedSec + 0.12 < targetTotalSec && bs.canAdd(15)) {
            double remSec = targetTotalSec - elapsedSec;
            double songTimeSec = startTimeOffset + elapsedSec;
            bool isDropSection = (songTimeSec >= g_songData.dropTimeSec && songTimeSec <= g_songData.dropTimeSec + 16.0);

            SpeedMode phraseSpeed = g_state.speedMode;
            if (g_state.speedMode == SpeedMode::SongAuto) {
                if (isDropSection) phraseSpeed = SpeedMode::Speed3x;
                else if (p % 4 == 0) phraseSpeed = SpeedMode::Speed1x;
                else if (p % 4 == 1) phraseSpeed = SpeedMode::Speed2x;
                else if (p % 4 == 2) phraseSpeed = SpeedMode::Speed3x;
                else phraseSpeed = SpeedMode::Speed2x;
            }

            double nextUPerSec = getSpeedUnitsPerSec(phraseSpeed);
            int spdPortal = getSpeedPortalID(phraseSpeed);

            bool useMini = false;
            if (g_state.allowMiniPortal) {
                if (g_state.sizeMode == SizeMode::Mini) useMini = true;
                else if (g_state.sizeMode == SizeMode::SongMix) useMini = (p % 2 == 1);
            }

            int modePortal = pool[p % pool.size()];
            const char* signText = isDropSection ? "DROP!" : getModeShortSign(modePortal);

            // Transition gate: first 30u at previous speed, speed portal at x+30, remaining 120u at new speed
            double gateTime = (30.0 / currentUPerSec) + (120.0 / nextUPerSec);
            if (remSec <= gateTime + 0.25) {
                // Final micro-runway to hit exact targetTotalSec
                float finalEndX = snap30(x + static_cast<float>(remSec * currentUPerSec));
                while (x < finalEndX - 1.f && bs.canAdd(1)) {
                    emitCustomGroundColumn(bs, x, baseY, mainGroup, false);
                    elapsedSec += 30.0 / currentUPerSec;
                    x += 30.f;
                }
                break;
            }

            emitCleanTransitionGate(bs, x, baseY, mainGroup, spdPortal, useMini, modePortal, signText);
            elapsedSec += gateTime;
            currentUPerSec = nextUPerSec;
            remSec = targetTotalSec - elapsedSec;

            double thisPhraseSec = std::min(remSec, phraseTargetSec);
            // Absorb tiny leftover sliver into final phrase so level ends on exact second
            if (remSec - thisPhraseSec < 1.2) {
                thisPhraseSec = remSec;
            }

            int beatsInPhrase = std::max(1, static_cast<int>(std::round(thisPhraseSec / beatPeriod)));
            for (int b = 0; b < beatsInPhrase; ++b) {
                double bt = songTimeSec + b * beatPeriod;
                beatXs.push_back(x + static_cast<float>(b * beatPeriod * currentUPerSec));
                size_t idx = static_cast<size_t>(bt / beatPeriod);
                float e = (idx < g_songData.beatEnergies.size()) ? g_songData.beatEnergies[idx] : (isDropSection ? 0.95f : 0.7f);
                beatEnergies.push_back(e);
            }

            float bodyStartX = x;
            float targetPhraseEndX = snap30(bodyStartX + static_cast<float>(thisPhraseSec * currentUPerSec));
            if (targetPhraseEndX < bodyStartX + 30.f) targetPhraseEndX = bodyStartX + 30.f;

            float uFloat = static_cast<float>(currentUPerSec);
            switch (modePortal) {
                case 12:   emitPlayerCube(bs, x, targetPhraseEndX, baseY, mainGroup, uFloat, rng); break;
                case 13:   emitPlayerFlightCorridor(bs, x, targetPhraseEndX, baseY, mainGroup, 13, rng); break;
                case 47:   emitPlayerBallSpider(bs, x, targetPhraseEndX, baseY, mainGroup, uFloat); break;
                case 111:  emitPlayerFlightCorridor(bs, x, targetPhraseEndX, baseY, mainGroup, 111, rng); break;
                case 660:  emitPlayerWave(bs, x, targetPhraseEndX, baseY, mainGroup, useMini, rng); break;
                case 749:  emitPlayerRobot(bs, x, targetPhraseEndX, baseY, mainGroup, uFloat); break;
                case 1331: emitPlayerBallSpider(bs, x, targetPhraseEndX, baseY, mainGroup, uFloat); break;
                case 1933: emitPlayerFlightCorridor(bs, x, targetPhraseEndX, baseY, mainGroup, 1933, rng); break;
                case 286:  emitPlayerDual(bs, x, targetPhraseEndX, baseY, mainGroup, uFloat); break;
            }

            elapsedSec += static_cast<double>(x - bodyStartX) / currentUPerSec;
            ++p;
        }

        // Place finish marker right at the exact target time coordinate
        emitLilSign(bs, x, baseY, "GG!", mainGroup);
        for (int b = 0; b < 4; ++b) emitCustomGroundColumn(bs, x + b * 30.f, baseY, mainGroup, false);

        emitAirAndBackgroundDeco(bs, startX, x, baseY, bgGroup, airGroup);
        emitSongSyncedTriggers(bs, beatXs, beatEnergies, baseY + 300.f, mainGroup, bgGroup);

        ui->pasteObjects(bs.ss.str(), false, false);

        summary.mainGroup = mainGroup;
        summary.placedObjects = bs.count;
        summary.beatCount = static_cast<int>(beatXs.size());
        summary.builtSeconds = elapsedSec;
        return summary;
    }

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
        float beatDx = std::max(60.f, snap30(beatDt * static_cast<float>(getSpeedUnitsPerSec(g_state.speedMode))));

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
        float beatDx = std::max(60.f, snap30(beatDt * static_cast<float>(getSpeedUnitsPerSec(g_state.speedMode))));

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
        float beatDx = std::max(60.f, snap30(beatDt * static_cast<float>(getSpeedUnitsPerSec(g_state.speedMode))));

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
        float beatDx = std::max(60.f, snap30(beatDt * static_cast<float>(getSpeedUnitsPerSec(g_state.speedMode))));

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

class EditorSuitePopup : public Popup {
protected:
    EditorUI* m_editorUI = nullptr;
    CCLayer* m_tabPages[4] = { nullptr, nullptr, nullptr, nullptr };
    CCLabelBMFont* m_statusBanner = nullptr;

    TextInput* m_minInput = nullptr;
    TextInput* m_secInput = nullptr;
    TextInput* m_mp3Input = nullptr;
    TextInput* m_bpmInput = nullptr;
    TextInput* m_objBudgetInput = nullptr;
    CCLabelBMFont* m_unlimLabel = nullptr;
    CCLabelBMFont* m_speedLabel = nullptr;
    CCLabelBMFont* m_sizeLabel = nullptr;
    CCLabelBMFont* m_startPosLabel = nullptr;

    CCLabelBMFont* m_toggleLabels[12] = {};

    CCLabelBMFont* m_themeLabel = nullptr;
    CCLabelBMFont* m_chLabel = nullptr;
    TextInput* m_signTextInput = nullptr;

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

        this->setTitle("Editor Suite v5.1 — MP3 & Exact Song Sync Studio");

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
        m_statusBanner->setScale(0.43f);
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

    bool parseColonTimeIfPresent(std::string const& raw) {
        auto colon = raw.find(':');
        if (colon == std::string::npos) return false;
        int m = geode::utils::numFromString<int>(raw.substr(0, colon)).unwrapOr(0);
        int s = geode::utils::numFromString<int>(raw.substr(colon + 1)).unwrapOr(0);
        g_state.lengthMin = std::clamp(m, 0, 30);
        g_state.lengthSec = std::clamp(s, 0, 59);
        if (m_minInput) m_minInput->setString(fmt::format("{}", g_state.lengthMin));
        if (m_secInput) m_secInput->setString(fmt::format("{:02d}", g_state.lengthSec));
        return true;
    }

    void syncInputsToState() {
        bool parsedColon = false;
        if (m_minInput) {
            std::string rawMin = std::string(m_minInput->getString());
            if (parseColonTimeIfPresent(rawMin)) {
                parsedColon = true;
            } else {
                int m = geode::utils::numFromString<int>(rawMin).unwrapOr(g_state.lengthMin);
                g_state.lengthMin = std::clamp(m, 0, 30);
            }
        }
        if (m_secInput && !parsedColon) {
            std::string rawSec = std::string(m_secInput->getString());
            if (!parseColonTimeIfPresent(rawSec)) {
                int s = geode::utils::numFromString<int>(rawSec).unwrapOr(g_state.lengthSec);
                g_state.lengthSec = std::clamp(s, 0, 59);
            }
        }
        if (m_mp3Input) {
            g_state.customMp3Path = EditorSuiteEngine::trimString(std::string(m_mp3Input->getString()));
        }
        if (m_bpmInput) {
            float b = geode::utils::numFromString<float>(m_bpmInput->getString()).unwrapOr(g_state.bpm);
            if (b >= 40.f && b <= 320.f) g_state.bpm = b;
        }
        if (m_objBudgetInput) {
            int obj = geode::utils::numFromString<int>(m_objBudgetInput->getString()).unwrapOr(g_state.maxObjects);
            if (obj >= 1000) g_state.maxObjects = std::clamp(obj, 1000, 999999);
        }
        if (m_signTextInput) {
            auto s = std::string(m_signTextInput->getString());
            if (!s.empty()) g_state.customSignText = s;
        }
    }

    void buildSongGenTab(CCLayer* page, float cx, float cy) {
        auto menu = CCMenu::create();
        menu->setPosition({ cx, cy });
        page->addChild(menu);

        // Row 1: Exact Length (Min : Sec) + Full Song Len + Analyze Song
        auto lenLbl = CCLabelBMFont::create("Len:", "goldFont.fnt");
        lenLbl->setScale(0.5f);
        lenLbl->setPosition({ cx - 202.f, cy + 58.f });
        page->addChild(lenLbl);

        m_minInput = TextInput::create(38.f, "4");
        m_minInput->setPosition({ cx - 164.f, cy + 58.f });
        m_minInput->setString(fmt::format("{}", g_state.lengthMin));
        page->addChild(m_minInput);

        auto colonLbl = CCLabelBMFont::create(":", "goldFont.fnt");
        colonLbl->setScale(0.55f);
        colonLbl->setPosition({ cx - 140.f, cy + 58.f });
        page->addChild(colonLbl);

        m_secInput = TextInput::create(42.f, "11");
        m_secInput->setPosition({ cx - 114.f, cy + 58.f });
        m_secInput->setString(fmt::format("{:02d}", g_state.lengthSec));
        page->addChild(m_secInput);

        auto fullSongBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Full Song Len", "goldFont.fnt", "GJ_button_05.png", 0.46f),
            this, menu_selector(EditorSuitePopup::onUseFullSongLength)
        );
        fullSongBtn->setPosition({ -24.f, 58.f });
        menu->addChild(fullSongBtn);

        auto analyzeBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Analyze Song", "goldFont.fnt", "GJ_button_02.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onAnalyzeSongNow)
        );
        analyzeBtn->setPosition({ 116.f, 58.f });
        menu->addChild(analyzeBtn);

        // Row 2: Direct MP3 Support (when Newgrounds song isn't available)
        auto mp3Lbl = CCLabelBMFont::create("MP3:", "goldFont.fnt");
        mp3Lbl->setScale(0.5f);
        mp3Lbl->setPosition({ cx - 202.f, cy + 20.f });
        page->addChild(mp3Lbl);

        m_mp3Input = TextInput::create(186.f, "song.mp3 or path");
        m_mp3Input->setPosition({ cx - 90.f, cy + 20.f });
        m_mp3Input->setString(g_state.customMp3Path);
        page->addChild(m_mp3Input);

        auto loadMp3Btn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Load MP3", "goldFont.fnt", "GJ_button_01.png", 0.46f),
            this, menu_selector(EditorSuitePopup::onLoadCustomMp3)
        );
        loadMp3Btn->setPosition({ 52.f, 20.f });
        menu->addChild(loadMp3Btn);

        auto scanMp3Btn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Scan MP3s", "goldFont.fnt", "GJ_button_04.png", 0.46f),
            this, menu_selector(EditorSuitePopup::onScanNextMp3)
        );
        scanMp3Btn->setPosition({ 152.f, 20.f });
        menu->addChild(scanMp3Btn);

        // Row 3: BPM & Object Budget
        auto bpmLbl = CCLabelBMFont::create("BPM:", "goldFont.fnt");
        bpmLbl->setScale(0.5f);
        bpmLbl->setPosition({ cx - 198.f, cy - 18.f });
        page->addChild(bpmLbl);

        m_bpmInput = TextInput::create(52.f, "130");
        m_bpmInput->setPosition({ cx - 150.f, cy - 18.f });
        m_bpmInput->setString(fmt::format("{:.0f}", g_state.bpm));
        page->addChild(m_bpmInput);

        auto objLbl = CCLabelBMFont::create("Max Obj:", "goldFont.fnt");
        objLbl->setScale(0.48f);
        objLbl->setPosition({ cx - 76.f, cy - 18.f });
        page->addChild(objLbl);

        m_objBudgetInput = TextInput::create(68.f, "25000");
        m_objBudgetInput->setPosition({ cx - 12.f, cy - 18.f });
        m_objBudgetInput->setString(fmt::format("{}", g_state.maxObjects));
        page->addChild(m_objBudgetInput);

        auto unlimBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Unlimited", "goldFont.fnt", "GJ_button_05.png", 0.46f),
            this, menu_selector(EditorSuitePopup::onToggleUnlimitedObjects)
        );
        unlimBtn->setPosition({ 78.f, -18.f });
        menu->addChild(unlimBtn);

        m_unlimLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_unlimLabel->setScale(0.34f);
        m_unlimLabel->setPosition({ cx + 156.f, cy - 18.f });
        page->addChild(m_unlimLabel);

        // Row 4: Speed, Size, StartPos
        auto spdBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Speed >", "goldFont.fnt", "GJ_button_04.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onCycleSpeed)
        );
        spdBtn->setPosition({ -165.f, -54.f });
        menu->addChild(spdBtn);

        m_speedLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_speedLabel->setScale(0.32f);
        m_speedLabel->setPosition({ cx - 84.f, cy - 54.f });
        page->addChild(m_speedLabel);

        auto sizeBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Size >", "goldFont.fnt", "GJ_button_04.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onCycleSize)
        );
        sizeBtn->setPosition({ 6.f, -54.f });
        menu->addChild(sizeBtn);

        m_sizeLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_sizeLabel->setScale(0.32f);
        m_sizeLabel->setPosition({ cx + 88.f, cy - 54.f });
        page->addChild(m_sizeLabel);

        auto spBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("StartPos", "goldFont.fnt", "GJ_button_05.png", 0.45f),
            this, menu_selector(EditorSuitePopup::onToggleStartPos)
        );
        spBtn->setPosition({ 162.f, -54.f });
        menu->addChild(spBtn);

        m_startPosLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_startPosLabel->setScale(0.31f);
        m_startPosLabel->setPosition({ cx + 210.f, cy - 54.f });
        page->addChild(m_startPosLabel);

        // Row 5: Generate + StartPos + Audit
        auto genBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Generate Player-Level Run", "goldFont.fnt", "GJ_button_01.png", 0.56f),
            this, menu_selector(EditorSuitePopup::onGeneratePlayerLevel)
        );
        genBtn->setPosition({ -85.f, -92.f });
        menu->addChild(genBtn);

        auto dropSpBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("+ StartPos", "goldFont.fnt", "GJ_button_04.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onDropStartPos)
        );
        dropSpBtn->setPosition({ 68.f, -92.f });
        menu->addChild(dropSpBtn);

        auto auditBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Audit", "goldFont.fnt", "GJ_button_02.png", 0.5f),
            this, menu_selector(EditorSuitePopup::onAuditTransitions)
        );
        auditBtn->setPosition({ 162.f, -92.f });
        menu->addChild(auditBtn);
    }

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
            fmt::format("{} ({}) | Drop @{:.1f}s | Group #{}",
                g_songData.songTitle,
                EditorSuiteEngine::formatMinutesSeconds(g_songData.durationSec),
                g_songData.dropTimeSec,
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
            EditorSuiteEngine::analyzeLevelSongAudio(m_editorUI->m_editorLayer, true, false);
            if (m_bpmInput) m_bpmInput->setString(fmt::format("{:.0f}", g_state.bpm));
            refreshAllLabels();
        }
    }

    void onLoadCustomMp3(CCObject*) {
        syncInputsToState();
        if (g_state.customMp3Path.empty()) {
            Notification::create("Type an .mp3 filename or path, or click Scan MP3s!", NotificationIcon::Warning)->show();
            return;
        }
        std::filesystem::path found;
        if (!EditorSuiteEngine::resolveMp3InputPath(g_state.customMp3Path, found)) {
            Notification::create(fmt::format("MP3 not found: {}", g_state.customMp3Path), NotificationIcon::Error)->show();
            return;
        }
        g_state.customMp3Path = found.string();
        if (m_mp3Input) m_mp3Input->setString(found.filename().string());

        if (m_editorUI && m_editorUI->m_editorLayer) {
            EditorSuiteEngine::analyzeLevelSongAudio(m_editorUI->m_editorLayer, true, true);
            if (m_bpmInput) m_bpmInput->setString(fmt::format("{:.0f}", g_state.bpm));
            refreshAllLabels();
        }
    }

    void onScanNextMp3(CCObject*) {
        auto files = EditorSuiteEngine::findAvailableMp3Files();
        if (files.empty()) {
            Notification::create("No .mp3 files found in GD, Downloads, or Music folders.", NotificationIcon::Warning)->show();
            return;
        }
        int idx = g_state.scannedMp3Index % static_cast<int>(files.size());
        g_state.scannedMp3Index++;
        g_state.customMp3Path = files[idx].string();
        if (m_mp3Input) m_mp3Input->setString(files[idx].filename().string());

        if (m_editorUI && m_editorUI->m_editorLayer) {
            EditorSuiteEngine::analyzeLevelSongAudio(m_editorUI->m_editorLayer, true, true);
            if (m_bpmInput) m_bpmInput->setString(fmt::format("{:.0f}", g_state.bpm));
            refreshAllLabels();
        }
    }

    void onUseFullSongLength(CCObject*) {
        if (m_editorUI && m_editorUI->m_editorLayer && !g_songData.analyzedFromAudio) {
            EditorSuiteEngine::analyzeLevelSongAudio(m_editorUI->m_editorLayer, false);
        }
        int total = std::clamp(static_cast<int>(std::round(g_songData.durationSec)), 4, 1800);
        g_state.lengthMin = total / 60;
        g_state.lengthSec = total % 60;
        if (m_minInput) m_minInput->setString(fmt::format("{}", g_state.lengthMin));
        if (m_secInput) m_secInput->setString(fmt::format("{:02d}", g_state.lengthSec));
        Notification::create(fmt::format("Set Exact Length to {}:{:02d}", g_state.lengthMin, g_state.lengthSec), NotificationIcon::Info)->show();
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
                fmt::format("Built Exact {} Run ({} objs, {} beats, Group #{})",
                    EditorSuiteEngine::formatMinutesSeconds(res.builtSeconds),
                    res.placedObjects,
                    res.beatCount,
                    res.mainGroup),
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
            Notification::create(fmt::format("Built {} Run ({} objs, Group #{})",
                EditorSuiteEngine::formatMinutesSeconds(res.builtSeconds), res.placedObjects, res.mainGroup), NotificationIcon::Success)->show();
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
