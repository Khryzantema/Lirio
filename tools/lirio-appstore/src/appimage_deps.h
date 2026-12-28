// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <string>

namespace store::appimage {

// Directory where on-demand shared libraries for AppImages are stored
// (normally /Apps/appimage/deps/lib).
std::string depsLibDir();

// Optional GSettings schema directory for GTK3 AppImages
// (normally /Apps/appimage/deps/share/glib-2.0/schemas).
std::string depsSchemasDir();

// Returns true if depsLibDir() currently contains at least one shared library.
bool hasInstalledDeps();

// Inspects an installed AppImage for missing shared libraries (via ldd),
// resolves them against Debian Trixie (Packages.xz + Contents-amd64.gz),
// downloads the needed .deb packages on demand, and extracts their .so files
// into depsLibDir().
// Returns true if any dependencies were downloaded/installed (or already present
// and needed by the AppImage).
bool resolveDependencies(const std::string& appImagePath,
                         bool useExtractAndRun,
                         const std::shared_ptr<std::atomic<bool>>& cancelled,
                         const std::function<void(int pct, const std::string& status)>& progress);

} // namespace store::appimage
