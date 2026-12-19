#include "archive_assets.hpp"
#include <algorithm>
#include <fstream>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#endif

namespace fs = std::filesystem;
using namespace th04::archive;

namespace {
std::string extension(const fs::path& path) {
    auto ext = path.extension().u8string();
    for (auto& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return ext;
}

FILE* temporaryStream() {
#ifdef _WIN32
    // The existing PF reader seeks on FILE*. Windows tmpfile() may require
    // write access to the drive root. Use an exclusive, delete-on-close stream.
    std::error_code error;
    const auto dir = fs::temp_directory_path(error);
    if (error) return nullptr;
    for (int n = 0; n < 32; ++n) {
        const auto path = dir / ("th04-" + std::to_string(GetCurrentProcessId()) +
                                 "-" + std::to_string(n) + ".tmp");
        const int fd = _wopen(path.c_str(), _O_CREAT | _O_EXCL | _O_TEMPORARY | _O_SHORT_LIVED |
                              _O_NOINHERIT | _O_RDWR | _O_BINARY, _S_IREAD | _S_IWRITE);
        if (fd < 0) continue;
        FILE* stream = _fdopen(fd, "w+b");
        if (!stream) _close(fd);
        return stream;
    }
    return nullptr;
#else
    return std::tmpfile();
#endif
}
} // namespace

namespace th04_desktop {
static fs::path findArchive(const fs::path& directory) {
    std::error_code error;
    fs::path match;
    for (fs::directory_iterator i(directory, error), end; !error && i != end; i.increment(error)) {
        const auto ext = extension(i->path());
        if ((ext != ".zip" && ext != ".hdi") || !i->is_regular_file(error)) continue;
        if (!match.empty())
            throw std::runtime_error(u8"目录中有多个 ZIP / HDI，请将其中一个拖到 th04-port.exe 上");
        match = i->path();
    }
    return match;
}

fs::path ArchiveAssets::locate(const fs::path& path, bool explicitPath) {
    std::error_code ec;
    if (!fs::is_directory(path, ec)) return path;
    auto loose = [&](const fs::path& dir) {
        return fs::is_regular_file(dir / fs::u8path(names[0]), ec) ||
               fs::is_regular_file(dir / fs::u8path(names[1]), ec);
    };
    if (explicitPath) {
        if (!loose(path)) {
            auto file = findArchive(path);
            if (!file.empty()) return file;
        }
        return path;
    }
    const auto cwd = fs::current_path();
    for (const auto& dir : {path, path / "GENSO", path / "assets", cwd, cwd / "GENSO"})
        if (loose(dir)) return dir;
    // Do not probe arbitrary ZIP files in the caller's working directory.
    for (const auto& dir : {path / "GENSO", path / "assets", path}) {
        auto file = findArchive(dir);
        if (!file.empty()) return file;
    }
    return path;
}

bool ArchiveAssets::load(const fs::path& path) {
    const auto ext = extension(path);
    if ((ext != ".zip" && ext != ".hdi") || fs::is_directory(path)) return false;
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) throw std::runtime_error(u8"无法打开 ZIP / HDI 文件");
    const std::streamoff length = input.tellg();
    if (length <= 0 || length > static_cast<std::streamoff>(maxContainer))
        throw std::runtime_error(u8"ZIP / HDI 必须非空且不超过 256 MiB");
    Bytes buffer(static_cast<size_t>(length));
    if (!input.seekg(0).read(reinterpret_cast<char*>(buffer.data()), length))
        throw std::runtime_error(u8"无法读取 ZIP / HDI 文件");
    files_ = read({buffer.data(), buffer.size()}, ext == ".zip");
    return true;
}

bool ArchiveAssets::containsName(const char* name) const {
    return !files_[0].empty() && std::find(names.begin(), names.end(), name) != names.end();
}

FILE* ArchiveAssets::open(const char* name) const {
    const auto it = std::find(names.begin(), names.end(), name);
    if (it == names.end()) return nullptr;
    const auto& data = files_[it - names.begin()];
    if (data.empty()) return nullptr;
    FILE* stream = temporaryStream();
    if (!stream) return nullptr;
    if (std::fwrite(data.data(), 1, data.size(), stream) != data.size() || std::fseek(stream, 0, SEEK_SET)) {
        std::fclose(stream);
        return nullptr;
    }
    return stream;
}
} // namespace th04_desktop
