#pragma once

#include "Engine/SceneEngine.h"

#include <filesystem>
#include <string>
#include <vector>

namespace stagelight::engine
{

class DmxControl3Importer
{
public:
    static bool importFromXml(
        const std::string& xmlText,
        std::vector<SceneDef>& outScenes,
        std::string* errOut = nullptr);

    static bool importManagedTreeProject(
        const std::string& presetsXml,
        const std::string& sceneListsXml,
        std::vector<SceneDef>& outScenes,
        std::string* errOut = nullptr);

    static bool importFromFile(
        const std::filesystem::path& filePath,
        std::vector<SceneDef>& outScenes,
        std::string* errOut = nullptr);
};

} // namespace stagelight::engine
