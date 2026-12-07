#include "TextOverlay.h"
#include "../Stage.h"
#include "../FloatingText/FloatingText.h"
#include "../../../gameLib/Graphic/Th5ExtFont.h"
#include "../../../gameLib/Graphic/PC98Font.h"
#include "../../Game.h"
#include <algorithm>
#include <cstring>

namespace th5w {
namespace {
constexpr const char* STAGE_TITLES[]={
	"Phantom Land", "Phantom Night", "Lake of Blood", "Darkness",
	"Dream of Frail Girl", "Phantasmagoria", "Raspberry Trap", "Puckish Angel"
};
constexpr const char* BGM_TITLES[]={
	"Witching Dream", "Selene's light", "Decoration Battle", "Break the Sabbath",
	"Scarlet Phoneme", "Bad Apple!!", "Perdition crisis",
	"\x83\x41\x83\x8a\x83\x58\x83\x7d\x83\x47\x83\x58\x83\x65\x83\x89", // Alice Maestra
	"Casket of Star", "Lotus Love", "Sleeping Terror", "Dream Land", "Inanimate Dream",
	"\x8b\xd6\x82\xb6\x82\xb4\x82\xe9\x82\xf0\x82\xa6\x82\xc8\x82\xa2\x97\x56\x8b\x59",
	"Icemilk Magic", "Innocence", "Capriccio"
};
constexpr unsigned char POPUP_STRINGS[][8]={
	{0x40,0x41,0x42,0x43,0x44,0x45,0x46,0x47}, {0x48,0x49,0x4a,0x4b,0x4c},
	{0x58,0x59,0x5a,0x5b}, {0x50,0x51,0x52,0x53,0x54,0x55,0x56,0x57}
};
constexpr int POPUP_LENGTHS[]={8,5,4,8};
constexpr int DISSOLVE_OUT=192, DISSOLVE_END=224;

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
	m_initialHighScore=m_pStage->m_highScore;
	m_highScoreShown=m_pStage->m_curScore>m_initialHighScore;
	m_popup=m_nextPopup=-1;
	m_popupFrame=m_popupNumber=m_nextPopupNumber=0;
	SetMode(TEXT_OVERLAY_STAGE_FADE_IN);
}

void CTextOverlay::StepStageFadeIn()
{
	if (++m_stageFadeTimer<72) return;
	if (original::DemoActive() && original::Demo().number!=5) SetMode(TEXT_OVERLAY_DEMO_PLAY);
	else SetMode(TEXT_OVERLAY_DRAW_STAGE_NAME_BGM_NAME);
}

void CTextOverlay::DrawStageFadeIn()
{
	DrawFade(*m_pStage->m_pStageRes,m_pStage->m_playAreaUpperLeftX,m_pStage->m_playAreaUpperLeftY,m_stageFadeTimer/8);
}

void CTextOverlay::StepStageFadeOut() { if (m_stageFadeTimer<72) ++m_stageFadeTimer; }

void CTextOverlay::DrawStageFadeOut()
{
	DrawFade(*m_pStage->m_pStageRes,m_pStage->m_playAreaUpperLeftX,m_pStage->m_playAreaUpperLeftY,8-m_stageFadeTimer/8);
}

void CTextOverlay::StepStageNameBGMName()
{
	if (++m_stageNameBGMNameTimer>=DISSOLVE_END) SetMode(TEXT_OVERLAY_NONE);
}

void CTextOverlay::DrawStageNameBGMName()
{
	const int frame=m_stageNameBGMNameTimer;
	const int cel=frame<32 ? 16+frame/4 : frame>=DISSOLVE_OUT ? (frame-DISSOLVE_OUT)/2 : -1;
	auto* mask=m_pStage->m_pStageRes->m_txtBBArray.GetImagePtr(cel);
	const int dx=m_pStage->m_playAreaUpperLeftX-32,dy=m_pStage->m_playAreaUpperLeftY-16;
	const auto dissolve=[&](int x,int y,int cells,bool yellow) {
		if (!mask) return;
		for (int i=0;i<cells;i++) mask->DrawColorScaled(float(x+dx-8+i*16),float(y+dy-8),1,1,yellow?0.f:1.f);
	};
	const bool show=frame>=24 && frame<DISSOLVE_OUT;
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
	if (auto* inbox=m_pStage->m_pFloatingText) {
		const int next=PopupInbox::Type(*inbox);
		if (next>=0) {
			if (next<4 && next!=m_popup) {
				m_nextPopup=next;
				m_nextPopupNumber=PopupInbox::Number(*inbox);
			}
			inbox->Initialize(); // Also drop the TH05-only Dream Max event.
		}
	}
	if (m_popup>=0 && ++m_popupFrame>=DISSOLVE_END) m_popup=-1;
	if (m_nextPopup>=0 && (m_popup<0 || m_popupFrame>=64)) {
		m_popup=m_nextPopup;
		m_popupNumber=m_nextPopupNumber;
		m_popupFrame=0;
		m_nextPopup=-1;
	}
}

void CTextOverlay::DrawPopup()
{
	if (m_popup<0) return;
	const int len=POPUP_LENGTHS[m_popup];
	const int right=m_pStage->m_playAreaUpperLeftX+384;
	const int y=m_pStage->m_playAreaUpperLeftY+16;
	const int dest=right-192-(m_popup==FLOATING_TEXT_BONUS?96:len*8);
	if (m_popupFrame>=DISSOLVE_OUT) {
		if (auto* mask=m_pStage->m_pStageRes->m_txtBBArray.GetImagePtr((m_popupFrame-DISSOLVE_OUT)/2)) {
			const int span=m_popup==FLOATING_TEXT_BONUS?12:len;
			for (int i=0;i<span;i++) mask->Draw(float(dest+i*16-8),float(y-8));
		}
		return;
	}
	const int n=std::min(len,m_popupFrame+1);
	const int x=std::max(dest,right-16*std::max(n,m_popupFrame+1));
	CTh5ExtFont::DrawExtString(POPUP_STRINGS[m_popup],n,x,y,1,1,1);
	if (x==dest && m_popup==FLOATING_TEXT_BONUS)
		m_pStage->m_pStageRes->DrawNumber(dest+80,y,m_popupNumber,7,false,true,1,1,1);
}

void CTextOverlay::DrawDemoPlay()
{
	const unsigned char demo[]={0xad,0xae,0xb6,0xb8,2,0xb9,0xb5,0xaa,0xc2};
	if (!(m_stageNameBGMNameTimer&32)) CTh5ExtFont::DrawExtString(demo,9,
		m_pStage->m_playAreaUpperLeftX+112,m_pStage->m_playAreaUpperLeftY+176,1,1,0);
}

void CTextOverlay::Step()
{
	if (!m_highScoreShown && m_pStage->m_curScore>m_initialHighScore) {
		m_highScoreShown=true;
		m_nextPopup=FLOATING_TEXT_HISCORE;
		m_nextPopupNumber=0;
	}
	StepPopup();
	switch (m_curMode) {
	case TEXT_OVERLAY_DEMO_PLAY: m_stageNameBGMNameTimer=(m_stageNameBGMNameTimer+1)&63; break;
	case TEXT_OVERLAY_STAGE_FADE_IN: StepStageFadeIn(); break;
	case TEXT_OVERLAY_DRAW_STAGE_NAME_BGM_NAME: StepStageNameBGMName(); break;
	case TEXT_OVERLAY_STAGE_FADE_OUT: StepStageFadeOut(); break;
	}
}

void CTextOverlay::Draw()
{
	if (m_pStage->BrowserDialogue()) return;
	switch (m_curMode) {
	case TEXT_OVERLAY_DEMO_PLAY: DrawDemoPlay(); break;
	case TEXT_OVERLAY_STAGE_FADE_IN: DrawStageFadeIn(); break;
	case TEXT_OVERLAY_DRAW_STAGE_NAME_BGM_NAME: DrawStageNameBGMName(); break;
	case TEXT_OVERLAY_STAGE_FADE_OUT: DrawStageFadeOut(); break;
	}
	DrawPopup();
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
