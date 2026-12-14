#include "Engine/SceneEngine.h"
#include "Util/PlatformWin32.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>

namespace stagelight::engine
{

namespace
{

constexpr double kPi = 3.14159265358979323846;

double clamp01(double v) noexcept
{
    return std::clamp(v, 0.0, 1.0);
}

double lerp(double a, double b, double t) noexcept
{
    return a + (b - a) * clamp01(t);
}

double cosineSmooth(double t) noexcept
{
    const double ct = clamp01(t);
    return 0.5 - 0.5 * std::cos(kPi * ct);
}

RgbColor samplePalette(const std::vector<RgbColor>& palette, double t01) noexcept
{
    if (palette.empty())
        return RgbColor{ 1.0, 1.0, 1.0 };
    if (palette.size() == 1)
        return palette[0];

    const double wrapped = t01 - std::floor(t01);
    const double scaled = wrapped * static_cast<double>(palette.size());
    const size_t idx0 = static_cast<size_t>(std::floor(scaled)) % palette.size();
    const size_t idx1 = (idx0 + 1) % palette.size();
    const double frac = scaled - std::floor(scaled);

    return RgbColor{
        lerp(palette[idx0].r, palette[idx1].r, frac),
        lerp(palette[idx0].g, palette[idx1].g, frac),
        lerp(palette[idx0].b, palette[idx1].b, frac)
    };
}

double parseColorComponent(const util::Json& obj, const char* key, double fallback)
{
    if (!obj.contains(key))
        return fallback;
    const double raw = obj.getNumber(key, fallback);
    if (raw > 1.0)
        return clamp01(raw / 255.0);
    return clamp01(raw);
}

void parsePaletteArray(const util::Json& arr, std::vector<RgbColor>& out)
{
    if (!arr.isArray())
        return;
    std::vector<RgbColor> parsed;
    for (const auto& c : arr.asArray())
    {
        if (!c.isObject())
            continue;
        parsed.push_back(RgbColor{
            parseColorComponent(c, "r", 0.0),
            parseColorComponent(c, "g", 0.0),
            parseColorComponent(c, "b", 0.0)
        });
    }
    if (!parsed.empty())
        out = std::move(parsed);
}

std::string normalizeGroupMode(const std::string& mode)
{
    if (mode == "alternate" || mode == "pairs" || mode == "halves" ||
        mode == "symmetric" || mode == "all")
    {
        return mode;
    }
    return "single";
}

void mapParToGroup(
    const std::string& groupMode,
    size_t parIdx,
    size_t parCount,
    size_t& outGroupIdx,
    size_t& outGroupCount) noexcept
{
    const size_t n = std::max<size_t>(parCount, 1);
    if (groupMode == "alternate")
    {
        outGroupIdx = parIdx % 2;
        outGroupCount = std::min<size_t>(n, 2);
    }
    else if (groupMode == "pairs")
    {
        outGroupIdx = parIdx / 2;
        outGroupCount = (n + 1) / 2;
    }
    else if (groupMode == "halves")
    {
        const size_t half = std::max<size_t>(n / 2, 1);
        outGroupIdx = (parIdx < half) ? 0 : 1;
        outGroupCount = (n > 1) ? 2 : 1;
    }
    else if (groupMode == "symmetric")
    {
        const size_t mirror = (n > 1) ? ((n - 1) - parIdx) : 0;
        outGroupIdx = std::min(parIdx, mirror);
        outGroupCount = (n + 1) / 2;
    }
    else if (groupMode == "all")
    {
        outGroupIdx = 0;
        outGroupCount = 1;
    }
    else
    {
        outGroupIdx = parIdx;
        outGroupCount = n;
    }
}

RgbColor lerpColor(RgbColor a, RgbColor b, double t) noexcept
{
    return RgbColor{
        lerp(a.r, b.r, t),
        lerp(a.g, b.g, t),
        lerp(a.b, b.b, t)
    };
}

std::string trimCopy(const std::string& s)
{
    const size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return {};
    const size_t last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

std::string slugifyAscii(const std::string& text)
{
    std::string out;
    bool prevUnderscore = false;
    for (unsigned char ch : text)
    {
        if (std::isalnum(ch))
        {
            out.push_back(static_cast<char>(std::tolower(ch)));
            prevUnderscore = false;
        }
        else if (!prevUnderscore && !out.empty())
        {
            out.push_back('_');
            prevUnderscore = true;
        }
    }
    while (!out.empty() && out.back() == '_')
        out.pop_back();
    return out.empty() ? std::string("item") : out;
}

std::string mapCategoryToFolderId(const std::string& cat)
{
    if (cat == "base" || cat == "pause" || cat == "base_pause")
        return "base_pause";
    return cat.empty() ? std::string("song") : cat;
}

bool sceneBelongsToFolder(const SceneDef& s, const std::string& folderId)
{
    return mapCategoryToFolderId(s.category) == folderId;
}

} // namespace

util::Json SceneDef::toJson() const
{
    util::Json obj = util::Json::object();
    obj["id"] = id;
    obj["name"] = name;
    obj["category"] = category;
    obj["fadeInMs"] = fadeInMs;

    util::Json fr = util::Json::object();
    fr["enabled"] = front.enabled;
    fr["cw"] = front.cw;
    fr["ww"] = front.ww;
    fr["amber"] = front.amber;
    fr["dimmer"] = front.dimmer;
    obj["front"] = std::move(fr);

    util::Json bl = util::Json::object();
    util::Json pal = util::Json::array();
    for (const auto& c : backlight.palette)
    {
        util::Json cObj = util::Json::object();
        cObj["r"] = static_cast<int>(std::lround(clamp01(c.r) * 255.0));
        cObj["g"] = static_cast<int>(std::lround(clamp01(c.g) * 255.0));
        cObj["b"] = static_cast<int>(std::lround(clamp01(c.b) * 255.0));
        pal.pushBack(std::move(cObj));
    }
    bl["palette"] = std::move(pal);
    bl["pattern"] = backlight.pattern;
    bl["groupMode"] = normalizeGroupMode(backlight.groupMode);
    bl["tempoDivider"] = backlight.tempoDivider;
    bl["intensity"] = backlight.intensity;
    bl["spread"] = backlight.spread;
    bl["depth"] = backlight.depth;
    bl["saturation"] = backlight.saturation;
    bl["warmth"] = backlight.warmth;
    bl["strobe"] = backlight.strobe;
    obj["backlight"] = std::move(bl);

    return obj;
}

bool SceneDef::fromJson(const util::Json& obj, SceneDef& out, std::string* errOut)
{
    if (!obj.isObject())
    {
        if (errOut)
            *errOut = "Szene ist kein JSON-Objekt";
        return false;
    }

    out = SceneDef{};
    out.id = obj.getString("id");
    if (out.id.empty())
    {
        if (errOut)
            *errOut = "Szene ohne gueltige 'id'";
        return false;
    }
    out.name = obj.getString("name", out.id);
    out.category = obj.getString("category", "song");
    out.fadeInMs = std::clamp(obj.getInt("fadeInMs", 600), 0, 10000);

    const auto& fr = obj.at("front");
    if (fr.isObject())
    {
        // If front object is present in legacy scenes.json without explicit enabled, treat as enabled.
        out.front.enabled = fr.getBool("enabled", true);
        out.front.cw = clamp01(fr.getNumber("cw", out.front.cw));
        out.front.ww = clamp01(fr.getNumber("ww", out.front.ww));
        out.front.amber = clamp01(fr.getNumber("amber", out.front.amber));
        out.front.dimmer = clamp01(fr.getNumber("dimmer", out.front.dimmer));
    }

    const auto& bl = obj.at("backlight");
    if (bl.isObject())
    {
        parsePaletteArray(bl.at("palette"), out.backlight.palette);
        out.backlight.pattern = bl.getString("pattern", out.backlight.pattern);
        out.backlight.groupMode = normalizeGroupMode(bl.getString("groupMode", out.backlight.groupMode));
        out.backlight.tempoDivider = bl.getString("tempoDivider", out.backlight.tempoDivider);
        out.backlight.intensity = clamp01(bl.getNumber("intensity", out.backlight.intensity));
        out.backlight.spread = std::clamp(bl.getNumber("spread", out.backlight.spread), 0.1, 4.0);
        out.backlight.depth = clamp01(bl.getNumber("depth", out.backlight.depth));
        out.backlight.saturation = std::clamp(bl.getNumber("saturation", out.backlight.saturation), 0.0, 1.5);
        out.backlight.warmth = std::clamp(bl.getNumber("warmth", out.backlight.warmth), -1.0, 1.0);
        out.backlight.strobe = clamp01(bl.getNumber("strobe", out.backlight.strobe));
    }

    return true;
}

bool SceneEngine::loadFromFile(const std::filesystem::path& path, std::string* errOut)
{
    scenesPath_ = path;

    util::Json root;
    std::string parseErr;
    if (!util::Json::parseFile(path.string(), root, &parseErr))
    {
        lastReloadError_ = parseErr;
        if (errOut)
            *errOut = parseErr;
        return false;
    }

    if (!loadFromJson(root, &parseErr))
    {
        lastReloadError_ = parseErr;
        if (errOut)
            *errOut = parseErr;
        return false;
    }

    std::error_code ec;
    const auto wt = std::filesystem::last_write_time(path, ec);
    if (!ec)
    {
        lastWriteTime_ = wt;
        hasWriteTime_ = true;
    }
    lastReloadError_.clear();
    return true;
}

bool SceneEngine::loadFromJson(const util::Json& root, std::string* errOut)
{
    if (!root.isObject())
    {
        if (errOut)
            *errOut = "scenes.json ist kein JSON-Objekt";
        return false;
    }

    const auto& arr = root.at("scenes");
    if (!arr.isArray())
    {
        if (errOut)
            *errOut = "scenes.json: 'scenes' fehlt oder ist kein Array";
        return false;
    }

    std::vector<SceneDef> loaded;
    for (const auto& item : arr.asArray())
    {
        SceneDef s;
        std::string itemErr;
        if (!SceneDef::fromJson(item, s, &itemErr))
        {
            if (errOut)
                *errOut = itemErr;
            return false;
        }
        loaded.push_back(std::move(s));
    }

    std::vector<SceneFolderDef> loadedFolders;
    const auto& foldersArr = root.at("folders");
    if (foldersArr.isArray())
    {
        for (const auto& fItem : foldersArr.asArray())
        {
            if (!fItem.isObject())
                continue;
            const std::string fid = trimCopy(fItem.getString("id"));
            if (fid.empty())
                continue;
            SceneFolderDef f;
            f.id = fid;
            f.name = trimCopy(fItem.getString("name", fid));
            if (f.name.empty())
                f.name = fid;
            f.showInQuickSelect = fItem.getBool("showInQuickSelect", true);
            loadedFolders.push_back(std::move(f));
        }
    }

    scenes_ = std::move(loaded);
    folders_ = std::move(loadedFolders);
    ensureDefaultFolders();

    if (!activeSceneId_.empty() && findScene(activeSceneId_) == nullptr)
    {
        activeSceneId_.clear();
        backlightActive_ = false;
    }
    if (!previousSceneId_.empty() && findScene(previousSceneId_) == nullptr)
    {
        previousSceneId_.clear();
        crossfadeT_ = 1.0;
    }

    return true;
}

bool SceneEngine::checkHotReload()
{
    if (scenesPath_.empty())
        return false;

    std::error_code ec;
    const auto currentWt = std::filesystem::last_write_time(scenesPath_, ec);
    if (ec)
        return false;

    if (hasWriteTime_ && currentWt == lastWriteTime_)
        return false;

    lastWriteTime_ = currentWt;
    hasWriteTime_ = true;

    std::string err;
    util::Json root;
    if (!util::Json::parseFile(scenesPath_.string(), root, &err))
    {
        lastReloadError_ = err;
        return false;
    }

    if (!loadFromJson(root, &err))
    {
        lastReloadError_ = err;
        return false;
    }

    lastReloadError_.clear();
    ++reloadCount_;
    return true;
}

bool SceneEngine::saveToFile(const std::filesystem::path& path, std::string* errOut)
{
    if (path.empty())
    {
        if (errOut)
            *errOut = "Kein Pfad fuer scenes.json angegeben";
        return false;
    }

    const util::Json doc = toFileJson();
    const std::string serialized = doc.dump(2) + "\n";
    std::filesystem::path tmpPath = path;
    tmpPath += ".tmp";

    {
        std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
        if (!ofs)
        {
            if (errOut)
                *errOut = "Temporaere Datei konnte nicht erstellt werden: " + tmpPath.string();
            return false;
        }
        ofs.write(serialized.data(), static_cast<std::streamsize>(serialized.size()));
        ofs.flush();
        if (!ofs.good())
        {
            if (errOut)
                *errOut = "Fehler beim Schreiben von: " + tmpPath.string();
            return false;
        }
    }

    if (!MoveFileExW(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        if (errOut)
            *errOut = "Atomares Speichern von scenes.json fehlgeschlagen (Win32 " + std::to_string(GetLastError()) + ")";
        return false;
    }

    scenesPath_ = path;
    std::error_code ec;
    const auto wt = std::filesystem::last_write_time(path, ec);
    if (!ec)
    {
        lastWriteTime_ = wt;
        hasWriteTime_ = true;
    }
    lastReloadError_.clear();
    return true;
}

bool SceneEngine::activateScene(
    const std::string& sceneId,
    int fadeMsOverride,
    const std::vector<dmx::FixtureState>* currentStates)
{
    const SceneDef* target = findScene(sceneId);
    if (!target)
        return false;

    const int fadeMs = (fadeMsOverride >= 0) ? std::clamp(fadeMsOverride, 0, 10000) : target->fadeInMs;

    if (fadeMs == 0)
    {
        previousSceneId_.clear();
        fadeFromManualValid_ = false;
        crossfadeDurationMs_ = 0;
        crossfadeT_ = 1.0;
    }
    else
    {
        if (backlightActive_ && !activeSceneId_.empty())
        {
            previousSceneId_ = activeSceneId_;
            fadeFromManualValid_ = false;
        }
        else if (currentStates != nullptr && !currentStates->empty())
        {
            previousSceneId_.clear();
            fadeFromManual_ = *currentStates;
            fadeFromManualValid_ = true;
        }
        else
        {
            previousSceneId_.clear();
            fadeFromManualValid_ = false;
        }
        crossfadeDurationMs_ = fadeMs;
        crossfadeT_ = 0.0;
    }

    activeSceneId_ = sceneId;
    backlightActive_ = true;
    frontManualOverride_ = false;
    return true;
}

void SceneEngine::deactivateBacklightScene() noexcept
{
    backlightActive_ = false;
    previousSceneId_.clear();
    fadeFromManualValid_ = false;
    crossfadeT_ = 1.0;
}

bool SceneEngine::updateScene(const SceneDef& updated, bool createIfMissing)
{
    if (updated.id.empty())
        return false;
    if (SceneDef* existing = findSceneMut(updated.id))
    {
        *existing = updated;
        return true;
    }
    if (createIfMissing)
    {
        scenes_.push_back(updated);
        return true;
    }
    return false;
}

bool SceneEngine::tuneActiveScene(const util::Json& patch, std::string* errOut)
{
    if (!patch.isObject())
    {
        if (errOut)
            *errOut = "Tune-Daten sind kein JSON-Objekt";
        return false;
    }

    const std::string targetId = patch.getString("sceneId", activeSceneId_);
    SceneDef* s = findSceneMut(targetId);
    if (!s)
    {
        if (errOut)
            *errOut = "Keine passende Szene fuer Live-Tuner aktiv";
        return false;
    }

    if (patch.contains("name")) s->name = patch.getString("name", s->name);
    if (patch.contains("category")) s->category = patch.getString("category", s->category);
    if (patch.contains("fadeInMs")) s->fadeInMs = std::clamp(patch.getInt("fadeInMs", s->fadeInMs), 0, 10000);

    if (patch.contains("pattern")) s->backlight.pattern = patch.getString("pattern", s->backlight.pattern);
    if (patch.contains("groupMode")) s->backlight.groupMode = normalizeGroupMode(patch.getString("groupMode", s->backlight.groupMode));
    if (patch.contains("tempoDivider")) s->backlight.tempoDivider = patch.getString("tempoDivider", s->backlight.tempoDivider);
    if (patch.contains("intensity")) s->backlight.intensity = clamp01(patch.getNumber("intensity", s->backlight.intensity));
    if (patch.contains("spread")) s->backlight.spread = std::clamp(patch.getNumber("spread", s->backlight.spread), 0.1, 4.0);
    if (patch.contains("depth")) s->backlight.depth = clamp01(patch.getNumber("depth", s->backlight.depth));
    if (patch.contains("saturation")) s->backlight.saturation = std::clamp(patch.getNumber("saturation", s->backlight.saturation), 0.0, 1.5);
    if (patch.contains("warmth")) s->backlight.warmth = std::clamp(patch.getNumber("warmth", s->backlight.warmth), -1.0, 1.0);
    if (patch.contains("strobe")) s->backlight.strobe = clamp01(patch.getNumber("strobe", s->backlight.strobe));
    if (patch.contains("palette"))
        parsePaletteArray(patch.at("palette"), s->backlight.palette);

    const auto& fr = patch.at("front");
    if (fr.isObject())
    {
        if (fr.contains("enabled")) s->front.enabled = fr.getBool("enabled", s->front.enabled);
        if (fr.contains("cw")) s->front.cw = clamp01(fr.getNumber("cw", s->front.cw));
        if (fr.contains("ww")) s->front.ww = clamp01(fr.getNumber("ww", s->front.ww));
        if (fr.contains("amber")) s->front.amber = clamp01(fr.getNumber("amber", s->front.amber));
        if (fr.contains("dimmer")) s->front.dimmer = clamp01(fr.getNumber("dimmer", s->front.dimmer));
    }

    return true;
}

bool SceneEngine::duplicateScene(
    const std::string& sourceId,
    const std::string& newId,
    const std::string& newName,
    std::string* errOut)
{
    const SceneDef* src = findScene(sourceId.empty() ? activeSceneId_ : sourceId);
    if (!src)
    {
        if (errOut)
            *errOut = "Quellszene nicht gefunden";
        return false;
    }
    if (newId.empty())
    {
        if (errOut)
            *errOut = "Neue sceneId darf nicht leer sein";
        return false;
    }
    if (findScene(newId) != nullptr)
    {
        if (errOut)
            *errOut = "sceneId existiert bereits: " + newId;
        return false;
    }

    SceneDef copy = *src;
    copy.id = newId;
    copy.name = newName.empty() ? (src->name + " (Kopie)") : newName;
    scenes_.push_back(std::move(copy));
    return true;
}

bool SceneEngine::renameScene(const std::string& sceneId, const std::string& newName, std::string* errOut)
{
    SceneDef* s = findSceneMut(sceneId);
    if (!s)
    {
        if (errOut)
            *errOut = "Szene nicht gefunden: " + sceneId;
        return false;
    }
    const std::string trimmed = trimCopy(newName);
    if (trimmed.empty())
    {
        if (errOut)
            *errOut = "Szenen-Name darf nicht leer sein";
        return false;
    }
    s->name = trimmed;
    return true;
}

bool SceneEngine::deleteScene(const std::string& sceneId, std::string* errOut)
{
    const auto it = std::find_if(scenes_.begin(), scenes_.end(), [&sceneId](const SceneDef& s) {
        return s.id == sceneId;
    });
    if (it == scenes_.end())
    {
        if (errOut)
            *errOut = "Szene nicht gefunden: " + sceneId;
        return false;
    }
    scenes_.erase(it);
    if (activeSceneId_ == sceneId)
    {
        activeSceneId_.clear();
        backlightActive_ = false;
    }
    if (previousSceneId_ == sceneId)
    {
        previousSceneId_.clear();
        crossfadeT_ = 1.0;
    }
    return true;
}

bool SceneEngine::moveSceneToFolder(const std::string& sceneId, const std::string& folderId, std::string* errOut)
{
    SceneDef* s = findSceneMut(sceneId);
    if (!s)
    {
        if (errOut)
            *errOut = "Szene nicht gefunden: " + sceneId;
        return false;
    }
    if (!findFolder(folderId))
    {
        if (errOut)
            *errOut = "Ziel-Ordner nicht gefunden: " + folderId;
        return false;
    }
    s->category = folderId;
    return true;
}

bool SceneEngine::createFolder(
    const std::string& name,
    bool showInQuickSelect,
    std::string* createdIdOut,
    std::string* errOut)
{
    const std::string trimmed = trimCopy(name);
    if (trimmed.empty())
    {
        if (errOut)
            *errOut = "Ordnername darf nicht leer sein";
        return false;
    }
    ensureDefaultFolders();
    const std::string newId = makeUniqueId("folder_" + slugifyAscii(trimmed), true);
    folders_.push_back(SceneFolderDef{ newId, trimmed, showInQuickSelect });
    if (createdIdOut)
        *createdIdOut = newId;
    return true;
}

bool SceneEngine::renameFolder(const std::string& folderId, const std::string& newName, std::string* errOut)
{
    SceneFolderDef* f = findFolderMut(folderId);
    if (!f)
    {
        if (errOut)
            *errOut = "Ordner nicht gefunden: " + folderId;
        return false;
    }
    const std::string trimmed = trimCopy(newName);
    if (trimmed.empty())
    {
        if (errOut)
            *errOut = "Ordnername darf nicht leer sein";
        return false;
    }
    f->name = trimmed;
    return true;
}

bool SceneEngine::duplicateFolder(
    const std::string& sourceFolderId,
    const std::string& newName,
    std::string* createdIdOut,
    std::string* errOut)
{
    const SceneFolderDef* src = findFolder(sourceFolderId);
    if (!src)
    {
        if (errOut)
            *errOut = "Quell-Ordner nicht gefunden: " + sourceFolderId;
        return false;
    }

    const std::string finalName = trimCopy(newName).empty() ? (src->name + " (Kopie)") : trimCopy(newName);
    const std::string newFolderId = makeUniqueId("folder_" + slugifyAscii(finalName), true);
    folders_.push_back(SceneFolderDef{ newFolderId, finalName, src->showInQuickSelect });

    std::vector<SceneDef> copies;
    for (const auto& s : scenes_)
    {
        if (sceneBelongsToFolder(s, sourceFolderId))
        {
            SceneDef c = s;
            c.category = newFolderId;
            int suffix = 1;
            const std::string base = s.id + "_copy";
            c.id = makeUniqueId(base, false);
            while (std::any_of(copies.begin(), copies.end(), [&c](const SceneDef& ex) { return ex.id == c.id; }))
            {
                ++suffix;
                c.id = makeUniqueId(base + "_" + std::to_string(suffix), false);
            }
            copies.push_back(std::move(c));
        }
    }
    for (auto& c : copies)
        scenes_.push_back(std::move(c));

    if (createdIdOut)
        *createdIdOut = newFolderId;
    return true;
}

bool SceneEngine::deleteFolder(const std::string& folderId, bool deleteScenes, std::string* errOut)
{
    ensureDefaultFolders();
    const auto it = std::find_if(folders_.begin(), folders_.end(), [&folderId](const SceneFolderDef& f) {
        return f.id == folderId;
    });
    if (it == folders_.end())
    {
        if (errOut)
            *errOut = "Ordner nicht gefunden: " + folderId;
        return false;
    }
    if (folders_.size() <= 1)
    {
        if (errOut)
            *errOut = "Der letzte Ordner kann nicht geloescht werden";
        return false;
    }

    std::string fallbackFolderId;
    for (const auto& f : folders_)
    {
        if (f.id != folderId)
        {
            if (f.id == "base_pause")
            {
                fallbackFolderId = f.id;
                break;
            }
            if (fallbackFolderId.empty())
                fallbackFolderId = f.id;
        }
    }

    if (deleteScenes)
    {
        for (auto sIt = scenes_.begin(); sIt != scenes_.end(); )
        {
            if (sceneBelongsToFolder(*sIt, folderId))
            {
                if (activeSceneId_ == sIt->id)
                {
                    activeSceneId_.clear();
                    backlightActive_ = false;
                }
                if (previousSceneId_ == sIt->id)
                {
                    previousSceneId_.clear();
                    crossfadeT_ = 1.0;
                }
                sIt = scenes_.erase(sIt);
            }
            else
            {
                ++sIt;
            }
        }
    }
    else
    {
        for (auto& s : scenes_)
        {
            if (sceneBelongsToFolder(s, folderId))
                s.category = fallbackFolderId;
        }
    }

    folders_.erase(it);
    return true;
}

bool SceneEngine::setFolderQuickSelect(const std::string& folderId, bool showInQuickSelect, std::string* errOut)
{
    SceneFolderDef* f = findFolderMut(folderId);
    if (!f)
    {
        if (errOut)
            *errOut = "Ordner nicht gefunden: " + folderId;
        return false;
    }
    f->showInQuickSelect = showInQuickSelect;
    return true;
}

int SceneEngine::mergeImportedScenes(const std::vector<SceneDef>& imported)
{
    int added = 0;
    for (const auto& item : imported)
    {
        if (item.id.empty())
            continue;
        if (SceneDef* existing = findSceneMut(item.id))
        {
            *existing = item;
        }
        else
        {
            scenes_.push_back(item);
        }
        ++added;
    }
    ensureDefaultFolders();
    return added;
}

double SceneEngine::tempoDividerMultiplier(const std::string& div) noexcept
{
    if (div == "1/32") return 0.03125;
    if (div == "1/16") return 0.0625;
    if (div == "1/8")  return 0.125;
    if (div == "1/4")  return 0.25;
    if (div == "1/2")  return 0.50;
    if (div == "2x")   return 2.00;
    return 1.00;
}

RgbColor SceneEngine::applyColorTuning(RgbColor c, double saturation, double warmth) noexcept
{
    const double sat = std::clamp(saturation, 0.0, 1.5);
    const double lum = 0.299 * c.r + 0.587 * c.g + 0.114 * c.b;
    c.r = clamp01(lum + (c.r - lum) * sat);
    c.g = clamp01(lum + (c.g - lum) * sat);
    c.b = clamp01(lum + (c.b - lum) * sat);

    const double w = std::clamp(warmth, -1.0, 1.0);
    if (w > 0.0)
    {
        c.r = clamp01(c.r + w * 0.28);
        c.g = clamp01(c.g + w * 0.08);
        c.b = clamp01(c.b * (1.0 - 0.55 * w));
    }
    else if (w < 0.0)
    {
        const double cool = -w;
        c.r = clamp01(c.r * (1.0 - 0.45 * cool));
        c.g = clamp01(c.g + cool * 0.08);
        c.b = clamp01(c.b + cool * 0.30);
    }
    return c;
}

dmx::FixtureState SceneEngine::synthesizePar(
    const BacklightSceneSpec& spec,
    double beatPhase,
    size_t parIdx,
    size_t parCount) noexcept
{
    dmx::FixtureState st;
    const size_t n = std::max<size_t>(parCount, 1);
    size_t effIdx = parIdx;
    size_t effCount = n;
    mapParToGroup(spec.groupMode, parIdx, n, effIdx, effCount);

    const double pos = (effCount > 1)
        ? (static_cast<double>(effIdx) / static_cast<double>(effCount - 1))
        : 0.0;
    const double speed = tempoDividerMultiplier(spec.tempoDivider);
    const double barPhase = (beatPhase / 4.0) * speed;
    const double stepPhase = beatPhase * speed;
    const double depth = clamp01(spec.depth);
    const double spread = std::clamp(spec.spread, 0.1, 4.0);

    RgbColor color = samplePalette(spec.palette, pos * 0.5);
    double level = 1.0;

    if (spec.pattern == "static")
    {
        if (effCount == 2 && spec.palette.size() >= 2)
        {
            color = spec.palette[effIdx % spec.palette.size()];
        }
        else
        {
            color = samplePalette(spec.palette, (effCount > 1) ? pos : 0.0);
        }
        level = 1.0;
    }
    else if (spec.pattern == "wave")
    {
        const double angle = 2.0 * kPi * (barPhase - pos * spread * 0.5);
        const double w = 0.5 + 0.5 * std::sin(angle);
        color = samplePalette(spec.palette, barPhase * 0.25 + pos * 0.5);
        level = (1.0 - depth) + depth * w;
    }
    else if (spec.pattern == "bounce")
    {
        const double cycle = barPhase - std::floor(barPhase);
        const double head = 1.0 - std::abs(2.0 * cycle - 1.0); // 0 -> 1 -> 0
        if (effCount == 2 && spec.palette.size() >= 2)
        {
            const double blend = (effIdx == 0) ? (1.0 - head) : head;
            color = lerpColor(spec.palette[0], spec.palette[1 % spec.palette.size()], cosineSmooth(blend));
            level = (1.0 - depth * 0.35) + (depth * 0.35) * (0.5 + 0.5 * std::abs(2.0 * head - 1.0));
        }
        else
        {
            const double dist = std::abs(pos - head);
            const double gauss = (effCount > 1) ? std::exp(-dist * dist * 14.0 * spread) : 1.0;
            color = samplePalette(spec.palette, head);
            level = (1.0 - depth) + depth * gauss;
        }
    }
    else if (spec.pattern == "chase")
    {
        const long long stepIdx = static_cast<long long>(std::floor(stepPhase));
        const double stepFrac = stepPhase - std::floor(stepPhase);
        constexpr double kEdge = 0.14;
        const double edgeBlend = (stepFrac < kEdge) ? cosineSmooth(stepFrac / kEdge) : 1.0;
        const size_t palSize = spec.palette.size();

        if (effCount == 2 && palSize >= 2)
        {
            const auto wrapIdx = [palSize](long long v) noexcept -> size_t {
                const long long m = static_cast<long long>(palSize);
                return static_cast<size_t>(((v % m) + m) % m);
            };
            const RgbColor curCol = spec.palette[wrapIdx(static_cast<long long>(effIdx) + stepIdx)];
            const RgbColor prevCol = spec.palette[wrapIdx(static_cast<long long>(effIdx) + stepIdx - 1)];
            color = lerpColor(prevCol, curCol, edgeBlend);
            level = 1.0;
        }
        else if (effCount == 2)
        {
            const bool activeNow = ((static_cast<long long>(effIdx) + stepIdx) & 1LL) == 0LL;
            const double curLvl = activeNow ? 1.0 : (1.0 - depth);
            const double prevLvl = (!activeNow) ? 1.0 : (1.0 - depth);
            color = spec.palette.empty() ? RgbColor{ 1.0, 1.0, 1.0 } : spec.palette[0];
            level = lerp(prevLvl, curLvl, edgeBlend);
        }
        else if (spec.groupMode != "single" && palSize >= 2)
        {
            const auto wrapIdx = [palSize](long long v) noexcept -> size_t {
                const long long m = static_cast<long long>(palSize);
                return static_cast<size_t>(((v % m) + m) % m);
            };
            const RgbColor curCol = spec.palette[wrapIdx(static_cast<long long>(effIdx) + stepIdx)];
            const RgbColor prevCol = spec.palette[wrapIdx(static_cast<long long>(effIdx) + stepIdx - 1)];
            color = lerpColor(prevCol, curCol, edgeBlend);

            const long long cntSigned = static_cast<long long>(effCount);
            const size_t headGroup = static_cast<size_t>(((stepIdx % cntSigned) + cntSigned) % cntSigned);
            const size_t prevHead = (headGroup + effCount - 1) % effCount;
            const double curLvl = (effIdx == headGroup) ? 1.0 : (1.0 - depth * 0.35);
            const double prevLvl = (effIdx == prevHead) ? 1.0 : (1.0 - depth * 0.35);
            level = (effCount > 1) ? lerp(prevLvl, curLvl, edgeBlend) : 1.0;
        }
        else if (effCount == 1)
        {
            color = samplePalette(spec.palette, barPhase * 0.25);
            level = (1.0 - depth * 0.4) + (depth * 0.4) * (0.5 + 0.5 * std::sin(2.0 * kPi * stepPhase));
        }
        else
        {
            const double effN = static_cast<double>(effCount);
            const double headPos = std::fmod(stepPhase, effN);
            double dist = static_cast<double>(effIdx) - headPos;
            if (dist > 0.0)
                dist -= effN;
            if (dist < -effN * 0.5)
                dist += effN;
            const double hit = std::exp(-dist * dist * 0.9 * spread);
            color = samplePalette(spec.palette, static_cast<double>(effIdx) / effN + barPhase * 0.5);
            level = (1.0 - depth) + depth * hit;
        }
    }
    else if (spec.pattern == "breathe")
    {
        const double phaseOffset = (spec.groupMode != "single" && effCount > 1) ? (pos * 0.5) : 0.0;
        const double breath = 0.5 - 0.5 * std::cos(2.0 * kPi * (barPhase + phaseOffset));
        color = samplePalette(spec.palette, barPhase * 0.25 + phaseOffset);
        level = (1.0 - depth) + depth * breath;
    }
    else if (spec.pattern == "sparkle")
    {
        const double step = std::floor(stepPhase);
        const double frac = stepPhase - step;
        const uint32_t seed = static_cast<uint32_t>(step * 73856093.0) ^ static_cast<uint32_t>((effIdx + 1) * 19349663);
        const uint32_t hashed = (seed * 2654435761U) & 0xFFFFU;
        const bool lit = (hashed % 100U) < 35U;
        const double env = lit ? std::sin(kPi * frac) : 0.0;
        color = samplePalette(spec.palette, static_cast<double>(hashed % 256U) / 255.0);
        level = (1.0 - depth * 0.85) + (depth * 0.85) * env;
    }

    color = applyColorTuning(color, spec.saturation, spec.warmth);

    st.r = color.r;
    st.g = color.g;
    st.b = color.b;
    st.dimmer = clamp01(spec.intensity * level);
    st.strobe = clamp01(spec.strobe);
    return st;
}

bool SceneEngine::tick(double dtSec, double bpm) noexcept
{
    const double safeDt = std::max(0.0, dtSec);
    const double safeBpm = std::clamp(bpm, 30.0, 260.0);

    bool changed = false;

    if (backlightActive_ && safeDt > 0.0)
    {
        beatPhase_ += (safeBpm / 60.0) * safeDt;
        if (beatPhase_ > 1000000.0)
            beatPhase_ = std::fmod(beatPhase_, 16.0);
    }

    if (tickCrossfadeOnly(safeDt))
        changed = true;

    return changed;
}

bool SceneEngine::tickCrossfadeOnly(double dtSec) noexcept
{
    const double safeDt = std::max(0.0, dtSec);
    bool changed = false;

    if (backlightActive_ && safeDt > 0.0)
    {
        const SceneDef* active = findScene(activeSceneId_);
        if (active && active->backlight.pattern != "static")
            changed = true;
    }

    if (crossfadeT_ < 1.0 && safeDt > 0.0)
    {
        if (crossfadeDurationMs_ <= 0)
            crossfadeT_ = 1.0;
        else
            crossfadeT_ = std::min(1.0, crossfadeT_ + (safeDt * 1000.0) / static_cast<double>(crossfadeDurationMs_));
        changed = true;
    }

    return changed;
}

void SceneEngine::applySingleScene(
    const SceneDef& scene,
    double phase,
    const std::vector<dmx::FixtureConfig>& fixtures,
    std::vector<dmx::FixtureState>& ioStates) const noexcept
{
    size_t parCount = 0;
    for (const auto& fc : fixtures)
    {
        if (fc.layer == dmx::FixtureLayer::Backlight)
            ++parCount;
    }

    size_t parIdx = 0;
    for (size_t i = 0; i < fixtures.size() && i < ioStates.size(); ++i)
    {
        if (fixtures[i].layer == dmx::FixtureLayer::Backlight)
        {
            ioStates[i] = synthesizePar(scene.backlight, phase, parIdx, parCount);
            ++parIdx;
        }
        else if (!frontLock_ && !frontManualOverride_ && scene.front.enabled)
        {
            ioStates[i].cw = scene.front.cw;
            ioStates[i].ww = scene.front.ww;
            ioStates[i].amber = scene.front.amber;
            ioStates[i].dimmer = scene.front.dimmer;
        }
    }
}

void SceneEngine::applyToStates(
    const std::vector<dmx::FixtureConfig>& fixtures,
    std::vector<dmx::FixtureState>& ioStates) const noexcept
{
    if (!backlightActive_)
        return;

    const SceneDef* active = findScene(activeSceneId_);
    if (!active)
        return;

    if (crossfadeT_ >= 1.0)
    {
        applySingleScene(*active, beatPhase_, fixtures, ioStates);
        return;
    }

    std::vector<dmx::FixtureState> fromStates = ioStates;
    if (const SceneDef* prev = findScene(previousSceneId_))
    {
        applySingleScene(*prev, beatPhase_, fixtures, fromStates);
    }
    else if (fadeFromManualValid_ && fadeFromManual_.size() == ioStates.size())
    {
        fromStates = fadeFromManual_;
    }

    std::vector<dmx::FixtureState> toStates = ioStates;
    applySingleScene(*active, beatPhase_, fixtures, toStates);

    const double w = cosineSmooth(crossfadeT_);
    for (size_t i = 0; i < fixtures.size() && i < ioStates.size(); ++i)
    {
        if (fixtures[i].layer == dmx::FixtureLayer::Front && (frontLock_ || frontManualOverride_ || !active->front.enabled))
            continue;

        ioStates[i].r = lerp(fromStates[i].r, toStates[i].r, w);
        ioStates[i].g = lerp(fromStates[i].g, toStates[i].g, w);
        ioStates[i].b = lerp(fromStates[i].b, toStates[i].b, w);
        ioStates[i].cw = lerp(fromStates[i].cw, toStates[i].cw, w);
        ioStates[i].ww = lerp(fromStates[i].ww, toStates[i].ww, w);
        ioStates[i].amber = lerp(fromStates[i].amber, toStates[i].amber, w);
        ioStates[i].dimmer = lerp(fromStates[i].dimmer, toStates[i].dimmer, w);
        ioStates[i].strobe = lerp(fromStates[i].strobe, toStates[i].strobe, w);
    }
}

const SceneDef* SceneEngine::findScene(const std::string& id) const noexcept
{
    for (const auto& s : scenes_)
    {
        if (s.id == id)
            return &s;
    }
    return nullptr;
}

SceneDef* SceneEngine::findSceneMut(const std::string& id) noexcept
{
    for (auto& s : scenes_)
    {
        if (s.id == id)
            return &s;
    }
    return nullptr;
}

const SceneFolderDef* SceneEngine::findFolder(const std::string& id) const noexcept
{
    for (const auto& f : folders_)
    {
        if (f.id == id)
            return &f;
    }
    return nullptr;
}

SceneFolderDef* SceneEngine::findFolderMut(const std::string& id) noexcept
{
    for (auto& f : folders_)
    {
        if (f.id == id)
            return &f;
    }
    return nullptr;
}

void SceneEngine::ensureDefaultFolders()
{
    if (folders_.empty())
    {
        folders_.push_back(SceneFolderDef{ "base_pause", "Basis / Pause", true });
        folders_.push_back(SceneFolderDef{ "song", "StageLight", true });
        folders_.push_back(SceneFolderDef{ "dmxc3_song", "DMXC3 Songs", true });
        folders_.push_back(SceneFolderDef{ "dmxc3", "DMXC3 Effekte", true });
    }
    for (const auto& s : scenes_)
    {
        const std::string fid = mapCategoryToFolderId(s.category);
        if (!findFolder(fid))
        {
            folders_.push_back(SceneFolderDef{ fid, fid, true });
        }
    }
}

std::string SceneEngine::makeUniqueId(const std::string& baseSlug, bool isFolder) const
{
    const std::string base = baseSlug.empty() ? std::string("item") : baseSlug;
    auto exists = [this, isFolder](const std::string& cand) {
        return isFolder ? (findFolder(cand) != nullptr) : (findScene(cand) != nullptr);
    };
    if (!exists(base))
        return base;
    for (int i = 2; i < 10000; ++i)
    {
        const std::string cand = base + "_" + std::to_string(i);
        if (!exists(cand))
            return cand;
    }
    return base + "_x";
}

util::Json SceneEngine::toJson() const
{
    util::Json root = util::Json::object();
    root["activeSceneId"] = activeSceneId_;
    root["backlightSceneActive"] = backlightActive_;
    root["frontLock"] = frontLock_;
    root["crossfadeProgress"] = crossfadeT_;
    root["reloadCount"] = static_cast<int64_t>(reloadCount_);
    root["lastReloadError"] = lastReloadError_;

    util::Json fArr = util::Json::array();
    for (const auto& f : folders_)
    {
        util::Json fObj = util::Json::object();
        fObj["id"] = f.id;
        fObj["name"] = f.name;
        fObj["showInQuickSelect"] = f.showInQuickSelect;
        fArr.pushBack(std::move(fObj));
    }
    root["folders"] = std::move(fArr);

    util::Json arr = util::Json::array();
    for (const auto& s : scenes_)
        arr.pushBack(s.toJson());
    root["list"] = std::move(arr);
    return root;
}

util::Json SceneEngine::toFileJson() const
{
    util::Json doc = util::Json::object();
    doc["version"] = 1;

    util::Json fArr = util::Json::array();
    for (const auto& f : folders_)
    {
        util::Json fObj = util::Json::object();
        fObj["id"] = f.id;
        fObj["name"] = f.name;
        fObj["showInQuickSelect"] = f.showInQuickSelect;
        fArr.pushBack(std::move(fObj));
    }
    doc["folders"] = std::move(fArr);

    util::Json arr = util::Json::array();
    for (const auto& s : scenes_)
        arr.pushBack(s.toJson());
    doc["scenes"] = std::move(arr);
    return doc;
}

util::Json SceneEngine::librarySummaryJson() const
{
    util::Json root = util::Json::object();
    root["type"] = "scene_library";
    root["version"] = 1;
    util::Json arr = util::Json::array();
    for (const auto& s : scenes_)
    {
        util::Json entry = util::Json::object();
        entry["id"] = s.id;
        entry["name"] = s.name;
        entry["category"] = s.category;
        arr.pushBack(std::move(entry));
    }
    root["scenes"] = std::move(arr);
    return root;
}

} // namespace stagelight::engine
