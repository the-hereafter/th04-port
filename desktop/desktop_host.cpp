#include "desktop_host.hpp"

#include "audio_driver.hpp"
#include "pmd_synth.hpp"

#include <SDL3/SDL.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <string>
#include <vector>

extern "C" {
int th05_initialize();
int th05_tick(int render);
void th05_present();
double th05_frame_seconds();
int th05_alive();
void th05_key(int key, int down);
void th05_clear();
void th05_focus(int active);
void th05_mouse(double x, double y, int down);
void th05_shutdown();
void th05_read_framebuffer(unsigned char* out_rgba640x480);
int th04_dump_trace(const char* path);
int th05_replay_open(const char* path,int stage);
int th05_replay_save(const char* path);
int th04_launch_demo(int number,const char* rec);
int th04_trace_complete();
int th04_replay_trace(const char* path,int segment,int playperf,int turbo);
int th04_trace_frame_count();
int th04_launch_stage(int stage, int chara, int shot, int warpMode);
int th04_launch_practice(int stage, int chara, int shot, int warp, int section);
void th04_debug_status(char* out, int cap);
}

namespace {

SDL_Window* g_window = nullptr;
SDL_GLContext g_gl_ctx = nullptr;
bool g_fullscreen = false;
bool g_smoke_mode = false;

th04::PmdSynth g_synth(th04::AudioDriver::kSampleRate);
th04::AudioDriver g_audio;
bool g_audio_ready = false;

std::filesystem::path g_asset_dir;
const auto g_start_clock = std::chrono::steady_clock::now();

#ifdef _WIN32
std::wstring utf8_to_wide(const char* s) {
    if (!s || !*s) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    if (n <= 1) return {};
    std::wstring w(static_cast<std::size_t>(n - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w.data(), n);
    return w;
}

std::wstring decode_to_wide(const void* ptr, int size, int codepage) {
    if (!ptr || size <= 0) return {};
    if (codepage == 12000) {
        if constexpr (sizeof(wchar_t) == 2) {
            const auto* w = static_cast<const wchar_t*>(ptr);
            return std::wstring(w, static_cast<std::size_t>(size));
        }
        const auto* u32 = static_cast<const std::uint32_t*>(ptr);
        std::wstring out;
        out.reserve(static_cast<std::size_t>(size));
        for (int i = 0; i < size; ++i) {
            const std::uint32_t cp = u32[i];
            if (cp <= 0xFFFFU) {
                out.push_back(static_cast<wchar_t>(cp));
            } else {
                const std::uint32_t v = cp - 0x10000U;
                out.push_back(static_cast<wchar_t>(0xD800U + (v >> 10)));
                out.push_back(static_cast<wchar_t>(0xDC00U + (v & 0x3FFU)));
            }
        }
        return out;
    }
    UINT cp = CP_UTF8;
    if (codepage == 932) cp = 932;
    else if (codepage == 936) cp = 936;
    const auto* bytes = static_cast<const char*>(ptr);
    const int n = MultiByteToWideChar(cp, 0, bytes, size, nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(cp, 0, bytes, size, w.data(), n);
    return w;
}
#endif

int sdl_scancode_to_vk(SDL_Scancode sc) noexcept {
    switch (sc) {
        case SDL_SCANCODE_UP:
        case SDL_SCANCODE_KP_8: return 38;       // VK_UP
        case SDL_SCANCODE_DOWN:
        case SDL_SCANCODE_KP_2: return 40;       // VK_DOWN
        case SDL_SCANCODE_LEFT:
        case SDL_SCANCODE_KP_4: return 37;       // VK_LEFT
        case SDL_SCANCODE_RIGHT:
        case SDL_SCANCODE_KP_6: return 39;       // VK_RIGHT
        case SDL_SCANCODE_Z:
        case SDL_SCANCODE_J: return 'Z';
        case SDL_SCANCODE_X:
        case SDL_SCANCODE_K: return 'X';
        case SDL_SCANCODE_LSHIFT: return 160;    // VK_LSHIFT
        case SDL_SCANCODE_RSHIFT: return 161;    // VK_RSHIFT
        case SDL_SCANCODE_LCTRL: return 162;     // VK_LCONTROL
        case SDL_SCANCODE_RCTRL: return 163;     // VK_RCONTROL
        case SDL_SCANCODE_ESCAPE: return 27;     // VK_ESCAPE
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER: return 13;   // VK_RETURN
        case SDL_SCANCODE_SPACE: return 32;      // VK_SPACE
        case SDL_SCANCODE_BACKSPACE: return 8;   // VK_BACK
        case SDL_SCANCODE_TAB: return 9;         // VK_TAB
        case SDL_SCANCODE_Q: return 'Q';
        case SDL_SCANCODE_R: return 'R';
        case SDL_SCANCODE_P: return 'P';
        case SDL_SCANCODE_A: return 'A';
        case SDL_SCANCODE_C: return 'C';
        case SDL_SCANCODE_D: return 'D';
        case SDL_SCANCODE_F: return 'F';
        case SDL_SCANCODE_S: return 'S';
        case SDL_SCANCODE_U: return 'U';
        case SDL_SCANCODE_V: return 'V';
        case SDL_SCANCODE_Y: return 'Y';
        case SDL_SCANCODE_F1: return 112;
        case SDL_SCANCODE_F2: return 113;
        case SDL_SCANCODE_F3: return 114;
        case SDL_SCANCODE_F4: return 115;
        case SDL_SCANCODE_F5: return 116;
        case SDL_SCANCODE_F6: return 117;
        case SDL_SCANCODE_F7: return 118;
        case SDL_SCANCODE_F11: return 122;
        case SDL_SCANCODE_F12: return 123;
        default: return 0;
    }
}

std::filesystem::path resolve_asset_fs_path(const char* name) {
    if (!name || !*name) return {};
#ifdef _WIN32
    std::filesystem::path p(utf8_to_wide(name));
#else
    std::filesystem::path p(name);
#endif
    if (p.is_absolute() && std::filesystem::exists(p)) return p;
    if (std::filesystem::exists(p)) return p;
    if (!g_asset_dir.empty()) {
        const auto candidate = g_asset_dir / p;
        if (std::filesystem::exists(candidate)) return candidate;
    }
    return g_asset_dir.empty() ? p : (g_asset_dir / p);
}

} // namespace

namespace th04_desktop {

double NowMs() noexcept {
    const auto elapsed = std::chrono::steady_clock::now() - g_start_clock;
    return std::chrono::duration<double, std::milli>(elapsed).count();
}

bool CreateWindowAndGL(const char* title, int width, int height) {
    if (!SDL_WasInit(SDL_INIT_VIDEO)) {
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            std::cerr << "[th04-port] SDL_Init failed: " << SDL_GetError() << "\n";
            return false;
        }
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 16);

    // Scale 640x480 cleanly to 960x720 on desktop for crisp visibility
    const int win_w = (width == 640 && height == 480) ? 960 : width;
    const int win_h = (width == 640 && height == 480) ? 720 : height;

    SDL_WindowFlags win_flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (g_smoke_mode) {
        win_flags = SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN;
    }
    g_window = SDL_CreateWindow(
        title ? title : "Touhou 04: Lotus Land Story (th04-port)",
        win_w,
        win_h,
        win_flags
    );
    if (!g_window) {
        std::cerr << "[th04-port] SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        return false;
    }
    if (!g_smoke_mode) {
        SDL_ShowWindow(g_window);
        SDL_RaiseWindow(g_window);
    }

    g_gl_ctx = SDL_GL_CreateContext(g_window);
    if (!g_gl_ctx) {
        std::cerr << "[th04-port] SDL_GL_CreateContext failed: " << SDL_GetError() << "\n";
        DestroyWindowAndGL();
        return false;
    }
    SDL_GL_SetSwapInterval(g_smoke_mode ? 0 : 1);
    if (!g_smoke_mode) {
        InitAudio();
    }
    return true;
}

void DestroyWindowAndGL() noexcept {
    ShutdownAudio();
    if (g_gl_ctx) {
        SDL_GL_DestroyContext(g_gl_ctx);
        g_gl_ctx = nullptr;
    }
    if (g_window) {
        SDL_DestroyWindow(g_window);
        g_window = nullptr;
    }
    SDL_Quit();
}

void SwapWindowBuffers() noexcept {
    if (g_window) {
        SDL_GL_SwapWindow(g_window);
    }
}

void GetDrawableSize(int* out_w, int* out_h) noexcept {
    int w = 640, h = 480;
    if (g_window) {
        SDL_GetWindowSizeInPixels(g_window, &w, &h);
    }
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
}

void* GetGLProcAddress(const char* name) noexcept {
    return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name));
}

void ToggleFullscreen() noexcept {
    if (!g_window) return;
    g_fullscreen = !g_fullscreen;
    SDL_SetWindowFullscreen(g_window, g_fullscreen);
}

bool InitAudio() {
    if (g_audio_ready) return true;
    g_audio_ready = g_audio.init([](std::int16_t* out, std::size_t frames) {
        g_synth.render_stereo_i16(out, frames);
    });
    if (!g_audio_ready) {
        std::cerr << "[th04-port] Audio device initialization failed: " << SDL_GetError() << "\n";
    }
    return g_audio_ready;
}

void ShutdownAudio() noexcept {
    if (g_audio_ready) {
        g_audio.shutdown();
        g_audio_ready = false;
    }
}

bool LoadEfcBank(const unsigned char* data, int size) {
    th04::PmdSynth prepared(th04::AudioDriver::kSampleRate);
    std::string error;
    if (!prepared.load_efc(data, size > 0 ? static_cast<std::size_t>(size) : 0, &error)) {
        std::cerr << "[th04-port] load_efc failed (" << size << " bytes): " << error << "\n";
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(g_audio.mutex());
        g_synth.adopt_efc(prepared);
    }
    return true; // prepared destroys the old bank outside the audio lock.
}

bool LoadPmdSong(const unsigned char* data, int size) {
    th04::PmdSynth prepared(th04::AudioDriver::kSampleRate);
    std::string error;
    if (!prepared.load_pmd(data, size > 0 ? static_cast<std::size_t>(size) : 0, &error)) {
        std::cerr << "[th04-port] load_pmd failed (" << size << " bytes): " << error << "\n";
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(g_audio.mutex());
        g_synth.adopt_bgm(prepared);
    }
    return true;
}

void AudioPlay() noexcept {
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    g_synth.set_paused(false);
}

void AudioPause() noexcept {
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    g_synth.set_paused(true);
}

void AudioResume() noexcept {
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    g_synth.set_paused(false);
}

void AudioStop() noexcept {
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    g_synth.stop_bgm();
}

int AudioMeasure() noexcept {
    if (!g_audio_ready) return -1;
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    return g_synth.measure();
}

void AudioSetVolume(float vol_0_1) noexcept {
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    g_synth.set_bgm_volume(std::clamp(vol_0_1, 0.0f, 1.0f));
}

void AudioPlaySe(int id) noexcept {
    if (id <= 0 || id > 15) return;
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    g_synth.play_se_id(id);
}

void RasterTextRgba(const void* ptr, int size, int codepage, unsigned char* out_rgba_bottom_up, int width) {
    if (!out_rgba_bottom_up || width <= 0) return;
    std::memset(out_rgba_bottom_up, 0, static_cast<std::size_t>(width) * 16U * 4U);
#ifdef _WIN32
    const std::wstring wtext = decode_to_wide(ptr, size, codepage);
    if (wtext.empty()) return;

    HDC hdc = CreateCompatibleDC(nullptr);
    if (!hdc) return;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -16; // top-down DIB
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        DeleteDC(hdc);
        return;
    }

    HGDIOBJ old_bmp = SelectObject(hdc, bmp);
    const wchar_t* face = (codepage == 936) ? L"SimSun" : L"MS Gothic";
    HFONT font = CreateFontW(
        -15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        (codepage == 936) ? GB2312_CHARSET : SHIFTJIS_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY,
        FIXED_PITCH | FF_DONTCARE, face
    );
    HGDIOBJ old_font = SelectObject(hdc, font);

    std::memset(bits, 0, static_cast<std::size_t>(width) * 16U * 4U);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));

    int pen_x = 0;
    for (std::size_t i = 0; i < wtext.size() && pen_x < width; ++i) {
        const wchar_t ch = wtext[i];
        const int adv = (ch < 0x80) ? 8 : 16;
        TextOutW(hdc, pen_x, 0, &ch, 1);
        pen_x += adv;
    }

    const auto* src = static_cast<const unsigned char*>(bits);
    for (int y = 0; y < 16; ++y) {
        const int dst_y = 15 - y; // OpenGL bottom-up
        for (int x = 0; x < width; ++x) {
            const std::size_t si = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4U;
            const std::size_t di = (static_cast<std::size_t>(dst_y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4U;
            const unsigned char v = src[si + 1];
            if (v >= 64) {
                out_rgba_bottom_up[di + 0] = 255;
                out_rgba_bottom_up[di + 1] = 255;
                out_rgba_bottom_up[di + 2] = 255;
                out_rgba_bottom_up[di + 3] = 255;
            }
        }
    }

    SelectObject(hdc, old_font);
    SelectObject(hdc, old_bmp);
    DeleteObject(font);
    DeleteObject(bmp);
    DeleteDC(hdc);
#else
    (void)ptr; (void)size; (void)codepage;
#endif
}

void ReportError(const char* message) noexcept {
    std::cerr << "[th04-port ERROR] " << (message ? message : "(null)") << "\n";
}

bool OpenAssetPath(const char* name, char* out_utf8_path, std::size_t out_cap) noexcept {
    if (!name || !out_utf8_path || out_cap == 0) return false;
    const auto p = resolve_asset_fs_path(name);
    const std::string s = p.u8string();
    if (s.size() + 1 > out_cap) return false;
    std::memcpy(out_utf8_path, s.c_str(), s.size() + 1);
    return true;
}

void* OpenAssetFile(const char* name, const char* mode) noexcept {
    if (!name || !mode) return nullptr;
    const auto p = resolve_asset_fs_path(name);
#ifdef _WIN32
    const std::wstring wmode = utf8_to_wide(mode);
    return _wfopen(p.c_str(), wmode.c_str());
#else
    return std::fopen(p.c_str(), mode);
#endif
}

} // namespace th04_desktop

namespace {

struct CaptureSpec {
    int frame = 0;
    std::filesystem::path path;
};

struct KeySpec {
    int start_frame = 0;
    int end_frame = 0;
    int vk = 0;
};

struct RunOptions {
    std::filesystem::path asset_dir;
    int smoke_frames = 0;
    bool smoke_render_all = false;
    bool smoke_audio = false;
    bool smoke_trace = false;
    std::filesystem::path dump_trace, replay_trace, demo_rec, replay_file, save_replay;
    int replay_stage=0;
    int segment=-1, demo=0, trace_playperf=-1, trace_turbo=-1;
    int launch_stage = -1;
    int launch_chara = 0;
    int launch_shot = 0;
    int launch_warp = 0;
    int launch_section = -1;
    bool launch_practice = false;
    std::vector<CaptureSpec> captures;
    std::vector<KeySpec> keys;
};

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
    const bool ok = (std::fwrite(png.data(), 1, png.size(), f) == png.size());
    std::fclose(f);
    return ok;
}

int run_desktop(const RunOptions& opt) {
    g_asset_dir = opt.asset_dir;
    int smoke_frames=opt.smoke_frames;
    g_smoke_mode = (smoke_frames > 0 || !opt.replay_trace.empty() || opt.demo>0);
    if(!opt.replay_trace.empty() && (opt.segment<0 || opt.demo || opt.launch_stage>=0)){
        std::cerr<<"[th04-port] --replay-trace requires --segment N and cannot be combined with --demo/--stage\n";return 1;
    }
    if(!opt.replay_file.empty() && (!opt.replay_trace.empty() || opt.demo || opt.launch_stage>=0)){
        std::cerr<<"[th04-port] --replay-file cannot be combined with another launch mode\n";return 1;
    }
    if(!opt.dump_trace.empty()&&!th04_dump_trace(opt.dump_trace.u8string().c_str()))return 1;
    if (!th05_initialize()) {
        std::cerr << "[th04-port] th05_initialize() failed.\n";
        return 1;
    }
    if (g_smoke_mode && opt.smoke_audio) {
        th04_desktop::InitAudio();
    }
    if(!opt.replay_file.empty()){
        if(!th05_replay_open(opt.replay_file.u8string().c_str(),opt.replay_stage)){th05_shutdown();return 1;}
    } else if(!opt.replay_trace.empty()){
        if(!th04_replay_trace(opt.replay_trace.u8string().c_str(),opt.segment,opt.trace_playperf,opt.trace_turbo)){th05_shutdown();return 1;}
        if(!smoke_frames)smoke_frames=th04_trace_frame_count();
    } else if(opt.demo){
        if(!th04_launch_demo(opt.demo,opt.demo_rec.u8string().c_str())){th05_shutdown();return 1;}
        if(!smoke_frames)smoke_frames=4200;
    } else if (opt.launch_practice && opt.launch_stage >= 0) {
        if (!th04_launch_practice(opt.launch_stage, opt.launch_chara, opt.launch_shot, opt.launch_warp, std::max(0, opt.launch_section))) {
            std::cerr << "[th04-port] th04_launch_practice() failed.\n";
            return 1;
        }
    } else if (opt.launch_stage >= 0) {
        if (!th04_launch_stage(opt.launch_stage, opt.launch_chara, opt.launch_shot, opt.launch_warp)) {
            std::cerr << "[th04-port] th04_launch_stage() failed.\n";
            return 1;
        }
    }

    if (smoke_frames > 0) {
        std::vector<uint8_t> rgba(640 * 480 * 4);
        std::string last_status;
        for (int f = 0; f < smoke_frames && th05_alive(); ++f) {
            for (const auto& k : opt.keys) {
                if (f == k.start_frame) th05_key(k.vk, 1);
                if (f == k.end_frame) th05_key(k.vk, 0);
            }
            bool want_capture = false;
            for (const auto& c : opt.captures) {
                if (c.frame == f) { want_capture = true; break; }
            }
            th05_tick((want_capture || opt.smoke_render_all) ? 1 : 0);
            if (opt.smoke_trace) {
                char buf[256]{};
                th04_debug_status(buf, sizeof(buf));
                if (last_status != buf) {
                    std::cout << "[trace f=" << f << "] " << buf << "\n";
                    last_status = buf;
                }
            }
            if (!th05_alive()) {
                std::cerr << "[th04-port] th05_alive() became false at frame " << f << "\n";
                break;
            }
            if (want_capture) {
                th05_read_framebuffer(rgba.data());
                for (const auto& c : opt.captures) {
                    if (c.frame == f) {
                        if (write_rgba_png(c.path, rgba.data(), 640, 480)) {
                            std::cout << "[th04-port] Captured frame " << f << " -> " << c.path.u8string() << "\n";
                        } else {
                            std::cerr << "[th04-port] Failed to write capture " << c.path.u8string() << "\n";
                        }
                    }
                }
            }
        }
        const bool success=th05_alive()!=0;
        const bool complete=opt.replay_trace.empty()||th04_trace_complete();
        if(opt.demo||!opt.replay_trace.empty()){
            char status[512]{};th04_debug_status(status,sizeof(status));
            std::cout<<"[trace-end] "<<status<<" complete="<<complete<<"\n";
            if(!complete)std::cerr<<"[trace] Replay incomplete: simulation stopped/blocked before the recorded endpoint. No golden states were forced.\n";
        }
        const bool saved=opt.save_replay.empty()||th05_replay_save(opt.save_replay.u8string().c_str());
        th05_shutdown();
        return !success||!saved?1:complete?0:2;
    }

    double last_ms = th04_desktop::NowMs();
    double accumulator_s = 0.0;
    bool running = true;

    while (running && th05_alive()) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                running = false;
            } else if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) {
                const bool down = (ev.type == SDL_EVENT_KEY_DOWN);
                if (down && ev.key.scancode == SDL_SCANCODE_F11) {
                    th04_desktop::ToggleFullscreen();
                    continue;
                }
                const int vk = sdl_scancode_to_vk(ev.key.scancode);
                if (vk != 0) {
                    th05_key(vk, down ? 1 : 0);
                }
            } else if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                th05_focus(0);
            } else if (ev.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
                th05_focus(1);
            }
        }

        const double now_ms = th04_desktop::NowMs();
        double dt_s = (now_ms - last_ms) / 1000.0;
        last_ms = now_ms;
        if (dt_s > 0.07) dt_s = 0.07;
        accumulator_s += dt_s;

        const double step_s = std::max(0.005, th05_frame_seconds());
        int steps = 0;
        while (accumulator_s >= step_s && steps < 4 && th05_alive()) {
            const bool is_last = (accumulator_s - step_s < step_s) || (steps == 3);
            th05_tick(is_last ? 1 : 0);
            accumulator_s -= step_s;
            ++steps;
        }
        if (steps > 0) {
            th05_present();
            th04_desktop::SwapWindowBuffers();
        }
        SDL_Delay(1);
    }

    th05_shutdown();
    return 0;
}

} // namespace

#ifdef _WIN32
static std::filesystem::path discover_default_asset_dir() {
    auto has_th04_assets = [](const std::filesystem::path& dir) {
        std::error_code ec;
        return std::filesystem::is_regular_file(dir / L"\u6771\u65b9\u5e7b\u60f3.\u90f7", ec)
            || std::filesystem::is_regular_file(dir / L"\u5e7b\u60f3\u90f7ED.DAT", ec);
    };
    if (const wchar_t* env = _wgetenv(L"TH04_ASSETS_DIR"); env && *env) {
        std::filesystem::path p(env);
        if (has_th04_assets(p)) return p;
    }
    wchar_t exe_buf[MAX_PATH]{};
    std::filesystem::path exe_dir;
    if (GetModuleFileNameW(nullptr, exe_buf, MAX_PATH) > 0) {
        exe_dir = std::filesystem::path(exe_buf).parent_path();
    }
    const std::filesystem::path candidates[] = {
        std::filesystem::path(L"GENSO"),
        std::filesystem::path(L"."),
        exe_dir / L"GENSO",
        exe_dir,
        exe_dir.parent_path() / L"GENSO",
    };
    for (const auto& c : candidates) {
        if (!c.empty() && has_th04_assets(c)) return c;
    }
    return std::filesystem::path(L".");
}

int wmain(int argc, wchar_t* argv[]) {
    SetConsoleOutputCP(CP_UTF8);
    RunOptions opt;
    opt.asset_dir = discover_default_asset_dir();
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if ((a == L"--assets" || a == L"--data") && i + 1 < argc) {
            opt.asset_dir = std::filesystem::path(argv[++i]);
        } else if (a == L"--smoke-frames" && i + 1 < argc) {
            opt.smoke_frames = std::stoi(argv[++i]);
        } else if (a == L"--render-all") {
            opt.smoke_render_all = true;
        } else if (a == L"--with-audio") {
            opt.smoke_audio = true;
        } else if (a == L"--dump-trace" && i+1<argc) {
            opt.dump_trace=std::filesystem::path(argv[++i]);
        } else if (a == L"--replay-trace" && i+1<argc) {
            opt.replay_trace=std::filesystem::path(argv[++i]);
        } else if (a == L"--segment" && i+1<argc) {
            opt.segment=std::stoi(argv[++i]);
        } else if (a == L"--replay-file" && i+1<argc) {
            opt.replay_file=std::filesystem::path(argv[++i]);
        } else if (a == L"--replay-stage" && i+1<argc) {
            opt.replay_stage=std::stoi(argv[++i]);
        } else if (a == L"--save-replay" && i+1<argc) {
            opt.save_replay=std::filesystem::path(argv[++i]);
        } else if (a == L"--demo-rec" && i+1<argc) {
            opt.demo_rec=std::filesystem::path(argv[++i]);
        } else if (a == L"--demo" && i+1<argc) {
            opt.demo=std::stoi(argv[++i]);
        } else if (a == L"--trace-playperf" && i+1<argc) {
            opt.trace_playperf=std::stoi(argv[++i]);
        } else if (a == L"--trace-turbo" && i+1<argc) {
            opt.trace_turbo=std::stoi(argv[++i]);
        } else if (a == L"--trace") {
            opt.smoke_trace = true;
        } else if (a == L"--stage" && i + 1 < argc) {
            opt.launch_stage = std::stoi(argv[++i]);
        } else if (a == L"--chara" && i + 1 < argc) {
            opt.launch_chara = std::stoi(argv[++i]);
        } else if (a == L"--shot" && i + 1 < argc) {
            opt.launch_shot = std::stoi(argv[++i]);
        } else if (a == L"--warp" && i + 1 < argc) {
            opt.launch_warp = std::stoi(argv[++i]);
        } else if (a == L"--practice") {
            opt.launch_practice = true;
        } else if (a == L"--section" && i + 1 < argc) {
            opt.launch_section = std::stoi(argv[++i]);
        } else if (a == L"--capture" && i + 1 < argc) {
            std::wstring spec = argv[++i];
            const auto colon = spec.find(L':');
            if (colon != std::wstring::npos) {
                CaptureSpec c;
                c.frame = std::stoi(spec.substr(0, colon));
                c.path = std::filesystem::path(spec.substr(colon + 1));
                opt.captures.push_back(std::move(c));
            }
        } else if (a == L"--key" && i + 1 < argc) {
            std::wstring spec = argv[++i];
            const auto dash = spec.find(L'-');
            const auto colon = spec.find(L':');
            if (dash != std::wstring::npos && colon != std::wstring::npos && dash < colon) {
                KeySpec k;
                k.start_frame = std::stoi(spec.substr(0, dash));
                k.end_frame = std::stoi(spec.substr(dash + 1, colon - dash - 1));
                k.vk = std::stoi(spec.substr(colon + 1));
                opt.keys.push_back(k);
            }
        } else if (!a.empty() && a[0] != L'-') {
            opt.asset_dir = std::filesystem::path(a);
        }
    }
    return run_desktop(opt);
}
#else
int main(int argc, char* argv[]) {
    RunOptions opt;
    opt.asset_dir = (argc >= 2) ? std::filesystem::path(argv[1]) : std::filesystem::path(".");
    return run_desktop(opt);
}
#endif
