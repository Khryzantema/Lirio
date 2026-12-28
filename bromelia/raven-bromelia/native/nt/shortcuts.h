#pragma once

#include <filesystem>

namespace raven {

// Scans Desktop and Start Menu .lnk files inside a Raven prefix, extracts
// icons, writes XDG .desktop entries tagged with Categories=X-Raven; into
// ~/.local/share/applications/, and prunes stale entries for that prefix.
void sync_shortcuts(const std::filesystem::path &prefix);

} // namespace raven
