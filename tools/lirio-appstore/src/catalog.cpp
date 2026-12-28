// SPDX-License-Identifier: BSD-3-Clause

#include "catalog.h"
#include "util.h"

#include "base/paths.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <unordered_set>
#include <sys/stat.h>
#include <zlib.h>

namespace fs = std::filesystem;

namespace store {
namespace {

std::string decodeEntities(std::string_view text);

std::string lower(std::string_view text)
{
    std::string result(text);
    std::transform(result.begin(), result.end(), result.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    return result;
}

// Builds a prioritized list of AppStream xml:lang codes from OS locale env vars
// (e.g. pt_BR.UTF-8 -> ["pt_br", "pt-br", "pt"]).
std::vector<std::string> preferredLanguages()
{
    std::vector<std::string> raw;
    auto pushList = [&raw](const char* value) {
        if (!value || !*value)
            return;
        std::string_view sv(value);
        size_t start = 0;
        while (start <= sv.size()) {
            const size_t colon = sv.find(':', start);
            const std::string_view part =
                sv.substr(start, colon == std::string_view::npos ? std::string_view::npos
                                                                 : colon - start);
            if (!part.empty())
                raw.emplace_back(part);
            if (colon == std::string_view::npos)
                break;
            start = colon + 1;
        }
    };

    pushList(std::getenv("LANGUAGE"));
    if (const char* lcAll = std::getenv("LC_ALL"); lcAll && *lcAll)
        raw.emplace_back(lcAll);
    else if (const char* lcMsg = std::getenv("LC_MESSAGES"); lcMsg && *lcMsg)
        raw.emplace_back(lcMsg);
    else if (const char* lang = std::getenv("LANG"); lang && *lang)
        raw.emplace_back(lang);

    std::vector<std::string> out;
    auto addUnique = [&out](std::string code) {
        if (code.empty() || code == "c" || code == "posix")
            return;
        if (std::find(out.begin(), out.end(), code) == out.end())
            out.push_back(std::move(code));
    };

    for (std::string loc : raw) {
        if (const size_t dot = loc.find('.'); dot != std::string::npos)
            loc.erase(dot);
        if (const size_t at = loc.find('@'); at != std::string::npos)
            loc.erase(at);
        loc = lower(loc);
        if (loc.empty() || loc == "c" || loc == "posix")
            continue;

        addUnique(loc);
        std::string hyphen = loc;
        std::replace(hyphen.begin(), hyphen.end(), '_', '-');
        addUnique(hyphen);
        std::string under = loc;
        std::replace(under.begin(), under.end(), '-', '_');
        addUnique(under);

        const size_t sep = under.find('_');
        if (sep != std::string::npos)
            addUnique(under.substr(0, sep));
    }
    return out;
}

std::string extractXmlLang(std::string_view attrs)
{
    size_t pos = attrs.find("xml:lang=");
    if (pos == std::string_view::npos)
        return {};
    pos += 9;
    if (pos >= attrs.size())
        return {};
    const char quote = attrs[pos];
    if (quote != '"' && quote != '\'')
        return {};
    ++pos;
    const size_t end = attrs.find(quote, pos);
    if (end == std::string_view::npos)
        return {};
    return lower(attrs.substr(pos, end - pos));
}

int langRank(const std::string& lang, const std::vector<std::string>& preferred)
{
    if (lang.empty())
        return -1;
    for (size_t i = 0; i < preferred.size(); ++i) {
        if (preferred[i] == lang)
            return int(i);
    }
    return -1;
}

struct SkipRange
{
    size_t start = std::string_view::npos;
    size_t end = std::string_view::npos;

    bool contains(size_t pos) const
    {
        return start != std::string_view::npos && pos >= start && pos < end;
    }
};

SkipRange findBlockRange(std::string_view block, std::string_view tag)
{
    const std::string open = "<" + std::string(tag);
    const std::string close = "</" + std::string(tag) + ">";
    const size_t start = block.find(open);
    if (start == std::string_view::npos)
        return {};
    const size_t after = start + open.size();
    if (after < block.size() && block[after] != '>' && block[after] != ' ' && block[after] != '\t')
        return {};
    const size_t end = block.find(close, after);
    if (end == std::string_view::npos)
        return {start, block.size()};
    return {start, end + close.size()};
}

std::string plainTag(std::string_view block, std::string_view tag)
{
    const std::string open = "<" + std::string(tag) + ">";
    const std::string close = "</" + std::string(tag) + ">";
    const size_t start = block.find(open);
    if (start == std::string_view::npos)
        return {};
    const size_t from = start + open.size();
    const size_t end = block.find(close, from);
    if (end == std::string_view::npos)
        return {};
    return decodeEntities(block.substr(from, end - from));
}

// Finds <tag xml:lang="..."> matching the OS preferred languages, falling back
// to untagged <tag>. Skips up to two excluded sub-blocks (e.g. <releases>, <developer>).
std::string localizedTag(std::string_view block, std::string_view tag,
                         const std::vector<std::string>& preferred,
                         SkipRange skip1 = {}, SkipRange skip2 = {})
{
    const std::string prefix = "<" + std::string(tag);
    const std::string close = "</" + std::string(tag) + ">";
    std::string fallback;
    std::string best;
    int bestRank = 100000;

    size_t pos = 0;
    while ((pos = block.find(prefix, pos)) != std::string_view::npos) {
        if (skip1.contains(pos)) {
            pos = skip1.end;
            continue;
        }
        if (skip2.contains(pos)) {
            pos = skip2.end;
            continue;
        }
        const size_t after = pos + prefix.size();
        if (after >= block.size())
            break;
        const char next = block[after];
        if (next != '>' && next != ' ' && next != '\t' && next != '\n') {
            pos = after;
            continue;
        }
        const size_t openEnd = block.find('>', after);
        if (openEnd == std::string_view::npos)
            break;
        const size_t closePos = block.find(close, openEnd + 1);
        if (closePos == std::string_view::npos)
            break;

        const std::string_view attrs = block.substr(after, openEnd - after);
        const std::string lang = extractXmlLang(attrs);
        const std::string_view body = block.substr(openEnd + 1, closePos - openEnd - 1);

        if (lang.empty()) {
            if (fallback.empty())
                fallback = decodeEntities(body);
        } else {
            const int rank = langRank(lang, preferred);
            if (rank >= 0 && rank < bestRank) {
                bestRank = rank;
                best = decodeEntities(body);
                if (bestRank == 0)
                    return best;
            }
        }
        pos = closePos + close.size();
    }
    return !best.empty() ? best : fallback;
}

std::string decodeEntities(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '&') {
            out += text[i];
            continue;
        }
        const size_t end = text.find(';', i + 1);
        if (end == std::string_view::npos || end - i > 12) {
            out += text[i];
            continue;
        }
        const std::string_view entity = text.substr(i + 1, end - i - 1);
        if (entity == "amp")
            out += '&';
        else if (entity == "lt")
            out += '<';
        else if (entity == "gt")
            out += '>';
        else if (entity == "quot")
            out += '"';
        else if (entity == "apos")
            out += '\'';
        else if (!entity.empty() && entity[0] == '#') {
            unsigned long code = 0;
            try {
                if (entity.size() > 1 && (entity[1] == 'x' || entity[1] == 'X'))
                    code = std::stoul(std::string(entity.substr(2)), nullptr, 16);
                else
                    code = std::stoul(std::string(entity.substr(1)), nullptr, 10);
            } catch (...) {
                code = 0;
            }
            if ((code >= 0xD800 && code <= 0xDFFF) || (i + end - i + 1 < text.size() && false)) {
                // Reject UTF-16 surrogates
                code = 0;
            }
            if (code >= 0x20 && code < 0x110000 && !(code >= 0xD800 && code <= 0xDFFF)) {
                if (code < 0x80) {
                    out += char(code);
                } else if (code < 0x800) {
                    out += char(0xC0 | (code >> 6));
                    out += char(0x80 | (code & 0x3F));
                } else if (code < 0x10000) {
                    out += char(0xE0 | (code >> 12));
                    out += char(0x80 | ((code >> 6) & 0x3F));
                    out += char(0x80 | (code & 0x3F));
                } else {
                    out += char(0xF0 | (code >> 18));
                    out += char(0x80 | ((code >> 12) & 0x3F));
                    out += char(0x80 | ((code >> 6) & 0x3F));
                    out += char(0x80 | (code & 0x3F));
                }
            }
        } else {
            out += text.substr(i, end - i + 1);
        }
        i = end;
    }
    return out;
}

std::vector<std::string> allPlainTags(std::string_view block, std::string_view tag)
{
    std::vector<std::string> values;
    const std::string open = "<" + std::string(tag) + ">";
    const std::string close = "</" + std::string(tag) + ">";
    size_t pos = 0;
    while ((pos = block.find(open, pos)) != std::string_view::npos) {
        const size_t from = pos + open.size();
        const size_t end = block.find(close, from);
        if (end == std::string_view::npos)
            break;
        values.push_back(decodeEntities(block.substr(from, end - from)));
        pos = end + close.size();
    }
    return values;
}

std::string collapseSpace(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    bool pending = false;
    for (char c : text) {
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            pending = !out.empty();
            continue;
        }
        if (pending) {
            out += ' ';
            pending = false;
        }
        out += c;
    }
    return out;
}

std::string stripTags(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    bool inTag = false;
    for (char c : text) {
        if (c == '<')
            inTag = true;
        else if (c == '>')
            inTag = false;
        else if (!inTag)
            out += c;
    }
    return out;
}

std::vector<std::string> parseDescriptionBody(std::string_view inner,
                                              const std::vector<std::string>& preferred,
                                              bool allowInnerLangFilter)
{
    std::vector<std::string> fallback;
    std::vector<std::string> localized;
    int bestRank = 100000;

    size_t pos = 0;
    while (pos < inner.size()) {
        const size_t pPos = inner.find("<p", pos);
        const size_t liPos = inner.find("<li", pos);
        if (pPos == std::string_view::npos && liPos == std::string_view::npos)
            break;
        const bool isBullet = liPos < pPos;
        const size_t at = isBullet ? liPos : pPos;
        const size_t tagLen = isBullet ? 3 : 2;
        if (at + tagLen >= inner.size())
            break;
        const char next = inner[at + tagLen];
        if (next != '>' && next != ' ' && next != '\t' && next != '\n') {
            pos = at + tagLen;
            continue;
        }
        const size_t openEnd = inner.find('>', at + tagLen);
        if (openEnd == std::string_view::npos)
            break;
        const std::string_view close = isBullet ? "</li>" : "</p>";
        const size_t bodyEnd = inner.find(close, openEnd + 1);
        if (bodyEnd == std::string_view::npos)
            break;

        const std::string_view attrs = inner.substr(at + tagLen, openEnd - (at + tagLen));
        const std::string lang = extractXmlLang(attrs);
        std::string text =
            collapseSpace(decodeEntities(stripTags(inner.substr(openEnd + 1, bodyEnd - openEnd - 1))));
        if (!text.empty()) {
            if (isBullet)
                text = "• " + text;
            if (!allowInnerLangFilter || lang.empty()) {
                fallback.push_back(std::move(text));
            } else {
                const int rank = langRank(lang, preferred);
                if (rank >= 0) {
                    if (rank < bestRank) {
                        bestRank = rank;
                        localized.clear();
                    }
                    if (rank == bestRank)
                        localized.push_back(std::move(text));
                }
            }
        }
        pos = bodyEnd + close.size();
    }
    return !localized.empty() ? localized : fallback;
}

// The paragraphs and bullet items of <description>, preferring the OS language
// and ignoring <description> blocks inside <releases>.
std::vector<std::string> descriptionParagraphs(std::string_view block,
                                             const std::vector<std::string>& preferred,
                                             SkipRange releases)
{
    std::string_view fallbackInner;
    std::string_view bestInner;
    int bestRank = 100000;

    size_t pos = 0;
    while ((pos = block.find("<description", pos)) != std::string_view::npos) {
        if (releases.contains(pos)) {
            pos = releases.end;
            continue;
        }
        const size_t after = pos + 12;
        if (after >= block.size())
            break;
        const char next = block[after];
        if (next != '>' && next != ' ' && next != '\t' && next != '\n') {
            pos = after;
            continue;
        }
        const size_t openEnd = block.find('>', after);
        if (openEnd == std::string_view::npos)
            break;
        const size_t closePos = block.find("</description>", openEnd + 1);
        if (closePos == std::string_view::npos)
            break;

        const std::string_view attrs = block.substr(after, openEnd - after);
        const std::string lang = extractXmlLang(attrs);
        const std::string_view inner = block.substr(openEnd + 1, closePos - openEnd - 1);

        if (lang.empty()) {
            if (fallbackInner.empty())
                fallbackInner = inner;
        } else {
            const int rank = langRank(lang, preferred);
            if (rank >= 0 && rank < bestRank) {
                bestRank = rank;
                bestInner = inner;
                if (bestRank == 0)
                    break;
            }
        }
        pos = closePos + 14;
    }

    if (!bestInner.empty())
        return parseDescriptionBody(bestInner, preferred, false);
    if (!fallbackInner.empty())
        return parseDescriptionBody(fallbackInner, preferred, true);
    return {};
}

std::string readFile(const std::string& path)
{
    if (path.size() > 3 && path.compare(path.size() - 3, 3, ".gz") == 0) {
        gzFile file = gzopen(path.c_str(), "rb");
        if (!file)
            return {};
        std::string out;
        char buffer[1 << 16];
        int count = 0;
        size_t total = 0;
        const size_t maxCap = 64 * 1024 * 1024; // 64 MiB cap
        while ((count = gzread(file, buffer, sizeof(buffer))) > 0) {
            if (count < 0) {
                gzclose(file);
                return {};
            }
            total += size_t(count);
            if (total > maxCap) {
                gzclose(file);
                return {};
            }
            out.append(buffer, size_t(count));
        }
        if (count < 0) {
            gzclose(file);
            return {};
        }
        gzclose(file);
        return out;
    }
    std::ifstream file(path, std::ios::binary);
    if (!file)
        return {};
    std::string out((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    return out;
}

std::optional<std::string> newestAppstream(std::string* remoteOut)
{
    struct Found
    {
        std::string path;
        std::string remote;
        std::time_t time = 0;
    };
    std::vector<Found> found;

    const std::vector<std::string> roots{
        "/var/lib/flatpak/appstream",
        util::dataHome() + "/flatpak/appstream",
    };

    std::error_code error;
    for (const std::string& root : roots) {
        if (!fs::is_directory(root, error))
            continue;
        for (const auto& remote : fs::directory_iterator(root, error)) {
            if (!remote.is_directory())
                continue;
            for (const auto& arch : fs::directory_iterator(remote.path(), error)) {
                if (!arch.is_directory())
                    continue;
                for (const auto& entry : fs::directory_iterator(arch.path(), error)) {
                    if (!entry.is_directory())
                        continue;
                    for (const char* name : {"appstream.xml", "appstream.xml.gz"}) {
                        const fs::path file = entry.path() / name;
                        if (!fs::is_regular_file(file, error))
                            continue;
                        struct stat info {};
                        if (stat(file.c_str(), &info) != 0)
                            continue;
                        found.push_back({file.string(), remote.path().filename().string(),
                                         info.st_mtime});
                    }
                }
            }
        }
    }

    if (found.empty())
        return std::nullopt;

    std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) {
        const bool aFlathub = a.remote == "flathub";
        const bool bFlathub = b.remote == "flathub";
        if (aFlathub != bFlathub)
            return aFlathub;
        return a.time > b.time;
    });

    if (remoteOut)
        *remoteOut = found.front().remote;
    return found.front().path;
}

} // namespace

bool AppEntry::hasCategory(std::string_view needle) const
{
    const std::string wanted = lower(needle);
    for (const std::string& category : categories) {
        if (lower(category).find(wanted) != std::string::npos)
            return true;
    }
    return false;
}

Catalog Catalog::load()
{
    Catalog catalog;
    std::string remote;
    const std::optional<std::string> path = newestAppstream(&remote);
    if (!path)
        return catalog;

    const std::string xml = readFile(*path);
    if (xml.empty())
        return catalog;

    catalog.source = *path;
    const std::vector<std::string> preferred = preferredLanguages();
    std::unordered_set<std::string> seenIds;
    catalog.apps.reserve(2048);

    size_t pos = 0;
    while ((pos = xml.find("<component", pos)) != std::string::npos) {
        const size_t tagEnd = xml.find('>', pos);
        if (tagEnd == std::string::npos)
            break;
        const size_t end = xml.find("</component>", tagEnd);
        if (end == std::string::npos)
            break;

        const std::string_view tag(xml.data() + pos, tagEnd - pos);
        const std::string_view block(xml.data() + tagEnd + 1, end - tagEnd - 1);
        pos = end + 12;

        // Older entries say type="desktop"; the catalogue treats both alike.
        if (tag.find("type=\"desktop-application\"") == std::string_view::npos
            && tag.find("type=\"desktop\"") == std::string_view::npos)
            continue;

        std::string id = plainTag(block, "id");
        if (id.empty() || !util::isValidAppId(id))
            continue;
        // Skip the debug and locale companions that share an application id's look.
        if (id.find(".Debug") != std::string::npos || id.find(".Locale") != std::string::npos)
            continue;
        if (!seenIds.insert(id).second)
            continue;

        const SkipRange releases = findBlockRange(block, "releases");
        const SkipRange developerBlock = findBlockRange(block, "developer");

        AppEntry entry;
        entry.id = std::move(id);
        entry.name = localizedTag(block, "name", preferred, releases, developerBlock);
        if (entry.name.empty())
            continue;
        entry.summary = localizedTag(block, "summary", preferred, releases, developerBlock);
        entry.developer = localizedTag(block, "developer_name", preferred, releases);
        if (entry.developer.empty() && developerBlock.start != std::string_view::npos) {
            const std::string_view devView =
                block.substr(developerBlock.start, developerBlock.end - developerBlock.start);
            entry.developer = localizedTag(devView, "name", preferred);
        }
        entry.license = plainTag(block, "project_license");
        entry.categories = allPlainTags(block, "category");
        entry.description = descriptionParagraphs(block, preferred, releases);
        entry.nameLower = lower(entry.name);
        entry.searchText = entry.nameLower + " " + lower(entry.id) + " " + lower(entry.summary);

        catalog.apps.push_back(std::move(entry));
    }

    std::sort(catalog.apps.begin(), catalog.apps.end(), [](const AppEntry& a, const AppEntry& b) {
        return a.nameLower < b.nameLower;
    });
    catalog.rebuildIndex();

    catalog.loaded = true;
    return catalog;
}

void Catalog::rebuildIndex()
{
    m_index.clear();
    m_index.reserve(apps.size());
    for (size_t i = 0; i < apps.size(); ++i) {
        m_index[apps[i].id] = i;
    }
}

const AppEntry* Catalog::find(const std::string& id) const
{
    auto it = m_index.find(id);
    if (it != m_index.end()) {
        return &apps[it->second];
    }
    return nullptr;
}

AppEntry* Catalog::find(const std::string& id)
{
    auto it = m_index.find(id);
    if (it != m_index.end()) {
        return &apps[it->second];
    }
    return nullptr;
}

} // namespace store
