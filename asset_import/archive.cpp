#include "archive.hpp"

namespace th04::archive {
namespace {
// Check the encrypted PF table and its game-specific marker before the game
// opens the data. The Web import additionally runs its normal loose-file checks.
bool validPack(View pack, std::string_view marker) {
    if (pack.size < 48) return false;
    const size_t length = pack.word(0);
    if (!length || length % 32 || length > pack.size - 16) return false;
    uint8_t key = pack.byte(6);
    bool found = false;
    size_t total = 0;
    for (size_t i = 16; i < length + 16; i += 32) {
        uint8_t decoded[32];
        for (size_t j = 0; j < 32; ++j) {
            decoded[j] = pack.data[i + j] ^ key;
            key -= decoded[j];
        }
        if (!decoded[0]) break;
        const View entry{decoded, 32};
        auto name = entry.slice(3, 13).text();
        const auto end = name.find('\0');
        if (!end || end == name.npos) return false;
        const size_t pos = entry.dword(20), size = entry.word(16);
        if (pos < 16 + length || pos > pack.size || size > pack.size - pos) return false;
        if (entry.word(0) == 0x9595) {
            int previous = -1;
            size_t unpacked = 0;
            for (size_t j = pos; j < pos + size; ++j) {
                const int value = pack.data[j] ^ decoded[2];
                ++unpacked;
                if (value == previous && j + 1 < pos + size) unpacked += pack.data[++j] ^ decoded[2];
                previous = value;
            }
            if (unpacked > 2000000) return false;
            total += unpacked;
        } else if (entry.word(0) == 0xf388) {
            total += size;
        } else return false;
        if (total > 64u * 1024 * 1024) return false;
        if (name.substr(0, end) == marker) found = true;
    }
    return found;
}
} // namespace

Files read(View source, bool zip) {
    if (!source.size || source.size > maxContainer)
        throw std::runtime_error(u8"ZIP / HDI 必须非空且不超过 256 MiB");
    auto files = zip ? readZip(source) : readHdi(source);
    for (size_t i = 0; i < 2; ++i) {
        const auto& bytes = files[i];
        if (!validPack({bytes.data(), bytes.size()}, i ? "_ED000.TXT" : "ST00.BB"))
            throw std::runtime_error(u8"TH04 原版数据损坏或版本不匹配");
    }
    const auto& cfg = files[2];
    if (!cfg.empty()) {
        if (cfg.size() != 10) throw std::runtime_error(u8"MIKO.CFG 长度错误");
        uint8_t sum = 0;
        for (size_t i = 0; i < 6; ++i) sum += cfg[i];
        if (sum != cfg[9]) throw std::runtime_error(u8"MIKO.CFG 校验失败");
    }
    if (!files[3].empty() && files[3].size() != 1960)
        throw std::runtime_error(u8"GENSOU.SCR 长度错误");
    return files;
}
} // namespace th04::archive
