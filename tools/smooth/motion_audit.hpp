#pragma once

namespace th5w::web::graphics { struct Offset; }

namespace th5w::motion_audit {
// Only the offline desktop dump path can enable this test build.
bool Configure();
bool Enabled();
bool LegacyPellets();
int ShotPattern(int pattern);
int OrbPattern(int pattern);
// Identity controls affect only the selected family in the offline dump.
class Identity {
    int saved;
public:
    bool visible = true;
    Identity(int slot, const void* object, int pattern);
    ~Identity();
};
int Color();
void Spawn(const void* object);
void Stage(int stage, int frame, int left, int top);
void Record(const char* pool, int slot, const void* object, int pattern, float x, float y);
web::graphics::Offset Pellet(int slot, const void* object, float x, float y, web::graphics::Offset offset);

// Limit the smooth option override to DrawLogicalFrame. Never write it to a save.
class DrawScope {
    bool& option;
    bool saved;
public:
    explicit DrawScope(bool& smooth);
    ~DrawScope();
};
}
