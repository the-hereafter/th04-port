#include "MusicRoom.h"
#include "MusicTracks.h"

namespace th5w {
namespace {
constexpr char CommentFile[] = "_MUSIC.TXT";
constexpr int QuitRow = MusicTrackCount + 1; // The line at MusicTrackCount is blank.
constexpr int TrackY(int row) { return 8 + 16 * row; }
constexpr int Selected = 3, Unselected = 5, CommentColor = 7;
int LastTrack = 0; // ReC98's track_playing survives re-entering this menu.
}

CMusicRoom::~CMusicRoom()
{
    if (m_background) m_background->Destroy();
    if (m_polygonBackground) m_polygonBackground->Destroy();
}

bool CMusicRoom::Available()
{
    if (!CGame::s_pCurGame) return false;
    auto& dat = CGame::s_pCurGame->m_th5Dat1;
    const int id = dat.GetChildFileIndex(CommentFile);
    return dat.GetChildFileIndex("MUSIC.PI") >= 0 && id >= 0 &&
           dat.GetChildFileLength(id) >= MusicTrackCount * CommentLines * CommentStride;
}

bool CMusicRoom::Initialize()
{
    if (!Available()) return false;
    op::IndexedPI background;
    if (!background.Load(CGame::s_pCurGame->m_th5Dat1, "MUSIC.PI", m_palette)) return false;
    m_background = background.Image(m_palette);
    m_polygonBackground = background.Image(m_palette, 1); // Set the B-plane bit only.
    if (!m_background || !m_polygonBackground) return false;
    for (auto& p : m_polygons) ResetPolygon(p, true);
    m_lastKey = op::Input::GetAllKeyState();
    CGame::s_pCurGame->m_fpsLimit = 56;
    m_selection = LastTrack;
    LoadComment(LastTrack); // Entry keeps the current OP BGM; no song reload.
    return true;
}

void CMusicRoom::LoadComment(int track)
{
    auto& dat = CGame::s_pCurGame->m_th5Dat1;
    const auto* block = reinterpret_cast<const char*>(dat.GetChildFileContentPointer(dat.GetChildFileIndex(CommentFile)))
                        + track * CommentLines * CommentStride;
    for (int i = 0; i < CommentLines; ++i) {
        const char* line = block + i * CommentStride;
        auto& text = m_comment[i];
        text.clear();
        if (i == 0 || *line != ';') {
            const char* end = std::find(line, line + CommentStride - 2, '\0');
            while (end > line && end[-1] == ' ') --end;
            text.assign(line, end);
        }
    }
}

void CMusicRoom::Play(int track)
{
    LastTrack = track;
    LoadComment(track);
    auto& dat = CGame::s_pCurGame->m_th5Dat1;
    m_playFailed = false;
    const int mode = CGame::GVar().m_bgmMode;
    if (!mode) {
        CPMDPlayer::UnloadPMDData();
        return;
    }
    const std::string name = std::string(MusicTracks[track].stem) + (mode == 1 ? ".M26" : ".M86");
    const int id = dat.GetChildFileIndex(name.c_str());
    if (id < 0 || !CPMDPlayer::LoadPMDData(dat.GetChildFileContentPointer(id), dat.GetChildFileLength(id))) {
        CPMDPlayer::Pause();
        m_playFailed = true;
        return;
    }
#ifdef __EMSCRIPTEN__
    web::MusicRoomTrack(name.c_str(), MusicTracks[track].title);
#endif
    CPMDPlayer::SetVolume(100);
    CPMDPlayer::Play();
}

void CMusicRoom::Input(unsigned short held)
{
    const auto key = static_cast<unsigned short>(m_lastKey ? 0 : held);
    m_lastKey = held;
    if (op::Cancel(key)) {
        m_quit = true;
    } else if (op::Input::UpKey(key)) {
        m_selection = m_selection == 0 ? QuitRow : m_selection == QuitRow ? MusicTrackCount - 1 : m_selection - 1;
    } else if (op::Input::DownKey(key)) {
        m_selection = m_selection == QuitRow ? 0 : m_selection == MusicTrackCount - 1 ? QuitRow : m_selection + 1;
    } else if (op::Confirm(key)) {
        if (m_selection == QuitRow) m_quit = true;
        else Play(m_selection);
    }
}

unsigned CMusicRoom::Random()
{
    // Display-only randomness must not affect the gameplay RNG.
    m_randomState = m_randomState * 1664525u + 1013904223u;
    return m_randomState >> 16;
}

void CMusicRoom::ResetPolygon(Polygon& p, bool initial)
{
    p.x = int(Random() % 640);
    p.y16 = initial ? int(Random() % (400 * 16)) : -100 * 16;
    p.vx = initial ? 4 - int(Random() & 7) : 8 - int(Random() & 15);
    if (!p.vx) p.vx = 1;
    p.vy16 = 16 * (2 + int(Random() & 3));
    p.angle = int(Random() & 255);
    p.turn = 4 - int(Random() & 7);
    if (!p.turn) p.turn = 4;
}

int CMusicRoom::Step()
{
    const auto held = op::Input::GetAllKeyState();
    // Native exit keeps animating until the exit key has been released.
    if (m_quit && (m_fade < 100 || !held)) {
        m_fade = (std::max)(0, m_fade - 6); // palette_black_out(1)
        if (m_fade) return 0;
        // SchemeSwitcher returns through Initialize(false, 5, true), which
        // restores OP once. Do not restart it a second time here.
        return 1;
    }
    if (!m_quit) Input(held);
    for (auto& p : m_polygons) {
        p.x += p.vx;
        p.y16 += p.vy16;
        p.angle = (p.angle + p.turn) & 255;
        if (p.x <= 0 || p.x >= 639) p.vx = -p.vx;
        if (p.y16 >= 500 * 16) ResetPolygon(p, false);
    }
    return 0;
}

void CMusicRoom::DrawPolygons()
{
    const int w = m_polygonBackground->m_width, h = m_polygonBackground->m_height;
    int tw = 1, th = 1;
    while (tw < w) tw *= 2;
    while (th < h) th *= 2;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, m_polygonBackground->GetTexID());
    glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, 640, 480, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 40, 640, 400);
    glColor4f(1, 1, 1, 1);
    for (int i = 0; i < int(m_polygons.size()); ++i) {
        const auto& p = m_polygons[i];
        const int vertices = 3 + i / 4;
        const int radius = 64 + (i & 3) * 16;
        glBegin(GL_POLYGON);
        for (int j = 0; j < vertices; ++j) {
            const int angle = (j * 256 / vertices + p.angle) & 255;
            const float x = float(p.x + ((radius * op::Sine8(angle + 64)) >> 8));
            const float y = float((p.y16 >> 4) + ((radius * op::Sine8(angle)) >> 8));
            glTexCoord2f(x / tw, (h - y) / th);
            glVertex2f(x, y + op::ScreenY(0));
        }
        glEnd();
    }
    glDisable(GL_SCISSOR_TEST);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
}

void CMusicRoom::Draw()
{
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    if (!m_background || !m_polygonBackground) return;
    m_background->Draw(0, op::ScreenY(0));
    DrawPolygons();
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 40, 640, 400);
    // Verified MUSIC.PI DAC colors: 3=#FFF, 5=#BBF, 7=#FCF. TH04
    // highlights the cursor selection, NOT the playing track, with no box,
    // shadow, yellow/green replacement, or reverse-video attribute.
    for (int i = 0; i < MusicTrackCount; ++i)
        op::BoldText(MusicTracks[i].title, 16, TrackY(i), m_palette, i == m_selection ? Selected : Unselected);
    op::BoldText(MusicQuit, 16, TrackY(QuitRow), m_palette, m_selection == QuitRow ? Selected : Unselected);
    for (int i = 0; i < CommentLines; ++i)
        op::BoldText(m_comment[i], 320, 64 + 16 * i, m_palette, CommentColor);
    if (m_playFailed) op::Text("Music playback failed", 320, 48, m_palette, CommentColor);
    CCommonFunctionGraphic::ScreenFade(float(m_fade));
    glDisable(GL_SCISSOR_TEST);
}

}
