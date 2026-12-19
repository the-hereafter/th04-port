#include "archive.hpp"

#include <algorithm>
#include <deque>

namespace th04::archive {
namespace {
using std::runtime_error;
constexpr std::array<std::string_view, 4> dosNames = {
    "\x93\x8c\x95\xfb\x8c\xb6\x91\x7a\x8b\xbd ", // 東方幻想.郷
    "\x8c\xb6\x91\x7a\x8b\xbd" "EDDAT",          // 幻想郷ED.DAT
    "MIKO    CFG", "GENSOU  SCR"
};

bool sectorSize(unsigned n) { return n >= 128 && n <= 4096 && !(n & (n - 1)); }

struct Volume {
    View fat{}, root{}, data{};
    size_t clusterBytes = 0;
    bool fat12 = false;
    std::vector<bool> visited;

    bool mount(View disk) {
        if (disk.size < 36) return false;
        const size_t bps = disk.word(11), spc = disk.byte(13);
        const size_t reserved = disk.word(14), copies = disk.byte(16);
        const size_t roots = disk.word(17), fatSectors = disk.word(22);
        const size_t total = disk.word(19) ? disk.word(19) : disk.dword(32);
        if (!sectorSize(bps) || !spc || (spc & (spc - 1)) || !reserved ||
            !copies || copies > 4 || !roots || !fatSectors || total > disk.size / bps) return false;
        const auto rootAt = reserved + copies * fatSectors;
        const auto first = rootAt + (roots * 32 + bps - 1) / bps;
        if (first >= total) return false;
        const auto count = (total - first) / spc;
        if (!count || count >= 65525) return false;
        fat12 = count < 4085;
        clusterBytes = bps * spc;
        fat = disk.slice(reserved * bps, fatSectors * bps);
        if ((count + 2) * (fat12 ? 12 : 16) > fat.size * 8) return false;
        root = disk.slice(rootAt * bps, roots * 32);
        data = disk.slice(first * bps, count * clusterBytes);
        visited.assign(count + 2, false);
        return true;
    }

    // A valid DOS filesystem never shares a cluster between two live chains.
    View take(unsigned& cluster) {
        if (cluster < 2 || cluster >= (fat12 ? 0xff0u : 0xfff0u) ||
            cluster >= visited.size() || visited[cluster])
            throw runtime_error(u8"HDI 文件簇链无效或循环");
        visited[cluster] = true;
        auto bytes = data.slice((cluster - 2) * clusterBytes, clusterBytes);
        if (fat12) {
            const auto word = fat.word(cluster + cluster / 2);
            cluster = (cluster & 1) ? word >> 4 : word & 0xfff;
        } else {
            cluster = fat.word(2 * cluster);
        }
        return bytes;
    }
    bool eof(unsigned n) const { return n >= (fat12 ? 0xff8u : 0xfff8u); }

    Bytes load(View entry) {
        const auto size = entry.dword(28);
        if (!size || size > maxAsset || size > data.size)
            throw runtime_error(u8"HDI 内游戏文件长度无效");
        unsigned cluster = entry.word(26);
        Bytes result(size);
        for (size_t pos = 0; pos < size; pos += clusterBytes) {
            auto block = take(cluster);
            std::copy_n(block.data, std::min(block.size, size - pos), result.data() + pos);
        }
        if (!eof(cluster)) throw runtime_error(u8"HDI 文件长度与簇链不匹配");
        return result;
    }

    Files search() {
        std::deque<unsigned> dirs{0}; // 0 denotes the fixed root directory.
        size_t remaining = 1u << 20;
        while (!dirs.empty()) {
            unsigned cluster = dirs.front();
            dirs.pop_front();
            std::array<View, names.size()> found{};
            const bool fixedRoot = cluster == 0;
            bool end = false;
            do {
                auto block = fixedRoot ? root : take(cluster);
                for (size_t pos = 0; pos < block.size; pos += 32) {
                    if (!remaining--) throw runtime_error(u8"HDI 目录过大");
                    const auto entry = block.slice(pos, 32);
                    const auto first = entry.byte(0), flags = entry.byte(11);
                    if (!first) { end = true; break; }
                    if (first == 0xe5 || first == '.' || (flags & 8)) continue;
                    if (flags & 16) {
                        const auto child = entry.word(26);
                        if (child < 2 || dirs.size() >= visited.size())
                            throw runtime_error(u8"HDI 子目录无效");
                        dirs.push_back(child);
                        continue;
                    }
                    const auto name = entry.slice(0, 11).text();
                    for (size_t i = 0; i < found.size(); ++i) {
                        if (name != dosNames[i]) continue;
                        if (found[i].data) throw runtime_error(u8"HDI 目录中存在重复的游戏文件");
                        found[i] = entry;
                    }
                }
            } while (!fixedRoot && !end && !eof(cluster));

            if (found[0].data && found[1].data) {
                Files files;
                for (size_t i = 0; i < files.size(); ++i)
                    if (found[i].data && (i < 2 || found[i].dword(28))) files[i] = load(found[i]);
                return files;
            }
        }
        return {};
    }
};
} // namespace

Files readHdi(View image) {
    const size_t header = image.dword(8), length = image.dword(12);
    const auto sector = image.dword(16), tracks = image.dword(20), heads = image.dword(24);
    if (header < 32 || !sectorSize(sector) || !tracks || !heads || tracks > 256 || heads > 256)
        throw runtime_error(u8"无效的 PC-98 HDI 镜像头");
    const auto disk = image.slice(header, length);
    // PC-98 partition entries are in physical sector 1. Their CHS is zero-based.
    // DOS logical sector sizes are independent of the HDI physical sector size.
    const auto table = disk.slice(sector, sector);
    std::vector<size_t> offsets;
    for (size_t pos = 0; pos < table.size && pos < 16 * 32; pos += 32) {
        const auto entry = table.slice(pos, 32);
        if (!entry.byte(0) || entry.byte(8) >= tracks || entry.byte(9) >= heads) continue;
        const uint64_t track = uint64_t(entry.word(10)) * heads + entry.byte(9);
        const uint64_t base = (track * tracks + entry.byte(8)) * sector;
        if (base && base < disk.size && std::find(offsets.begin(), offsets.end(), base) == offsets.end())
            offsets.push_back(static_cast<size_t>(base));
    }
    offsets.push_back(0); // HDI with a BPB directly after the header.
    for (const size_t base : offsets) {
        Volume volume;
        if (!volume.mount(disk.slice(base, disk.size - base))) continue;
        auto files = volume.search();
        if (!files[0].empty()) return files;
    }
    throw runtime_error(u8"HDI 的 FAT12/16 分区中找不到完整的 TH04 目录");
}
} // namespace th04::archive
