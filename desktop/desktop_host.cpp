#ifdef TH04_MOTION_AUDIT
#include "motion_audit.hpp"
#include <GL/gl.h>
#endif
#include "desktop_host.hpp"
#include "display_viewport.hpp"
#include "frame_pacer.hpp"
#include "archive_assets.hpp"
#include "../Game/Original/OriginalFeatures.h"

#include "audio_driver.hpp"
#include "frame_dump.hpp"
#include "pmd_synth.hpp"
#include "efs_beeper.hpp"

#include <SDL3/SDL.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cwchar>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

extern "C" {
int th05_initialize();
int th05_tick(int render);
void th05_present();
void th05_post_present();
double th05_frame_seconds();
int th05_motion(double fraction,int redraw);
int th05_alive();
int th04_current_stage_frame();
void th05_key(int key, int down);
void th04_about_letter(int letter);
int th04_editing_setup_number();
void th05_clear();
void th05_focus(int active);
void th05_mouse(double x, double y, int down);
void th05_shutdown();
void th05_read_framebuffer(unsigned char* out_rgba640x480);
int th05_draw();
void th04_set_seed(uint32_t seed);
int th04_live_init(const char* json);
void th04_live_idle();
int th04_live_frame(int frame,int key,int shift,int render);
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
int g_display_aspect = 0;
bool g_smoke_mode = false;
bool g_muted = false;
bool g_unpaced = false;
int g_win_rect[4] = {0,0,0,0};

th04::EfsBeeper g_beeper(th04::AudioDriver::kSampleRate);
th04::PmdSynth g_synth(th04::AudioDriver::kSampleRate);
th04::AudioDriver g_audio;
bool g_audio_ready = false;
bool g_audio_focused = true; // Protected by g_audio.mutex(), independent of playback and volume.
std::array<std::uint8_t, 0x2000> g_external_rhythm_rom{};
bool g_external_rhythm_rom_loaded = false;
bool g_external_rhythm_rom_probed = false;
struct AlbumPlayer {
    std::vector<std::int16_t> pcm;
    std::size_t position=0;
    float volume=1;
    bool playing=false;
    int fadeLeft=0,fadeFrames=0;

    void mix(std::int16_t* out,std::size_t frames) {
        if(!playing || pcm.empty())return;
        for(std::size_t i=0;i<frames;++i){
            const float gain=.70f*volume*(fadeFrames?float(fadeLeft)/fadeFrames:1.f);
            for(int channel=0;channel<2;++channel){
                *out=static_cast<std::int16_t>(std::clamp(int(*out)+int(pcm[position++]*gain),-32768,32767));
                ++out;
            }
            if(position==pcm.size())position=0;
            if(fadeLeft && --fadeLeft==0){playing=false;break;}
        }
    }
};
AlbumPlayer g_album;

std::filesystem::path g_asset_dir;
th04_desktop::ArchiveAssets g_archive;
bool g_explicit_asset_dir = false;
std::string g_last_error;
bool g_scancode_down[SDL_SCANCODE_COUNT]{};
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
        case SDL_SCANCODE_KP_6: return 39;
    case SDL_SCANCODE_KP_7: return 103;
    case SDL_SCANCODE_KP_9: return 105;
    case SDL_SCANCODE_KP_1: return 97;
    case SDL_SCANCODE_KP_3: return 99;       // VK_RIGHT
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
        case SDL_SCANCODE_GRAVE: return 192;   // VK_OEM_3
        case SDL_SCANCODE_TAB: return 9;         // VK_TAB
        case SDL_SCANCODE_PAGEUP: return 33;     // VK_PRIOR
        case SDL_SCANCODE_PAGEDOWN: return 34;   // VK_NEXT
        case SDL_SCANCODE_END: return 35;        // VK_END
        case SDL_SCANCODE_HOME: return 36;       // VK_HOME
        case SDL_SCANCODE_DELETE: return 46;     // VK_DELETE
        case SDL_SCANCODE_0: return '0';
        case SDL_SCANCODE_1: return '1';
        case SDL_SCANCODE_2: return '2';
        case SDL_SCANCODE_3: return '3';
        case SDL_SCANCODE_4: return '4';
        case SDL_SCANCODE_5: return '5';
        case SDL_SCANCODE_6: return '6';
        case SDL_SCANCODE_7: return '7';
        case SDL_SCANCODE_8: return '8';
        case SDL_SCANCODE_9: return '9';
        case SDL_SCANCODE_KP_0: return 96;       // VK_NUMPAD0
        case SDL_SCANCODE_KP_5: return 101;      // VK_NUMPAD5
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

bool is_vk_held(int vk) noexcept {
    static constexpr SDL_Scancode kMapped[] = {
        SDL_SCANCODE_UP, SDL_SCANCODE_KP_8, SDL_SCANCODE_DOWN, SDL_SCANCODE_KP_2,
        SDL_SCANCODE_LEFT, SDL_SCANCODE_KP_4, SDL_SCANCODE_RIGHT, SDL_SCANCODE_KP_6,
        SDL_SCANCODE_KP_7, SDL_SCANCODE_KP_9, SDL_SCANCODE_KP_1, SDL_SCANCODE_KP_3,
        SDL_SCANCODE_Z, SDL_SCANCODE_J, SDL_SCANCODE_X, SDL_SCANCODE_K,
        SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT, SDL_SCANCODE_LCTRL, SDL_SCANCODE_RCTRL,
        SDL_SCANCODE_ESCAPE, SDL_SCANCODE_RETURN, SDL_SCANCODE_KP_ENTER, SDL_SCANCODE_SPACE,
        SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_TAB, SDL_SCANCODE_GRAVE,
        SDL_SCANCODE_PAGEUP, SDL_SCANCODE_PAGEDOWN, SDL_SCANCODE_END, SDL_SCANCODE_HOME, SDL_SCANCODE_DELETE,
        SDL_SCANCODE_0, SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4,
        SDL_SCANCODE_5, SDL_SCANCODE_6, SDL_SCANCODE_7, SDL_SCANCODE_8, SDL_SCANCODE_9,
        SDL_SCANCODE_KP_0, SDL_SCANCODE_KP_5,
        SDL_SCANCODE_Q, SDL_SCANCODE_R, SDL_SCANCODE_P, SDL_SCANCODE_A, SDL_SCANCODE_C,
        SDL_SCANCODE_D, SDL_SCANCODE_F, SDL_SCANCODE_S, SDL_SCANCODE_U, SDL_SCANCODE_V, SDL_SCANCODE_Y,
        SDL_SCANCODE_F1, SDL_SCANCODE_F2, SDL_SCANCODE_F3, SDL_SCANCODE_F4,
        SDL_SCANCODE_F5, SDL_SCANCODE_F6, SDL_SCANCODE_F7, SDL_SCANCODE_F11, SDL_SCANCODE_F12,
    };
    for (SDL_Scancode s : kMapped) {
        if (g_scancode_down[s] && sdl_scancode_to_vk(s) == vk) return true;
    }
    return false;
}

bool map_window_point_to_game(float win_x, float win_y, double& out_x, double& out_y) noexcept {
    if (!g_window) return false;
    int win_w = 640, win_h = 480;
    SDL_GetWindowSize(g_window, &win_w, &win_h);
    if (win_w <= 0 || win_h <= 0) return false;
    int pixel_w, pixel_h;
    if (!SDL_GetWindowSizeInPixels(g_window, &pixel_w, &pixel_h)) return false;
    const auto viewport = th04_desktop::GetDisplayViewport(pixel_w, pixel_h);
    return viewport.mapPointer(double(win_x) * pixel_w / win_w, double(win_y) * pixel_h / win_h,
                               out_x, out_y);
}

std::filesystem::path resolve_asset_fs_path(const char* name) {
    if (!name || !*name) return {};
#ifdef _WIN32
    std::filesystem::path p(utf8_to_wide(name));
#else
    std::filesystem::path p(name);
#endif
    std::error_code ec;
    if (p.is_absolute()) return p;
    // WIN-04: Explicit --assets directory takes priority over CWD so a stray broken file in CWD cannot shadow it.
    if (g_explicit_asset_dir && !g_asset_dir.empty()) {
        return g_asset_dir / p;
    }
    if (std::filesystem::exists(p, ec)) return p;
    if (!g_asset_dir.empty()) {
        const auto candidate = g_asset_dir / p;
        if (std::filesystem::exists(candidate, ec)) return candidate;
    }
    return g_asset_dir.empty() ? p : (g_asset_dir / p);
}

} // namespace

namespace th04_desktop {

double NowMs() noexcept {
    const auto elapsed = std::chrono::steady_clock::now() - g_start_clock;
    return std::chrono::duration<double, std::milli>(elapsed).count();
}

DisplayViewport GetDisplayViewport(int w, int h) noexcept {
    return DisplayViewport::fit(w, h, g_display_aspect);
}

void SetDisplayAspect(int mode) noexcept {
    g_display_aspect = mode;
    const auto ratio = aspectRatio(mode);
    // A positioned comparison window or a fullscreen desktop owns its size.
    if (!g_window || !ratio.x || g_win_rect[2] || g_smoke_mode ||
        (SDL_GetWindowFlags(g_window) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED))) return;
    int w, h;
    if (!SDL_GetWindowSize(g_window, &w, &h) || w <= 0) return;
    int target = ratio.heightFor(w);
    SDL_Rect bounds;
    if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(g_window), &bounds)) {
        int top = 0, bottom = 0;
        SDL_GetWindowBordersSize(g_window, &top, nullptr, &bottom, nullptr);
        const int available = bounds.h - top - bottom;
        if (available > 0 && target > available) {
            w = available * ratio.x / ratio.y;
            target = ratio.heightFor(w);
        }
    }
    if (target > 0) SDL_SetWindowSize(g_window, w, target);
}

bool CreateWindowAndGL(const char* title, int width, int height) {
    if (!SDL_WasInit(SDL_INIT_VIDEO)) {
#ifdef _WIN32
        // Use the same icon group as Explorer for the taskbar and title bar.
        SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1");
        SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "1");
#endif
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

    const bool standard = width == 640 && height == 480;
    const int win_w = g_win_rect[2] > 0 ? g_win_rect[2] : standard ? 960 : width;
    const auto ratio = aspectRatio(g_display_aspect);
    const int win_h = g_win_rect[3] > 0 ? g_win_rect[3] :
        standard ? (ratio.x ? ratio.heightFor(win_w) : 600) : height;

    SDL_WindowFlags win_flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    // Create placed windows hidden; show only after their initial position is set.
    if (g_smoke_mode) win_flags=SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN;
    else if(g_win_rect[2]>0) win_flags |= SDL_WINDOW_HIDDEN;
    g_window = SDL_CreateWindow(
        title ? title : "Touhou 04: Lotus Land Story (th04-port)",
#ifdef TH04_MOTION_AUDIT
        g_smoke_mode && std::getenv("TH04_AUDIT_SCREEN") ? 1280 : win_w,
        g_smoke_mode && std::getenv("TH04_AUDIT_SCREEN") ? 800 : win_h,
#else
        win_w,
        win_h,
#endif
        win_flags
    );
    if (!g_window) {
        std::cerr << "[th04-port] SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        return false;
    }
    if(g_win_rect[2]>0) SDL_SetWindowPosition(g_window,g_win_rect[0],g_win_rect[1]);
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
    SDL_GL_SetSwapInterval((g_smoke_mode || g_unpaced) ? 0 : 1);
    if (!g_smoke_mode) {
        SetAudioFocused((SDL_GetWindowFlags(g_window) & SDL_WINDOW_INPUT_FOCUS) != 0);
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

double GetDisplayRefreshHz() noexcept {
    if (!g_window) return 0.0;
    const SDL_DisplayID display = SDL_GetDisplayForWindow(g_window);
    if (!display) return 0.0;
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(display);
    if (!mode || mode->refresh_rate <= 0.0f) return 0.0;
    return static_cast<double>(mode->refresh_rate);
}

void* GetGLProcAddress(const char* name) noexcept {
    return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name));
}

void ToggleFullscreen() noexcept {
    if (!g_window) return;
    // WIN-07: derive current state from SDL window flags and only flip on success.
    const bool currently_fs = (SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN) != 0;
    const bool target = !currently_fs;
    if (SDL_SetWindowFullscreen(g_window, target)) {
        g_fullscreen = target;
    } else {
        g_fullscreen = currently_fs;
        std::cerr << "[th04-port] SDL_SetWindowFullscreen failed: " << SDL_GetError() << "\n";
    }
}

void SetAudioFocused(bool focused) noexcept {
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    g_audio_focused = focused;
}

// AudioDriver holds the audio mutex. Let music advance and effects expire in
// the background, then silence the complete mix without changing player state.
static void MixAudio(std::int16_t* out, std::size_t frames) {
    g_synth.render_stereo_i16(out, frames);
    g_beeper.mix(out, frames);
    g_album.mix(out, frames);
    if (!g_audio_focused) {
        std::fill_n(out, frames * th04::AudioDriver::kChannels, std::int16_t{0});
    }
}

#if defined(TH04_ROUND2_TEST)
void RenderAudioForTest(std::int16_t* out, std::size_t frames) {
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    MixAudio(out, frames);
}
#endif

bool InitAudio() {
    if (!g_external_rhythm_rom_probed) {
        g_external_rhythm_rom_probed = true;
        const std::filesystem::path candidates[] = {
            resolve_asset_fs_path("ym2608_adpcm_rom.bin"),
            std::filesystem::path("GENSO") / "ym2608_adpcm_rom.bin",
            std::filesystem::path("ym2608_adpcm_rom.bin"),
        };
        for (const auto& path : candidates) {
            if (path.empty()) continue;
            std::error_code ec;
            if (!std::filesystem::is_regular_file(path, ec) ||
                std::filesystem::file_size(path, ec) != g_external_rhythm_rom.size()) {
                continue;
            }
            std::ifstream stream(path, std::ios::binary);
            if (stream && stream.read(reinterpret_cast<char*>(g_external_rhythm_rom.data()),
                                      static_cast<std::streamsize>(g_external_rhythm_rom.size()))) {
                g_external_rhythm_rom_loaded = true;
                g_synth.load_rhythm_rom(g_external_rhythm_rom.data(), g_external_rhythm_rom.size());
                break;
            }
        }
    }
    if (g_muted) return true;
    if (g_audio_ready) return true;
    g_audio_ready = g_audio.init(MixAudio);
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

bool LoadEfsBank(const unsigned char* data, int size) {
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    return size > 0 && g_beeper.load(data, size);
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

bool AkyuAvailable() {
    return std::filesystem::is_regular_file(resolve_asset_fs_path("akyu/01.pcm"));
}

bool LoadPmdSong(const unsigned char* data, int size, int album, float gain, bool board_26) {
    th04::PmdSynth prepared(th04::AudioDriver::kSampleRate);
    if (g_external_rhythm_rom_loaded) {
        prepared.load_rhythm_rom(g_external_rhythm_rom.data(), g_external_rhythm_rom.size());
    }
    std::string error;
    if (!prepared.load_pmd(data, size > 0 ? static_cast<std::size_t>(size) : 0, &error, board_26)) {
        std::cerr << "[th04-port] load_pmd failed (" << size << " bytes): " << error << "\n";
        return false;
    }
    AlbumPlayer next;
    next.volume=gain;
    if(album){
        char file[32];
        std::snprintf(file,sizeof(file),"akyu/%02d.pcm",album);
        std::ifstream stream(resolve_asset_fs_path(file),std::ios::binary|std::ios::ate);
        const auto bytes=stream.tellg();
        if(bytes<=0 || std::streamoff(bytes)%4!=0)return false;
        next.pcm.resize(std::size_t(bytes)/sizeof(std::int16_t));
        stream.seekg(0);
        if(!stream.read(reinterpret_cast<char*>(next.pcm.data()),bytes))return false;
    }
    {
        std::lock_guard<std::mutex> lock(g_audio.mutex());
        std::swap(next,g_album);
        g_synth.adopt_bgm(prepared);
        g_synth.set_bgm_volume(album?0.f:gain);
    }
    return true;
}

void AudioPlay() noexcept {
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    g_album.playing=true;
    g_synth.set_paused(false);
}

void AudioPause() noexcept {
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    g_album.playing=false;
    g_synth.set_paused(true);
}

void AudioResume() noexcept {
    AudioPlay();
}

void AudioStop() noexcept {
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    g_album.playing=false;
    g_album.pcm.clear();
    g_synth.stop_bgm();
}

int AudioMeasure() noexcept {
    if (!g_audio_ready) return -1;
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    return g_synth.measure();
}

void AudioSetVolume(float vol_0_1) noexcept {
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    g_album.volume=std::clamp(vol_0_1,0.f,1.f);
    g_synth.set_bgm_volume(g_album.pcm.empty()?g_album.volume:0.f);
}

void AudioFadeOut(int speed) noexcept {
    if (speed <= 0 || speed > 255) return;
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    g_synth.start_fadeout(4.7f / static_cast<float>(speed));
    g_album.fadeFrames=g_album.fadeLeft=int(4.7f*th04::AudioDriver::kSampleRate/speed);
}

void AudioSetEffectVolume(float volume) noexcept {
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    g_synth.set_se_volume(volume);
    g_beeper.volume(volume);
}

void AudioPlaySe(int id, bool beep) noexcept {
    if (id <= 0 || id > 15) return;
    std::lock_guard<std::mutex> lock(g_audio.mutex());
    if (beep) {
        g_synth.play_se_id(0);
        g_beeper.play(id);
    } else {
        g_beeper.stop();
        g_synth.play_se_id(id);
    }
}

// Match web/font-cells.mjs. MS Gothic supplies the English mode's fixed-width
// Latin cells and Japanese kana. Shared Han and punctuation follow the locale.
static bool use_chinese_face(unsigned cp) {
    if (cp < 128 || (cp >= 0x3040 && cp <= 0x30ff) || (cp >= 0xff61 && cp <= 0xff9f))
        return false;
    if ((cp >= 0x00c0 && cp <= 0x024f && cp != 0x00d7 && cp != 0x00f7) ||
        (cp >= 0xff10 && cp <= 0xff19) || (cp >= 0xff21 && cp <= 0xff3a) ||
        (cp >= 0xff41 && cp <= 0xff5a))
        return false;
    return true;
}

void RasterTextRgba(const void* ptr, int size, int codepage, unsigned char* out_rgba, int width, bool chinese, bool ui, int fontSize) {
    if (!out_rgba || width <= 0) return;
    std::memset(out_rgba, 0, static_cast<std::size_t>(width) * 16U * 4U);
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
    // Create at most one font per face for this rasterization, even in mixed lines.
    HFONT fonts[2]{};
    const auto old_font = GetCurrentObject(hdc, OBJ_FONT);
    int current = -1;

    std::memset(bits, 0, static_cast<std::size_t>(width) * 16U * 4U);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));

    int pen_x = 0;
    for (std::size_t i = 0; i < wtext.size() && pen_x < width; ++i) {
        const wchar_t ch = wtext[i];
        const int face = chinese && use_chinese_face(ch);
        if (face != current) {
            if (!fonts[face]) {
                fonts[face] = CreateFontW(
                    -fontSize, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                    face ? GB2312_CHARSET : SHIFTJIS_CHARSET,
                    OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY,
                    FIXED_PITCH | FF_DONTCARE, face ? L"SimSun" : L"MS Gothic");
            }
            if (fonts[face]) SelectObject(hdc, fonts[face]);
            current = face;
        }
        const int adv = (ch < 0x80 || (ch >= 0xff61 && ch <= 0xff9f)) ? fontSize/2 : fontSize;
        TextOutW(hdc, pen_x, (16-fontSize)/2, &ch, 1);
        pen_x += adv;
    }

    const auto* src = static_cast<const unsigned char*>(bits);
    for (int y = 0; y < 16; ++y) {
        const int dst_y = ui ? y : 15 - y;
        for (int x = 0; x < width; ++x) {
            const std::size_t si = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4U;
            const std::size_t di = (static_cast<std::size_t>(dst_y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4U;
            const unsigned char v = src[si + 1];
            if (v >= 96) {
                out_rgba[di + 0] = 255;
                out_rgba[di + 1] = 255;
                out_rgba[di + 2] = 255;
                out_rgba[di + 3] = 255;
            }
        }
    }

    SelectObject(hdc, old_font);
    SelectObject(hdc, old_bmp);
    for (HFONT font : fonts) if (font) DeleteObject(font);
    DeleteObject(bmp);
    DeleteDC(hdc);
#else
    (void)ptr; (void)size; (void)codepage;
#endif
}

void ReportError(const char* message) noexcept {
    if (message && *message) g_last_error = message;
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
    if (g_archive.containsName(name))
        return std::strcmp(mode, "rb") == 0 ? g_archive.open(name) : nullptr;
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
    bool explicit_asset_dir = false;
    int smoke_frames = 0;
    bool smoke_render_all = false;
    bool smoke_audio = false;
    bool smoke_trace = false;
    std::filesystem::path dump_trace, replay_trace, demo_rec, replay_file, save_replay, dump_frames;
    int replay_stage=0;
    int segment=-1, demo=0, trace_playperf=-1, trace_turbo=-1;
    int launch_stage = -1;
    int launch_chara = 0;
    int launch_shot = 0;
    int launch_warp = 0;
    int launch_section = -1;
    bool launch_practice = false;
    bool live_mirror=false,watch=false,mute=false,seed_known=false;
    uint32_t seed=0;
    int win_rect[4]={0,0,0,0};
    std::vector<CaptureSpec> captures;
    std::vector<KeySpec> keys;
};

using th04::capture::FrameDump;
using th04::capture::write_rgba_png;

// Flat NDJSON command decoder. Strings support JSON escapes, including UTF-16
// surrogate pairs from Python's default ensure_ascii=True serialization.
std::map<std::string,std::string> command_fields(const std::string& line) {
    std::size_t p=0;
    auto ws=[&]{while(p<line.size()&&std::strchr(" \t\r\n",line[p]))++p;};
    auto string=[&]() {
        std::string out;
        if(p>=line.size()||line[p++]!='"')throw std::runtime_error("Expected JSON string");
        auto hex=[&](){unsigned n=0;for(int i=0;i<4;++i){if(p>=line.size())throw std::runtime_error("Short JSON escape");const char c=line[p++];n<<=4;if(c>='0'&&c<='9')n+=c-'0';else if(c>='a'&&c<='f')n+=c-'a'+10;else if(c>='A'&&c<='F')n+=c-'A'+10;else throw std::runtime_error("Bad JSON escape");}return n;};
        while(p<line.size()){
            char c=line[p++];if(c=='"')return out;
            if(c!='\\'){out+=c;continue;}
            if(p==line.size())break;c=line[p++];
            if(c=='u'){
                unsigned cp=hex();
                if(cp>=0xd800&&cp<=0xdbff){if(line.substr(p,2)!="\\u")throw std::runtime_error("Missing low surrogate");p+=2;const unsigned low=hex();if(low<0xdc00||low>0xdfff)throw std::runtime_error("Bad low surrogate");cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);}
                if(cp<0x80)out+=char(cp);
                else if(cp<0x800){out+=char(0xc0|(cp>>6));out+=char(0x80|(cp&63));}
                else if(cp<0x10000){out+=char(0xe0|(cp>>12));out+=char(0x80|((cp>>6)&63));out+=char(0x80|(cp&63));}
                else {out+=char(0xf0|(cp>>18));out+=char(0x80|((cp>>12)&63));out+=char(0x80|((cp>>6)&63));out+=char(0x80|(cp&63));}
            } else if(c=='n')out+='\n';else if(c=='r')out+='\r';else if(c=='t')out+='\t';else if(c=='b')out+='\b';else if(c=='f')out+='\f';else if(c=='"'||c=='\\'||c=='/')out+=c;else throw std::runtime_error("Bad JSON escape");
        }
        throw std::runtime_error("Unterminated JSON string");
    };
    std::map<std::string,std::string> fields;ws();
    if(p>=line.size()||line[p++]!='{')throw std::runtime_error("Expected command object");ws();
    while(p<line.size()&&line[p]!='}'){
        const auto key=string();ws();if(p>=line.size()||line[p++]!=':')throw std::runtime_error("Expected colon");ws();
        std::string value;
        if(p<line.size()&&line[p]=='"')value=string();
        else {const auto begin=p;int depth=0;bool quoted=false,escape=false;
            for(;p<line.size();++p){const char c=line[p];if(quoted){if(escape)escape=false;else if(c=='\\')escape=true;else if(c=='"')quoted=false;continue;}if(c=='"')quoted=true;else if(c=='['||c=='{')++depth;else if(c==']')--depth;else if(c=='}'){if(depth==0)break;--depth;}else if(c==','&&depth==0)break;}
            value=line.substr(begin,p-begin);
        }
        fields[key]=value;ws();if(p<line.size()&&line[p]==','){++p;ws();}else break;
    }
    if(p>=line.size()||line[p++]!='}')throw std::runtime_error("Expected closing brace");ws();if(p!=line.size())throw std::runtime_error("Trailing JSON data");
    return fields;
}

bool poll_mirror_event(SDL_Event& ev) {
    if (!SDL_PollEvent(&ev)) return false;
    if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) th04_desktop::SetAudioFocused(false);
    if (ev.type == SDL_EVENT_WINDOW_FOCUS_GAINED) th04_desktop::SetAudioFocused(true);
    return true;
}

int run_live_mirror(FrameDump& frames) {
#ifdef _WIN32
    HANDLE input=GetStdHandle(STD_INPUT_HANDLE);
    if(input==INVALID_HANDLE_VALUE||GetFileType(input)!=FILE_TYPE_PIPE){std::cerr<<"[mirror] stdin must be an NDJSON pipe\n";return 1;}
    bool running=true,eof=false,active=false;int next_body=0,active_segment=1;std::string pending;
    std::vector<uint8_t> rgba(640*480*4);
    th04_live_idle();th05_draw();th05_present();th04_desktop::SwapWindowBuffers();
    while(running&&th05_alive()){
        SDL_Event ev;bool repaint=false;
        while(poll_mirror_event(ev)){
            if(ev.type==SDL_EVENT_QUIT||(ev.type==SDL_EVENT_KEY_DOWN&&ev.key.scancode==SDL_SCANCODE_ESCAPE))running=false;
            if(ev.type==SDL_EVENT_KEY_DOWN&&!ev.key.repeat&&ev.key.scancode==SDL_SCANCODE_F11)th04_desktop::ToggleFullscreen();
            if(ev.type==SDL_EVENT_WINDOW_EXPOSED||ev.type==SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)repaint=true;
        }
        if(!running)break;
        DWORD available=0;
        if(!eof&&!PeekNamedPipe(input,nullptr,0,nullptr,&available,nullptr)){
            if(GetLastError()==ERROR_BROKEN_PIPE)eof=true;else {std::cerr<<"[mirror] PeekNamedPipe failed\n";return 1;}
        }
        if(available){char bytes[65536];DWORD got=0;
            if(!ReadFile(input,bytes,std::min<DWORD>(available,sizeof(bytes)),&got,nullptr)||!got)eof=true;
            else pending.append(bytes,got);
        }
        if(pending.size()>4*1024*1024){std::cerr<<"[mirror] Oversized command buffer\n";return 1;}
        bool dirty=repaint,needs_draw=false;const double deadline=th04_desktop::NowMs()+8;
        while(running){
            const auto end=pending.find('\n');if(end==std::string::npos)break;
            const auto line=pending.substr(0,end);pending.erase(0,end+1);if(line.empty())continue;
            try {
                const auto fields=command_fields(line);
                const auto type=fields.at("type");
                if(type=="quit")running=false;
                else if(type=="title")SDL_SetWindowTitle(g_window,fields.at("text").c_str());
                else if(type=="idle"){
                    if(frames.enabled()&&!frames.flush())throw std::runtime_error("Frame dump flush failed");
                    th04_live_idle();active=false;th05_draw();dirty=true;
                }
                else if(type=="stage_init"){
                    if(!th04_live_init(line.c_str()))return 1;
                    if(frames.enabled())active_segment=fields.count("segment")?std::stoi(fields.at("segment")):1;
                    active=true;next_body=0;needs_draw=true;dirty=true;
                }else if(type=="frame"){
                    if(!active)throw std::runtime_error("frame without stage_init");
                    const int frame=std::stoi(fields.at("frame"));
                    if(frame<next_body||frame>65535)throw std::runtime_error("Non-monotonic/invalid body");
                    const int key=std::stoi(fields.at("key")),shift=std::stoi(fields.at("shift"));
                    if(key<0||key>65535||shift<0||shift>255)throw std::runtime_error("Invalid input");
                    if(frames.enabled()&&fields.count("segment"))active_segment=std::stoi(fields.at("segment"));
                    while(next_body<=frame){
                        const bool dumping=frames.enabled();
                        if(!th04_live_frame(next_body,next_body==frame?key:0,next_body==frame?shift:0,dumping?1:0))throw std::runtime_error("Stage body did not complete");
                        if(dumping&&!frames.frame(active_segment,next_body,1u|(next_body<frame?2u:0u)))throw std::runtime_error("Frame dump write failed");
                        ++next_body;dirty=true;needs_draw=!dumping;
                        // A large boundary gap must not starve the OS event queue.
                        while(poll_mirror_event(ev)){
                            if(ev.type==SDL_EVENT_QUIT||(ev.type==SDL_EVENT_KEY_DOWN&&ev.key.scancode==SDL_SCANCODE_ESCAPE))running=false;
                            if(ev.type==SDL_EVENT_KEY_DOWN&&!ev.key.repeat&&ev.key.scancode==SDL_SCANCODE_F11)th04_desktop::ToggleFullscreen();
                        }
                        if(!running)break;
                    }
                }else if(type=="capture"){
                    if(needs_draw){th05_draw();needs_draw=false;}
                    th05_read_framebuffer(rgba.data());
                    if(!write_rgba_png(std::filesystem::u8path(fields.at("path")),rgba.data(),640,480))throw std::runtime_error("Capture failed");
                }else throw std::runtime_error("Unknown command type");
            }catch(const std::exception& e){std::cerr<<"[mirror] "<<e.what()<<"\n";return 1;}
            if(th04_desktop::NowMs()>=deadline)break;
        }
        if(dirty){if(needs_draw)th05_draw();th05_present();th04_desktop::SwapWindowBuffers();}
        if(eof&&pending.find('\n')==std::string::npos){if(!pending.empty()){pending+='\n';continue;}break;}
        SDL_Delay(1);
    }
    return th05_alive()?0:1;
#else
    (void)frames;
    std::cerr<<"[mirror] Windows pipe input is required\n";return 1;
#endif
}

int run_desktop(const RunOptions& opt) {
    g_last_error.clear();
    std::fill_n(g_scancode_down, SDL_SCANCODE_COUNT, false);
    int smoke_frames=opt.smoke_frames;
    g_smoke_mode = !opt.live_mirror && !opt.watch && (smoke_frames > 0 || !opt.replay_trace.empty() || opt.demo>0);
    g_muted=opt.mute||(opt.live_mirror&&!opt.smoke_audio);
    g_unpaced=opt.live_mirror||opt.watch;
    std::copy(opt.win_rect,opt.win_rect+4,g_win_rect);
    if(opt.live_mirror&&(opt.demo||opt.launch_stage>=0||!opt.replay_trace.empty()||!opt.replay_file.empty()||smoke_frames)){
        std::cerr<<"[mirror] --live-mirror is an exclusive launch mode\n";return 1;
    }
    if(opt.watch&&opt.replay_trace.empty()&&!opt.demo){std::cerr<<"--watch requires --replay-trace or --demo\n";return 1;}
    if(opt.seed_known)th04_set_seed(opt.seed);
    if(!opt.replay_trace.empty() && (opt.segment<0 || opt.demo || opt.launch_stage>=0)){
        std::cerr<<"[th04-port] --replay-trace requires --segment N and cannot be combined with --demo/--stage\n";return 1;
    }
    if(!opt.replay_file.empty() && (!opt.replay_trace.empty() || opt.demo || opt.launch_stage>=0)){
        std::cerr<<"[th04-port] --replay-file cannot be combined with another launch mode\n";return 1;
    }
    try {
        const auto source = th04_desktop::ArchiveAssets::locate(opt.asset_dir, opt.explicit_asset_dir);
        const bool bundled = g_archive.load(source);
        g_asset_dir = bundled ? source.parent_path() : source;
        g_explicit_asset_dir = bundled || opt.explicit_asset_dir;
    } catch (const std::exception& e) {
        std::cerr << "[th04-port] " << e.what() << "\n";
#ifdef _WIN32
        if (!g_smoke_mode && !opt.live_mirror)
            MessageBoxW(nullptr, utf8_to_wide(e.what()).c_str(), L"TH04 - ZIP / HDI", MB_OK | MB_ICONERROR);
#endif
        return 1;
    }
    FrameDump frames;
    if(!opt.dump_frames.empty()&&!frames.open(opt.dump_frames))return 1;
    const bool dump_frames=frames.enabled();
#ifdef TH04_MOTION_AUDIT
    const char* screen=g_smoke_mode ? std::getenv("TH04_AUDIT_SCREEN") : nullptr;
    int first=0,last=0;
    if(screen && (std::sscanf(screen,"%d-%d",&first,&last)!=2 || first<0 || last<first ||
                  last-first>120 || dump_frames || opt.watch || !opt.smoke_render_all ||
                  !std::getenv("TH04_AUDIT_MODE") || !std::getenv("TH04_AUDIT_PHASE") ||
                  std::strcmp(std::getenv("TH04_AUDIT_PHASE"),"0")!=0)) return 1;
    if (g_smoke_mode && (dump_frames || screen) && !th5w::motion_audit::Configure()) {
        std::cerr << "Invalid motion audit settings or motion.csv already exists.\n";
        return 1;
    }
#endif
    const int dump_segment=!opt.replay_trace.empty()?opt.segment:opt.demo?opt.demo:1;
    if(!opt.dump_trace.empty()&&!th04_dump_trace(opt.dump_trace.u8string().c_str()))return 1;
    if (!th05_initialize()) {
        std::cerr << "[th04-port] Game initialization failed"
                  << (g_last_error.empty() ? "" : (": " + g_last_error)) << "\n";
#ifdef _WIN32
        if (!g_smoke_mode && !opt.live_mirror) {
            const bool is_asset_error = (g_last_error.find("ED/OP DAT") != std::string::npos);
            if (is_asset_error || g_last_error.empty()) {
                std::wstring msg =
                    L"\u672a\u627e\u5230\u300a\u4e1c\u65b9\u5e7b\u60f3\u4e61\u300b\u539f\u7248\u8d44\u6e90\u6587\u4ef6\uff01\n\n"
                    L"\u8bf7\u5c06\u4ee5\u4e0b\u4e24\u4e2a\u6587\u4ef6\u653e\u5165\u672c\u7a0b\u5e8f\u540c\u7ea7\u76ee\u5f55\u6216 GENSO \u6587\u4ef6\u5939\uff1a\n"
                    L"  \u2022 \u6771\u65b9\u5e7b\u60f3.\u90f7\n"
                    L"  \u2022 \u5e7b\u60f3\u90f7ED.DAT\n";
                msg += L"\n\u4e5f\u53ef\u5c06 ZIP / HDI \u6587\u4ef6\u653e\u5165 GENSO \u6216\u62d6\u5230 th04-port.exe \u4e0a\u3002\n";
                if (!g_last_error.empty()) msg += L"\n" + utf8_to_wide(g_last_error.c_str());
                MessageBoxW(nullptr, msg.c_str(), L"th04-port - \u7f3a\u5c11\u6e38\u620f\u8d44\u6e90", MB_OK | MB_ICONWARNING);
            } else {
                const std::wstring werr = utf8_to_wide(g_last_error.c_str());
                MessageBoxW(nullptr, werr.c_str(), L"th04-port - \u521d\u59cb\u5316\u5931\u8d25", MB_OK | MB_ICONERROR);
            }
        }
#endif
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

    if(opt.live_mirror){const int result=run_live_mirror(frames);const bool closed=frames.close();th05_shutdown();return closed?result:1;}
    if(dump_frames)frames.begin_stage();

    if (smoke_frames > 0 && !opt.watch) {
        std::vector<uint8_t> rgba(640 * 480 * 4);
        std::vector<bool> captured(opt.captures.size(), false);
        bool capture_failed = false;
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
            th05_tick((dump_frames || want_capture || opt.smoke_render_all) ? 1 : 0);
#ifdef TH04_MOTION_AUDIT
            // Capture the actual output grid, including redraws between ticks.
            if(screen) {
                const int frame=th04_current_stage_frame();
                if(frame>=first && frame<=last) {
                    int w,h;
                    th04_desktop::GetDrawableSize(&w,&h);
                    if(w!=1280 || h!=800) return 1;
                    for(int p=0;p<256;p+=64) {
                        if(p) th05_motion(p/256.,1);
                        th05_present();
                        std::vector<uint8_t> rgb(size_t(w)*h*3);
                        glReadPixels(0,0,w,h,GL_RGB,GL_UNSIGNED_BYTE,rgb.data());
                        if(glGetError()!=GL_NO_ERROR) return 1;
                        std::ofstream out("display-"+std::to_string(frame)+"-"+std::to_string(p)+".rgb",std::ios::binary);
                        if(!out.write(reinterpret_cast<const char*>(rgb.data()),rgb.size())) return 1;
                    }
                }
            }
#endif
            if(dump_frames&&!frames.completed_stage_body(dump_segment)){th05_shutdown();return 1;}
            if (opt.smoke_trace) {
                char buf[256]{};
                th04_debug_status(buf, sizeof(buf));
                if (last_status != buf) {
                    std::cout << "[trace f=" << f << "] " << buf << "\n";
                    last_status = buf;
                }
            }
            if (!th05_alive()) {
                std::cerr << "[th04-port] Game stopped at frame " << f << "\n";
                break;
            }
            if (want_capture) {
                th05_read_framebuffer(rgba.data());
                for (std::size_t ci = 0; ci < opt.captures.size(); ++ci) {
                    const auto& c = opt.captures[ci];
                    if (c.frame == f) {
                        if (write_rgba_png(c.path, rgba.data(), 640, 480)) {
                            captured[ci] = true;
                            std::cout << "[th04-port] Captured frame " << f << " -> " << c.path.u8string() << "\n";
                        } else {
                            capture_failed = true;
                            std::cerr << "[th04-port] Failed to write capture " << c.path.u8string() << "\n";
                        }
                    }
                }
            }
        }
        for (std::size_t ci = 0; ci < opt.captures.size(); ++ci) {
            if (!captured[ci]) {
                capture_failed = true;
                std::cerr << "[th04-port] Requested capture at frame " << opt.captures[ci].frame
                          << " was not executed (" << opt.captures[ci].path.u8string() << ")\n";
            }
        }
        const bool success=th05_alive()!=0 && !capture_failed;
        const bool complete=opt.replay_trace.empty()||th04_trace_complete();
        if(opt.demo||!opt.replay_trace.empty()){
            char status[512]{};th04_debug_status(status,sizeof(status));
            std::cout<<"[trace-end] "<<status<<" complete="<<complete<<"\n";
            if(!complete)std::cerr<<"[trace] Replay incomplete: simulation stopped/blocked before the recorded endpoint. No golden states were forced.\n";
        }
        const bool saved=opt.save_replay.empty()||th05_replay_save(opt.save_replay.u8string().c_str());
        const bool closed=frames.close();
        th05_shutdown();
        return !success||!saved||!closed?1:complete?0:2;
    }

    // Optional local frame timing for reports that cannot be reproduced
    // with a replay. Keep input, asset paths and player names out of the log.
    std::FILE* timing = nullptr;
    if (const char* enabled = std::getenv("TH04_FRAME_LOG"); enabled && std::strcmp(enabled, "1") == 0) {
        const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto path = "th04-timing-" + std::to_string(stamp) + ".csv";
        timing = std::fopen(path.c_str(), "w");
        if (timing) std::fputs("stage_frame,steps,target_ms,present_interval_ms,work_ms,swap_ms,post_ms,status\n", timing);
        else std::cerr << "Could not create " << path << "\n";
    }
    double last_ms = th04_desktop::NowMs();
    double last_swap = last_ms;
    double accumulator_s = 0.0;
    int swap_interval = 0;
    const bool vsync_enabled = !g_unpaced && SDL_GL_GetSwapInterval(&swap_interval) && swap_interval != 0;
    double display_refresh_hz = th04_desktop::GetDisplayRefreshHz();
    th04_desktop::FramePacer pacer;
    bool prev_vsync_swapped = false;
    bool running = true,paused=false,fast=false,user_exit=false;
    int watched=0;
    std::vector<bool> watch_captured(opt.captures.size(), false);
    bool watch_capture_failed = false;

    while (running && th05_alive()) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                running = false;user_exit=true;
            } else if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) {
                const bool down = (ev.type == SDL_EVENT_KEY_DOWN);
                if (down && !ev.key.repeat && ev.key.scancode == SDL_SCANCODE_F11) {
                    th04_desktop::ToggleFullscreen();
                    display_refresh_hz = th04_desktop::GetDisplayRefreshHz();
                    continue;
                }
                if(opt.watch){
                    if(down&&ev.key.scancode==SDL_SCANCODE_ESCAPE){running=false;user_exit=true;}
                    if(down&&!ev.key.repeat&&ev.key.scancode==SDL_SCANCODE_SPACE)paused=!paused;
                    if(ev.key.scancode==SDL_SCANCODE_LCTRL)fast=down;
                    continue;
                }
                const SDL_Scancode sc = ev.key.scancode;
                if (down && !ev.key.repeat && sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z)
                    th04_about_letter('A' + sc - SDL_SCANCODE_A);
                if (sc >= 0 && sc < SDL_SCANCODE_COUNT) g_scancode_down[sc] = down;
                if (th04_editing_setup_number() &&
                    ((sc >= SDL_SCANCODE_KP_1 && sc <= SDL_SCANCODE_KP_9) || sc == SDL_SCANCODE_KP_0)) {
                    if (down && !ev.key.repeat) {
                        const int digit = sc == SDL_SCANCODE_KP_0 ? '0' : ('1' + (sc - SDL_SCANCODE_KP_1));
                        th05_key(digit, 1);
                        th05_key(digit, 0);
                    }
                    continue;
                }
                const int vk = sdl_scancode_to_vk(sc);
                if (vk != 0) {
                    th05_key(vk, is_vk_held(vk) ? 1 : 0);
                }
            } else if (!opt.watch && ev.type == SDL_EVENT_MOUSE_MOTION) {
                double gx = -1, gy = -1;
                if (map_window_point_to_game(ev.motion.x, ev.motion.y, gx, gy)) th05_mouse(gx, gy, -1);
                else th05_mouse(-1, -1, -1);
            } else if (!opt.watch && (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP)) {
                if (ev.button.button == SDL_BUTTON_LEFT) {
                    double gx = -1, gy = -1;
                    const bool inside = map_window_point_to_game(ev.button.x, ev.button.y, gx, gy);
                    if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                        if (inside) th05_mouse(gx, gy, 1);
                    } else {
                        th05_mouse(inside ? gx : -1, inside ? gy : -1, 0);
                    }
                }
            } else if (ev.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED || ev.type == SDL_EVENT_WINDOW_MOVED) {
                display_refresh_hz = th04_desktop::GetDisplayRefreshHz();
            } else if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                std::fill_n(g_scancode_down, SDL_SCANCODE_COUNT, false);
                pacer.Reset();
                prev_vsync_swapped = false;
                if (!opt.watch) {
                    th05_mouse(-1,-1,0);
                    th05_focus(0);
                } else {
                    fast = false;
                    th04_desktop::SetAudioFocused(false);
                }
            } else if (ev.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
                display_refresh_hz = th04_desktop::GetDisplayRefreshHz();
                pacer.Reset();
                prev_vsync_swapped = false;
                if (!opt.watch) th05_focus(1);
                else th04_desktop::SetAudioFocused(true);
            }
        }

        const double now_ms = th04_desktop::NowMs();
        const double raw_dt_s = std::clamp((now_ms - last_ms) / 1000.0, 0.0, 0.07);
        last_ms = now_ms;
        if(!running)break;
        if(opt.watch&&paused){accumulator_s=0;pacer.Reset();prev_vsync_swapped=false;SDL_Delay(1);continue;}
        const double dt_s = opt.watch ? raw_dt_s : pacer.Advance(raw_dt_s, prev_vsync_swapped, display_refresh_hz);
        accumulator_s += dt_s * ((opt.watch&&fast)?4.0:1.0);

        const double step_s = std::max(0.005, th05_frame_seconds()*(opt.watch?56.0/56.4:1.0));
        // A playable tick owns one swap and one subsequent sound commit.
        // Only the accelerated trace viewer may skip intermediate renders.
        const int max_steps = opt.watch && fast ? 4 : 1;
        if (max_steps == 1) accumulator_s = std::min(accumulator_s, 2 * step_s);
        int steps = 0;
        while (accumulator_s >= step_s && steps < max_steps && th05_alive()) {
            const bool is_last = (accumulator_s - step_s < step_s) || (steps + 1 == max_steps);
            if(opt.watch){
                for(const auto& k:opt.keys){if(watched==k.start_frame)th05_key(k.vk,1);if(watched==k.end_frame)th05_key(k.vk,0);}
                bool capture=false;for(const auto& c:opt.captures)if(c.frame==watched)capture=true;
                th05_tick((dump_frames||is_last||capture||watched+1>=smoke_frames)?1:0);
                if(dump_frames&&!frames.completed_stage_body(dump_segment)){th05_shutdown();return 1;}
                if(capture){
                    std::vector<uint8_t> rgba(640*480*4);
                    th05_read_framebuffer(rgba.data());
                    for(std::size_t ci=0;ci<opt.captures.size();++ci){
                        const auto& c=opt.captures[ci];
                        if(c.frame==watched){
                            if(write_rgba_png(c.path,rgba.data(),640,480)) watch_captured[ci]=true;
                            else { watch_capture_failed=true; std::cerr<<"[th04-port] Failed to write capture "<<c.path.u8string()<<"\n"; }
                        }
                    }
                }
                if(++watched>=smoke_frames){running=false;++steps;break;}
            }else {
                // Sample the free-running TRAM clock even after long pauses.
                // The simulation accumulator and replay inputs are independent.
                th5w::original::SampleDisplayTime(now_ms);
                th05_motion((accumulator_s-step_s)/step_s,0);
                th05_tick(1);
                if(dump_frames&&!frames.completed_stage_body(dump_segment)){th05_shutdown();return 1;}
            }
            accumulator_s -= step_s;
            ++steps;
        }
        bool did_swap = false;
        if (steps > 0 || (!opt.watch && th05_motion(accumulator_s/step_s,1))) {
            th05_present();
            const double ready = timing ? th04_desktop::NowMs() : 0;
            th04_desktop::SwapWindowBuffers();
            const double swapped = timing ? th04_desktop::NowMs() : 0;
            if (steps > 0) th05_post_present();
            did_swap = true;
            if (timing) {
                const double done = th04_desktop::NowMs();
                char status[256]{};
                th04_debug_status(status, sizeof(status));
                std::fprintf(timing, "%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%s\n",
                    th04_current_stage_frame(), steps, step_s*1000, swapped-last_swap,
                    ready-now_ms, swapped-ready, done-swapped, status);
                last_swap = swapped;
            }
        }
        prev_vsync_swapped = did_swap && vsync_enabled && !opt.watch;
        // Avoid sleeping after a VSync-paced swap: at 144-300 Hz even a 1-2 ms OS sleep
        // causes dropped VSyncs and phase jitter. Sleep precisely only when idle or if
        // the GPU driver ignores SwapInterval(1).
        if (!did_swap) {
            if (!g_unpaced) {
                const double remaining_s = step_s - accumulator_s;
                const double sleep_s = remaining_s > 0.0005
                    ? std::clamp(remaining_s - 0.0005, 0.0005, 0.004)
                    : 0.00025;
                SDL_DelayPrecise(static_cast<Uint64>(sleep_s * 1e9));
            }
        } else if (vsync_enabled && pacer.DriverForcedVsyncOff()) {
            SDL_DelayPrecise(1000000);
        }
    }

    if (timing) std::fclose(timing);
    if (opt.watch && !user_exit) {
        for (std::size_t ci = 0; ci < opt.captures.size(); ++ci) {
            if (!watch_captured[ci]) {
                watch_capture_failed = true;
                std::cerr << "[th04-port] Requested capture at frame " << opt.captures[ci].frame
                          << " was not executed (" << opt.captures[ci].path.u8string() << ")\n";
            }
        }
    }
    const bool saved=opt.save_replay.empty()||th05_replay_save(opt.save_replay.u8string().c_str());
    const bool complete=!opt.watch||user_exit||opt.replay_trace.empty()||th04_trace_complete();
    const bool success=th05_alive()!=0 && !watch_capture_failed;
    const bool closed=frames.close();
    th05_shutdown();
    return !saved||!success||!closed?1:complete?0:2;
}

} // namespace

#if defined(TH04_ROUND2_TEST)
int RunRound2Tests();
int main() {
    g_smoke_mode = true;
    if (sdl_scancode_to_vk(SDL_SCANCODE_KP_7)!=103 || sdl_scancode_to_vk(SDL_SCANCODE_KP_9)!=105 ||
        sdl_scancode_to_vk(SDL_SCANCODE_KP_1)!=97 || sdl_scancode_to_vk(SDL_SCANCODE_KP_3)!=99) return 1;
    return RunRound2Tests();
}
#elif defined(_WIN32)
static void setup_console(int argc, wchar_t* argv[]) {
    bool manual = false, diagnostics = IsDebuggerPresent() != FALSE;
    for (int i = 1; i < argc; ++i) {
        const std::wstring_view arg(argv[i]);
        if (arg == L"--console") manual = true;
        if (arg == L"--trace" || arg == L"--smoke-frames" || arg == L"--live-mirror" ||
            arg == L"--dump-trace" || arg == L"--replay-trace" || arg == L"--dump-frames" ||
            arg == L"--capture" || arg == L"--watch" || arg == L"--demo" || arg == L"--stage")
            diagnostics = true;
    }
    if (!manual && !diagnostics) return;

    // An automation host can supply a pipe for any of the three streams.
    // Attaching or reopening them would break the live mirror protocol.
    for (DWORD id : {STD_INPUT_HANDLE, STD_OUTPUT_HANDLE, STD_ERROR_HANDLE}) {
        const DWORD type = GetFileType(GetStdHandle(id));
        if (type == FILE_TYPE_PIPE || type == FILE_TYPE_DISK) return;
    }
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) {
        if (!AllocConsole()) return;
        SetConsoleOutputCP(CP_UTF8);
    }
    if (std::freopen("CONOUT$", "w", stdout)) std::cout.clear();
    if (std::freopen("CONOUT$", "w", stderr)) std::cerr.clear();
    if (manual) std::cerr << "[th04-port] Console enabled. Exit from the game window to save.\n";
}

int wmain(int argc, wchar_t* argv[]) {
    setup_console(argc, argv);
    RunOptions opt;
    {
        wchar_t exe_buf[MAX_PATH]{};
        const DWORD exe_len = GetModuleFileNameW(nullptr, exe_buf, MAX_PATH);
        const std::filesystem::path exe_dir = (exe_len > 0 && exe_len < MAX_PATH)
            ? std::filesystem::path(exe_buf).parent_path()
            : std::filesystem::current_path();
        opt.asset_dir = exe_dir;
    }
    auto parse_int = [](const std::wstring& s, int& out) -> bool {
        if (s.empty()) return false;
        try {
            std::size_t used = 0;
            const long long v = std::stoll(s, &used, 10);
            if (used != s.size() || v < INT_MIN || v > INT_MAX) return false;
            out = static_cast<int>(v);
            return true;
        } catch (...) {
            return false;
        }
    };
    auto need_value = [&](int& idx, const char* flag, std::wstring& out) -> bool {
        if (idx + 1 >= argc || !argv[idx + 1][0]) {
            std::cerr << "[th04-port] " << flag << " requires a value\n";
            return false;
        }
        out = argv[++idx];
        return true;
    };
    auto need_int = [&](int& idx, const char* flag, int& out) -> bool {
        std::wstring val;
        if (!need_value(idx, flag, val)) return false;
        if (!parse_int(val, out)) {
            std::cerr << "[th04-port] Invalid integer for " << flag << "\n";
            return false;
        }
        return true;
    };
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        std::wstring val;
        if (a == L"--console") continue;
        if (a == L"--assets") {
            if (!need_value(i, "--assets", val)) return 1;
            opt.asset_dir = std::filesystem::path(val);
            opt.explicit_asset_dir = true;
        } else if (a == L"--live-mirror") {
            opt.live_mirror=true;
        } else if (a == L"--watch") {
            opt.watch=true;
        } else if (a == L"--mute") {
            opt.mute=true;
        } else if (a == L"--seed") {
            if (!need_value(i, "--seed", val)) return 1;
            try {
                std::size_t used=0;
                const auto seed=std::stoull(val,&used,10);
                if(used!=val.size()||seed>0xffffffffull)throw std::runtime_error("Invalid seed");
                opt.seed=static_cast<uint32_t>(seed);opt.seed_known=true;
            }catch(const std::exception&){std::cerr<<"Invalid --seed uint32\n";return 1;}
        } else if (a == L"--win-rect") {
            if (!need_value(i, "--win-rect", val)) return 1;
            wchar_t tail=0;
            if(swscanf(val.c_str(),L"%d,%d,%d,%d%c",&opt.win_rect[0],&opt.win_rect[1],&opt.win_rect[2],&opt.win_rect[3],&tail)!=4||opt.win_rect[2]<=0||opt.win_rect[3]<=0){std::cerr<<"Invalid --win-rect X,Y,W,H\n";return 1;}
        } else if (a == L"--smoke-frames") {
            if (!need_int(i, "--smoke-frames", opt.smoke_frames) || opt.smoke_frames < 0) { std::cerr << "Invalid --smoke-frames\n"; return 1; }
        } else if (a == L"--render-all") {
            opt.smoke_render_all = true;
        } else if (a == L"--with-audio") {
            opt.smoke_audio = true;
        } else if (a == L"--dump-frames") {
            if (!need_value(i, "--dump-frames", val)) return 1;
            opt.dump_frames=std::filesystem::path(val);
        } else if (a == L"--dump-trace") {
            if (!need_value(i, "--dump-trace", val)) return 1;
            opt.dump_trace=std::filesystem::path(val);
        } else if (a == L"--replay-trace") {
            if (!need_value(i, "--replay-trace", val)) return 1;
            opt.replay_trace=std::filesystem::path(val);
        } else if (a == L"--segment") {
            if (!need_int(i, "--segment", opt.segment)) return 1;
        } else if (a == L"--replay-file") {
            if (!need_value(i, "--replay-file", val)) return 1;
            opt.replay_file=std::filesystem::path(val);
        } else if (a == L"--replay-stage") {
            if (!need_int(i, "--replay-stage", opt.replay_stage)) return 1;
        } else if (a == L"--save-replay") {
            if (!need_value(i, "--save-replay", val)) return 1;
            opt.save_replay=std::filesystem::path(val);
        } else if (a == L"--demo-rec") {
            if (!need_value(i, "--demo-rec", val)) return 1;
            opt.demo_rec=std::filesystem::path(val);
        } else if (a == L"--demo") {
            if (!need_int(i, "--demo", opt.demo)) return 1;
        } else if (a == L"--trace-playperf") {
            if (!need_int(i, "--trace-playperf", opt.trace_playperf)) return 1;
        } else if (a == L"--trace-turbo") {
            if (!need_int(i, "--trace-turbo", opt.trace_turbo)) return 1;
        } else if (a == L"--trace") {
            opt.smoke_trace = true;
        } else if (a == L"--stage") {
            if (!need_int(i, "--stage", opt.launch_stage)) return 1;
        } else if (a == L"--chara") {
            if (!need_int(i, "--chara", opt.launch_chara)) return 1;
        } else if (a == L"--shot") {
            if (!need_int(i, "--shot", opt.launch_shot)) return 1;
        } else if (a == L"--warp") {
            if (!need_int(i, "--warp", opt.launch_warp)) return 1;
        } else if (a == L"--practice") {
            opt.launch_practice = true;
        } else if (a == L"--section") {
            if (!need_int(i, "--section", opt.launch_section)) return 1;
        } else if (a == L"--capture") {
            if (!need_value(i, "--capture", val)) return 1;
            const auto colon = val.find(L':');
            CaptureSpec c;
            if (colon == std::wstring::npos || colon == 0 || colon + 1 >= val.size() ||
                !parse_int(val.substr(0, colon), c.frame) || c.frame < 0) {
                std::cerr << "[th04-port] Invalid --capture FRAME:PATH\n";
                return 1;
            }
            c.path = std::filesystem::path(val.substr(colon + 1));
            opt.captures.push_back(std::move(c));
        } else if (a == L"--key") {
            if (!need_value(i, "--key", val)) return 1;
            const auto dash = val.find(L'-');
            const auto colon = val.find(L':');
            KeySpec k;
            if (dash == std::wstring::npos || colon == std::wstring::npos || dash >= colon ||
                !parse_int(val.substr(0, dash), k.start_frame) ||
                !parse_int(val.substr(dash + 1, colon - dash - 1), k.end_frame) ||
                !parse_int(val.substr(colon + 1), k.vk) ||
                k.start_frame < 0 || k.end_frame < k.start_frame) {
                std::cerr << "[th04-port] Invalid --key START-END:VK\n";
                return 1;
            }
            opt.keys.push_back(k);
        } else if (!a.empty() && a[0] != L'-') {
            opt.asset_dir = std::filesystem::path(a);
            opt.explicit_asset_dir = true;
        } else {
            std::cerr << "[th04-port] Unknown argument\n";
            return 1;
        }
    }
    return run_desktop(opt);
}
#else
int main(int argc, char* argv[]) {
    RunOptions opt;
    opt.asset_dir = ".";
    for(int i=1;i<argc;++i){
        const std::string a=argv[i];
        if(a=="--dump-frames"){
            if(i+1>=argc||!argv[i+1][0]){std::cerr<<"--dump-frames requires a path\n";return 1;}
            opt.dump_frames=std::filesystem::path(argv[++i]);
        }else if(a=="--assets"&&i+1<argc)opt.asset_dir=argv[++i];
        else if(a=="--smoke-frames"&&i+1<argc)opt.smoke_frames=std::stoi(argv[++i]);
        else if(a=="--demo"&&i+1<argc)opt.demo=std::stoi(argv[++i]);
        else if(a=="--demo-rec"&&i+1<argc)opt.demo_rec=argv[++i];
        else if(a=="--replay-trace"&&i+1<argc)opt.replay_trace=argv[++i];
        else if(a=="--segment"&&i+1<argc)opt.segment=std::stoi(argv[++i]);
        else if(a=="--watch")opt.watch=true;
        else if(a=="--live-mirror")opt.live_mirror=true;
        else if(a=="--mute")opt.mute=true;
        else if(a=="--render-all")opt.smoke_render_all=true;
        else if(!a.empty()&&a[0]!='-')opt.asset_dir=a;
    }
    return run_desktop(opt);
}
#endif
