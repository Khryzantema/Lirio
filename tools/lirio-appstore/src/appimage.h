// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "catalog.h"
#include "flatpak.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace cutefish::base {
class EventLoop;
}

namespace store::appimage {

struct AppImageMeta
{
    std::string id;        // "appimage:<slug>"
    std::string slug;
    std::string name;
    std::string summary;
    std::string version;
    std::string execPath;
    std::string iconPath;
    std::string desktopPath;
    std::string updInfo;        // Embedded ELF .upd_info section
    std::string updateUrl;      // User-configured URL (Gear Lever style)
    std::string releaseTag;     // Last installed GitHub/GitLab/Codeberg tag
    std::string etag;           // Last installed ETag (static URL)
    std::string lastModified;   // Last installed Last-Modified (static URL)
    uint64_t sizeBytes = 0;
    bool convertedFuse3 = false;
    bool extractAndRun = false;
    bool isSystem = false;
};

struct InspectionResult
{
    bool valid = false;
    bool isType2 = false;
    bool isType1 = false;
    bool hasSquashfs = false;
    bool needsFuse3Convert = false;
    uint64_t elfSize = 0;
    uint64_t fileSize = 0;
    std::string updInfo;
    std::string guessedName;
    std::string error;
};

struct AppImageUpdate
{
    std::string id;             // "appimage:<slug>"
    std::string name;
    std::string currentVersion;
    std::string newVersion;
    std::string downloadUrl;
    std::string newTag;
    std::string newEtag;
    std::string newLastModified;
    std::string provider;       // "GitHub", "GitLab", "Codeberg", "URL"
};

bool isAppImageId(const std::string& id);
std::string storageRoot();
std::string runtimePath();

// Inspects an .AppImage file's ELF header without executing it.
InspectionResult inspectFile(const std::string& path);

// Extracts preview metadata (display name + temp icon path) for the drag-to-install dialog.
struct PreviewInfo
{
    std::string name;
    std::string summary;
    std::string version;
    std::string tempIconPath;
    std::string tempDir; // caller should clean up or let destructor clean up
    InspectionResult inspection;
};
PreviewInfo extractPreview(const std::string& path);

// Installed AppImage management
std::vector<AppImageMeta> listInstalled();
std::optional<AppImageMeta> findById(const std::string& id);
std::string iconPathForId(const std::string& id);
AppEntry toAppEntry(const AppImageMeta& meta);

// Installs (and converts FUSE2 -> FUSE3 when needed) an .AppImage into user or system storage.
flatpak::CancelFn installFile(const std::string& srcPath,
                              flatpak::ProgressFn progress,
                              std::function<void(bool ok, AppImageMeta meta, std::string error)> done,
                              cutefish::base::EventLoop& loop,
                              const std::string& overrideSlug = {},
                              const std::string& releaseTag = {},
                              const std::string& etag = {},
                              const std::string& lastModified = {},
                              bool systemWide = false);

bool uninstall(const std::string& id);
void launch(const std::string& id);

// Gear Lever-style update source management
bool setUpdateUrl(const std::string& id, const std::string& url);
std::string effectiveUpdateSourceLabel(const AppImageMeta& meta);

// Checks all installed AppImages with updateUrl or embedded .upd_info for updates.
void checkUpdates(std::function<void(std::vector<AppImageUpdate>)> done,
                  cutefish::base::EventLoop& loop);

// Downloads and atomically replaces an installed AppImage.
flatpak::CancelFn updateApp(const AppImageUpdate& update,
                            flatpak::ProgressFn progress,
                            std::function<void(bool ok, std::string error)> done,
                            cutefish::base::EventLoop& loop);

} // namespace store::appimage
