#pragma once

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <vector>

namespace th04::capture {

// T4FR v1: explicit little-endian words, followed by lossless RGB24 RLE.
// Buffers are allocated once on open, including the worst-case RLE payload.
class FrameDump {
    FILE* file_ = nullptr;
    std::vector<uint8_t> rgba_, payload_;
    int last_stage_frame_ = -1;

    bool bytes(const void* data, std::size_t size);
    bool word(uint32_t value);
    static bool error();
public:
    FrameDump() = default;
    FrameDump(const FrameDump&) = delete;
    FrameDump& operator=(const FrameDump&) = delete;
    ~FrameDump();

    bool open(const std::filesystem::path& path);
    bool enabled() const { return file_ != nullptr; }
    bool flush();
    bool close();
    bool frame(int segment, int stage_frame, uint32_t flags);
    void begin_stage();
    bool completed_stage_body(int segment);
};

bool write_rgba_png(const std::filesystem::path& path, const uint8_t* rgba, int w, int h);

} // namespace th04::capture
