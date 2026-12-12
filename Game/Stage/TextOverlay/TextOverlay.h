#pragma once
#include <stdio.h>

namespace th5w{

#define TEXT_OVERLAY_NONE 0
#define TEXT_OVERLAY_STAGE_FADE_IN 1
#define TEXT_OVERLAY_DRAW_STAGE_NAME_BGM_NAME 2
#define TEXT_OVERLAY_STAGE_FADE_OUT 3
#define TEXT_OVERLAY_DEMO_PLAY 4

class CStage;

class CTextOverlay
{
friend class CStage;
friend struct PracticeTests;

protected:
	CStage *m_pStage;
	int m_curMode;

	int m_stageFadeTimer;

	int m_stageNameBGMNameTimer;
	char m_stageName[100];
	char m_bgmName[100];

protected:
	void StepStageFadeIn();
	void DrawStageFadeIn();
	void StepStageNameBGMName();
	void DrawStageNameBGMName();
	void StepStageFadeOut();
	void DrawStageFadeOut();
	void DrawDemoPlay();
	void StepPopup();
	void DrawPopup();
	int m_popup=-1,m_popupFrame=0,m_popupNumber=0;
	int m_nextPopup=-1,m_nextPopupNumber=0;
	bool m_showStageTitle=false;
	bool m_demoLabelActive=false;
	unsigned int m_tramBlinkTick=0;

public:
	static const char* StageTitle(int stage,bool marisa);
	static const char* MusicTitle(int stage,bool marisa,bool boss);
	void Initialize();
	void Step();
	void Draw();
	void TickTramBlink() { ++m_tramBlinkTick; }
	void ClearDemoPlay() { m_demoLabelActive=false; }
	void SetMode(int mode,char *stageName=NULL,char *bgmName=NULL);
public:
	CTextOverlay(CStage *pStage);
	~CTextOverlay(void);
};

}
