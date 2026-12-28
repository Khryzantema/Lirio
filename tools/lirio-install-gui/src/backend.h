// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "base/event_loop.h"

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace installer {

struct LanguageDef {
    std::string locale;
    std::string nativeName;
    std::string englishName;
    std::vector<std::string> suggestedTimezones;
    std::vector<std::string> suggestedKeymaps;
};

struct KeymapDef {
    std::string xkb;
    std::string vconsole;
    std::string label;
};

struct DiskInfo {
    std::string path;
    std::string name;
    uint64_t sizeBytes = 0;
    std::string model;
    std::string tran;
    bool removable = false;

    std::string sizeHuman() const;
};

struct Metadata {
    std::vector<LanguageDef> languages;
    std::vector<std::string> timezones;
    std::vector<KeymapDef> keymaps;
    std::set<std::string> systemNames;
    std::map<std::string, std::map<std::string, std::string>> catalogs;
};

struct InstallRequest {
    std::string diskPath;
    std::string locale;
    std::string fullName;
    std::string username;
    std::string password;
    std::string hostname;
    std::string timezone;
    std::string keymap;
    std::string xkbLayout;
};

struct InstallEvent {
    enum class Type {
        Step,
        Progress,
        Log,
        Done,
        Error,
    };

    Type type = Type::Log;
    int stepIndex = 0;
    int progress = 0;
    std::string text;
};

class Translator
{
public:
    void setCatalogs(std::map<std::string, std::map<std::string, std::string>> catalogs);
    void setLocale(const std::string& locale);
    const std::string& locale() const { return m_locale; }

    std::string t(const std::string& key) const;
    std::string tf(const std::string& key, const std::string& placeholder, const std::string& value) const;

private:
    std::string m_locale = "en_US.UTF-8";
    std::map<std::string, std::map<std::string, std::string>> m_catalogs;
};

std::string backendBinaryPath();
Metadata loadMetadata();
std::vector<DiskInfo> listDisks();
void startInstall(const InstallRequest& request,
                  cutefish::base::EventLoop& loop,
                  std::function<void(const InstallEvent&)> onEvent);
void rebootSystem();

// ASCII-folding case-insensitive token search matching lirio-install's i18n::matches_query.
bool matchesQuery(const std::string& haystack, const std::string& query);
std::string deriveUsername(const std::string& fullName);

} // namespace installer
