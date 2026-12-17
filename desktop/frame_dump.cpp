#include "frame_dump.hpp"

#include <algorithm>
#include <iostream>

extern "C" {
int th05_scene();
int th04_current_stage_frame();
void th05_read_framebuffer(unsigned char* out_rgba640x480);
}

namespace th04::capture {

bool FrameDump::bytes(const void* data, std::size_t size) {
    return std::fwrite(data, 1, size, file_) == size;
}

bool FrameDump::word(uint32_t value) {
    const uint8_t data[4] = {
        static_cast<uint8_t>(value), static_cast<uint8_t>(value >> 8),
        static_cast<uint8_t>(value >> 16), static_cast<uint8_t>(value >> 24)
    };
    return bytes(data, sizeof(data));
}

bool FrameDump::error() {
    std::cerr << "[dump-frames] T4FR file I/O failed\n";
    return false;
}

FrameDump::~FrameDump() {
    if (file_) std::fclose(file_);
}

bool FrameDump::open(const std::filesystem::path& path) {
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return error();
    rgba_.resize(640 * 480 * 4);
    payload_.resize(640 * 400 * 4);
#ifdef _WIN32
    file_ = _wfopen(path.c_str(), L"wb");
#else
    file_ = std::fopen(path.c_str(), "wb");
#endif
    if (!file_) return error();
    if (!bytes("T4FR", 4) || !word(1) || !word(640) || !word(400) || !word(1) || !word(0)) return error();
    return flush();
}

bool FrameDump::flush() {
    return !file_ || std::fflush(file_) == 0 || error();
}

bool FrameDump::close() {
    if (!file_) return true;
    FILE* file = file_;
    file_ = nullptr;
    return std::fclose(file) == 0 || error();
}

bool FrameDump::frame(int segment, int stage_frame, uint32_t flags) {
    th05_read_framebuffer(rgba_.data());
    // Graphics.cpp already flips glReadPixels: row 0 is TOP, just as in
    // write_rgba_png(). CGame centers the 640x400 PC-98 frame vertically
    // inside the 640x480 framebuffer (m_playArea.top = 16 + 40), so the
    // native 640x400 PC-98 area occupies rows 40..439.
    constexpr std::size_t pixels = 640 * 400;
    const uint8_t* base = rgba_.data() + 40 * 640 * 4;
    std::size_t used = 0;
    for (std::size_t i = 0; i < pixels;) {
        const uint8_t* rgb = base + i * 4;
        std::size_t count = 1;
        while (count < 255 && i + count < pixels) {
            const uint8_t* next = base + (i + count) * 4;
            if (next[0] != rgb[0] || next[1] != rgb[1] || next[2] != rgb[2]) break;
            ++count;
        }
        payload_[used++] = static_cast<uint8_t>(count);
        payload_[used++] = rgb[0];
        payload_[used++] = rgb[1];
        payload_[used++] = rgb[2];
        i += count;
    }
    if (!word(static_cast<uint32_t>(segment)) || !word(static_cast<uint32_t>(stage_frame)) ||
        !word(static_cast<uint32_t>(used)) || !word(flags) || !bytes(payload_.data(), used)) return error();
    return true;
}

void FrameDump::begin_stage() {
    last_stage_frame_ = th04_current_stage_frame();
}

bool FrameDump::completed_stage_body(int segment) {
    const int current = th04_current_stage_frame();
    if (current < 0) {
        if (th05_scene() != 4) last_stage_frame_ = -1;
        return true;
    }
    if (current == last_stage_frame_) return true;
    if (!frame(segment, current, 0)) return false;
    last_stage_frame_ = current;
    return true;
}

namespace {

uint32_t png_crc32(const uint8_t* data, std::size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

void push_be32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>(v & 0xFF));
}

void push_png_chunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* data, std::size_t len) {
    push_be32(out, static_cast<uint32_t>(len));
    const std::size_t start = out.size();
    out.insert(out.end(), reinterpret_cast<const uint8_t*>(type), reinterpret_cast<const uint8_t*>(type) + 4);
    if (len > 0 && data) out.insert(out.end(), data, data + len);
    const uint32_t crc = png_crc32(out.data() + start, 4 + len);
    push_be32(out, crc);
}

} // namespace

bool write_rgba_png(const std::filesystem::path& path, const uint8_t* rgba, int w, int h) {
    if (!rgba || w <= 0 || h <= 0) return false;
    std::vector<uint8_t> raw;
    raw.reserve(static_cast<std::size_t>(h) * (1 + static_cast<std::size_t>(w) * 4));
    for (int y = 0; y < h; ++y) {
        raw.push_back(0); // filter = None
        const uint8_t* row = rgba + static_cast<std::size_t>(y) * w * 4;
        raw.insert(raw.end(), row, row + static_cast<std::size_t>(w) * 4);
    }

    uint32_t s1 = 1, s2 = 0;
    for (uint8_t b : raw) {
        s1 = (s1 + b) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }
    const uint32_t adler = (s2 << 16) | s1;

    std::vector<uint8_t> zstream;
    zstream.reserve(raw.size() + 64);
    zstream.push_back(0x78);
    zstream.push_back(0x01);
    std::size_t pos = 0;
    while (pos < raw.size()) {
        const std::size_t chunk = std::min<std::size_t>(65535, raw.size() - pos);
        const bool last = (pos + chunk >= raw.size());
        zstream.push_back(last ? 0x01 : 0x00);
        const uint16_t len16 = static_cast<uint16_t>(chunk);
        const uint16_t nlen16 = static_cast<uint16_t>(~len16);
        zstream.push_back(static_cast<uint8_t>(len16 & 0xFF));
        zstream.push_back(static_cast<uint8_t>((len16 >> 8) & 0xFF));
        zstream.push_back(static_cast<uint8_t>(nlen16 & 0xFF));
        zstream.push_back(static_cast<uint8_t>((nlen16 >> 8) & 0xFF));
        zstream.insert(zstream.end(), raw.begin() + pos, raw.begin() + pos + chunk);
        pos += chunk;
    }
    push_be32(zstream, adler);

    std::vector<uint8_t> png = {137, 80, 78, 71, 13, 10, 26, 10};
    uint8_t ihdr[13] = {
        static_cast<uint8_t>((w >> 24) & 0xFF), static_cast<uint8_t>((w >> 16) & 0xFF),
        static_cast<uint8_t>((w >> 8) & 0xFF),  static_cast<uint8_t>(w & 0xFF),
        static_cast<uint8_t>((h >> 24) & 0xFF), static_cast<uint8_t>((h >> 16) & 0xFF),
        static_cast<uint8_t>((h >> 8) & 0xFF),  static_cast<uint8_t>(h & 0xFF),
        8, 6, 0, 0, 0
    };
    push_png_chunk(png, "IHDR", ihdr, 13);
    push_png_chunk(png, "IDAT", zstream.data(), zstream.size());
    push_png_chunk(png, "IEND", nullptr, 0);

    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
#ifdef _WIN32
    FILE* f = _wfopen(path.c_str(), L"wb");
#else
    FILE* f = std::fopen(path.c_str(), "wb");
#endif
    if (!f) return false;
    const bool write_ok = (std::fwrite(png.data(), 1, png.size(), f) == png.size());
    const bool close_ok = (std::fclose(f) == 0);
    return write_ok && close_ok;
}

} // namespace th04::capture
