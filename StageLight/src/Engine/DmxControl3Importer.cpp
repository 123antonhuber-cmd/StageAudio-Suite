#include "Engine/DmxControl3Importer.h"
#include "Util/PlatformWin32.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace stagelight::engine
{

namespace
{

std::string toLowerAscii(std::string s)
{
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trimAscii(const std::string& s)
{
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a])))
        ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1])))
        --b;
    return s.substr(a, b - a);
}

std::string unescapeXml(const std::string& s)
{
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '&')
        {
            if (s.compare(i, 4, "&lt;") == 0) { out.push_back('<'); i += 3; continue; }
            if (s.compare(i, 4, "&gt;") == 0) { out.push_back('>'); i += 3; continue; }
            if (s.compare(i, 5, "&amp;") == 0) { out.push_back('&'); i += 4; continue; }
            if (s.compare(i, 6, "&quot;") == 0) { out.push_back('"'); i += 5; continue; }
            if (s.compare(i, 6, "&apos;") == 0) { out.push_back('\''); i += 5; continue; }
        }
        out.push_back(s[i]);
    }
    return out;
}

std::string slugify(const std::string& name)
{
    std::string out;
    bool prevUnderscore = false;
    for (unsigned char ch : name)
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
    return out.empty() ? "scene" : out;
}

std::string base64EncodeBytes(const uint8_t* data, size_t len)
{
    static constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (size_t i = 0; i < len; i += 3)
    {
        const uint32_t b0 = data[i];
        const uint32_t b1 = (i + 1 < len) ? data[i + 1] : 0;
        const uint32_t b2 = (i + 2 < len) ? data[i + 2] : 0;
        const uint32_t triple = (b0 << 16) | (b1 << 8) | b2;
        out.push_back(kAlphabet[(triple >> 18) & 0x3F]);
        out.push_back(kAlphabet[(triple >> 12) & 0x3F]);
        out.push_back((i + 1 < len) ? kAlphabet[(triple >> 6) & 0x3F] : '=');
        out.push_back((i + 2 < len) ? kAlphabet[triple & 0x3F] : '=');
    }
    return out;
}

#ifdef _WIN32
std::wstring encodePowerShellCommandBase64(const std::wstring& script)
{
    std::vector<uint8_t> bytes;
    bytes.reserve(script.size() * 2);
    for (wchar_t wc : script)
    {
        const uint16_t u = static_cast<uint16_t>(wc);
        bytes.push_back(static_cast<uint8_t>(u & 0xFF));
        bytes.push_back(static_cast<uint8_t>((u >> 8) & 0xFF));
    }
    const std::string b64 = base64EncodeBytes(bytes.data(), bytes.size());
    return std::wstring(b64.begin(), b64.end());
}
#endif

std::string extractAttr(const std::string& block, const std::vector<std::string>& keys)
{
    const std::string lower = toLowerAscii(block);
    for (const auto& k : keys)
    {
        const std::string pattern = toLowerAscii(k) + "=";
        size_t pos = 0;
        while ((pos = lower.find(pattern, pos)) != std::string::npos)
        {
            if (pos > 0 && !std::isspace(static_cast<unsigned char>(lower[pos - 1])) && lower[pos - 1] != '<')
            {
                pos += pattern.size();
                continue;
            }
            size_t valStart = pos + pattern.size();
            if (valStart < block.size() && (block[valStart] == '"' || block[valStart] == '\''))
            {
                const char quote = block[valStart];
                ++valStart;
                const size_t valEnd = block.find(quote, valStart);
                if (valEnd != std::string::npos)
                    return trimAscii(unescapeXml(block.substr(valStart, valEnd - valStart)));
            }
            pos += pattern.size();
        }
    }
    return {};
}

std::string extractTagValue(const std::string& block, const std::string& tagName)
{
    const std::string lower = toLowerAscii(block);
    const std::string openTag = "<" + toLowerAscii(tagName);
    const size_t openPos = lower.find(openTag);
    if (openPos == std::string::npos)
        return {};
    const size_t gtPos = block.find('>', openPos);
    if (gtPos == std::string::npos)
        return {};
    const std::string closeTag = "</" + toLowerAscii(tagName) + ">";
    const size_t closePos = lower.find(closeTag, gtPos + 1);
    if (closePos == std::string::npos)
        return {};
    return trimAscii(unescapeXml(block.substr(gtPos + 1, closePos - (gtPos + 1))));
}

double normalizeByteOrUnit(double v) noexcept
{
    if (v > 1.0)
        return std::clamp(v / 255.0, 0.0, 1.0);
    return std::clamp(v, 0.0, 1.0);
}

bool parseColorTuple(const std::string& text, RgbColor& out)
{
    std::string cleaned = text;
    for (char& c : cleaned)
    {
        if (c == ';' || c == ',' || c == '|' || c == '/')
            c = ' ';
    }
    std::istringstream iss(cleaned);
    double r = 0.0, g = 0.0, b = 0.0;
    if (!(iss >> r >> g >> b))
        return false;
    out.r = normalizeByteOrUnit(r);
    out.g = normalizeByteOrUnit(g);
    out.b = normalizeByteOrUnit(b);
    return true;
}

std::vector<RgbColor> extractGenericColors(const std::string& block)
{
    std::vector<RgbColor> colors;
    const std::string lower = toLowerAscii(block);
    size_t pos = 0;
    while ((pos = lower.find("color=", pos)) != std::string::npos)
    {
        const size_t qStart = block.find_first_of("\"'", pos + 6);
        if (qStart != std::string::npos)
        {
            const char q = block[qStart];
            const size_t qEnd = block.find(q, qStart + 1);
            if (qEnd != std::string::npos)
            {
                RgbColor c;
                if (parseColorTuple(block.substr(qStart + 1, qEnd - qStart - 1), c))
                    colors.push_back(c);
                pos = qEnd + 1;
                continue;
            }
        }
        pos += 6;
    }

    const std::string rAttr = extractAttr(block, { "r", "red" });
    const std::string gAttr = extractAttr(block, { "g", "green" });
    const std::string bAttr = extractAttr(block, { "b", "blue" });
    if (!rAttr.empty() && !gAttr.empty() && !bAttr.empty())
    {
        try
        {
            colors.push_back(RgbColor{
                normalizeByteOrUnit(std::stod(rAttr)),
                normalizeByteOrUnit(std::stod(gAttr)),
                normalizeByteOrUnit(std::stod(bAttr))
            });
        }
        catch (...) {}
    }

    const std::string rTag = extractTagValue(block, "Red");
    const std::string gTag = extractTagValue(block, "Green");
    const std::string bTag = extractTagValue(block, "Blue");
    if (!rTag.empty() && !gTag.empty() && !bTag.empty())
    {
        try
        {
            colors.push_back(RgbColor{
                normalizeByteOrUnit(std::stod(rTag)),
                normalizeByteOrUnit(std::stod(gTag)),
                normalizeByteOrUnit(std::stod(bTag))
            });
        }
        catch (...) {}
    }
    return colors;
}

std::vector<std::string> extractElementBlocks(const std::string& xml, const std::vector<std::string>& tagNames)
{
    std::vector<std::string> blocks;
    const std::string lower = toLowerAscii(xml);

    for (const auto& tag : tagNames)
    {
        const std::string openPat = "<" + toLowerAscii(tag);
        const std::string closePat = "</" + toLowerAscii(tag) + ">";
        size_t pos = 0;

        while ((pos = lower.find(openPat, pos)) != std::string::npos)
        {
            const size_t afterName = pos + openPat.size();
            if (afterName < lower.size() &&
                !std::isspace(static_cast<unsigned char>(lower[afterName])) &&
                lower[afterName] != '>' &&
                lower[afterName] != '/')
            {
                pos = afterName;
                continue;
            }

            const size_t gtPos = xml.find('>', afterName);
            if (gtPos == std::string::npos)
                break;

            if (gtPos > 0 && xml[gtPos - 1] == '/')
            {
                blocks.push_back(xml.substr(pos, gtPos - pos + 1));
                pos = gtPos + 1;
            }
            else
            {
                const size_t closePos = lower.find(closePat, gtPos + 1);
                if (closePos == std::string::npos)
                {
                    pos = gtPos + 1;
                }
                else
                {
                    const size_t endPos = closePos + closePat.size();
                    blocks.push_back(xml.substr(pos, endPos - pos));
                    pos = endPos;
                }
            }
        }
    }
    return blocks;
}

// ============================================================================
// DMXControl 3 <ManagedTreeData> Parser
// ============================================================================

struct ManagedTreeBlock
{
    size_t start { 0 };
    size_t end { 0 };
};

// Finds matching </TreeItem> for an opening <TreeItem ...> at openPos, respecting nested TreeItem tags.
bool findMatchingTreeItemEnd(const std::string& xml, size_t openPos, size_t& outEnd)
{
    const size_t firstGt = xml.find('>', openPos);
    if (firstGt == std::string::npos)
        return false;
    if (firstGt > 0 && xml[firstGt - 1] == '/')
    {
        outEnd = firstGt + 1;
        return true;
    }

    int depth = 1;
    size_t pos = firstGt + 1;
    while (pos < xml.size())
    {
        const size_t lt = xml.find('<', pos);
        if (lt == std::string::npos)
            break;

        if (xml.compare(lt, 9, "<TreeItem") == 0)
        {
            const size_t nextChar = lt + 9;
            if (nextChar < xml.size() && (xml[nextChar] == ' ' || xml[nextChar] == '>' || xml[nextChar] == '/'))
            {
                const size_t gt = xml.find('>', lt);
                if (gt == std::string::npos)
                    break;
                if (!(gt > 0 && xml[gt - 1] == '/'))
                    ++depth;
                pos = gt + 1;
                continue;
            }
        }
        else if (xml.compare(lt, 11, "</TreeItem>") == 0)
        {
            --depth;
            if (depth == 0)
            {
                outEnd = lt + 11;
                return true;
            }
            pos = lt + 11;
            continue;
        }
        pos = lt + 1;
    }
    return false;
}

std::vector<ManagedTreeBlock> extractTreeItemsByName(const std::string& xml, const std::string& itemName)
{
    std::vector<ManagedTreeBlock> result;
    const std::string needle = "<TreeItem Name=\"" + itemName + "\"";
    size_t pos = 0;

    while ((pos = xml.find(needle, pos)) != std::string::npos)
    {
        size_t endPos = 0;
        if (!findMatchingTreeItemEnd(xml, pos, endPos))
            break;
        result.push_back(ManagedTreeBlock{ pos, endPos });
        pos = endPos;
    }
    return result;
}

std::string extractManagedAttrValue(const std::string& xml, size_t start, size_t end, const std::string& attrName)
{
    const std::string needle = "<Attribute Name=\"" + attrName + "\"";
    const size_t pos = xml.find(needle, start);
    if (pos == std::string::npos || pos >= end)
        return {};
    const size_t gt = xml.find('>', pos);
    if (gt == std::string::npos || gt >= end)
        return {};
    return extractAttr(xml.substr(pos, gt - pos + 1), { "Value" });
}

void appendUniqueColor(std::vector<RgbColor>& dst, const RgbColor& c)
{
    // Ignore pure black used as DMXControl default background/off state.
    if (c.r < 0.01 && c.g < 0.01 && c.b < 0.01)
        return;

    for (const auto& ex : dst)
    {
        if (std::abs(ex.r - c.r) < 0.03 && std::abs(ex.g - c.g) < 0.03 && std::abs(ex.b - c.b) < 0.03)
            return;
    }
    if (dst.size() < 4)
        dst.push_back(c);
}

std::vector<RgbColor> extractSerializedColors(const std::string& xml, size_t start, size_t end)
{
    std::vector<RgbColor> colors;
    const std::string needle = "<TreeItem Name=\"SerializedColor\">";
    size_t pos = start;
    while ((pos = xml.find(needle, pos)) != std::string::npos && pos < end)
    {
        const size_t close = xml.find("</TreeItem>", pos);
        if (close == std::string::npos || close >= end)
            break;
        const std::string valStr = extractManagedAttrValue(xml, pos, close, "Value");
        if (!valStr.empty())
        {
            try
            {
                const int64_t signedArgb = std::stoll(valStr);
                const uint32_t argb = static_cast<uint32_t>(signedArgb);
                const double r = static_cast<double>((argb >> 16) & 0xFFU) / 255.0;
                const double g = static_cast<double>((argb >> 8) & 0xFFU) / 255.0;
                const double b = static_cast<double>(argb & 0xFFU) / 255.0;
                appendUniqueColor(colors, RgbColor{ r, g, b });
            }
            catch (...) {}
        }
        pos = close + 11;
    }
    return colors;
}

struct DmxcPreset
{
    std::string id;
    std::string name;
    std::vector<RgbColor> colors;
    double dimmer01 { -1.0 };
};

struct DmxcSceneList
{
    std::string id;
    std::string name;
    int fadeMs { 1200 };
    std::vector<RgbColor> directColors;
    std::vector<std::string> presetIds;
    std::vector<std::string> childSceneListIds;
    std::vector<std::string> childGoNames;
};

std::map<std::string, DmxcPreset> parseDmxc3Presets(const std::string& xml)
{
    std::map<std::string, DmxcPreset> map;
    const auto blocks = extractTreeItemsByName(xml, "Preset");
    for (const auto& blk : blocks)
    {
        DmxcPreset p;
        p.id = toLowerAscii(extractManagedAttrValue(xml, blk.start, blk.end, "ID"));
        p.name = extractManagedAttrValue(xml, blk.start, blk.end, "Name");
        if (p.id.empty() || p.name.empty())
            continue;
        p.colors = extractSerializedColors(xml, blk.start, blk.end);

        const size_t dimProp = xml.find("Value=\"DimmerProperty\"", blk.start);
        if (dimProp != std::string::npos && dimProp < blk.end)
        {
            const std::string dimVal = extractManagedAttrValue(xml, dimProp, blk.end, "Value");
            if (!dimVal.empty())
            {
                try
                {
                    const double d = std::stod(dimVal);
                    p.dimmer01 = std::clamp(d / 100.0, 0.0, 1.0);
                }
                catch (...) {}
            }
        }

        map.insert_or_assign(p.id, std::move(p));
    }
    return map;
}

std::vector<DmxcSceneList> parseDmxc3SceneLists(const std::string& xml)
{
    std::vector<DmxcSceneList> lists;
    const auto blocks = extractTreeItemsByName(xml, "SceneList");
    for (const auto& blk : blocks)
    {
        DmxcSceneList sl;
        sl.id = toLowerAscii(extractManagedAttrValue(xml, blk.start, blk.end, "ID"));
        sl.name = extractManagedAttrValue(xml, blk.start, blk.end, "Name");
        if (sl.id.empty() || sl.name.empty())
            continue;

        // DefaultFadeTime
        const size_t fadePos = xml.find("<Attribute Name=\"DefaultFadeTime\"", blk.start);
        if (fadePos != std::string::npos && fadePos < blk.end)
        {
            size_t fadeEnd = blk.end;
            const size_t nextAttr = xml.find("</Attribute>", fadePos);
            if (nextAttr != std::string::npos && nextAttr < blk.end)
                fadeEnd = nextAttr;
            const size_t innerVal = xml.find("<Attribute Name=\"Value\"", fadePos);
            if (innerVal != std::string::npos && innerVal < fadeEnd)
            {
                const std::string valStr = extractManagedAttrValue(xml, innerVal, fadeEnd, "Value");
                if (!valStr.empty())
                {
                    try { sl.fadeMs = std::clamp(static_cast<int>(std::stod(valStr)), 0, 10000); }
                    catch (...) {}
                }
            }
        }

        sl.directColors = extractSerializedColors(xml, blk.start, blk.end);

        // Referenced Presets (<TreeItem Name="Preset"><Attribute Name="ID" ... Value="..." />)
        size_t pPos = blk.start;
        const std::string presetNeedle = "<TreeItem Name=\"Preset\">";
        while ((pPos = xml.find(presetNeedle, pPos)) != std::string::npos && pPos < blk.end)
        {
            const size_t pClose = xml.find("</TreeItem>", pPos);
            if (pClose == std::string::npos || pClose >= blk.end)
                break;
            const std::string refId = toLowerAscii(extractManagedAttrValue(xml, pPos, pClose, "ID"));
            if (!refId.empty())
                sl.presetIds.push_back(refId);
            pPos = pClose + 11;
        }

        // Referenced child SceneLists (Go: <Name> or <TreeItem Name="Scenelist"> / <TreeItem Name="SceneList">)
        const auto childScenes = extractTreeItemsByName(xml.substr(blk.start, blk.end - blk.start), "Scene");
        for (const auto& sc : childScenes)
        {
            const size_t absStart = blk.start + sc.start;
            const size_t absEnd = blk.start + sc.end;
            const std::string scType = extractManagedAttrValue(xml, absStart, absEnd, "SceneType");
            if (scType == "ScenelistType" || scType == "SceneListType")
            {
                const std::string scName = extractManagedAttrValue(xml, absStart, absEnd, "Name");
                if (scName.rfind("Go: ", 0) == 0)
                    sl.childGoNames.push_back(trimAscii(scName.substr(4)));

                for (const char* refTag : { "<TreeItem Name=\"Scenelist\">", "<TreeItem Name=\"SceneList\">" })
                {
                    const size_t rPos = xml.find(refTag, absStart);
                    if (rPos != std::string::npos && rPos < absEnd)
                    {
                        const size_t rClose = xml.find("</TreeItem>", rPos);
                        if (rClose != std::string::npos && rClose < absEnd)
                        {
                            const std::string refId = toLowerAscii(extractManagedAttrValue(xml, rPos, rClose, "ID"));
                            if (!refId.empty())
                                sl.childSceneListIds.push_back(refId);
                        }
                    }
                }
            }
        }

        lists.push_back(std::move(sl));
    }
    return lists;
}

bool shouldSkipDmxcSceneList(const std::string& name)
{
    const std::string low = toLowerAscii(trimAscii(name));
    if (low.rfind("kopie von", 0) == 0) return true;
    if (low.rfind("test ", 0) == 0) return true;
    if (low.rfind("speedmaster", 0) == 0) return true;
    if (low == "front schwarz") return true;
    if (low.rfind("frontlicht ", 0) == 0) return true;
    if (low == "tri alle lumos") return true;
    return false;
}

bool isNumberedSongList(const std::string& name, int& outSongNum)
{
    const std::string t = trimAscii(name);
    if (t.size() >= 3 && std::isdigit(static_cast<unsigned char>(t[0])))
    {
        size_t pos = 0;
        while (pos < t.size() && std::isdigit(static_cast<unsigned char>(t[pos])))
            ++pos;
        if (pos >= 1 && pos <= 2 && pos < t.size() && (t[pos] == ':' || t[pos] == ' '))
        {
            const std::string low = toLowerAscii(t);
            if (low.find("song") != std::string::npos || t[pos] == ':')
            {
                outSongNum = std::atoi(t.substr(0, pos).c_str());
                return true;
            }
        }
    }
    return false;
}

void assignEffectFallbackPalette(const std::string& nameLower, std::vector<RgbColor>& outPalette)
{
    if (!outPalette.empty())
        return;

    if (nameLower.find("regenbogen") != std::string::npos || nameLower.find("360") != std::string::npos)
    {
        outPalette = {
            RgbColor{ 1.0, 0.12, 0.0 },
            RgbColor{ 1.0, 0.82, 0.0 },
            RgbColor{ 0.0, 0.86, 0.35 },
            RgbColor{ 0.12, 0.35, 1.0 }
        };
    }
    else if (nameLower.find("wasser") != std::string::npos)
    {
        outPalette = { RgbColor{ 0.0, 0.27, 1.0 }, RgbColor{ 0.0, 0.82, 1.0 } };
    }
    else if (nameLower.find("lila feuer") != std::string::npos)
    {
        outPalette = { RgbColor{ 0.63, 0.08, 1.0 }, RgbColor{ 1.0, 0.12, 0.55 }, RgbColor{ 1.0, 0.43, 0.0 } };
    }
    else if (nameLower.find("feuer") != std::string::npos)
    {
        outPalette = { RgbColor{ 1.0, 0.16, 0.0 }, RgbColor{ 1.0, 0.59, 0.0 } };
    }
}

void resolveSceneListDetails(
    const DmxcSceneList& sl,
    const std::map<std::string, DmxcPreset>& presets,
    const std::map<std::string, const DmxcSceneList*>& listsById,
    const std::map<std::string, const DmxcSceneList*>& listsByNameLower,
    std::vector<RgbColor>& outPalette,
    std::string& outCombinedHints,
    double& outFrontDimmer,
    int depth,
    std::set<std::string>& visitedIds)
{
    if (depth > 3 || visitedIds.count(sl.id))
        return;
    visitedIds.insert(sl.id);

    outCombinedHints += " " + toLowerAscii(sl.name);

    for (const auto& c : sl.directColors)
        appendUniqueColor(outPalette, c);

    for (const auto& pid : sl.presetIds)
    {
        const auto it = presets.find(pid);
        if (it == presets.end())
            continue;
        const auto& p = it->second;
        outCombinedHints += " " + toLowerAscii(p.name);
        if (toLowerAscii(p.name).find("frontlicht") != std::string::npos && p.dimmer01 >= 0.0)
            outFrontDimmer = std::max(outFrontDimmer, p.dimmer01);

        for (const auto& c : p.colors)
            appendUniqueColor(outPalette, c);
    }

    for (const auto& cid : sl.childSceneListIds)
    {
        if (const auto it = listsById.find(cid); it != listsById.end())
        {
            resolveSceneListDetails(
                *it->second, presets, listsById, listsByNameLower,
                outPalette, outCombinedHints, outFrontDimmer, depth + 1, visitedIds);
        }
    }

    for (const auto& cname : sl.childGoNames)
    {
        if (const auto it = listsByNameLower.find(toLowerAscii(cname)); it != listsByNameLower.end())
        {
            resolveSceneListDetails(
                *it->second, presets, listsById, listsByNameLower,
                outPalette, outCombinedHints, outFrontDimmer, depth + 1, visitedIds);
        }
    }

    assignEffectFallbackPalette(toLowerAscii(sl.name), outPalette);
}

void inferPatternAndDivider(
    const std::string& hintsLower,
    size_t paletteSize,
    std::string& outPattern,
    std::string& outDivider)
{
    if (hintsLower.find("chase") != std::string::npos || hintsLower.find("lauflicht") != std::string::npos)
    {
        outPattern = "chase";
        outDivider = (hintsLower.find("16") != std::string::npos) ? "1/8" : "1/4";
    }
    else if (hintsLower.find("feuer") != std::string::npos)
    {
        outPattern = "sparkle";
        outDivider = "1/8";
    }
    else if (hintsLower.find("wasser") != std::string::npos || hintsLower.find("matrix") != std::string::npos)
    {
        outPattern = "wave";
        outDivider = "1/8";
    }
    else if (hintsLower.find("regenbogen") != std::string::npos || hintsLower.find("360") != std::string::npos)
    {
        outPattern = "wave";
        if (hintsLower.find("langsam") != std::string::npos)
            outDivider = "1/16";
        else if (hintsLower.find("schnell") != std::string::npos)
            outDivider = "1/4";
        else
            outDivider = "1/8";
    }
    else if (hintsLower.find("fade") != std::string::npos || hintsLower.find("wechsel") != std::string::npos)
    {
        outPattern = "breathe";
        outDivider = (hintsLower.find("16") != std::string::npos || hintsLower.find("langsam") != std::string::npos)
            ? "1/16"
            : "1/8";
    }
    else if (hintsLower.find("statisch") != std::string::npos)
    {
        outPattern = "static";
        outDivider = "1/8";
    }
    else if (hintsLower.find("><") != std::string::npos || hintsLower.find("<>") != std::string::npos)
    {
        outPattern = "bounce";
        outDivider = "1/8";
    }
    else
    {
        outPattern = (paletteSize > 1) ? "wave" : "static";
        outDivider = "1/8";
    }
}

bool readFileString(const std::filesystem::path& p, std::string& out)
{
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs)
        return false;
    std::ostringstream ss;
    ss << ifs.rdbuf();
    out = ss.str();
    return true;
}

} // namespace

bool DmxControl3Importer::importManagedTreeProject(
    const std::string& presetsXml,
    const std::string& sceneListsXml,
    std::vector<SceneDef>& outScenes,
    std::string* errOut)
{
    const auto presets = parseDmxc3Presets(presetsXml);
    const auto lists = parseDmxc3SceneLists(sceneListsXml);

    std::map<std::string, const DmxcSceneList*> listsById;
    std::map<std::string, const DmxcSceneList*> listsByNameLower;
    for (const auto& sl : lists)
    {
        listsById.insert_or_assign(sl.id, &sl);
        listsByNameLower.insert_or_assign(toLowerAscii(trimAscii(sl.name)), &sl);
    }

    std::set<std::string> usedIds;
    for (const auto& s : outScenes)
        usedIds.insert(s.id);

    struct RankedScene
    {
        bool isSong { false };
        int songNum { 9999 };
        SceneDef scene;
    };
    std::vector<RankedScene> imported;

    for (const auto& sl : lists)
    {
        if (shouldSkipDmxcSceneList(sl.name))
            continue;

        std::vector<RgbColor> palette;
        std::string hints;
        double frontDimmer = -1.0;
        std::set<std::string> visited;

        resolveSceneListDetails(
            sl, presets, listsById, listsByNameLower,
            palette, hints, frontDimmer, 0, visited);

        if (palette.empty())
            continue;

        std::string pattern;
        std::string divider;
        inferPatternAndDivider(hints, palette.size(), pattern, divider);

        int songNum = 9999;
        const bool isSong = isNumberedSongList(sl.name, songNum);

        std::string baseId = "dmxc3_" + slugify(sl.name);
        std::string uniqueId = baseId;
        int suffix = 2;
        while (usedIds.count(uniqueId))
            uniqueId = baseId + "_" + std::to_string(suffix++);
        usedIds.insert(uniqueId);

        SceneDef s;
        s.id = uniqueId;
        s.name = trimAscii(sl.name);
        s.category = isSong ? "dmxc3_song" : "dmxc3";
        s.fadeInMs = sl.fadeMs;
        if (frontDimmer >= 0.0)
        {
            s.front.enabled = true;
            s.front.cw = 0.25;
            s.front.ww = 1.0;
            s.front.amber = 0.35;
            s.front.dimmer = frontDimmer;
        }
        else
        {
            s.front.enabled = false;
        }

        s.backlight.palette = std::move(palette);
        s.backlight.pattern = pattern;
        s.backlight.tempoDivider = divider;
        s.backlight.intensity = 0.85;
        s.backlight.depth = 0.75;

        imported.push_back(RankedScene{ isSong, songNum, std::move(s) });
    }

    // Also import named color Presets if SceneLists was empty
    if (imported.empty() && !presets.empty())
    {
        for (const auto& [_, p] : presets)
        {
            if (p.colors.empty())
                continue;
            std::string baseId = "dmxc3_" + slugify(p.name);
            std::string uniqueId = baseId;
            int suffix = 2;
            while (usedIds.count(uniqueId))
                uniqueId = baseId + "_" + std::to_string(suffix++);
            usedIds.insert(uniqueId);

            SceneDef s;
            s.id = uniqueId;
            s.name = trimAscii(p.name);
            s.category = "dmxc3";
            s.fadeInMs = 1000;
            s.front.enabled = false;
            s.backlight.palette = p.colors;
            s.backlight.pattern = (p.colors.size() > 1) ? "wave" : "static";
            s.backlight.tempoDivider = "1/8";
            s.backlight.intensity = 0.85;
            imported.push_back(RankedScene{ false, 9999, std::move(s) });
        }
    }

    if (imported.empty())
    {
        if (errOut)
            *errOut = "Keine RGB-Szenenlisten oder Farb-Presets in der DMXControl-3-Projektdatei gefunden";
        return false;
    }

    std::stable_sort(imported.begin(), imported.end(), [](const RankedScene& a, const RankedScene& b) {
        if (a.isSong != b.isSong)
            return a.isSong > b.isSong;
        if (a.isSong && a.songNum != b.songNum)
            return a.songNum < b.songNum;
        return toLowerAscii(a.scene.name) < toLowerAscii(b.scene.name);
    });

    for (auto& r : imported)
        outScenes.push_back(std::move(r.scene));

    return true;
}

bool DmxControl3Importer::importFromXml(
    const std::string& xmlText,
    std::vector<SceneDef>& outScenes,
    std::string* errOut)
{
    if (xmlText.empty())
    {
        if (errOut)
            *errOut = "Leere XML-Eingabe";
        return false;
    }

    if (xmlText.find("<ManagedTreeData") != std::string::npos)
    {
        const bool isPresetsOnly = xmlText.find("<TreeItem Name=\"Presets\">") != std::string::npos;
        return importManagedTreeProject(
            isPresetsOnly ? xmlText : std::string{},
            isPresetsOnly ? std::string{} : xmlText,
            outScenes,
            errOut);
    }

    const auto blocks = extractElementBlocks(xmlText, { "Cue", "Scene", "SceneList" });
    if (blocks.empty())
    {
        if (errOut)
            *errOut = "Keine <Cue>, <Scene>, <SceneList> oder <ManagedTreeData> Elemente im XML gefunden";
        return false;
    }

    std::set<std::string> usedIds;
    for (const auto& s : outScenes)
        usedIds.insert(s.id);

    int importedCount = 0;
    for (const auto& block : blocks)
    {
        std::string name = extractAttr(block, { "Name", "Caption", "Title" });
        if (name.empty())
            name = extractTagValue(block, "Name");
        if (name.empty())
            name = extractTagValue(block, "Caption");
        if (name.empty())
            continue;

        std::vector<RgbColor> palette = extractGenericColors(block);
        if (palette.empty())
            continue;

        std::string baseId = "dmxc3_" + slugify(name);
        std::string uniqueId = baseId;
        int suffix = 2;
        while (usedIds.count(uniqueId))
            uniqueId = baseId + "_" + std::to_string(suffix++);
        usedIds.insert(uniqueId);

        int fadeMs = 600;
        std::string fadeStr = extractAttr(block, { "FadeTime", "FadeIn", "FadeInMs" });
        if (fadeStr.empty())
            fadeStr = extractTagValue(block, "FadeTime");
        if (!fadeStr.empty())
        {
            try
            {
                const double val = std::stod(fadeStr);
                fadeMs = (val <= 30.0) ? static_cast<int>(val * 1000.0) : static_cast<int>(val);
                fadeMs = std::clamp(fadeMs, 0, 10000);
            }
            catch (...) {}
        }

        SceneDef s;
        s.id = uniqueId;
        s.name = name;
        s.category = "dmxc3";
        s.fadeInMs = fadeMs;
        s.front.enabled = false;
        s.backlight.palette = std::move(palette);
        s.backlight.pattern = (s.backlight.palette.size() > 1) ? "wave" : "static";
        s.backlight.tempoDivider = "1/8";
        s.backlight.intensity = 0.85;

        outScenes.push_back(std::move(s));
        ++importedCount;
    }

    if (importedCount == 0)
    {
        if (errOut)
            *errOut = "Keine importierbaren RGB-Szenen im DMXControl-3-XML gefunden";
        return false;
    }
    return true;
}

bool DmxControl3Importer::importFromFile(
    const std::filesystem::path& filePath,
    std::vector<SceneDef>& outScenes,
    std::string* errOut)
{
    if (!std::filesystem::exists(filePath))
    {
        if (errOut)
            *errOut = "Datei nicht gefunden: " + filePath.string();
        return false;
    }

    const std::string ext = toLowerAscii(filePath.extension().string());
    if (ext == ".xml")
    {
        std::string xml;
        if (!readFileString(filePath, xml))
        {
            if (errOut)
                *errOut = "XML-Datei konnte nicht geoeffnet werden";
            return false;
        }
        return importFromXml(xml, outScenes, errOut);
    }

    if (ext == ".zip")
    {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        const std::filesystem::path tempDir =
            std::filesystem::temp_directory_path() / ("stagelight_dmxc3_" + std::to_string(stamp));
        std::error_code ec;
        std::filesystem::create_directories(tempDir, ec);

#ifdef _WIN32
        auto escapePsSingle = [](const std::wstring& w) {
            std::wstring out;
            for (wchar_t c : w)
            {
                if (c == L'\'')
                    out += L"''";
                else
                    out.push_back(c);
            }
            return out;
        };

        const std::wstring psScript =
            L"Add-Type -AssemblyName System.IO.Compression.FileSystem; "
            L"[System.IO.Compression.ZipFile]::ExtractToDirectory('" +
            escapePsSingle(filePath.wstring()) + L"', '" +
            escapePsSingle(tempDir.wstring()) + L"')";

        std::wstring cmd =
            L"powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -EncodedCommand " +
            encodePowerShellCommandBase64(psScript);

        STARTUPINFOW si {};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi {};

        BOOL started = CreateProcessW(
            nullptr,
            cmd.data(),
            nullptr,
            nullptr,
            FALSE,
            CREATE_NO_WINDOW,
            nullptr,
            nullptr,
            &si,
            &pi);

        if (!started)
        {
            std::filesystem::remove_all(tempDir, ec);
            if (errOut)
                *errOut = "PowerShell ZIP-Extraktion konnte nicht gestartet werden";
            return false;
        }

        WaitForSingleObject(pi.hProcess, 20000);
        DWORD exitCode = 1;
        GetExitCodeProcess(pi.hProcess, &exitCode);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);

        if (exitCode != 0)
        {
            std::filesystem::remove_all(tempDir, ec);
            if (errOut)
                *errOut = "ZIP-Archiv konnte nicht entpackt werden (ExitCode " + std::to_string(exitCode) + ")";
            return false;
        }
#else
        const std::string zipStr = filePath.string();
        const std::string dstStr = tempDir.string();
        const pid_t pid = ::fork();
        if (pid < 0)
        {
            std::filesystem::remove_all(tempDir, ec);
            if (errOut)
                *errOut = "fork() fuer ZIP-Extraktion fehlgeschlagen";
            return false;
        }
        if (pid == 0)
        {
            ::execlp("unzip", "unzip", "-q", "-o", zipStr.c_str(), "-d", dstStr.c_str(), static_cast<char*>(nullptr));
            ::_exit(127);
        }
        int status = 0;
        if (::waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
        {
            const int exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
            std::filesystem::remove_all(tempDir, ec);
            if (errOut)
                *errOut = "ZIP-Archiv konnte nicht mit 'unzip' entpackt werden (ExitCode " + std::to_string(exitCode) + ")";
            return false;
        }
#endif

        const std::filesystem::path presetsPath = tempDir / "Config" / "Presets.xml";
        const std::filesystem::path sceneListsPath = tempDir / "Config" / "SceneLists.xml";
        if (std::filesystem::exists(presetsPath) || std::filesystem::exists(sceneListsPath))
        {
            std::string presetsXml;
            std::string sceneListsXml;
            readFileString(presetsPath, presetsXml);
            readFileString(sceneListsPath, sceneListsXml);
            const bool ok = importManagedTreeProject(presetsXml, sceneListsXml, outScenes, errOut);
            std::filesystem::remove_all(tempDir, ec);
            return ok;
        }

        const size_t initialSize = outScenes.size();
        for (const auto& entry : std::filesystem::recursive_directory_iterator(tempDir, ec))
        {
            if (entry.is_regular_file() && toLowerAscii(entry.path().extension().string()) == ".xml")
            {
                std::string xml;
                if (readFileString(entry.path(), xml))
                    importFromXml(xml, outScenes, nullptr);
            }
        }

        std::filesystem::remove_all(tempDir, ec);

        if (outScenes.size() == initialSize)
        {
            if (errOut)
                *errOut = "Keine RGB-Szenen in den XML-Dateien des ZIP-Archivs gefunden";
            return false;
        }
        return true;
    }

    if (errOut)
        *errOut = "Nur .xml oder .zip Dateien werden fuer den DMXControl-3-Import unterstuetzt";
    return false;
}

} // namespace stagelight::engine
