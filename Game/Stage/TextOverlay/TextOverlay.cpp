#include "TextOverlay.h"
#include "../Summary/Summary.h"
#include "../../Original/OriginalFeatures.h"
#include "../Stage.h"
#include "../../../gameLib/Graphic/Th5ExtFont.h"
#include "../../../portable/GameText.hpp"
#include "../../Game.h"
#include <algorithm>
#include <cstring>
#include <iterator>

namespace th5w {
namespace {
// ReC98 th04/main/hud/overlay[data].asm:40-68, CP932.
// Spaces are part of the TRAM column count and the TXT.BB dissolve.
constexpr const char* STAGE_TITLES[]={
	" \214\266\226\354 \201` Phantom Land ",
	" \214\266\226\351 \201` Phantom Night",
	" \214\315\212\211 \201` Lake of Blood",
	" \226\273\227H \201` Darkness ",
	" \226\262\214\266 \201` Dream of Frail Girl",
	" \214\266\221z \201` Phantasmagoria ",
	" \222\307\214\202 \201` Raspberry Trap ",
	"  \346\250\224\374\226\255\223I\352\232\210\300\350\316\222n\225\302\217\343\212\341\341\313 \201` Puckish Angel "
};
constexpr const char* BGM_TITLES[]={
	"Witching Dream",
	"Selene's light",
	"\221\225\217\374\220\355\201@\201` Decoration Battle",
	"Break the Sabbath",
	" \215g\213\277\213\310 \201` Scarlet Phoneme",
	"BAD Apple!!",
	" \227\354\220\355 \201` Perdition crisis ",
	" Alice Maestera ",
	" \220\257\224V\212\355 \201` Casket of Star ",
	"Lotus Love",
	" \347\243\220\207\223I\213\260\225| \201` Sleeping Terror",
	"Dream Land",
	" \227H\226\262 \201` Inanimate Dream ",
	"   \225s\223\276\225s\213\326\216~\223I\227V\235E  ",
	"  \217\227\226l\214\266\221z \201` Icemilk Magic  ",
	"  \211\302\210\244\223I\234\246\226\202 \201` Innocence ",
	" \217\255\217\227\343Y\221z\213\310 \201` Capriccio "
};
constexpr const char* STAGE_KEYS[] = {"S0", "S1", "S2", "S3", "S4", "S5", "S6", "S7"};
// The overlay lists the two Stage 4 bosses in a different order from Music Room.
constexpr const char* MUSIC_KEYS[] = {
	"T1", "T2", "T3", "T4", "T5", "T6", "T7", "T8", "T10",
	"T11", "T12", "T13", "T14", "T15", "T16", "T17", "T9"
};
static_assert(std::size(STAGE_KEYS) == std::size(STAGE_TITLES));
static_assert(std::size(MUSIC_KEYS) == std::size(BGM_TITLES));

int StageTitleIndex(int stage, bool marisa)
{
	stage = std::clamp(stage, 0, 6);
	return stage == 0 ? int(marisa) : stage + 1;
}

const char* MusicKey(const char* title)
{
	for (size_t i = 0; i < std::size(BGM_TITLES); ++i)
		if (!strcmp(title, BGM_TITLES[i])) return MUSIC_KEYS[i];
	return nullptr;
}

// Resolve language on each draw. Only the catalog key is stable across
// language changes. Original CP932 text uses one TRAM column per byte.
struct OverlayLabel
{
	const char* original;
	const char* translation;

	OverlayLabel(const char* text, const char* key)
		: original(text), translation(key ? locale::Line(key) : nullptr) {}

	int Columns() const
	{
		return translation ? locale::Pixels(translation) / 8 : int(strlen(original));
	}

	void Draw(int x, int y) const
	{
		if (translation) locale::Print(translation, x, y, 1, 1, 1);
		else locale::Original(original, x, y, 1, 1, 1);
	}
};

constexpr int DISSOLVE_OUT=192, DISSOLVE_END=224;

bool DemoPlayback()
{
	return original::DemoActive() ||
		(original::TraceReplayActive() && original::Trace().demo!=0);
}

void DrawFade(CStageResource& resource,int x,int y,int band)
{
	if (band<=0) {
		resource.ClearPlayArea(0,0,0);
		return;
	}
	if (band>8) return;
	unsigned char row[24];
	memset(row,0x40-band,sizeof(row));
	for (int i=0;i<23;i++) CTh5ExtFont::DrawExtString(row,24,x,y+i*16,0,0,0);
}
}

const char* CTextOverlay::StageTitle(int stage,bool marisa)
{
	return STAGE_TITLES[StageTitleIndex(stage, marisa)];
}

const char* CTextOverlay::MusicTitle(int stage,bool marisa,bool boss)
{
	stage=std::clamp(stage,0,6);
	if (stage==0 && !boss) return BGM_TITLES[marisa];
	if (stage==3 && marisa && boss) return BGM_TITLES[16];
	return BGM_TITLES[stage*2+1+int(boss)];
}

CTextOverlay::CTextOverlay(CStage* stage) : m_pStage(stage) { Initialize(); }
CTextOverlay::~CTextOverlay() = default;

void CTextOverlay::Initialize()
{
	m_demoLabelActive=false;
	SetMode(TEXT_OVERLAY_STAGE_FADE_IN);
}

void CTextOverlay::StepStageFadeIn()
{
	// Native overlay_fade.in_frame is tested before being incremented:
	// frame 72 wipes the dissolve and installs the persistent TRAM label.
	if (m_stageFadeTimer++<72) return;
	if (DemoPlayback()) {
		m_demoLabelActive=true;
		SetMode(TEXT_OVERLAY_DEMO_PLAY);
	}
	else SetMode(TEXT_OVERLAY_DRAW_STAGE_NAME_BGM_NAME);
}

void CTextOverlay::DrawStageFadeIn()
{
	DrawFade(*m_pStage->m_pStageRes,m_pStage->m_playAreaUpperLeftX,m_pStage->m_playAreaUpperLeftY,m_stageFadeTimer/8);
}

void CTextOverlay::StepStageFadeOut()
{
	// th04/main/hud/overlay.cpp:126-143,174-180. TRAM keeps its
	// previous contents until a nonzero cel replaces the bonus table.
	if (m_stageFadeTimer<73) ++m_stageFadeTimer;
	// TRAM is live, unlike double-buffered GVRAM. As on stage enter,
	// the first completed scanout includes the next overlay write.
	// Keep the quit boundary (overlay_black) on its actual body.
	if (m_stageFadeTimer+1==8) m_pStage->m_pSummary->Stop();
}

void CTextOverlay::DrawStageFadeOut()
{
	const int visible=m_stageFadeTimer+1;
	if (visible<8) return;
	const int band=m_stageFadeTimer>72 ? 0 : std::max(1,9-visible/8);
	DrawFade(*m_pStage->m_pStageRes,m_pStage->m_playAreaUpperLeftX,m_pStage->m_playAreaUpperLeftY,band);
}

void CTextOverlay::StepStageNameBGMName()
{
	if (++m_stageNameBGMNameTimer>=DISSOLVE_END) SetMode(TEXT_OVERLAY_NONE);
}

void CTextOverlay::DrawStageNameBGMName()
{
	// overlay.cpp:310-365. Stage enter installs this routine for the next
	// frame. The first dissolve cel lasts five calls, subsequent cels four.
	const int frame=m_stageNameBGMNameTimer-1;
	if (frame<0) return;
	const int cel=frame<=32 ? 16+std::max(0,frame-1)/4 : frame>=DISSOLVE_OUT ? (frame-DISSOLVE_OUT)/2 : -1;
	auto* mask=m_pStage->m_pStageRes->m_txtBBArray.GetImagePtr(cel);
	const int dx=m_pStage->m_playAreaUpperLeftX-32,dy=m_pStage->m_playAreaUpperLeftY-16;
	const auto dissolve=[&](int x,int y,int cells,bool yellow) {
		if (!mask) return;
		// TH04 overlay.cpp:299-308 writes GVRAM indices. After the stage 6
		// dialogue the DAC still holds the fade palette, even for V_WHITE.
		const auto& res=*m_pStage->m_pStageRes;
		const int ci=yellow?11:15;
		const float cr=res.DisplayColorF(ci,0), cg=res.DisplayColorF(ci,1), cb=res.DisplayColorF(ci,2);
		for (int i=0;i<cells;i++) mask->DrawColorScaled(float(x+dx-8+i*16),float(y+dy-8),cr,cg,cb);
	};
	// TRAM glyph writes are visible one scanout before the associated
	// back-page GVRAM dissolve. Leave the mask on its own clock.
	const int textFrame=frame+1;
	const bool show=textFrame>=25 && textFrame<DISSOLVE_OUT;
	if (m_showStageTitle) {
		const int stage=std::clamp(CGame::GVar().m_playStage,0,6);
		const unsigned char numbered[]={0xbc,0xbd,0xaa,0xb0,0xae,2,static_cast<unsigned char>(0xa1+stage)};
		const unsigned char final[]={0xaf,0xb2,0xb7,0xaa,0xb5,2,0xbc,0xbd,0xaa,0xb0,0xae};
		const unsigned char extra[]={0xae,0xc1,0xbd,0xbb,0xaa,2,0xbc,0xbd,0xaa,0xb0,0xae};
		const int cells=stage<5?7:11;
		const int x=224-cells*8;
		dissolve(x,176,cells,true);
		if (show) CTh5ExtFont::DrawExtString(stage<5?numbered:stage==5?final:extra,cells,x+dx,176+dy,1,1,0);
		const int index = StageTitleIndex(stage, CGame::GVar().m_playChara == 1);
		const OverlayLabel label(m_stageName, STAGE_KEYS[index]);
		const int len = label.Columns();
		const int titleX = 224 - len * 4;
		dissolve(titleX, 208, (len + 1) / 2, false);
		if (show) label.Draw(titleX + dx, 208 + dy);
	}
	if (*m_bgmName) {
		const OverlayLabel label(m_bgmName, m_musicKey);
		const int len = label.Columns();
		const int x = (51 - len) * 8;
		dissolve(x - 24, 368, 1, true);
		dissolve(x, 368, (len + 1) / 2, false);
		if (show) {
			CTh5ExtFont::DrawExtChar(3, x - 24 + dx, 368 + dy, 1, 1, 0);
			label.Draw(x + dx, 368 + dy);
		}
	}
}

void CTextOverlay::DrawDemoPlay()
{
	// ReC98 th04/main/hud/overlay.cpp:145-162 & dialog/shared.cpp:257:
	// DEMO PLAY is written once to TRAM with hardware TX_BLINK at frame 72,
	// and permanently erased when dialogue finishes (overlay_wipe).
	if (!m_demoLabelActive || m_pStage->BrowserDialogue() ||
		(m_curMode==TEXT_OVERLAY_STAGE_FADE_OUT && m_stageFadeTimer+1>=8)) return;
	// TX_BLINK is a free-running hardware GDC VSync attribute: 96 visible, 32 hidden.
	if (!original::TramBlinkVisible(m_pStage->GetCurFrameCount())) return;
	const unsigned char demo[]={0xad,0xae,0xb6,0xb8,2,0xb9,0xb5,0xaa,0xc2};
	// ReC98 overlay.cpp: TRAM (18,12), deliberately 8 pixels left of center.
	CTh5ExtFont::DrawExtString(demo,9,
		18*8+m_pStage->m_playAreaUpperLeftX-32,
		12*16+m_pStage->m_playAreaUpperLeftY-16,1,1,0);
}

void CTextOverlay::Step()
{
	switch (m_curMode) {
	case TEXT_OVERLAY_STAGE_FADE_IN: StepStageFadeIn(); break;
	case TEXT_OVERLAY_DRAW_STAGE_NAME_BGM_NAME: StepStageNameBGMName(); break;
	case TEXT_OVERLAY_STAGE_FADE_OUT: StepStageFadeOut(); break;
	}
}

void CTextOverlay::Draw()
{
	if (m_pStage->BrowserDialogue()) return;
	switch (m_curMode) {
	case TEXT_OVERLAY_STAGE_FADE_IN: DrawStageFadeIn(); break;
	case TEXT_OVERLAY_DRAW_STAGE_NAME_BGM_NAME:
		if (m_pStage->GetPauseOwner()==CStage::PauseOwnerNone) DrawStageNameBGMName();
		break;
	case TEXT_OVERLAY_STAGE_FADE_OUT: DrawStageFadeOut(); break;
	}
}

void CTextOverlay::ShowGengetsuTitle()
{
	// th04/main/boss/boss.cpp:292. Use the padded HUD title, without
	// the track number from the music room. The dialog starts ST06C.
	SetMode(TEXT_OVERLAY_DRAW_STAGE_NAME_BGM_NAME,nullptr,BGM_TITLES[15]);
}

void CTextOverlay::SetMode(int mode,const char* stageName,const char* bgmName)
{
	m_curMode=mode;
	m_stageFadeTimer=m_stageNameBGMNameTimer=0;
	if (mode!=TEXT_OVERLAY_DRAW_STAGE_NAME_BGM_NAME) return;
	const auto& gv=CGame::GVar();
	const bool marisa=gv.m_playChara==1;
	m_showStageTitle=stageName || !bgmName;
	const char* title=m_showStageTitle ? StageTitle(gv.m_playStage,marisa) : "";
	const char* music=bgmName && *bgmName ? bgmName : MusicTitle(gv.m_playStage,marisa,!m_showStageTitle);
	snprintf(m_stageName,sizeof(m_stageName),"%s",title);
	snprintf(m_bgmName,sizeof(m_bgmName),"%s",music);
	m_musicKey = MusicKey(m_bgmName);
}
}
