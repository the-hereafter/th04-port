#include "archive.hpp"
#include "../third_party/tinf/tinf.h"

#include <algorithm>
#include <map>
#include <string>

namespace th04::archive {
namespace {
using std::runtime_error;
using std::string_view;

struct Member {
    View header{};
    std::string_view name;
    bool duplicate = false;

    Bytes extract(View zip, size_t limit) const {
        if (duplicate) throw runtime_error(u8"ZIP 中存在重复的游戏文件");
        const auto method = header.word(10);
        const auto packed = header.dword(20), length = header.dword(24);
        if (!length || length > limit) throw runtime_error(u8"ZIP 内文件为空或过大");
        if ((header.word(8) & 1) || (method != 0 && method != 8))
            throw runtime_error(u8"请使用未加密的 ZIP（存储或 Deflate）");
        const size_t offset = header.dword(42);
        const auto local = zip.slice(offset, 30);
        if (local.dword(0) != 0x04034b50 || local.word(8) != method || (local.word(6) & 1) ||
            zip.slice(offset + 30, local.word(26)).text() != name)
            throw runtime_error(u8"ZIP 文件头无效");
        // Sizes come from the central directory, including for data descriptors.
        const auto input = zip.slice(offset + 30 + local.word(26) + local.word(28), packed);
        Bytes result(length);
        if (method == 0) {
            if (length != packed) throw runtime_error(u8"ZIP 文件长度错误");
            std::copy_n(input.data, length, result.data());
        } else {
            unsigned int written = length;
            if (tinf_uncompress(result.data(), &written, input.data, packed) != TINF_OK ||
                written != length) throw runtime_error(u8"ZIP 解压失败");
        }
        if (tinf_crc32(result.data(), length) != header.dword(16))
            throw runtime_error(u8"ZIP 文件 CRC 校验失败");
        return result;
    }
};

// Only the ASCII suffix is case insensitive. Folding all bytes would damage
// trail bytes in DOS Japanese (CP932) and Windows Chinese (GBK) filenames.
bool matches(string_view name, string_view prefix, string_view suffix) {
    if (name.size() != prefix.size() + suffix.size() || name.substr(0, prefix.size()) != prefix)
        return false;
    for (size_t i = 0; i < suffix.size(); ++i) {
        char c = name[prefix.size() + i];
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (c != suffix[i]) return false;
    }
    return true;
}

int fileIndex(string_view name) {
    if (name == names[0] || name == "\x93\x8c\x95\xfb\x8c\xb6\x91\x7a.\x8b\xbd" ||
        name == "\x96\x7c\xb7\xbd\xbb\xc3\xcf\xeb.\xe0\x5f") return 0;
    if (matches(name, u8"幻想郷", "ED.DAT") || matches(name, "\x8c\xb6\x91\x7a\x8b\xbd", "ED.DAT") ||
        matches(name, "\xbb\xc3\xcf\xeb\xe0\x5f", "ED.DAT")) return 1;
    if (matches(name, {}, names[2])) return 2;
    if (matches(name, {}, names[3])) return 3;
    return -1;
}

size_t endRecord(View zip) {
    if (zip.size >= 22) {
        const size_t start = zip.size - 22;
        for (size_t n = 0; n <= std::min<size_t>(start, 65535); ++n) {
            const size_t at = start - n;
            if (zip.dword(at) == 0x06054b50 && zip.word(at + 20) == n) return at;
        }
    }
    throw runtime_error(u8"ZIP 中央目录不存在或文件不完整");
}
} // namespace

Files readZip(View zip) {
    const size_t end = endRecord(zip);
    const auto count = zip.word(end + 10);
    if (zip.dword(end + 4) || zip.word(end + 8) != count || count == 65535)
        throw runtime_error(u8"不支持分卷 ZIP 或 ZIP64");
    const size_t directory = zip.dword(end + 16);
    const auto contents = zip.slice(0, directory);
    const auto entries = zip.slice(0, end).slice(directory, zip.dword(end + 12));
    using Folder = std::array<Member, names.size()>;
    std::map<string_view, Folder> folders;
    Member image;
    size_t at = 0;
    for (unsigned i = 0; i < count; ++i) {
        const auto h = entries.slice(at, 46);
        if (h.dword(0) != 0x02014b50 || h.word(34)) throw runtime_error(u8"ZIP 目录损坏");
        const auto name = entries.slice(at + 46, h.word(28)).text();
        at += 46 + h.word(28) + h.word(30) + h.word(32);
        if (at > entries.size) throw runtime_error(u8"ZIP 目录被截断");
        if (name.empty() || name.size() > 4096 || name.find('\0') != string_view::npos) continue;
        const auto pos = name.find_last_of("/\\") + 1;
        auto leaf = name.substr(pos);
        if (leaf.size() > 4 && matches(leaf.substr(leaf.size() - 4), {}, ".HDI")) {
            image = {h, name, image.header.data != nullptr};
        } else if (const int id = fileIndex(leaf); id >= 0) {
            auto& file = folders[name.substr(0, pos)][id];
            file = {h, name, file.header.data != nullptr};
        }
    }

    const Folder* selected = nullptr;
    for (const auto& pair : folders) {
        const auto& folder = pair.second;
        if (!folder[0].header.data || !folder[1].header.data) continue;
        if (selected) throw runtime_error(u8"ZIP 中有多个 TH04 目录，请单独打包一份");
        selected = &folder;
    }
    if (selected) {
        Files files;
        for (size_t i = 0; i < files.size(); ++i)
            if ((*selected)[i].header.data) files[i] = (*selected)[i].extract(contents, maxAsset);
        return files;
    }
    if (image.header.data) {
        const auto disk = image.extract(contents, maxContainer);
        return readHdi({disk.data(), disk.size()});
    }
    throw runtime_error(u8"ZIP 内同一目录中找不到 東方幻想.郷 和 幻想郷ED.DAT");
}
} // namespace th04::archive
