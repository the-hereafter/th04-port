#include "TextOverlay.h"
#include "../Summary/Summary.h"
#include "../../Original/OriginalFeatures.h"
#include "../Stage.h"
#include "../FloatingText/FloatingText.h"
#include "../../../gameLib/Graphic/Th5ExtFont.h"
#include "../../../gameLib/Graphic/PC98Font.h"
#include "../../Game.h"
#include <algorithm>
#include <cstring>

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
constexpr unsigned char POPUP_STRINGS[][8]={
	{0x40,0x41,0x42,0x43,0x44,0x45,0x46,0x47}, {0x48,0x49,0x4a,0x4b,0x4c},
	{0x58,0x59,0x5a,0x5b}, {0x50,0x51,0x52,0x53,0x54,0x55,0x56,0x57}
};
constexpr int POPUP_LENGTHS[]={8,5,4,8};
constexpr int DISSOLVE_OUT=192, DISSOLVE_END=224;

bool DemoPlayback()
{
	return original::DemoActive() ||
		(original::TraceReplayActive() && original::Trace().demo!=0);
}

// Legacy callers still enqueue on CFloatingText. Drain that single pending
// event into the TH04 renderer, rather than drawing the same popup twice.
struct PopupInbox : CFloatingText {
	static int Type(const CFloatingText& popup) { return popup.*(&PopupInbox::m_textType); }
	static int Number(const CFloatingText& popup) { return popup.*(&PopupInbox::m_textNumber); }
};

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
	stage=std::clamp(stage,0,6);
	return STAGE_TITLES[stage==0?int(marisa):stage+1];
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
	m_popup=m_nextPopup=-1;
	m_popupFrame=m_popupNumber=m_nextPopupNumber=0;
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
		const auto* c=m_pStage->m_pStageRes->m_palette+(yellow?11:15)*3;
		for (int i=0;i<cells;i++) mask->DrawColorScaled(float(x+dx-8+i*16),float(y+dy-8),
			c[0]/255.f,c[1]/255.f,c[2]/255.f);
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
		const int len=int(strlen(m_stageName));
		const int titleX=224-len*4;
		dissolve(titleX,208,(len+1)/2,false);
		if (show) CPC98Font::DrawString(m_stageName,len,titleX+dx,208+dy,1,1,1);
	}
	if (*m_bgmName) {
		const int len=int(strlen(m_bgmName));
		const int x=(51-len)*8;
		dissolve(x-24,368,1,true);
		dissolve(x,368,(len+1)/2,false);
		if (show) {
			CTh5ExtFont::DrawExtChar(3,x-24+dx,368+dy,1,1,0);
			CPC98Font::DrawString(m_bgmName,len,x+dx,368+dy,1,1,1);
		}
	}
}

void CTextOverlay::StepPopup()
{
	// ReC98 th04/main/hud/overlay.cpp:409-520:
	// POPUP_FRAMES = 128; incoming popup overwrites pending ID (even if equal to current);
	// switches at frame >= 64 only when pending ID differs from current.
	if (auto* inbox=m_pStage->m_pFloatingText) {
		const int next=PopupInbox::Type(*inbox);
		if (next>=0) {
			if (next<4) {
				m_nextPopup=next;
				m_nextPopupNumber=PopupInbox::Number(*inbox);
			}
			inbox->Initialize(); // Also drop the TH05-only Dream Max event.
		}
	}
	if (m_popup>=0 && ++m_popupFrame>=128) m_popup=-1;
	if (m_nextPopup>=0) {
		if (m_popup<0) {
			m_popup=m_nextPopup;
			m_popupNumber=m_nextPopupNumber;
			m_popupFrame=0;
			m_nextPopup=-1;
		} else if (m_popupFrame>=64 && m_nextPopup!=m_popup) {
			m_popup=m_nextPopup;
			m_popupNumber=m_nextPopupNumber;
			m_popupFrame=0;
			m_nextPopup=-1;
		}
	}
}

void CTextOverlay::DrawPopup()
{
	if (m_popup<0) return;
	const int len=POPUP_LENGTHS[m_popup];
	const int right=m_pStage->m_playAreaUpperLeftX+384;
	const int y=m_pStage->m_playAreaUpperLeftY+16;
	const int dest=right-192-(m_popup==FLOATING_TEXT_BONUS?96:len*8);
	const int n=std::min(len,m_popupFrame+1);
	const int x=std::max(dest,right-16*std::max(n,m_popupFrame+1));
	CTh5ExtFont::DrawExtString(POPUP_STRINGS[m_popup],n,x,y,1,1,1);
	if (x==dest && m_popup==FLOATING_TEXT_BONUS)
		m_pStage->m_pStageRes->DrawNumber(right-192,y,m_popupNumber,8,false,true,1,1,1);
}

void CTextOverlay::DrawDemoPlay()
{
	// ReC98 th04/main/hud/overlay.cpp:145-162 & dialog/shared.cpp:257:
	// DEMO PLAY is written once to TRAM with hardware TX_BLINK at frame 72,
	// and permanently erased when dialogue finishes (overlay_wipe).
	if (!m_demoLabelActive || m_pStage->BrowserDialogue() ||
		(m_curMode==TEXT_OVERLAY_STAGE_FADE_OUT && m_stageFadeTimer+1>=8)) return;
	// TX_BLINK is a free-running hardware GDC VSync attribute: 96 visible, 32 hidden.
	if (!original::TramBlinkVisible()) return;
	const unsigned char demo[]={0xad,0xae,0xb6,0xb8,2,0xb9,0xb5,0xaa,0xc2};
	// ReC98 overlay.cpp: TRAM (18,12), deliberately 8 pixels left of center.
	CTh5ExtFont::DrawExtString(demo,9,
		18*8+m_pStage->m_playAreaUpperLeftX-32,
		12*16+m_pStage->m_playAreaUpperLeftY-16,1,1,0);
}

void CTextOverlay::Step()
{
	StepPopup();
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
	case TEXT_OVERLAY_DRAW_STAGE_NAME_BGM_NAME: DrawStageNameBGMName(); break;
	case TEXT_OVERLAY_STAGE_FADE_OUT: DrawStageFadeOut(); break;
	}
}

void CTextOverlay::SetMode(int mode,char* stageName,char* bgmName)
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
}
}
