#pragma once

#include <cstdint>

namespace th04_desktop {

// Mode order is shared with ExtraOptions::aspect and the web canvas.
struct AspectRatio {
    int x, y;
    constexpr int heightFor(int width) const noexcept {
        return x ? int(std::int64_t(width) * y / x) : 0;
    }
};

constexpr AspectRatio aspectRatio(int mode) noexcept {
    switch (mode) {
    case 1: return {4, 3};
    case 2: return {16, 9};
    case 3: return {0, 0}; // Fill the current window.
    default: return {16, 10};
    }
}

struct DisplayViewport {
    int left, top, width, height;

    // Screen coordinates have a top-left origin, including on odd-sized windows.
    static constexpr DisplayViewport fit(int w, int h, int mode) noexcept {
        if (w <= 0 || h <= 0) return {};
        const auto ratio = aspectRatio(mode);
        if (!ratio.x) return {0, 0, w, h};
        int vw = w, vh = h;
        if (std::int64_t(w) * ratio.y > std::int64_t(h) * ratio.x)
            vw = int(std::int64_t(h) * ratio.x / ratio.y);
        else
            vh = ratio.heightFor(w);
        if (vw < 1) vw = 1;
        if (vh < 1) vh = 1;
        return {(w - vw) / 2, (h - vh) / 2, vw, vh};
    }

    // ImGui lays out 480 logical rows inside the 400 visible game rows.
    bool mapPointer(double x, double y, double& uiX, double& uiY) const noexcept {
        if (x < left || x >= left + width || y < top || y >= top + height) return false;
        uiX = (x - left) * 640 / width;
        uiY = (y - top) * 480 / height;
        return true;
    }
};

void SetDisplayAspect(int mode) noexcept;
DisplayViewport GetDisplayViewport(int w, int h) noexcept;

} // namespace th04_desktop
