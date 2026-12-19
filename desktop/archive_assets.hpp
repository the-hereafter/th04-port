#pragma once

#include "../asset_import/archive.hpp"
#include <cstdio>
#include <filesystem>

namespace th04_desktop {
class ArchiveAssets {
public:
    // Prefer loose files in a directory. A direct path always selects that archive.
    static std::filesystem::path locate(const std::filesystem::path& path, bool explicitPath);
    bool load(const std::filesystem::path& path);
    bool containsName(const char* name) const;
    FILE* open(const char* name) const;
private:
    th04::archive::Files files_;
};
} // namespace th04_desktop
