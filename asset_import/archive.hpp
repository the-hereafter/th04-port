#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace th04::archive {
using Bytes = std::vector<uint8_t>;
constexpr size_t maxContainer = 256u << 20;
constexpr size_t maxAsset = 32u << 20;
constexpr std::array<std::string_view, 4> names = {
    u8"東方幻想.郷", u8"幻想郷ED.DAT", "MIKO.CFG", "GENSOU.SCR"
};
using Files = std::array<Bytes, names.size()>;

// All offsets are relative to a bounded view. No archive path is used for I/O.
struct View {
    const uint8_t* data;
    size_t size;

    View slice(size_t offset, size_t length) const {
        if (offset > size || length > size - offset)
            throw std::runtime_error(u8"ZIP / HDI 数据越界或文件不完整");
        return {data + offset, length};
    }
    uint8_t byte(size_t i) const { return *slice(i, 1).data; }
    uint16_t word(size_t i) const {
        const auto p = slice(i, 2).data;
        return uint16_t(p[0] | (p[1] << 8));
    }
    uint32_t dword(size_t i) const {
        return word(i) | (uint32_t(word(i + 2)) << 16);
    }
    std::string_view text() const { return {reinterpret_cast<const char*>(data), size}; }
};

Files readHdi(View image);
Files readZip(View zip);
Files read(View source, bool zip);
} // namespace th04::archive
