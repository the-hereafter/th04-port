#pragma once
#include "../OP/ScreenSupport.h"

namespace th5w {

class CMusicRoom : public CScheme {
    static constexpr int CommentLines = 20, CommentStride = 40;
    struct Polygon { int x, y16, vx, vy16, angle, turn; };
    C2DImage* m_background = nullptr;
    C2DImage* m_polygonBackground = nullptr;
    op::Palette m_palette{};
    std::array<Polygon, 16> m_polygons{};
    std::array<std::string, CommentLines> m_comment;
    unsigned m_randomState = 0x5a17;
    int m_selection = 0, m_fade = 100;
    bool m_quit = false, m_playFailed = false;
    unsigned short m_lastKey = 0;

    unsigned Random();
    void ResetPolygon(Polygon& polygon, bool initial);
    void Input(unsigned short held);
    void LoadComment(int track);
    void Play(int track);
    void DrawPolygons();

public:
    ~CMusicRoom() override;
    static bool Available();
    bool Initialize();
    int Step() override;
    void Draw() override;
};

}
