#pragma once
#include <cstdint>
#include <vector>

namespace th5w {
class CGame;
class CStage;

#if defined(_WIN32)
// Only changes to live tools and confirmed continues are absent from the input replay.
struct StateHistory {
    struct Change { uint32_t input, tools; };
    struct Continue { uint32_t input, seed; };
    std::vector<Change> changes;
    std::vector<Continue> continues;
    void Record(uint32_t input);
};

class QuickState {
public:
    static void Key(int key);
    static bool BeforeStep(CGame& game);
    static void Draw();
    static bool Restoring();
private:
    static bool Save(CStage& stage);
    struct RestoreSession;
    static bool Load(CGame& game);
};
#else
struct QuickState {
    static constexpr bool Restoring() { return false; }
};
#endif
}
