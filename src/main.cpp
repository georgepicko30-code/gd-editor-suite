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
#include <functional>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace geode::prelude;

enum class LevelDifficulty : int {
    Auto = 0,
    Easy = 1,
    Normal = 2,
    Hard = 3,
    Harder = 4,
    Insane = 5,
    EasyDemon = 6,
    MediumDemon = 7,
    HardDemon = 8,
    InsaneDemon = 9,
    ExtremeDemon = 10
};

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

enum class SignStyle : int {
    CuteSmiley = 0,
    HappyFace = 1,
    AlertExclaim = 2,
    ForwardArrow = 3,
    CustomText = 4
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

struct DifficultyConfig {
    const char* name;
    ccColor3B color;
    int maxSpikes;
    float waveGap;
    float flightGap;
    float minClickIntervalSec;
    bool useSubBeatsOnDrop;
    bool useAdvancedOrbs;
    SpeedMode defaultDropSpeed;
};

static constexpr std::array<DifficultyConfig, 11> kDifficulties {{
    { "Auto (1*)",     { 100, 235, 255 }, 0, 180.f, 240.f, 0.42f, false, false, SpeedMode::Speed2x },
    { "Easy (2*)",     { 110, 185, 255 }, 1, 240.f, 270.f, 0.65f, false, false, SpeedMode::Speed1x },
    { "Normal (3*)",   { 105, 245, 130 }, 1, 210.f, 255.f, 0.52f, false, false, SpeedMode::Speed2x },
    { "Hard (4*)",     { 255, 225, 95  }, 2, 195.f, 240.f, 0.44f, false, true,  SpeedMode::Speed2x },
    { "Harder (5*)",   { 255, 160, 75  }, 2, 180.f, 225.f, 0.38f, false, true,  SpeedMode::Speed2x },
    { "Insane (6-7*)", { 255, 105, 220 }, 3, 165.f, 210.f, 0.33f, true,  true,  SpeedMode::Speed3x },
    { "Easy Demon",    { 255, 85,  105 }, 3, 150.f, 195.f, 0.29f, true,  true,  SpeedMode::Speed3x },
    { "Medium Demon",  { 255, 65,  80  }, 3, 150.f, 180.f, 0.26f, true,  true,  SpeedMode::Speed3x },
    { "Hard Demon",    { 245, 45,  55  }, 3, 135.f, 180.f, 0.23f, true,  true,  SpeedMode::Speed4x },
    { "Insane Demon",  { 230, 30,  45  }, 3, 135.f, 165.f, 0.20f, true,  true,  SpeedMode::Speed4x },
    { "Extreme Demon", { 255, 20,  35  }, 3, 120.f, 150.f, 0.17f, true,  true,  SpeedMode::Speed4x }
}};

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
    std::string songTitle = "Active Song";
    int importedSongID = 0;
    float detectedBPM = 130.f;
    double durationSec = 60.0;
    float dropTimeSec = 15.f;
    std::vector<float> beatTimes;
    std::vector<float> beatEnergies;
    std::array<float, 16> bandPeaks {};
};

struct DiscoveredAudioFile {
    std::filesystem::path fullPath;
    std::string displayName;
    std::string folderTag;
    uintmax_t fileSizeBytes = 0;
};

struct SuiteState {
    int activeTab = 0;

    int lengthMin = 0;
    int lengthSec = 30;
    float bpm = 130.f;
    std::string customMp3Path = "";

    int maxObjects = 30000;
    bool unlimitedObjects = false;

    LevelDifficulty difficulty = LevelDifficulty::Hard;
    SpeedMode speedMode = SpeedMode::SongAuto;
    SizeMode sizeMode = SizeMode::Normal;
    bool placeStartPos = false;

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
    SignStyle signStyle = SignStyle::CuteSmiley;
    std::string customSignText = "DROP!";

    std::array<bool, 64> canvas {};
    DrawBrush brush = DrawBrush::NeonBlock;
    CrazyFXType crazyFX = CrazyFXType::DropShockwaveZoom;
    bool canvasInitialized = false;
};

static SuiteState g_state;
static SongAnalysisData g_songData;

namespace EditorSuiteEngine {

    template <typename P>
    std::filesystem::path toStdPath(P const& p) {
        return std::filesystem::path(std::string(p.string()));
    }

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

    const DifficultyConfig& getDifficultyConfig(LevelDifficulty diff) {
        int idx = std::clamp(static_cast<int>(diff), 0, static_cast<int>(kDifficulties.size()) - 1);
        return kDifficulties[idx];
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

    const char* getSignStyleName(SignStyle st) {
        switch (st) {
            case SignStyle::CuteSmiley:   return "Smiley (:))";
            case SignStyle::HappyFace:    return "Happy (^_^)";
            case SignStyle::AlertExclaim: return "Alert (!)";
            case SignStyle::ForwardArrow: return "Arrow (->)";
            case SignStyle::CustomText:   return "Custom Text";
        }
        return "Smiley (:))";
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
    // MP3 FILE DISCOVERY, DIRECT GD LEVEL IMPORT, & MPEG AUDIO ANALYZER
    // ========================================================================
    std::filesystem::path getGdSongsDirectory() {
        if (auto* mdm = MusicDownloadManager::sharedState()) {
            std::string samplePath = std::string(mdm->pathForSong(1));
            if (!samplePath.empty()) {
                std::filesystem::path p(samplePath);
                if (!p.parent_path().empty()) {
                    return p.parent_path();
                }
            }
        }
        return toStdPath(geode::dirs::getSaveDir());
    }

    struct LabeledDir {
        std::filesystem::path path;
        std::string tag;
    };

    std::vector<LabeledDir> getLabeledSearchDirs() {
        std::vector<LabeledDir> dirs;
        auto addUnique = [&](std::filesystem::path const& p, std::string const& tag) {
            if (p.empty()) return;
            std::error_code ec;
            if (std::filesystem::exists(p, ec) && std::filesystem::is_directory(p, ec)) {
                for (auto const& existing : dirs) {
                    if (existing.path == p) return;
                }
                dirs.push_back({ p, tag });
            }
        };

        addUnique(getGdSongsDirectory(), "GD Songs");

        std::filesystem::path saveStd = toStdPath(geode::dirs::getSaveDir());
        std::filesystem::path gameStd = toStdPath(geode::dirs::getGameDir());
        addUnique(saveStd, "GD Save");
        addUnique(saveStd / "songs", "GD Songs");
        addUnique(gameStd, "GD Folder");
        addUnique(gameStd / "Resources", "GD Res");
        addUnique(gameStd / "songs", "GD Songs");

        if (auto* fu = CCFileUtils::sharedFileUtils()) {
            std::filesystem::path wDir(std::string(fu->getWritablePath()));
            addUnique(wDir, "GD Data");
            addUnique(wDir / "songs", "GD Songs");
        }

#ifdef _WIN32
        if (const char* up = std::getenv("USERPROFILE")) {
            std::filesystem::path home(up);
            addUnique(home / "Downloads", "Downloads");
            addUnique(home / "Music", "Music");
            addUnique(home / "Desktop", "Desktop");
            addUnique(home / "Documents", "Documents");
            addUnique(home / "OneDrive" / "Downloads", "OneDrive DL");
            addUnique(home / "OneDrive" / "Music", "OneDrive Music");
            addUnique(home / "OneDrive" / "Desktop", "OneDrive Desk");
        }
        auto inferredHome = saveStd.parent_path().parent_path().parent_path();
        if (!inferredHome.empty()) {
            addUnique(inferredHome / "Downloads", "Downloads");
            addUnique(inferredHome / "Music", "Music");
            addUnique(inferredHome / "Desktop", "Desktop");
        }
#else
        if (const char* hm = std::getenv("HOME")) {
            std::filesystem::path home(hm);
            addUnique(home / "Downloads", "Downloads");
            addUnique(home / "Music", "Music");
            addUnique(home / "Desktop", "Desktop");
        }
        addUnique("/sdcard/Download", "Download");
        addUnique("/sdcard/Downloads", "Downloads");
        addUnique("/sdcard/Music", "Music");
        addUnique("/sdcard/Documents", "Documents");
        addUnique("/storage/emulated/0/Download", "Download");
        addUnique("/storage/emulated/0/Downloads", "Downloads");
        addUnique("/storage/emulated/0/Music", "Music");
#endif
        return dirs;
    }

    std::vector<DiscoveredAudioFile> scanAllAvailableAudioFiles() {
        std::vector<DiscoveredAudioFile> out;
        std::error_code ec;
        for (auto const& ld : getLabeledSearchDirs()) {
            for (auto const& entry : std::filesystem::directory_iterator(ld.path, ec)) {
                if (ec) break;
                if (!entry.is_regular_file(ec)) continue;
                std::string ext = toLowerAscii(entry.path().extension().string());
                if (ext == ".mp3" || ext == ".ogg") {
                    uintmax_t sz = entry.file_size(ec);
                    out.push_back({
                        entry.path(),
                        entry.path().filename().string(),
                        ld.tag,
                        sz
                    });
                    if (out.size() >= 180) return out;
                }
            }
        }
        std::sort(out.begin(), out.end(), [](DiscoveredAudioFile const& a, DiscoveredAudioFile const& b) {
            return a.displayName < b.displayName;
        });
        return out;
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

        for (auto const& ld : getLabeledSearchDirs()) {
            for (auto const& nm : names) {
                std::filesystem::path cand = ld.path / nm;
                if (std::filesystem::exists(cand, ec) && std::filesystem::is_regular_file(cand, ec)) {
                    outPath = cand;
                    return true;
                }
            }
        }
        return false;
    }

    int computeCustomSongIDForFile(std::filesystem::path const& filePath) {
        std::string stem = filePath.stem().string();
        bool allDigits = !stem.empty();
        for (char c : stem) {
            if (c < '0' || c > '9') { allDigits = false; break; }
        }
        if (allDigits) {
            int numeric = geode::utils::numFromString<int>(stem).unwrapOr(0);
            if (numeric > 0 && numeric < 100000000) return numeric;
        }
        uint32_t hash = 2166136261u;
        for (unsigned char c : filePath.filename().string()) {
            hash ^= c;
            hash *= 16777619u;
        }
        return 9500001 + static_cast<int>(hash % 499999u);
    }

    int importAudioFileIntoLevel(LevelEditorLayer* lel, std::filesystem::path const& srcFile) {
        std::error_code ec;
        if (!std::filesystem::exists(srcFile, ec) || !std::filesystem::is_regular_file(srcFile, ec)) {
            return 0;
        }

        int songID = computeCustomSongIDForFile(srcFile);
        std::filesystem::path targetPath;

        if (auto* mdm = MusicDownloadManager::sharedState()) {
            std::string pStr = std::string(mdm->pathForSong(songID));
            if (!pStr.empty()) {
                targetPath = std::filesystem::path(pStr);
            }
        }
        if (targetPath.empty()) {
            std::string ext = toLowerAscii(srcFile.extension().string());
            if (ext != ".ogg") ext = ".mp3";
            targetPath = getGdSongsDirectory() / fmt::format("{}{}", songID, ext);
        }

        if (!targetPath.parent_path().empty()) {
            std::filesystem::create_directories(targetPath.parent_path(), ec);
        }

        if (srcFile != targetPath) {
            std::filesystem::copy_file(srcFile, targetPath, std::filesystem::copy_options::overwrite_existing, ec);
            if (ec) {
                return 0;
            }
        }

        if (lel && lel->m_level) {
            lel->m_level->m_songID = songID;
            lel->m_level->m_audioTrack = 0;
        }
        g_songData.importedSongID = songID;
        return songID;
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

    bool parseMp3FramesAndEnvelope(
        std::vector<uint8_t> const& data,
        double& outDurationSec,
        std::string& outEmbeddedTitle,
        std::vector<float>& outEnv40Hz
    ) {
        size_t pos = 0;
        size_t n = data.size();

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
            { 11025, 12000, 8000,  0 },
            { 0,     0,     0,     0 },
            { 22050, 24000, 16000, 0 },
            { 44100, 48000, 32000, 0 }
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

                float gainEnergy = 0.5f;
                size_t hdrEnd = pos + 4 + ((data[pos + 1] & 0x01) == 0 ? 2 : 0);
                if (layerBits == 1 && hdrEnd + 6 < pos + frameLen) {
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

        std::filesystem::path resolvedCustom;
        if (forceCustomMp3 && resolveMp3InputPath(g_state.customMp3Path, resolvedCustom)) {
            int importedID = importAudioFileIntoLevel(lel, resolvedCustom);
            if (importedID > 0) {
                songID = importedID;
            }
            if (readFileBytes(resolvedCustom, audioBytes)) {
                sourceLabel = resolvedCustom.filename().string();
            }
        }

        if (audioBytes.empty() && !forceCustomMp3 && songID > 0) {
            sourceLabel = fmt::format("Song #{}", songID);
            if (auto* mdm = MusicDownloadManager::sharedState()) {
                std::string pStr = std::string(mdm->pathForSong(songID));
                if (!pStr.empty()) {
                    std::error_code ec;
                    std::filesystem::path mdmPath(pStr);
                    if (std::filesystem::exists(mdmPath, ec)) {
                        readFileBytes(mdmPath, audioBytes);
                    }
                }
            }
            if (audioBytes.empty()) {
                for (auto const& ld : getLabeledSearchDirs()) {
                    std::error_code ec;
                    std::array<std::filesystem::path, 2> cands = {
                        ld.path / fmt::format("{}.mp3", songID),
                        ld.path / fmt::format("{}.ogg", songID)
                    };
                    for (auto const& c : cands) {
                        if (std::filesystem::exists(c, ec) && readFileBytes(c, audioBytes)) {
                            break;
                        }
                    }
                    if (!audioBytes.empty()) break;
                }
            }
        }

        if (audioBytes.empty() && resolveMp3InputPath(g_state.customMp3Path, resolvedCustom)) {
            int importedID = importAudioFileIntoLevel(lel, resolvedCustom);
            if (importedID > 0) songID = importedID;
            if (readFileBytes(resolvedCustom, audioBytes)) {
                sourceLabel = resolvedCustom.filename().string();
            }
        }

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

            for (int b = 0; b < 16; ++b) {
                size_t startW = (numWindows * b) / 16;
                size_t endW = std::min(numWindows, (numWindows * (b + 1)) / 16);
                float avg = 0.f;
                for (size_t w = startW; w < endW; ++w) avg += env[w];
                g_songData.bandPeaks[b] = (endW > startW)
                    ? std::clamp((avg / (endW - startW)) * 1.45f, 0.25f, 1.0f)
                    : 0.5f;
            }

            std::vector<float> flux(numWindows, 0.f);
            for (size_t w = 1; w < numWindows; ++w) {
                flux[w] = std::max(0.f, env[w] - env[w - 1]);
            }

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
            for (double t = 0.0; t <= g_songData.durationSec + 30.0; t += beatPeriod) {
                size_t centerW = static_cast<size_t>(t * 40.0);
                if (centerW < numWindows) {
                    size_t bestW = centerW;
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
                } else {
                    g_songData.beatTimes.push_back(static_cast<float>(t));
                    g_songData.beatEnergies.push_back(0.75f);
                }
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
                fmt::format("{}{} ({}): {:.0f} BPM | Drop @{:.1f}s",
                    g_songData.importedSongID > 0 ? fmt::format("Imported #{} ", g_songData.importedSongID) : "",
                    g_songData.analyzedFromAudio ? "Music Synced" : "BPM Synced",
                    formatMinutesSeconds(g_songData.durationSec),
                    g_songData.detectedBPM,
                    g_songData.dropTimeSec
                ),
                NotificationIcon::Success
            )->show();
        }
        return g_songData.analyzedFromAudio;
    }

    float getEnergyAtSongTime(double tSec) {
        if (g_songData.beatTimes.empty()) return 0.75f;
        auto it = std::lower_bound(g_songData.beatTimes.begin(), g_songData.beatTimes.end(), static_cast<float>(tSec));
        size_t idx = static_cast<size_t>(std::distance(g_songData.beatTimes.begin(), it));
        if (idx >= g_songData.beatEnergies.size()) idx = g_songData.beatEnergies.size() - 1;
        return g_songData.beatEnergies[idx];
    }

    struct BuildStream {
        std::ostringstream ss;
        int count = 0;
        int budget = 30000;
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

    void emitPlatformDeck(BuildStream& bs, float startX, float endX, float topY, int groupID) {
        for (float x = startX; x < endX - 1.f && bs.canAdd(1); x += 30.f) {
            bool trim = (static_cast<int>(std::round(x / 30.f)) % 2 == 0);
            emitCustomGroundColumn(bs, x, topY, groupID, trim);
        }
    }

    void emitSpikeCluster(BuildStream& bs, float x, float surfaceBlockCenterY, int spikeCount, bool upsideDown, int groupID) {
        int rot = upsideDown ? 180 : 0;
        float sy = upsideDown ? (surfaceBlockCenterY - 30.f) : (surfaceBlockCenterY + 30.f);
        for (int i = 0; i < spikeCount; ++i) {
            if (!bs.canAdd(1)) break;
            bs.addRaw(fmt::format("1,8,2,{},3,{},6,{},57,{};", x + i * 30.f, sy, rot, groupID), 1);
        }
    }

    // ========================================================================
    // WOODEN PLANK LIL SIGN (Matches user's screenshot: notched wood planks +
    // tilted post + crisp white eyes & curved smile or custom icon/text!)
    // ========================================================================
    void emitLilSign(BuildStream& bs, float x, float baseY, std::string const& customText, int groupID, SignStyle styleOverride = SignStyle::CuteSmiley, bool useOverride = false) {
        if (!bs.canAdd(18)) return;

        SignStyle style = useOverride ? styleOverride : g_state.signStyle;
        constexpr float kTilt = -3.5f;
        constexpr float kRad = kTilt * 3.14159265f / 180.f;
        float cosT = std::cos(kRad);
        float sinT = std::sin(kRad);

        float cx = x;
        float cy = baseY + 52.f;

        auto rotX = [&](float dx, float dy) -> float {
            return cx + (dx * cosT - dy * sinT);
        };
        auto rotY = [&](float dx, float dy) -> float {
            return cy + (dx * sinT + dy * cosT);
        };

        // Warm wood HSV applied onto detailChannel / baseChannel so planks & post look authentically wooden
        const char* postHSV  = "25a0.75a0.72a0a0";
        const char* plankHSV = "28a0.85a0.95a0a0";
        const char* grainHSV = "22a0.90a0.58a0a0";
        const char* whiteHSV = "0a0.0a2.0a0a0";

        // 1. Slanted wooden post planted into the ground
        for (float pdy : { -21.f, -31.f }) {
            bs.addRaw(fmt::format("1,211,2,{:.2f},3,{:.2f},6,{:.1f},21,{},41,1,43,{},24,1,25,1,32,0.22,57,{};",
                rotX(0.f, pdy), rotY(0.f, pdy), kTilt, g_state.detailChannel, postHSV, groupID), 1);
        }

        // 2. Three notched horizontal wood planks (top & bottom wider, middle notched inward on both ends)
        const float topOffsets[5] = { -16.f, -8.f, 0.f, 8.f, 16.f };
        const float midOffsets[4] = { -12.f, -4.f, 4.f, 12.f };

        for (float dx : topOffsets) {
            bs.addRaw(fmt::format("1,211,2,{:.2f},3,{:.2f},6,{:.1f},21,{},41,1,43,{},24,1,25,2,32,0.36,57,{};",
                rotX(dx, 10.5f), rotY(dx, 10.5f), kTilt, g_state.detailChannel, plankHSV, groupID), 1);
        }
        for (float dx : midOffsets) {
            bs.addRaw(fmt::format("1,211,2,{:.2f},3,{:.2f},6,{:.1f},21,{},41,1,43,{},24,1,25,2,32,0.36,57,{};",
                rotX(dx, 0.f), rotY(dx, 0.f), kTilt, g_state.detailChannel, plankHSV, groupID), 1);
        }
        for (float dx : topOffsets) {
            bs.addRaw(fmt::format("1,211,2,{:.2f},3,{:.2f},6,{:.1f},21,{},41,1,43,{},24,1,25,2,32,0.36,57,{};",
                rotX(dx, -10.5f), rotY(dx, -10.5f), kTilt, g_state.detailChannel, plankHSV, groupID), 1);
        }

        // 3. Subtle plank seam & wood-grain streaks
        for (float seamY : { 5.2f, -5.2f }) {
            for (float gx : { -9.f, 9.f }) {
                bs.addRaw(fmt::format("1,504,2,{:.2f},3,{:.2f},6,{:.1f},21,{},41,1,43,{},24,1,25,3,32,0.48,57,{};",
                    rotX(gx, seamY), rotY(gx, seamY), kTilt, g_state.baseChannel, grainHSV, groupID), 1);
            }
        }

        // 4. Crisp white expression / emblem on the wooden signboard
        if (style == SignStyle::CuteSmiley) {
            // Exact match to screenshot: two round white eyes + curved white smile!
            bs.addRaw(fmt::format("1,1764,2,{:.2f},3,{:.2f},21,{},41,1,43,{},24,1,25,5,32,0.28,57,{};",
                rotX(-9.5f, 5.5f), rotY(-9.5f, 5.5f), g_state.glowChannel, whiteHSV, groupID), 1);
            bs.addRaw(fmt::format("1,1764,2,{:.2f},3,{:.2f},21,{},41,1,43,{},24,1,25,5,32,0.28,57,{};",
                rotX(9.5f, 5.5f), rotY(9.5f, 5.5f), g_state.glowChannel, whiteHSV, groupID), 1);

            const float smileXs[5]    = { -10.f, -5.f, 0.f, 5.f, 10.f };
            const float smileRots[5]  = { -28.f, -14.f, 0.f, 14.f, 28.f };
            for (int i = 0; i < 5; ++i) {
                float sx = smileXs[i];
                float sy = -7.2f + 0.032f * sx * sx;
                bs.addRaw(fmt::format("1,504,2,{:.2f},3,{:.2f},6,{:.1f},21,{},41,1,43,{},24,1,25,5,32,0.25,57,{};",
                    rotX(sx, sy), rotY(sx, sy), kTilt + smileRots[i], g_state.glowChannel, whiteHSV, groupID), 1);
            }
        } else if (style == SignStyle::HappyFace) {
            // Happy (^_^) eyes + big smile
            bs.addRaw(fmt::format("1,504,2,{:.2f},3,{:.2f},6,{:.1f},21,{},41,1,43,{},24,1,25,5,32,0.22,57,{};",
                rotX(-11.f, 5.5f), rotY(-11.f, 5.5f), kTilt + 32.f, g_state.glowChannel, whiteHSV, groupID), 1);
            bs.addRaw(fmt::format("1,504,2,{:.2f},3,{:.2f},6,{:.1f},21,{},41,1,43,{},24,1,25,5,32,0.22,57,{};",
                rotX(-7.f, 5.5f), rotY(-7.f, 5.5f), kTilt - 32.f, g_state.glowChannel, whiteHSV, groupID), 1);
            bs.addRaw(fmt::format("1,504,2,{:.2f},3,{:.2f},6,{:.1f},21,{},41,1,43,{},24,1,25,5,32,0.22,57,{};",
                rotX(7.f, 5.5f), rotY(7.f, 5.5f), kTilt + 32.f, g_state.glowChannel, whiteHSV, groupID), 1);
            bs.addRaw(fmt::format("1,504,2,{:.2f},3,{:.2f},6,{:.1f},21,{},41,1,43,{},24,1,25,5,32,0.22,57,{};",
                rotX(11.f, 5.5f), rotY(11.f, 5.5f), kTilt - 32.f, g_state.glowChannel, whiteHSV, groupID), 1);

            const float smileXs[5]    = { -10.f, -5.f, 0.f, 5.f, 10.f };
            const float smileRots[5]  = { -28.f, -14.f, 0.f, 14.f, 28.f };
            for (int i = 0; i < 5; ++i) {
                float sx = smileXs[i];
                float sy = -7.2f + 0.032f * sx * sx;
                bs.addRaw(fmt::format("1,504,2,{:.2f},3,{:.2f},6,{:.1f},21,{},41,1,43,{},24,1,25,5,32,0.25,57,{};",
                    rotX(sx, sy), rotY(sx, sy), kTilt + smileRots[i], g_state.glowChannel, whiteHSV, groupID), 1);
            }
        } else if (style == SignStyle::AlertExclaim) {
            // Bold white '!' icon on the wooden sign
            bs.addRaw(fmt::format("1,504,2,{:.2f},3,{:.2f},6,{:.1f},21,{},41,1,43,{},24,1,25,5,32,0.45,57,{};",
                rotX(0.f, 4.f), rotY(0.f, 4.f), kTilt + 90.f, g_state.glowChannel, whiteHSV, groupID), 1);
            bs.addRaw(fmt::format("1,1764,2,{:.2f},3,{:.2f},21,{},41,1,43,{},24,1,25,5,32,0.32,57,{};",
                rotX(0.f, -7.5f), rotY(0.f, -7.5f), g_state.glowChannel, whiteHSV, groupID), 1);
        } else if (style == SignStyle::ForwardArrow) {
            // Crisp white arrow '->' on the wooden sign
            bs.addRaw(fmt::format("1,504,2,{:.2f},3,{:.2f},6,{:.1f},21,{},41,1,43,{},24,1,25,5,32,0.65,57,{};",
                rotX(-2.f, 0.f), rotY(-2.f, 0.f), kTilt, g_state.glowChannel, whiteHSV, groupID), 1);
            bs.addRaw(fmt::format("1,504,2,{:.2f},3,{:.2f},6,{:.1f},21,{},41,1,43,{},24,1,25,5,32,0.36,57,{};",
                rotX(6.f, 4.f), rotY(6.f, 4.f), kTilt - 38.f, g_state.glowChannel, whiteHSV, groupID), 1);
            bs.addRaw(fmt::format("1,504,2,{:.2f},3,{:.2f},6,{:.1f},21,{},41,1,43,{},24,1,25,5,32,0.36,57,{};",
                rotX(6.f, -4.f), rotY(6.f, -4.f), kTilt + 38.f, g_state.glowChannel, whiteHSV, groupID), 1);
        } else {
            // Custom text centered right on the wooden signboard
            std::string b64 = base64Encode(customText.empty() ? "GO!" : customText);
            bs.addRaw(fmt::format("1,914,2,{:.2f},3,{:.2f},6,{:.1f},31,{},21,{},41,1,43,{},24,1,25,5,32,0.44,57,{};",
                rotX(0.f, 0.f), rotY(0.f, 0.f), kTilt, b64, g_state.glowChannel, whiteHSV, groupID), 1);
        }
    }

    void emitAirAndBackgroundDeco(BuildStream& bs, float startX, float endX, float baseY, int bgGroup, int airGroup) {
        if (!g_state.allowAirBgDeco || bs.compactMode) return;

        for (float bx = startX + 90.f; bx < endX - 90.f; bx += 240.f) {
            if (!bs.canAdd(7)) break;
            int towerH = 4 + (static_cast<int>(bx / 240) % 4);
            for (int h = 0; h < towerH; ++h) {
                bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,-3,25,1,32,1.15,57,{};",
                    bx, baseY + 60.f + h * 34.f, g_state.bgDecoChannel, bgGroup), 1);
            }
            bs.addRaw(fmt::format("1,467,2,{},3,{},6,0,21,{},24,-3,25,2,32,1.15,57,{};",
                bx, baseY + 60.f + towerH * 34.f, g_state.bgDecoChannel, bgGroup), 1);
            // Floating music note & cloud accents matching the screenshot's atmosphere
            bs.addRaw(fmt::format("1,1759,2,{},3,{},21,{},24,-2,25,2,32,1.1,57,{};",
                bx + 75.f, baseY + 255.f, g_state.bgDecoChannel, bgGroup), 1);
            bs.addRaw(fmt::format("1,129,2,{},3,{},21,{},24,-2,25,2,32,1.15,57,{};",
                bx + 150.f, baseY + 285.f, g_state.bgDecoChannel, bgGroup), 1);
        }

        for (float ax = startX + 120.f; ax < endX - 120.f; ax += 180.f) {
            if (!bs.canAdd(3)) break;
            float ay = baseY + 315.f + ((static_cast<int>(ax / 180) % 2) * 30.f);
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

    void emitCleanTransitionGate(
        BuildStream& bs,
        float& x,
        double& cursorTime,
        double& currentUPerSec,
        float baseY,
        int groupID,
        int speedPortalID,
        double nextUPerSec,
        bool isMini,
        int modePortalID,
        bool isDropSection
    ) {
        for (int b = 0; b < 5; ++b) {
            emitCustomGroundColumn(bs, x + b * 30.f, baseY, groupID, false);
        }
        if (!bs.compactMode) {
            SignStyle gateSign = isDropSection ? SignStyle::AlertExclaim : SignStyle::CuteSmiley;
            emitLilSign(bs, x, baseY, "", groupID, gateSign, true);
        }

        // Speed portal at x + 30 (ground + mid-air coverage)
        bs.addRaw(fmt::format("1,{},2,{},3,{},57,{};", speedPortalID, x + 30.f, baseY + 45.f, groupID), 1);
        bs.addRaw(fmt::format("1,{},2,{},3,{},57,{};", speedPortalID, x + 30.f, baseY + 135.f, groupID), 1);

        // Size portal at x + 60 (ground + mid-air coverage)
        int sizeID = isMini ? 101 : 99;
        bs.addRaw(fmt::format("1,{},2,{},3,{},57,{};", sizeID, x + 60.f, baseY + 45.f, groupID), 1);
        bs.addRaw(fmt::format("1,{},2,{},3,{},57,{};", sizeID, x + 60.f, baseY + 135.f, groupID), 1);

        // Gamemode portal at x + 90 (ground + mid-air coverage)
        bs.addRaw(fmt::format("1,{},2,{},3,{},57,{};", modePortalID, x + 90.f, baseY + 45.f, groupID), 1);
        bs.addRaw(fmt::format("1,{},2,{},3,{},57,{};", modePortalID, x + 90.f, baseY + 135.f, groupID), 1);

        cursorTime += (30.0 / currentUPerSec) + (120.0 / nextUPerSec);
        currentUPerSec = nextUPerSec;
        x += 150.f;
    }

    // ========================================================================
    // BEAT-SYNCED PLAYER-LEVEL GAMEMODE GENERATORS (AUTO TO EXTREME DEMON)
    // ========================================================================
    void emitBeatSyncedAuto(
        BuildStream& bs,
        float& x,
        double& cursorTime,
        float targetEndX,
        float baseY,
        int groupID,
        double uPerSec,
        double beatPeriod,
        std::mt19937& rng
    ) {
        std::uniform_int_distribution<int> autoPat(0, 2);

        while (x + 150.f <= targetEndX && bs.canAdd(6)) {
            float beatDx = std::max(120.f, snap30(static_cast<float>(beatPeriod * uPerSec)));
            float nextX = std::min(targetEndX, x + beatDx);
            int pat = autoPat(rng);

            if (pat == 0 && nextX - x >= 150.f) {
                emitCustomGroundColumn(bs, x, baseY, groupID, true);
                bs.addRaw(fmt::format("1,35,2,{},3,{},57,{};", x, baseY + 20.f, groupID), 1);
                float midX = x + 60.f;
                emitCustomGroundColumn(bs, midX, baseY + 60.f, groupID, true);
                bs.addRaw(fmt::format("1,140,2,{},3,{},57,{};", midX, baseY + 80.f, groupID), 1);
                emitPlatformDeck(bs, midX + 60.f, nextX, baseY + 90.f, groupID);
                emitPlatformDeck(bs, nextX, std::min(targetEndX, nextX + 60.f), baseY, groupID);
            } else if (pat == 1 && nextX - x >= 150.f) {
                emitCustomGroundColumn(bs, x, baseY, groupID, true);
                bs.addRaw(fmt::format("1,67,2,{},3,{},57,{};", x, baseY + 20.f, groupID), 1);
                float ceilY = baseY + 150.f;
                emitPlatformDeck(bs, x + 30.f, nextX, ceilY, groupID);
                bs.addRaw(fmt::format("1,67,2,{},3,{},6,180,57,{};", nextX - 30.f, ceilY - 20.f, groupID), 1);
                emitPlatformDeck(bs, nextX, std::min(targetEndX, nextX + 60.f), baseY, groupID);
            } else {
                emitCustomGroundColumn(bs, x, baseY, groupID, true);
                bs.addRaw(fmt::format("1,1332,2,{},3,{},57,{};", x, baseY + 20.f, groupID), 1);
                emitPlatformDeck(bs, x + 60.f, nextX, baseY + 120.f, groupID);
                emitPlatformDeck(bs, nextX, std::min(targetEndX, nextX + 60.f), baseY, groupID);
            }

            cursorTime += static_cast<double>(nextX - x) / uPerSec;
            x = nextX;
        }

        if (x < targetEndX - 1.f) {
            emitPlatformDeck(bs, x, targetEndX, baseY, groupID);
            cursorTime += static_cast<double>(targetEndX - x) / uPerSec;
            x = targetEndX;
        }
    }

    void emitBeatSyncedCube(
        BuildStream& bs,
        float& x,
        double& cursorTime,
        float targetEndX,
        float baseY,
        int groupID,
        double uPerSec,
        double beatPeriod,
        DifficultyConfig const& diff,
        std::mt19937& rng
    ) {
        if (g_state.difficulty == LevelDifficulty::Auto) {
            emitBeatSyncedAuto(bs, x, cursorTime, targetEndX, baseY, groupID, uPerSec, beatPeriod, rng);
            return;
        }

        float currentY = baseY;
        float minBeatDx = snap30(static_cast<float>(std::max(beatPeriod, static_cast<double>(diff.minClickIntervalSec)) * uPerSec));
        minBeatDx = std::max(150.f, minBeatDx);

        int maxPat = (g_state.allowOrbsPads && diff.useAdvancedOrbs) ? 4 : (g_state.allowOrbsPads ? 2 : 1);
        std::uniform_int_distribution<int> patDist(0, maxPat);

        int speedSafeSpikes = (uPerSec >= 460.0) ? std::min(diff.maxSpikes, 2) : diff.maxSpikes;
        speedSafeSpikes = std::max(1, speedSafeSpikes);

        while (x + minBeatDx + 90.f <= targetEndX && bs.canAdd(8)) {
            float energy = getEnergyAtSongTime(cursorTime);
            float beatDx = minBeatDx;
            if (diff.useSubBeatsOnDrop && energy >= 0.82f && minBeatDx >= 240.f) {
                beatDx = snap30(minBeatDx * 0.5f);
            }

            int pat = patDist(rng);
            float nextX = std::min(targetEndX - 60.f, x + beatDx);
            if (nextX - x < 150.f) break;

            if (pat == 0) {
                emitPlatformDeck(bs, x, nextX, currentY, groupID);
                float spikeX = snap30(x + (nextX - x) * 0.45f);
                int count = (energy >= 0.8f) ? speedSafeSpikes : std::max(1, speedSafeSpikes - 1);
                if (spikeX + count * 30.f <= nextX - 30.f) {
                    emitSpikeCluster(bs, spikeX, currentY, count, false, groupID);
                }
                cursorTime += static_cast<double>(nextX - x) / uPerSec;
                x = nextX;
            } else if (pat == 1) {
                float nextY = (currentY <= baseY + 30.f) ? (currentY + 60.f) : baseY;
                float jumpX = snap30(x + 60.f);
                emitPlatformDeck(bs, x, jumpX, currentY, groupID);
                float landX = jumpX + snap30(std::clamp(static_cast<float>(uPerSec * 0.24), 60.f, 120.f));
                if (landX + 60.f > nextX) landX = nextX - 60.f;
                emitPlatformDeck(bs, landX, nextX, nextY, groupID);
                currentY = nextY;
                cursorTime += static_cast<double>(nextX - x) / uPerSec;
                x = nextX;
            } else if (pat == 2) {
                emitPlatformDeck(bs, x, x + 60.f, currentY, groupID);
                float orbX = snap30(x + 105.f);
                int orbID = (energy >= 0.85f && diff.useAdvancedOrbs) ? 1333 : 141;
                bs.addRaw(fmt::format("1,{},2,{},3,{},57,{};", orbID, orbX, currentY + 60.f, groupID), 1);

                float landX = orbX + snap30(std::clamp(static_cast<float>(uPerSec * 0.25), 90.f, 150.f));
                if (landX + 60.f > nextX) nextX = std::min(targetEndX, landX + 90.f);
                float landY = (orbID == 1333) ? std::min(baseY + 120.f, currentY + 60.f) : currentY;
                emitPlatformDeck(bs, landX, nextX, landY, groupID);
                currentY = landY;
                cursorTime += static_cast<double>(nextX - x) / uPerSec;
                x = nextX;
            } else if (pat == 3) {
                emitPlatformDeck(bs, x, x + 60.f, baseY, groupID);
                bs.addRaw(fmt::format("1,140,2,{},3,{},57,{};", x + 30.f, baseY + 20.f, groupID), 1);
                float blueX = x + snap30(std::clamp(static_cast<float>(uPerSec * 0.26), 90.f, 150.f));
                bs.addRaw(fmt::format("1,84,2,{},3,{},57,{};", blueX, baseY + 90.f, groupID), 1);
                float ceilY = baseY + 180.f;
                float ceilEnd = std::min(targetEndX, blueX + 150.f);
                emitPlatformDeck(bs, blueX + 30.f, ceilEnd, ceilY, groupID);
                bs.addRaw(fmt::format("1,67,2,{},3,{},6,180,57,{};", ceilEnd - 30.f, ceilY - 20.f, groupID), 1);
                float dropLandEnd = std::min(targetEndX, ceilEnd + 90.f);
                emitPlatformDeck(bs, ceilEnd, dropLandEnd, baseY, groupID);
                currentY = baseY;
                cursorTime += static_cast<double>(dropLandEnd - x) / uPerSec;
                x = dropLandEnd;
            } else {
                emitPlatformDeck(bs, x, x + 60.f, baseY + 60.f, groupID);
                float orbX = x + 105.f;
                bs.addRaw(fmt::format("1,1023,2,{},3,{},57,{};", orbX, baseY + 105.f, groupID), 1);
                float landX = orbX + snap30(std::clamp(static_cast<float>(uPerSec * 0.25), 90.f, 150.f));
                float landEnd = std::min(targetEndX, landX + 90.f);
                emitPlatformDeck(bs, landX, landEnd, baseY, groupID);
                currentY = baseY;
                cursorTime += static_cast<double>(landEnd - x) / uPerSec;
                x = landEnd;
            }
        }

        if (x < targetEndX - 1.f) {
            emitPlatformDeck(bs, x, targetEndX, baseY, groupID);
            cursorTime += static_cast<double>(targetEndX - x) / uPerSec;
            x = targetEndX;
        }
    }

    void emitBeatSyncedWave(
        BuildStream& bs,
        float& x,
        double& cursorTime,
        float targetEndX,
        float baseY,
        int groupID,
        double uPerSec,
        double beatPeriod,
        bool isMini,
        DifficultyConfig const& diff,
        std::mt19937& rng
    ) {
        float gap = diff.waveGap;
        if (isMini) gap += 15.f;
        bool isAuto = (g_state.difficulty == LevelDifficulty::Auto);

        for (int e = 0; e < 3 && x + 30.f <= targetEndX && bs.canAdd(2); ++e) {
            emitCustomGroundColumn(bs, x, baseY, groupID, false);
            bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x, baseY + gap + 30.f, groupID), 1);
            if (isAuto) {
                bs.addRaw(fmt::format("1,1756,2,{},3,{},57,{};", x, baseY + 30.f, groupID), 1);
            }
            cursorTime += 30.0 / uPerSec;
            x += 30.f;
        }

        float currentY = baseY + 30.f;
        std::uniform_int_distribution<int> dirDist(0, 1);
        int leg = 0;
        int blocksPerBeat = std::clamp(static_cast<int>(std::round((beatPeriod * uPerSec) / 30.0)), 2, 5);

        while (x + blocksPerBeat * 30.f <= targetEndX && bs.canAdd(6)) {
            float energy = getEnergyAtSongTime(cursorTime);
            int dir = (leg % 2 == 0) ? 1 : -1;
            if (leg >= 2 && energy < 0.75f) dir = (dirDist(rng) == 0) ? 1 : -1;
            if (currentY >= baseY + 120.f) dir = -1;
            if (currentY <= baseY + 30.f)  dir = 1;

            for (int s = 0; s < blocksPerBeat && x + 30.f <= targetEndX; ++s) {
                if (dir < 0) currentY -= 30.f;

                int floorRot = (dir > 0) ? 0 : 90;
                int ceilRot  = (dir > 0) ? 270 : 180;
                float floorY = currentY;
                float ceilY  = currentY + gap;

                bs.addRaw(fmt::format("1,321,2,{},3,{},6,{},57,{};", x, floorY, floorRot, groupID), 1);
                if (isAuto) {
                    bs.addRaw(fmt::format("1,1756,2,{},3,{},57,{};", x, floorY, groupID), 1);
                    bs.addRaw(fmt::format("1,1756,2,{},3,{},57,{};", x, ceilY, groupID), 1);
                } else {
                    bs.addRaw(fmt::format("1,1755,2,{},3,{},57,{};", x, floorY, groupID), 1);
                }
                if (!bs.compactMode) {
                    bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,5,25,1,57,{};", x, floorY - 30.f, g_state.baseChannel, groupID), 1);
                }

                bs.addRaw(fmt::format("1,321,2,{},3,{},6,{},57,{};", x, ceilY, ceilRot, groupID), 1);
                if (!bs.compactMode) {
                    bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,5,25,1,57,{};", x, ceilY + 30.f, g_state.baseChannel, groupID), 1);
                }

                if (dir > 0) currentY += 30.f;
                cursorTime += 30.0 / uPerSec;
                x += 30.f;
            }
            ++leg;
        }

        while (x < targetEndX - 1.f && bs.canAdd(2)) {
            emitCustomGroundColumn(bs, x, baseY, groupID, false);
            bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", x, baseY + gap + 30.f, groupID), 1);
            cursorTime += 30.0 / uPerSec;
            x += 30.f;
        }
    }

    void emitBeatSyncedFlight(
        BuildStream& bs,
        float& x,
        double& cursorTime,
        float targetEndX,
        float baseY,
        int groupID,
        int modeID,
        double uPerSec,
        double beatPeriod,
        DifficultyConfig const& diff,
        std::mt19937& rng
    ) {
        if (g_state.difficulty == LevelDifficulty::Auto) {
            emitBeatSyncedAuto(bs, x, cursorTime, targetEndX, baseY, groupID, uPerSec, beatPeriod, rng);
            return;
        }

        float gap = diff.flightGap;
        float floorY = baseY;
        float ceilY = baseY + gap;
        std::uniform_int_distribution<int> shiftDist(-1, 1);

        float beatStep = snap30(std::max(210.f, static_cast<float>(beatPeriod * uPerSec)));
        int idx = 0;

        while (x + beatStep <= targetEndX && bs.canAdd(8)) {
            float energy = getEnergyAtSongTime(cursorTime);
            int delta = (idx == 0) ? 0 : ((energy >= 0.78f) ? ((idx % 2 == 0) ? 1 : -1) : shiftDist(rng));
            float nextFloor = std::clamp(floorY + delta * 30.f, baseY, baseY + 60.f);
            float nextCeil  = nextFloor + gap;

            if (nextFloor > floorY && x + 30.f <= targetEndX) {
                bs.addRaw(fmt::format("1,321,2,{},3,{},6,0,57,{};", x, nextFloor, groupID), 1);
                bs.addRaw(fmt::format("1,321,2,{},3,{},6,270,57,{};", x, nextCeil, groupID), 1);
                cursorTime += 30.0 / uPerSec;
                x += 30.f;
            } else if (nextFloor < floorY && x + 30.f <= targetEndX) {
                bs.addRaw(fmt::format("1,321,2,{},3,{},6,90,57,{};", x, floorY, groupID), 1);
                bs.addRaw(fmt::format("1,321,2,{},3,{},6,180,57,{};", x, ceilY, groupID), 1);
                cursorTime += 30.0 / uPerSec;
                x += 30.f;
            }
            floorY = nextFloor;
            ceilY = nextCeil;

            float segEnd = std::min(targetEndX, x + beatStep - 30.f);
            if (segEnd <= x) segEnd = std::min(targetEndX, x + 150.f);

            for (float dx = x; dx < segEnd - 1.f; dx += 30.f) {
                emitCustomGroundColumn(bs, dx, floorY, groupID, static_cast<int>(dx / 30) % 3 == 0);
                bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", dx, ceilY, groupID), 1);
                if (!bs.compactMode) {
                    bs.addRaw(fmt::format("1,211,2,{},3,{},21,{},24,5,25,1,57,{};", dx, ceilY + 30.f, g_state.baseChannel, groupID), 1);
                }
            }

            float hazardX = snap30((x + segEnd) * 0.5f);
            float midY = snap30((floorY + ceilY) * 0.5f);

            if (modeID == 1933) {
                bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", hazardX, midY, groupID), 1);
                bs.addRaw(fmt::format("1,1755,2,{},3,{},21,{},24,5,25,3,57,{};", hazardX, midY, g_state.glowChannel, groupID), 1);
            } else if (idx % 3 == 1 && g_state.allowOrbsPads) {
                int orbID = (modeID == 111) ? 1022 : 141;
                bs.addRaw(fmt::format("1,{},2,{},3,{},57,{};", orbID, hazardX, midY, groupID), 1);
                bs.addRaw(fmt::format("1,8,2,{},3,{},6,0,57,{};", hazardX, floorY + 30.f, groupID), 1);
            } else if (idx % 2 == 0) {
                bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", hazardX, floorY + 30.f, groupID), 1);
                if (diff.maxSpikes >= 2) {
                    bs.addRaw(fmt::format("1,8,2,{},3,{},6,0,57,{};", hazardX, floorY + 60.f, groupID), 1);
                }
            } else {
                bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", hazardX, ceilY - 30.f, groupID), 1);
                if (diff.maxSpikes >= 2) {
                    bs.addRaw(fmt::format("1,8,2,{},3,{},6,180,57,{};", hazardX, ceilY - 60.f, groupID), 1);
                }
            }

            cursorTime += static_cast<double>(segEnd - x) / uPerSec;
            x = segEnd;
            ++idx;
        }

        if (x < targetEndX - 1.f) {
            for (float dx = x; dx < targetEndX - 1.f; dx += 30.f) {
                emitCustomGroundColumn(bs, dx, baseY, groupID, false);
                bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", dx, ceilY, groupID), 1);
            }
            cursorTime += static_cast<double>(targetEndX - x) / uPerSec;
            x = targetEndX;
        }
    }

    void emitBeatSyncedBallSpider(
        BuildStream& bs,
        float& x,
        double& cursorTime,
        float targetEndX,
        float baseY,
        int groupID,
        int modeID,
        double uPerSec,
        double beatPeriod,
        DifficultyConfig const& diff,
        std::mt19937& rng
    ) {
        if (g_state.difficulty == LevelDifficulty::Auto) {
            emitBeatSyncedAuto(bs, x, cursorTime, targetEndX, baseY, groupID, uPerSec, beatPeriod, rng);
            return;
        }

        float ceilY = baseY + 150.f;
        float minStep = (modeID == 1331)
            ? snap30(std::max(150.f, static_cast<float>(beatPeriod * uPerSec)))
            : snap30(std::max(180.f, static_cast<float>(beatPeriod * uPerSec)));

        int idx = 0;
        while (x + minStep <= targetEndX && bs.canAdd(6)) {
            float segEnd = std::min(targetEndX, x + minStep);
            for (float dx = x; dx < segEnd - 1.f; dx += 30.f) {
                emitCustomGroundColumn(bs, dx, baseY, groupID, static_cast<int>(dx / 30) % 2 == 0);
                bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", dx, ceilY, groupID), 1);
                if (!bs.compactMode) {
                    bs.addRaw(fmt::format("1,504,2,{},3,{},21,{},24,5,25,3,57,{};", dx, ceilY, g_state.detailChannel, groupID), 1);
                }
            }

            float clickX = snap30(x + (segEnd - x) * 0.45f);
            if (idx % 2 == 0) {
                bs.addRaw(fmt::format("1,8,2,{},3,{},6,0,57,{};", clickX + 30.f, baseY + 30.f, groupID), 1);
                bs.addRaw(fmt::format("1,1755,2,{},3,{},21,{},24,5,25,3,57,{};", clickX, baseY + 45.f, g_state.glowChannel, groupID), 1);
            } else {
                bs.addRaw(fmt::format("1,8,2,{},3,{},6,180,57,{};", clickX + 30.f, ceilY - 30.f, groupID), 1);
                bs.addRaw(fmt::format("1,1755,2,{},3,{},21,{},24,5,25,3,57,{};", clickX, ceilY - 45.f, g_state.glowChannel, groupID), 1);
            }

            cursorTime += static_cast<double>(segEnd - x) / uPerSec;
            x = segEnd;
            ++idx;
        }

        if (x < targetEndX - 1.f) {
            for (float dx = x; dx < targetEndX - 1.f; dx += 30.f) {
                emitCustomGroundColumn(bs, dx, baseY, groupID, false);
                bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", dx, ceilY, groupID), 1);
            }
            cursorTime += static_cast<double>(targetEndX - x) / uPerSec;
            x = targetEndX;
        }
    }

    void emitBeatSyncedRobot(
        BuildStream& bs,
        float& x,
        double& cursorTime,
        float targetEndX,
        float baseY,
        int groupID,
        double uPerSec,
        double beatPeriod,
        DifficultyConfig const& diff,
        std::mt19937& rng
    ) {
        if (g_state.difficulty == LevelDifficulty::Auto) {
            emitBeatSyncedAuto(bs, x, cursorTime, targetEndX, baseY, groupID, uPerSec, beatPeriod, rng);
            return;
        }

        float beatStep = snap30(std::max(180.f, static_cast<float>(beatPeriod * uPerSec)));
        float gap = snap30(std::clamp(static_cast<float>(uPerSec * 0.25), 60.f, 150.f));
        int idx = 0;

        while (x + beatStep <= targetEndX && bs.canAdd(6)) {
            float energy = getEnergyAtSongTime(cursorTime);
            float platY = (energy >= 0.78f || idx % 2 == 0) ? (baseY + 90.f) : (baseY + 30.f);
            float jumpX = x + 60.f;
            emitPlatformDeck(bs, x, jumpX, baseY, groupID);

            float landX = jumpX + gap;
            float segEnd = std::min(targetEndX, std::max(landX + 90.f, x + beatStep));
            emitPlatformDeck(bs, landX, segEnd, platY, groupID);

            cursorTime += static_cast<double>(segEnd - x) / uPerSec;
            x = segEnd;
            ++idx;
        }

        if (x < targetEndX - 1.f) {
            emitPlatformDeck(bs, x, targetEndX, baseY, groupID);
            cursorTime += static_cast<double>(targetEndX - x) / uPerSec;
            x = targetEndX;
        }
    }

    void emitBeatSyncedDual(
        BuildStream& bs,
        float& x,
        double& cursorTime,
        float targetEndX,
        float baseY,
        int groupID,
        double uPerSec,
        double beatPeriod,
        DifficultyConfig const& diff,
        std::mt19937& rng
    ) {
        if (g_state.difficulty == LevelDifficulty::Auto) {
            emitBeatSyncedAuto(bs, x, cursorTime, targetEndX, baseY, groupID, uPerSec, beatPeriod, rng);
            return;
        }

        float midFloorY = baseY + 120.f;
        float topCeilY  = baseY + 240.f;
        float step = snap30(std::max(180.f, static_cast<float>(beatPeriod * uPerSec)));

        while (x + step + 90.f <= targetEndX && bs.canAdd(8)) {
            float segEnd = std::min(targetEndX - 60.f, x + step);
            for (float dx = x; dx < segEnd - 1.f; dx += 30.f) {
                emitCustomGroundColumn(bs, dx, baseY, groupID, false);
                bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", dx, midFloorY, groupID), 1);
                bs.addRaw(fmt::format("1,1,2,{},3,{},57,{};", dx, topCeilY, groupID), 1);
            }
            float spX = snap30((x + segEnd) * 0.5f);
            bs.addRaw(fmt::format("1,8,2,{},3,{},57,{};", spX, baseY + 30.f, groupID), 1);
            bs.addRaw(fmt::format("1,8,2,{},3,{},57,{};", spX, midFloorY + 30.f, groupID), 1);

            cursorTime += static_cast<double>(segEnd - x) / uPerSec;
            x = segEnd;
        }

        bs.addRaw(fmt::format("1,287,2,{},3,{},57,{};", x, baseY + 45.f, groupID), 1);
        bs.addRaw(fmt::format("1,287,2,{},3,{},57,{};", x, baseY + 135.f, groupID), 1);
        if (x < targetEndX - 1.f) {
            emitPlatformDeck(bs, x, targetEndX, baseY, groupID);
            cursorTime += static_cast<double>(targetEndX - x) / uPerSec;
            x = targetEndX;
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

            if (strongHit && (i % 4 == 0) && i > 0) {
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

    struct GenSummary {
        int mainGroup = 0;
        int placedObjects = 0;
        int beatCount = 0;
        double builtSeconds = 0.0;
    };

    GenSummary generateFullPlayerLevel(EditorUI* ui) {
        GenSummary summary;
        if (!ui || !ui->m_editorLayer) return summary;

        analyzeLevelSongAudio(ui->m_editorLayer, false, false);

        int mainGroup = findNextFreeGroupID(ui->m_editorLayer);
        int bgGroup   = findNextFreeGroupID(ui->m_editorLayer, mainGroup);
        int airGroup  = findNextFreeGroupID(ui->m_editorLayer, mainGroup, bgGroup);

        const auto& diffCfg = getDifficultyConfig(g_state.difficulty);
        double targetTotalSec = getRequestedTotalSeconds();

        BuildStream bs;
        bs.budget = std::clamp(g_state.maxObjects, 1000, 999999);
        bs.unlimited = g_state.unlimitedObjects;
        if (!bs.unlimited && bs.budget < static_cast<int>(targetTotalSec * 65.0)) {
            bs.compactMode = true;
        }

        std::random_device rd;
        std::mt19937 rng(rd());

        float startX = g_state.placeStartPos ? getCameraCenterX(ui) : 150.f;
        float x = startX;
        float baseY = 105.f;

        if (g_state.placeStartPos) {
            emitCustomGroundColumn(bs, startX - 60.f, baseY, mainGroup, false);
            emitCustomGroundColumn(bs, startX - 30.f, baseY, mainGroup, false);
            bs.addRaw(fmt::format("1,31,2,{},3,{},57,{};", startX, baseY + 30.f, mainGroup), 1);
        } else {
            for (float lx = 60.f; lx < startX; lx += 30.f) {
                emitCustomGroundColumn(bs, lx, baseY, mainGroup, false);
            }
        }

        double cursorTime = std::max(0.0, (startX - 150.0) / 311.58);
        double startSongTime = cursorTime;
        double beatPeriod = 60.0 / std::clamp(static_cast<double>(g_state.bpm), 40.0, 320.0);
        double phraseTargetSec = 8.0 * beatPeriod;

        auto pool = getEnabledModePool();
        std::vector<float> beatXs;
        std::vector<float> beatEnergies;

        double currentUPerSec = 311.58;
        int p = 0;

        while ((cursorTime - startSongTime) + 0.12 < targetTotalSec && bs.canAdd(15)) {
            double elapsedSec = cursorTime - startSongTime;
            double remSec = targetTotalSec - elapsedSec;
            bool isDropSection = (cursorTime >= g_songData.dropTimeSec && cursorTime <= g_songData.dropTimeSec + 18.0);

            SpeedMode phraseSpeed = g_state.speedMode;
            if (g_state.speedMode == SpeedMode::SongAuto) {
                if (isDropSection) {
                    phraseSpeed = diffCfg.defaultDropSpeed;
                } else if (g_state.difficulty <= LevelDifficulty::Normal) {
                    phraseSpeed = (p % 3 == 1) ? SpeedMode::Speed2x : SpeedMode::Speed1x;
                } else if (g_state.difficulty <= LevelDifficulty::Harder) {
                    phraseSpeed = (p % 2 == 1) ? SpeedMode::Speed2x : SpeedMode::Speed1x;
                } else {
                    phraseSpeed = (p % 3 == 0) ? SpeedMode::Speed2x : SpeedMode::Speed3x;
                }
            }

            double nextUPerSec = getSpeedUnitsPerSec(phraseSpeed);
            int spdPortal = getSpeedPortalID(phraseSpeed);

            bool useMini = false;
            if (g_state.allowMiniPortal && g_state.difficulty != LevelDifficulty::Auto) {
                if (g_state.sizeMode == SizeMode::Mini) useMini = true;
                else if (g_state.sizeMode == SizeMode::SongMix) useMini = (p % 2 == 1);
            }

            int modePortal = (g_state.difficulty == LevelDifficulty::Auto && p % 2 == 0)
                ? 12
                : pool[p % pool.size()];

            double gateTime = (30.0 / currentUPerSec) + (120.0 / nextUPerSec);
            if (remSec <= gateTime + 0.25) {
                float finalEndX = snap30(x + static_cast<float>(remSec * currentUPerSec));
                emitPlatformDeck(bs, x, finalEndX, baseY, mainGroup);
                cursorTime += static_cast<double>(finalEndX - x) / currentUPerSec;
                x = finalEndX;
                break;
            }

            emitCleanTransitionGate(
                bs, x, cursorTime, currentUPerSec,
                baseY, mainGroup, spdPortal, nextUPerSec, useMini, modePortal, isDropSection
            );

            elapsedSec = cursorTime - startSongTime;
            remSec = targetTotalSec - elapsedSec;

            double thisPhraseSec = std::min(remSec, phraseTargetSec);
            if (remSec - thisPhraseSec < 1.2) {
                thisPhraseSec = remSec;
            }

            int beatsInPhrase = std::max(1, static_cast<int>(std::round(thisPhraseSec / beatPeriod)));
            for (int b = 0; b < beatsInPhrase; ++b) {
                double bt = cursorTime + b * beatPeriod;
                beatXs.push_back(x + static_cast<float>(b * beatPeriod * currentUPerSec));
                beatEnergies.push_back(getEnergyAtSongTime(bt));
            }

            float targetPhraseEndX = snap30(x + static_cast<float>(thisPhraseSec * currentUPerSec));
            if (targetPhraseEndX < x + 30.f) targetPhraseEndX = x + 30.f;

            switch (modePortal) {
                case 12:
                    emitBeatSyncedCube(bs, x, cursorTime, targetPhraseEndX, baseY, mainGroup, currentUPerSec, beatPeriod, diffCfg, rng);
                    break;
                case 13:
                case 111:
                case 1933:
                    emitBeatSyncedFlight(bs, x, cursorTime, targetPhraseEndX, baseY, mainGroup, modePortal, currentUPerSec, beatPeriod, diffCfg, rng);
                    break;
                case 47:
                case 1331:
                    emitBeatSyncedBallSpider(bs, x, cursorTime, targetPhraseEndX, baseY, mainGroup, modePortal, currentUPerSec, beatPeriod, diffCfg, rng);
                    break;
                case 660:
                    emitBeatSyncedWave(bs, x, cursorTime, targetPhraseEndX, baseY, mainGroup, currentUPerSec, beatPeriod, useMini, diffCfg, rng);
                    break;
                case 749:
                    emitBeatSyncedRobot(bs, x, cursorTime, targetPhraseEndX, baseY, mainGroup, currentUPerSec, beatPeriod, diffCfg, rng);
                    break;
                case 286:
                    emitBeatSyncedDual(bs, x, cursorTime, targetPhraseEndX, baseY, mainGroup, currentUPerSec, beatPeriod, diffCfg, rng);
                    break;
            }

            ++p;
        }

        // Cute Happy (^_^) Wooden Sign at the finish!
        emitLilSign(bs, x, baseY, "GG!", mainGroup, SignStyle::HappyFace, true);
        for (int b = 0; b < 5; ++b) emitCustomGroundColumn(bs, x + b * 30.f, baseY, mainGroup, false);

        emitAirAndBackgroundDeco(bs, startX, x, baseY, bgGroup, airGroup);
        emitSongSyncedTriggers(bs, beatXs, beatEnergies, baseY + 300.f, mainGroup, bgGroup);

        ui->pasteObjects(bs.ss.str(), false, false);

        summary.mainGroup = mainGroup;
        summary.placedObjects = bs.count;
        summary.beatCount = static_cast<int>(beatXs.size());
        summary.builtSeconds = cursorTime - startSongTime;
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

        emitLilSign(bs, x, 105.f, text.empty() ? "GO!" : text, gid, g_state.signStyle, false);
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
                bs.addRaw(fmt::format("1,13,2,{},3,150,57,{};", x, mainGroup), 1);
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

class Mp3BrowserPopup : public Popup {
protected:
    std::vector<DiscoveredAudioFile> m_files;
    int m_page = 0;
    CCLayer* m_listLayer = nullptr;
    CCLabelBMFont* m_pageLabel = nullptr;
    std::function<void(std::filesystem::path const&)> m_onPicked;

    bool init(std::function<void(std::filesystem::path const&)> onPicked) {
        if (!Popup::init(446.f, 294.f)) return false;
        m_onPicked = std::move(onPicked);
        this->setTitle("Import .MP3 File into Level");

        auto winSize = m_mainLayer->getContentSize();
        float cx = winSize.width / 2.f;

        m_listLayer = CCLayer::create();
        m_listLayer->setContentSize(winSize);
        m_mainLayer->addChild(m_listLayer, 2);

        auto navMenu = CCMenu::create();
        navMenu->setPosition({ cx, 36.f });
        m_mainLayer->addChild(navMenu, 5);

        auto prevBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("< Prev", "goldFont.fnt", "GJ_button_04.png", 0.48f),
            this, menu_selector(Mp3BrowserPopup::onPrevPage)
        );
        prevBtn->setPosition({ -155.f, 0.f });
        navMenu->addChild(prevBtn);

        auto refreshBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Rescan Folders", "goldFont.fnt", "GJ_button_05.png", 0.48f),
            this, menu_selector(Mp3BrowserPopup::onRefresh)
        );
        refreshBtn->setPosition({ 0.f, 0.f });
        navMenu->addChild(refreshBtn);

        auto nextBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Next >", "goldFont.fnt", "GJ_button_04.png", 0.48f),
            this, menu_selector(Mp3BrowserPopup::onNextPage)
        );
        nextBtn->setPosition({ 155.f, 0.f });
        navMenu->addChild(nextBtn);

        m_pageLabel = CCLabelBMFont::create("", "goldFont.fnt");
        m_pageLabel->setScale(0.42f);
        m_pageLabel->setPosition({ cx, 60.f });
        m_mainLayer->addChild(m_pageLabel);

        auto hintLbl = CCLabelBMFont::create(
            fmt::format("GD Songs Dir: {}", EditorSuiteEngine::getGdSongsDirectory().string()).c_str(),
            "chatFont.fnt"
        );
        hintLbl->setScale(0.55f);
        hintLbl->setColor({ 180, 210, 255 });
        hintLbl->setPosition({ cx, 14.f });
        m_mainLayer->addChild(hintLbl);

        reloadFiles();
        return true;
    }

    void reloadFiles() {
        m_files = EditorSuiteEngine::scanAllAvailableAudioFiles();
        m_page = 0;
        renderPage();
    }

    void renderPage() {
        if (!m_listLayer) return;
        m_listLayer->removeAllChildrenWithCleanup(true);

        auto winSize = m_mainLayer->getContentSize();
        float cx = winSize.width / 2.f;

        if (m_files.empty()) {
            auto emptyLbl = CCLabelBMFont::create(
                "No .mp3 files found in Downloads, Music, Desktop, or GD Songs.\nPut an .mp3 in your Downloads or GD folder and click Rescan!",
                "goldFont.fnt"
            );
            emptyLbl->setScale(0.42f);
            emptyLbl->setAlignment(kCCTextAlignmentCenter);
            emptyLbl->setPosition({ cx, winSize.height / 2.f + 10.f });
            m_listLayer->addChild(emptyLbl);
            m_pageLabel->setString("0 files found");
            return;
        }

        constexpr int kPerPage = 6;
        int totalPages = std::max(1, static_cast<int>((m_files.size() + kPerPage - 1) / kPerPage));
        m_page = std::clamp(m_page, 0, totalPages - 1);

        int startIdx = m_page * kPerPage;
        int endIdx = std::min<int>(static_cast<int>(m_files.size()), startIdx + kPerPage);

        auto rowMenu = CCMenu::create();
        rowMenu->setPosition({ cx, 0.f });
        m_listLayer->addChild(rowMenu);

        for (int i = startIdx; i < endIdx; ++i) {
            int row = i - startIdx;
            float y = winSize.height - 58.f - row * 31.f;
            auto const& item = m_files[i];

            std::string shortName = item.displayName;
            if (shortName.size() > 30) {
                shortName = shortName.substr(0, 27) + "...";
            }

            double mb = static_cast<double>(item.fileSizeBytes) / (1024.0 * 1024.0);
            auto nameLbl = CCLabelBMFont::create(
                fmt::format("[{}] {} ({:.1f} MB)", item.folderTag, shortName, mb).c_str(),
                "bigFont.fnt"
            );
            nameLbl->setAnchorPoint({ 0.f, 0.5f });
            nameLbl->setScale(0.31f);
            nameLbl->setPosition({ cx - 205.f, y });
            m_listLayer->addChild(nameLbl);

            auto pickBtn = CCMenuItemSpriteExtra::create(
                ButtonSprite::create("Import", "goldFont.fnt", "GJ_button_01.png", 0.44f),
                this, menu_selector(Mp3BrowserPopup::onPickRow)
            );
            pickBtn->setTag(i);
            pickBtn->setPosition({ 172.f, y });
            rowMenu->addChild(pickBtn);
        }

        m_pageLabel->setString(fmt::format("Page {} / {} ({} audio files found)", m_page + 1, totalPages, m_files.size()).c_str());
    }

    void onPrevPage(CCObject*) {
        if (m_page > 0) {
            m_page--;
            renderPage();
        }
    }

    void onNextPage(CCObject*) {
        constexpr int kPerPage = 6;
        int totalPages = std::max(1, static_cast<int>((m_files.size() + kPerPage - 1) / kPerPage));
        if (m_page + 1 < totalPages) {
            m_page++;
            renderPage();
        }
    }

    void onRefresh(CCObject*) {
        reloadFiles();
    }

    void onPickRow(CCObject* sender) {
        if (!sender) return;
        int idx = sender->getTag();
        if (idx >= 0 && idx < static_cast<int>(m_files.size())) {
            auto chosen = m_files[idx].fullPath;
            if (m_onPicked) m_onPicked(chosen);
            this->onClose(nullptr);
        }
    }

public:
    static Mp3BrowserPopup* create(std::function<void(std::filesystem::path const&)> onPicked) {
        auto ret = new Mp3BrowserPopup();
        if (ret && ret->init(std::move(onPicked))) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }
};

class EditorSuitePopup : public Popup {
protected:
    EditorUI* m_editorUI = nullptr;
    CCLayer* m_tabPages[4] = { nullptr, nullptr, nullptr, nullptr };
    CCLabelBMFont* m_statusBanner = nullptr;

    TextInput* m_minInput = nullptr;
    TextInput* m_secInput = nullptr;
    TextInput* m_mp3Input = nullptr;
    TextInput* m_objBudgetInput = nullptr;
    CCLabelBMFont* m_diffLabel = nullptr;
    CCLabelBMFont* m_speedLabel = nullptr;
    CCLabelBMFont* m_sizeLabel = nullptr;
    CCLabelBMFont* m_startPosLabel = nullptr;
    CCLabelBMFont* m_unlimLabel = nullptr;

    CCLabelBMFont* m_toggleLabels[12] = {};

    CCLabelBMFont* m_themeLabel = nullptr;
    CCLabelBMFont* m_chLabel = nullptr;
    CCLabelBMFont* m_signStyleLabel = nullptr;
    TextInput* m_signTextInput = nullptr;

    CCLabelBMFont* m_brushLabel = nullptr;
    CCLabelBMFont* m_fxLabel = nullptr;
    CCLabelBMFont* m_pixelLabels[64] = {};

    bool init(EditorUI* editorUI) {
        if (!Popup::init(468.f, 314.f)) return false;
        m_editorUI = editorUI;
        EditorSuiteEngine::ensureDefaultCanvas();
        if (m_editorUI && m_editorUI->m_editorLayer) {
            EditorSuiteEngine::analyzeLevelSongAudio(m_editorUI->m_editorLayer, false);
        }

        this->setTitle("Editor Suite v5.4 — Wooden Signs & Beat-Synced Builder");

        auto winSize = m_mainLayer->getContentSize();
        float cx = winSize.width / 2.f;
        float cy = winSize.height / 2.f;

        auto navMenu = CCMenu::create();
        navMenu->setPosition({ cx, winSize.height - 43.f });
        m_mainLayer->addChild(navMenu, 5);

        const char* tabNames[4] = { "1. Song & Gen", "2. Modes & Style", "3. Deco & Signs", "4. Draw & Crazy FX" };
        for (int t = 0; t < 4; ++t) {
            auto spr = ButtonSprite::create(tabNames[t], "goldFont.fnt", "GJ_button_04.png", 0.49f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(EditorSuitePopup::onSelectTab));
            btn->setTag(t);
            btn->setPosition({ -165.f + t * 110.f, 0.f });
            navMenu->addChild(btn);
        }

        m_statusBanner = CCLabelBMFont::create("", "goldFont.fnt");
        m_statusBanner->setScale(0.41f);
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
            std::string typed = EditorSuiteEngine::trimString(std::string(m_mp3Input->getString()));
            if (!typed.empty()) {
                g_state.customMp3Path = typed;
            }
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
            ButtonSprite::create("Sync Music", "goldFont.fnt", "GJ_button_02.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onAnalyzeSongNow)
        );
        analyzeBtn->setPosition({ 116.f, 58.f });
        menu->addChild(analyzeBtn);

        auto mp3Lbl = CCLabelBMFont::create("MP3:", "goldFont.fnt");
        mp3Lbl->setScale(0.5f);
        mp3Lbl->setPosition({ cx - 202.f, cy + 22.f });
        page->addChild(mp3Lbl);

        m_mp3Input = TextInput::create(172.f, "Pick or type .mp3");
        m_mp3Input->setPosition({ cx - 96.f, cy + 22.f });
        if (!g_state.customMp3Path.empty()) {
            m_mp3Input->setString(std::filesystem::path(g_state.customMp3Path).filename().string());
        }
        page->addChild(m_mp3Input);

        auto browseMp3Btn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Browse MP3s", "goldFont.fnt", "GJ_button_01.png", 0.45f),
            this, menu_selector(EditorSuitePopup::onBrowseMp3Files)
        );
        browseMp3Btn->setPosition({ 48.f, 22.f });
        menu->addChild(browseMp3Btn);

        auto importMp3Btn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Import MP3", "goldFont.fnt", "GJ_button_04.png", 0.45f),
            this, menu_selector(EditorSuitePopup::onLoadCustomMp3)
        );
        importMp3Btn->setPosition({ 156.f, 22.f });
        menu->addChild(importMp3Btn);

        auto diffBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Diff >", "goldFont.fnt", "GJ_button_05.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onCycleDifficulty)
        );
        diffBtn->setPosition({ -172.f, -14.f });
        menu->addChild(diffBtn);

        m_diffLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_diffLabel->setScale(0.35f);
        m_diffLabel->setPosition({ cx - 74.f, cy - 14.f });
        page->addChild(m_diffLabel);

        auto spdBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Speed >", "goldFont.fnt", "GJ_button_04.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onCycleSpeed)
        );
        spdBtn->setPosition({ 48.f, -14.f });
        menu->addChild(spdBtn);

        m_speedLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_speedLabel->setScale(0.33f);
        m_speedLabel->setPosition({ cx + 148.f, cy - 14.f });
        page->addChild(m_speedLabel);

        auto sizeBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Size >", "goldFont.fnt", "GJ_button_04.png", 0.46f),
            this, menu_selector(EditorSuitePopup::onCycleSize)
        );
        sizeBtn->setPosition({ -176.f, -50.f });
        menu->addChild(sizeBtn);

        m_sizeLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_sizeLabel->setScale(0.30f);
        m_sizeLabel->setPosition({ cx - 102.f, cy - 50.f });
        page->addChild(m_sizeLabel);

        auto spBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("StartPos", "goldFont.fnt", "GJ_button_05.png", 0.44f),
            this, menu_selector(EditorSuitePopup::onToggleStartPos)
        );
        spBtn->setPosition({ -24.f, -50.f });
        menu->addChild(spBtn);

        m_startPosLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_startPosLabel->setScale(0.31f);
        m_startPosLabel->setPosition({ cx + 24.f, cy - 50.f });
        page->addChild(m_startPosLabel);

        m_objBudgetInput = TextInput::create(56.f, "30000");
        m_objBudgetInput->setPosition({ cx + 76.f, cy - 50.f });
        m_objBudgetInput->setString(fmt::format("{}", g_state.maxObjects));
        page->addChild(m_objBudgetInput);

        auto unlimBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Unlim", "goldFont.fnt", "GJ_button_05.png", 0.44f),
            this, menu_selector(EditorSuitePopup::onToggleUnlimitedObjects)
        );
        unlimBtn->setPosition({ 142.f, -50.f });
        menu->addChild(unlimBtn);

        m_unlimLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_unlimLabel->setScale(0.31f);
        m_unlimLabel->setPosition({ cx + 195.f, cy - 50.f });
        page->addChild(m_unlimLabel);

        auto genBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Generate Player-Level Run", "goldFont.fnt", "GJ_button_01.png", 0.56f),
            this, menu_selector(EditorSuitePopup::onGeneratePlayerLevel)
        );
        genBtn->setPosition({ -85.f, -88.f });
        menu->addChild(genBtn);

        auto dropSpBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("+ StartPos", "goldFont.fnt", "GJ_button_04.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onDropStartPos)
        );
        dropSpBtn->setPosition({ 68.f, -88.f });
        menu->addChild(dropSpBtn);

        auto auditBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Audit", "goldFont.fnt", "GJ_button_02.png", 0.5f),
            this, menu_selector(EditorSuitePopup::onAuditTransitions)
        );
        auditBtn->setPosition({ 162.f, -88.f });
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
            ButtonSprite::create("Theme >", "goldFont.fnt", "GJ_button_05.png", 0.52f),
            this, menu_selector(EditorSuitePopup::onCycleTheme)
        );
        themeBtn->setPosition({ -158.f, 50.f });
        menu->addChild(themeBtn);

        m_themeLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_themeLabel->setScale(0.34f);
        m_themeLabel->setPosition({ cx - 55.f, cy + 50.f });
        page->addChild(m_themeLabel);

        auto chBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Channels +", "goldFont.fnt", "GJ_button_05.png", 0.52f),
            this, menu_selector(EditorSuitePopup::onCycleChannels)
        );
        chBtn->setPosition({ 65.f, 50.f });
        menu->addChild(chBtn);

        m_chLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_chLabel->setScale(0.33f);
        m_chLabel->setPosition({ cx + 165.f, cy + 50.f });
        page->addChild(m_chLabel);

        auto decoBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Ground & Block Deco", "goldFont.fnt", "GJ_button_01.png", 0.52f),
            this, menu_selector(EditorSuitePopup::onApplyGroundBlockDeco)
        );
        decoBtn->setPosition({ -105.f, 10.f });
        menu->addChild(decoBtn);

        auto airBgBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Add Air & BG Deco", "goldFont.fnt", "GJ_button_02.png", 0.52f),
            this, menu_selector(EditorSuitePopup::onAddAirBgDeco)
        );
        airBgBtn->setPosition({ 105.f, 10.f });
        menu->addChild(airBgBtn);

        // Wooden Plank Lil Sign Row (Smiley (:)), Happy (^_^), Alert (!), Arrow (->), Custom Text)
        auto signStyleBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Sign >", "goldFont.fnt", "GJ_button_05.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onCycleSignStyle)
        );
        signStyleBtn->setPosition({ -172.f, -32.f });
        menu->addChild(signStyleBtn);

        m_signStyleLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_signStyleLabel->setScale(0.31f);
        m_signStyleLabel->setPosition({ cx - 94.f, cy - 32.f });
        page->addChild(m_signStyleLabel);

        m_signTextInput = TextInput::create(74.f, "DROP!");
        m_signTextInput->setPosition({ cx + 4.f, cy - 32.f });
        m_signTextInput->setString(g_state.customSignText);
        page->addChild(m_signTextInput);

        auto spawnSignBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Place Wood Sign", "goldFont.fnt", "GJ_button_04.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onSpawnLilSign)
        );
        spawnSignBtn->setPosition({ 132.f, -32.f });
        menu->addChild(spawnSignBtn);

        auto eqBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("16-Band Song EQ", "goldFont.fnt", "GJ_button_02.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onSpawnSongEQ)
        );
        eqBtn->setPosition({ -125.f, -78.f });
        menu->addChild(eqBtn);

        auto monsterBtn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Spawn Clubstep Monster", "goldFont.fnt", "GJ_button_04.png", 0.48f),
            this, menu_selector(EditorSuitePopup::onSpawnClubstepMonster)
        );
        monsterBtn->setPosition({ 82.f, -78.f });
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
        const auto& diffCfg = EditorSuiteEngine::getDifficultyConfig(g_state.difficulty);

        m_statusBanner->setString(
            fmt::format("SYNCED: {} ({}) | {:.0f} BPM | Drop @{:.1f}s",
                g_songData.songTitle,
                EditorSuiteEngine::formatMinutesSeconds(g_songData.durationSec),
                g_songData.detectedBPM,
                g_songData.dropTimeSec
            ).c_str()
        );

        m_diffLabel->setString(diffCfg.name);
        m_diffLabel->setColor(diffCfg.color);

        m_speedLabel->setString(EditorSuiteEngine::getSpeedName(g_state.speedMode));
        m_sizeLabel->setString(EditorSuiteEngine::getSizeName(g_state.sizeMode));
        m_startPosLabel->setString(g_state.placeStartPos ? "ON" : "OFF");
        m_unlimLabel->setString(g_state.unlimitedObjects ? "ON" : "OFF");
        m_unlimLabel->setColor(g_state.unlimitedObjects ? ccColor3B{ 100, 255, 130 } : ccColor3B{ 220, 220, 230 });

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
        if (m_signStyleLabel) m_signStyleLabel->setString(EditorSuiteEngine::getSignStyleName(g_state.signStyle));

        if (m_brushLabel) m_brushLabel->setString(EditorSuiteEngine::getBrushName(g_state.brush));
        if (m_fxLabel) m_fxLabel->setString(EditorSuiteEngine::getCrazyFXName(g_state.crazyFX));

        for (int i = 0; i < 64; ++i) {
            if (!m_pixelLabels[i]) continue;
            bool on = g_state.canvas[i];
            m_pixelLabels[i]->setString(on ? "#" : ".");
            m_pixelLabels[i]->setColor(on ? ccColor3B{ 0, 235, 255 } : ccColor3B{ 110, 110, 125 });
        }
    }

    void importSelectedMp3Path(std::filesystem::path const& chosenPath) {
        g_state.customMp3Path = chosenPath.string();
        if (m_mp3Input) m_mp3Input->setString(chosenPath.filename().string());

        if (m_editorUI && m_editorUI->m_editorLayer) {
            EditorSuiteEngine::analyzeLevelSongAudio(m_editorUI->m_editorLayer, true, true);

            int total = std::clamp(static_cast<int>(std::round(g_songData.durationSec)), 4, 1800);
            g_state.lengthMin = total / 60;
            g_state.lengthSec = total % 60;
            if (m_minInput) m_minInput->setString(fmt::format("{}", g_state.lengthMin));
            if (m_secInput) m_secInput->setString(fmt::format("{:02d}", g_state.lengthSec));
            refreshAllLabels();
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
            refreshAllLabels();
        }
    }

    void onBrowseMp3Files(CCObject*) {
        if (auto* browser = Mp3BrowserPopup::create([this](std::filesystem::path const& chosen) {
            this->importSelectedMp3Path(chosen);
        })) {
            browser->show();
        }
    }

    void onLoadCustomMp3(CCObject*) {
        syncInputsToState();
        if (g_state.customMp3Path.empty()) {
            onBrowseMp3Files(nullptr);
            return;
        }
        std::filesystem::path found;
        if (!EditorSuiteEngine::resolveMp3InputPath(g_state.customMp3Path, found)) {
            Notification::create(fmt::format("MP3 not found: {}", g_state.customMp3Path), NotificationIcon::Warning)->show();
            return;
        }
        importSelectedMp3Path(found);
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

    void onCycleDifficulty(CCObject*) {
        g_state.difficulty = static_cast<LevelDifficulty>(
            (static_cast<int>(g_state.difficulty) + 1) % static_cast<int>(kDifficulties.size())
        );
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
            const auto& diffCfg = EditorSuiteEngine::getDifficultyConfig(g_state.difficulty);
            Notification::create(
                fmt::format("Built {} {} Run ({} objs, {} beats synced)",
                    diffCfg.name,
                    EditorSuiteEngine::formatMinutesSeconds(res.builtSeconds),
                    res.placedObjects,
                    res.beatCount),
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

    void onCycleSignStyle(CCObject*) {
        g_state.signStyle = static_cast<SignStyle>((static_cast<int>(g_state.signStyle) + 1) % 5);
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
            Notification::create(fmt::format("Placed Wooden Sign ({}, Group #{})",
                EditorSuiteEngine::getSignStyleName(g_state.signStyle), gid), NotificationIcon::Success)->show();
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
