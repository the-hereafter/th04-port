#include "motion_audit.hpp"
#include "portable/Graphics.hpp"
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

namespace th5w::motion_audit {
namespace {
enum class Mode { Off, Round, RoundGrid, PixelGrid, ShotA, ShotB, Orb };
Mode mode = Mode::Off;
int phase = 256;
int stage = -1, frame = -1, originX, originY;
bool captureFrame = false;
std::FILE* csv = nullptr;
std::unordered_map<const void*, unsigned> generations;
unsigned nextId;

float shift(float a, float b) { return a + (b-a) * (phase / 256.f); }
float grid(float v) { return std::floor(v + .5f); }

void write(const char* pool, int slot, const void* object, int pattern,
           float x, float y, web::graphics::Offset delta, bool fractional) {
    if (!csv || !captureFrame) return;
    float dx = shift(delta.x0, delta.x1), dy = shift(delta.y0, delta.y1);
    if (!fractional) { dx = grid(dx); dy = grid(dy); }
    // Stage adapters use SAR 4 before submitting the sprite. The 640x400
    // capture omits the top 40 rows of the 640x480 game framebuffer.
    float cx = originX + (int(x) >> 4) + dx;
    float cy = originY + (int(y) >> 4) + dy;
    std::fprintf(csv,"%d,%d,%d,%s,%d,%u,%d,%.6f,%.6f,%.6f,%.6f\n",
        stage, frame, phase, pool, slot, generations.at(object), pattern, x/16, y/16, cx, cy);
}
}

bool Configure() {
    const auto* name = std::getenv("TH04_AUDIT_MODE");
    if (!name) return true;
    if (!std::strcmp(name,"round")) mode = Mode::Round;
    else if (!std::strcmp(name,"round-grid")) mode = Mode::RoundGrid;
    else if (!std::strcmp(name,"pixel-grid")) mode = Mode::PixelGrid;
    else if (!std::strcmp(name,"shot28")) mode = Mode::ShotA;
    else if (!std::strcmp(name,"shot29")) mode = Mode::ShotB;
    else if (!std::strcmp(name,"orb-fixed")) mode = Mode::Orb;
    else return false;
    const auto* value = std::getenv("TH04_AUDIT_PHASE");
    if (!value) return false;
    const auto* end = value + std::strlen(value);
    const auto parsed = std::from_chars(value,end,phase);
    if (parsed.ec != std::errc{} || parsed.ptr != end || phase < 0 || phase > 256) return false;
    csv = std::fopen("motion.csv","wx");
    if (!csv) return false;
    std::fputs("stage,frame,phase,pool,slot,generation,pattern,x,y,draw_x,draw_y\n",csv);
    return true;
}

bool Enabled() { return csv != nullptr; }
bool PixelPellets() { return mode == Mode::PixelGrid; }

DrawScope::DrawScope(bool& smooth) : option(smooth), saved(smooth) {
    if (Enabled()) {
        option = true;
        web::graphics::MotionPhase(phase, false);
    }
}
DrawScope::~DrawScope() { option = saved; }

int ShotPattern(int pattern) {
    if (pattern == 28 || pattern == 29) {
        if (mode == Mode::ShotA) return 28;
        if (mode == Mode::ShotB) return 29;
    }
    return pattern;
}
int OrbPattern(int pattern) {
    return mode == Mode::Orb ? (pattern & ~3) : pattern;
}

void Spawn(const void* object) {
    if (Enabled()) generations[object] = ++nextId;
}
void Stage(int index, int number, int left, int top) {
    // Match FrameDump::completed_stage_body: fades can draw the last
    // logical frame repeatedly. They must not look like duplicate bullets.
    captureFrame = number >= 0 && (stage != index || frame != number);
    stage = index;
    frame = number;
    originX = left;
    originY = top - 40;
}
void Record(const char* pool, int slot, const void* object, int pattern, float x, float y) {
    if (Enabled()) write(pool, slot, object, pattern, x, y, web::graphics::Follow(object), false);
}

web::graphics::Offset Pellet(int slot, const void* object, float x, float y, web::graphics::Offset delta) {
    if (!Enabled()) return delta;
    if (mode == Mode::RoundGrid) {
        // Keep the SDF shader and its padded quad intact. Snap only the
        // interpolated position, exactly as the sprite vertex shader does.
        float dx = grid(shift(delta.x0, delta.x1)), dy = grid(shift(delta.y0, delta.y1));
        delta = {dx,dy,dx,dy};
    }
    write("pellet", slot, object, -1, x, y, delta, mode != Mode::RoundGrid && mode != Mode::PixelGrid);
    return delta;
}
}
