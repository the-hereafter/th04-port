#include <cstdlib>
#ifdef TH04_MOTION_AUDIT
#include "motion_audit.hpp"
#endif
#include ".\stage.h"
#include "../Game.h"
#include "../../portable/GameText.hpp"
#include "../Practice/Practice.h"
#include <stdexcept>
#include "Chara/Chara.h"
#include "CharaBullet/CharaBullet.h"
#include "EnemyBullet/EnemyBullet.h"
#include "GatherEffect/GatherEffect.h"
#include "SparkEffect/SparkEffect.h"
#include "PopupNumber/PopupNumber.h"
#include "Circle/Circle.h"
#include "Item/Item.h"
#include "FloatingText/FloatingText.h"
#include "Background/Background.h"
#include "Enemy/Enemy.h"
#include "MidBoss/MidBoss.h"
#include "TextOverlay/TextOverlay.h"
#include "Dialogue/Dialogue.h"
#include "boss/Boss.h"
#include "Laser/Laser.h"
#include "Summary/Summary.h"

#include "Chara/CharaReimu.h"
#include "Chara/CharaMarisa.h"
#include "MidBoss/MidBossStage1.h"
#include "MidBoss/MidBossStage2.h"
#include "MidBoss/MidBossStage3.h"
#include "MidBoss/MidBossStage4.h"
#include "MidBoss/MidBossStageEx.h"
#include "Boss/BossStage1.h"
#include "Boss/BossStage2.h"
#include "Boss/BossStage3.h"
#include "Boss/BossStage4.h"
#include "Boss/BossStage5.h"
#include "Boss/BossStage6.h"
#include "Boss/BossStageEx.h"
#include "../../gameLib/PMDPlayer/PMDPlayer.h"
#include "../../gameLib/Graphic/Th5ExtFont.h"
#include "../../gameLib/Graphic/PC98Font.h"

#define SAFE_DELETE(x) {if (x) delete x;x=NULL;}

namespace th5w{
// Keep audit arguments and calls out of every non-instrumented build.
#ifdef TH04_DETAIL_AUDIT
#define TH04_STAGE_AUDIT(point) Audit(AuditPoint::point)
#else
#define TH04_STAGE_AUDIT(point) ((void)0)
#endif

CStage::CStage(void) : m_bPlaySound(this)
{
	m_pChara=NULL;
	m_pCharaBullet=NULL;
	m_pEnemyBullet=NULL;
	m_pGatherEffect=NULL;
	m_pSparkEffect=NULL;
	m_pPopupNumber=NULL;
	m_pCircle=NULL;
	m_pItem=NULL;
	m_pFloatingText=NULL;
	m_pBackground=NULL;
	m_pEnemy=NULL;
	m_pTextOverlay=NULL;
	m_pDialogue=NULL;
	m_pLaser=NULL;
	m_pSummary=NULL;

	m_pMidBoss=NULL;
	m_pBoss=NULL;

	m_pStageRes=NULL;

	m_bPaused=false;
	m_pauseOwner=PauseOwnerNone;
	m_vPausePhase=VPauseInitialRelease;
	m_pauseExitCode=0;
	m_pauseCursorPos=0;
	m_curMenuKeyState=0;
	m_lastMenuKeyState=0;
	m_continueInputReleased=false;
	ResetSound();
}

CStage::~CStage(void)
{
	SAFE_DELETE(m_pChara);
	SAFE_DELETE(m_pCharaBullet);
	SAFE_DELETE(m_pEnemyBullet);
	SAFE_DELETE(m_pGatherEffect);
	SAFE_DELETE(m_pSparkEffect);
	SAFE_DELETE(m_pPopupNumber);
	SAFE_DELETE(m_pCircle);
	SAFE_DELETE(m_pItem);
	SAFE_DELETE(m_pFloatingText);
	SAFE_DELETE(m_pBackground);
	SAFE_DELETE(m_pEnemy);
	SAFE_DELETE(m_pTextOverlay);
	SAFE_DELETE(m_pDialogue);
	SAFE_DELETE(m_pLaser);
	SAFE_DELETE(m_pSummary);

	SAFE_DELETE(m_pMidBoss);
	SAFE_DELETE(m_pBoss);
	SAFE_DELETE(m_pStageRes);
}

void CStage::UploadVarToGlobal()
{
	CGame::GVar().m_nCurLife=m_nCurLife;
	CGame::GVar().m_nCurBomb=m_nCurBomb;
	CGame::GVar().m_powerOverflowLevel=m_powerOverflowLevel;
	CGame::GVar().m_curDream=m_curDream;
	CGame::GVar().m_curScore=m_curScore;
	CGame::GVar().m_curHighScore=m_drawHighScore;
	CGame::GVar().m_totalNPointItem=m_totalNPointItem;
	CGame::GVar().m_playerPerformance=m_playerPerformance;
 CGame::GVar().m_itemRankProgress=m_itemRankProgress;
 CGame::GVar().m_itemMissRankProgress=m_itemMissRankProgress;
 CGame::GVar().m_extendsGained=m_extendsGained;
	CGame::GVar().m_nContinueUsed=m_nContinueUsed;
	CGame::GVar().m_curPower=m_pChara->GetPower();
}

void CStage::DownloadVarFromGlobal()
{
	//make sure that after creation of CStage, no original::Random() calls before this statement,
	//otherwise, replays may work incorrectly!
	auto& g = CGame::GVar();
	const int stage = g.m_playStage;
	// Live runs and replays use the same snapshot. A legacy replay only
	// inherits the shot counter, and retains the old per-stage RNG seed.
	auto& carry = g.m_replay.m_stageCarry[stage];
	if (!g.m_bReplayMode) {
		carry = g.m_pendingStage == stage ? g.m_pendingCarry : CReplay::StageCarryState{};
	}
	if (carry.valid) {
		original::Demo().seed = carry.liveSeed;
		original::Demo().bulletTemplateAngle = carry.bulletTemplateAngle;
		g.m_itemMissRankProgress = carry.itemMissRankProgress;
		g.m_extendsGained = carry.extendsGained;
		g.m_midbossExplodeAngle = carry.midbossExplodeAngle;
		original::RefillStageRngFromLivePrng();
	} else {
		original::ResetStageRng(g.m_randomSeed[stage]);
	}
	//printf("------------------\n");
	//printf("%d\n",CGame::GVar().m_randomSeed[CGame::GVar().m_playStage]);
	//printf("------------------\n");
	m_nCurLife=CGame::GVar().m_nCurLife;
	m_nCurBomb=CGame::GVar().m_nCurBomb;
	m_powerOverflowLevel=CGame::GVar().m_powerOverflowLevel;
	m_curDream=g.m_curDream;
	m_dreamScore=kDreamScoreTable[m_curDream];
	m_curScore=CGame::GVar().m_curScore;
	m_highScore=CGame::GVar().m_curHighScore;
	if (m_highScore<m_curScore)			//this may occur if we play a replay file from stage 2+
		m_highScore=m_curScore;
	m_curNPointItem=CGame::GVar().m_practiceConfig.mode?CGame::GVar().m_practiceConfig.points:0;
	m_totalNPointItem=CGame::GVar().m_totalNPointItem;
	m_curNGraze=CGame::GVar().m_practiceConfig.mode?CGame::GVar().m_practiceConfig.graze:0;
	m_playerPerformance=CGame::GVar().m_playerPerformance;
 m_itemRankProgress=CGame::GVar().m_itemRankProgress;
 m_itemMissRankProgress=CGame::GVar().m_itemMissRankProgress;
 m_extendsGained=CGame::GVar().m_extendsGained;
	m_nContinueUsed=CGame::GVar().m_nContinueUsed;

	m_nContinueLimit=CGame::GVar().m_nContinueLimit;
	m_pointItemMaxScore=CGame::GVar().m_pointItemMaxScore;
	m_grazeBonus=CGame::GVar().m_grazeBonus;
	m_playerPerformanceLowerBound=CGame::GVar().m_playerPerformanceLowerBound;
	m_playerPerformanceUpperBound=CGame::GVar().m_playerPerformanceUpperBound;

	m_nLifeOnContinue=CGame::GVar().m_nLifeOnContinue;
	m_nBombOnMiss=CGame::GVar().m_nBombOnMiss;
	if (CGame::GVar().m_playDifficulty==4)
	{
		m_nLifeOnContinue=3;
		m_nBombOnMiss=2; // TH04 Extra: 2 bombs
	}

	//curPower is given to m_pChara in InitChara
}

void CStage::InitChara()
{
	switch(CGame::GVar().m_playChara)
	{
	case 1:
		m_pChara=new CCharaMarisa;
		break;
	case 0:
	default:
		m_pChara=new CCharaReimu;
		break;
	}
	m_pChara->m_pStage=this;

	m_pChara->m_moveAreaXLow=128.0f;
	m_pChara->m_moveAreaXHigh=6016.0f;
	m_pChara->m_moveAreaYLow=128.0f;
	m_pChara->m_moveAreaYHigh=5632.0f;

	m_pChara->m_curX=3072;
	m_pChara->m_curY=5120;

	m_pChara->m_bBombDisabled=false;
	m_pChara->m_bCharaCanShoot=true;
	m_pChara->m_bCharaCanMove=true;
	m_pChara->m_bMiss=false;
	m_pChara->m_invulnerableTimeLeft=64;
	m_pChara->m_cannotControlTimeLeft=0;
	m_pChara->m_nextLifeComeTimeLeft=0;
	m_pChara->m_charaShootTimer=0;
	m_pChara->m_power=CGame::GVar().m_curPower;		//assign twice to avoid floating text "FullPower"
	m_pChara->SetPower(CGame::GVar().m_curPower);
//	m_pChara->m_power=128;					//TODO: remove these two lines which are only for test use
//	m_pChara->SetPower(128);
	m_pChara->m_getPointItemPerformance=0;
}

void CStage::Initialize()
{
	// Normalize before OpenStage snapshots the run. Older story replays stored
	// the previous stage's Dream count; only practice starts carry a preset.
	auto& g=CGame::GVar();
	g.m_curDream=g.m_bPracticeMode ? std::clamp(g.m_curDream,0,7) : 0;
	m_collisionOverlay.Begin(false);
	bool replayOpenFailed = false;
	if (original::DemoActive()) {}
	else if (CGame::GVar().m_bReplayMode==false)
		CGame::GVar().m_replay.OpenStage(CGame::GVar().m_playStage,false);
	else
		replayOpenFailed = !CGame::GVar().m_replay.OpenStage(CGame::GVar().m_playStage,true);

	m_bQuit=replayOpenFailed;
	if (replayOpenFailed) m_quitCode=STAGE_END_REPLAY_END;
	m_quitFadeActive=false;
	m_quitFadeSpeed=0;
	m_quitFadeClock=0;
	m_demoSavedKeyState=0;
 m_lockTimer=0;m_lockPhase=-1;m_lockKind=0;m_fastRetryCountdown=0;m_practiceDialoguePending=false;m_bossBar=practice::BossBarAnimation();m_bossRings[0]=m_bossRings[1]=practice::BossRingAnimation();

	m_bLogo=true;
	m_logoFrame=0;

	m_bPaused=false;
	m_pauseOwner=PauseOwnerNone;
	m_vPausePhase=VPauseInitialRelease;
	m_pauseExitCode=0;
	m_pauseCursorPos=0;
	m_curMenuKeyState=0;
	m_lastMenuKeyState=0;
	m_bCanPause=true;
	m_bContinueScr=false;
	m_continueInputReleased=false;
	ResetSound();

	m_curFrame=-1;					//assign -1 so that when Step() is called the first time,
									//its first statement, which is m_curFrame++ will make it 0
	m_shakeFromFrame=-1;
	m_shakeUntilFrame=-1;

	m_bInCharaBomb=false;
	m_bInCharaBombForItem=false;
	m_bInBossBattle=false;
	m_resumeAfterBossDialogue=false;

	m_nMiss=0;
	m_nBomb=0;

	DownloadVarFromGlobal();
	// TH04 boss/boss.cpp:320-346 carries unpaid points across MAIN stages.
	// Only StepScore may roll them into the displayed score and award extends.
	const auto& start=CGame::GVar().m_replay.m_stageCarry[CGame::GVar().m_playStage];
	// MAIN:25027-25045 uses run totals to award stage-end playperf.
	// Legacy replays have no totals and keep the counts from continuous play.
	if (start.valid && (start.misses || start.bombs) && CGame::GVar().m_bReplayMode) {
		original::Stats().misses=start.misses;
		original::Stats().bombs=start.bombs;
	}
	m_drawScore=m_curScore-(start.valid ? int(start.PendingScore()) : 0);
	m_drawScoreDelta=0;
	const auto& scores=CGame::GVar();
	m_drawHighScore=(std::max)(scores.m_curHighScore,m_drawScore);
	const int ch=scores.m_playChara & 1, rk=scores.m_playDifficulty;
	m_drawHighScoreContinues=m_drawHighScore==scores.m_highScore[ch][rk][0]
		? scores.m_highScoreContinues[ch][rk][0] : m_nContinueUsed;
	if (m_drawScore==m_drawHighScore)
		m_drawHighScoreContinues=(std::max)(m_drawHighScoreContinues,m_nContinueUsed);
	m_hiscorePopupShown=false;

	m_playAreaUpperLeftX=CGame::s_pCurGame->m_playArea.left;
	m_playAreaUpperLeftY=CGame::s_pCurGame->m_playArea.top;

	m_pStageRes=new CStageResource(this);

	const auto& carry = g.m_replay.m_stageCarry[g.m_playStage];
	InitChara();
	if (carry.valid && (carry.flags & 2)) m_pChara->SetCarriedOptionPos(carry.optionX, carry.optionY);
	m_pCharaBullet = new CCharaBullet(this);
	if (carry.valid) {
		m_pCharaBullet->m_originalHitCounter = static_cast<unsigned char>(carry.shotHitCounter);
		m_pCharaBullet->m_tailUsed = carry.ShotTailUsed();
		m_pCharaBullet->m_burstIndex = carry.burstIndex;
		// MAIN.EXE keeps word_2598C and _score_delta_frame between stages.
		m_pChara->m_originalLastDirection = carry.LastDirection();
		m_drawScoreDelta = carry.scoreStep;
		m_bHomingEnemyExist = (carry.flags & 1) != 0;
		m_homingEnemyX = carry.homingX;
		m_homingEnemyY = carry.homingY;
		m_hiscorePopupShown = (carry.flags & 4) != 0;
	} else if (g.m_bReplayMode && g.m_pendingStage == g.m_playStage) {
		m_pCharaBullet->m_originalHitCounter = static_cast<unsigned char>(g.m_pendingCarry.shotHitCounter);
		m_pCharaBullet->m_tailUsed = g.m_pendingCarry.ShotTailUsed();
	}
	m_pEnemyBullet = new CEnemyBullet(this);
	if (g.m_pendingStage == g.m_playStage) m_pEnemyBullet->SetSpecialTurnsMax(g.m_pendingBulletSpecial);
	g.m_pendingStage = -1;
	if (carry.valid) m_pEnemyBullet->SetTemplateAngle(carry.bulletTemplateAngle);
	m_pGatherEffect = new CGatherEffect(this);
	m_pSparkEffect = new CSparkEffect(this);
	if (carry.valid) m_pSparkEffect->m_nativeRingOffset = carry.sparkRingOffset & ~15;
	m_pPopupNumber=new CPopupNumber(this);
	m_pCircle=new CCircle(this);

	m_pItem=new CItem(this);
	m_pFloatingText=new CFloatingText(this);
	m_pBackground=new CBackground(this);
	m_pEnemy=new CEnemy(this);
	m_pTextOverlay=new CTextOverlay(this);
	m_pDialogue=new CDialogue(this);
	m_pLaser=new CLaser(this);
	m_pSummary=new CSummary(this);

	m_curScrFade=100;

	ResetSound();

	//CPMDPlayer::Pause();

	CGame::s_pCurGame->m_fpsLimit=56;

	m_lastGameKeyState=0;
	m_curGameKeyState=0;
	ApplyPracticeWarp();
	const bool quickRetry=practice::TakeQuickIntro() && !CGame::GVar().m_bReplayMode;
	if(m_bLogo && !original::DemoActive() && (quickRetry || !CGame::GVar().m_options.stageIntro)){
		m_bLogo=false;
		m_pStageRes->StartStageMusic();
	}
 GetPhaseTimeout();
 CGame::GVar().OnStageEnter();
 TickBossBar();
 // Native bomb_frame starts at zero and persists after the bomb ends.
 // MAIN resets bomb_frame on activation, not on stage entry.
 m_pChara->m_bombTimer=carry.valid ? carry.bombFrame : 0;
 if(!original::TraceReplayActive())DumpTrace(true);
}

void CStage::DebugWarp(int warpMode)
{
	// RPY-02: Debug-warped runs cannot be saved as normal replays.
	CGame::GVar().m_bDebugWarped = true;
	CGame::GVar().DisableReplaySave();
	// warpMode:
	//   1 = midboss, 2 = boss, 3 = boss + full-power invulnerable (defeat test)
	//   4 = boss + full-power invulnerable + continueUsed=1 (bad-ending branch test)
	//   5 = stage start (frame 0) + full-power invulnerable (full-stage & midboss test)
	if (warpMode == 5)
	{
		m_bLogo = false;
		m_pTextOverlay->SetMode(TEXT_OVERLAY_NONE);
		m_pStageRes->StartStageMusic();
		m_pChara->SetPower(128);
		m_pChara->m_invulnerableTimeLeft = 255;
		m_bDebugInvuln = true;
		m_curScrFade = 100;
		return;
	}
	m_bLogo = false;
	m_pTextOverlay->SetMode(TEXT_OVERLAY_NONE);
	m_pStageRes->StartStageMusic();
	const int midFrames[]={3100,2600,1600,2800,300000,300000,5400};
	const int stg = CGame::GVar().m_playStage;
	if (warpMode == 1 && stg >= 0 && stg <= 6 && midFrames[stg] < 100000)
	{
		for (int f = 1; f < midFrames[stg]; ++f)
		{
			m_curFrame = f;
			if (m_pBackground->GetCurScrollSpeed() != 0) m_pBackground->Step();
		}
		m_curFrame = midFrames[stg] - 1;
	}
	else if (warpMode >= 2 && warpMode <= 4)
	{
		for (int f = 1; f < 30000; ++f)
		{
			m_curFrame = f;
			if (m_pBackground->GetCurScrollSpeed() != 0) m_pBackground->Step();
			else break;
		}
		m_pBackground->SetCurScrollSpeed(0);
	}
	if (warpMode == 3 || warpMode == 4)
	{
		m_pChara->SetPower(128);
		m_pChara->m_invulnerableTimeLeft = 255;
		m_bDebugInvuln = true;
		if (warpMode == 4)
		{
			m_nContinueUsed = 1;
			CGame::GVar().m_nContinueUsed = 1;
		}
	}
	else
		m_pChara->m_invulnerableTimeLeft = 0;
	m_curScrFade = 100;
}

void CStage::DebugStatus(char* out, int cap) const
{
	if (!out || cap <= 0) return;
	const int stg = CGame::GVar().m_playStage;
	const int mbp = m_pMidBoss ? m_pMidBoss->m_curPhase : -1;
	const int bp = m_pBoss ? m_pBoss->m_curPhase : -1;
	const int dlg = (m_pDialogue && m_pDialogue->IsRunning()) ? 1 : 0;
	const int sum = (m_pSummary && m_pSummary->m_bRunning) ? 1 : 0;
	const int spd = m_pBackground ? m_pBackground->GetCurScrollSpeed() : -1;
	const int q = m_bQuit ? m_quitCode : 0;
	const int cont = m_bContinueScr ? 1 : 0;
	snprintf(out, cap, "stg=%d logo=%d spd=%d dlg=%d mb=%d boss=%d sum=%d cont=%d miss=%d quit=%d",
		stg, m_bLogo ? 1 : 0, spd, dlg, mbp, bp, sum, cont, m_nMiss, q);
}

void CStage::StepScore()
{
	if (m_drawScore>m_curScore)
	{
		m_drawScore=m_curScore;
		return;
	}
	if (m_drawScore==m_curScore)
		return;
	if (m_drawScoreDelta>m_curScore-m_drawScore)
		m_drawScoreDelta=m_curScore-m_drawScore;
	int curDelta=(m_curScore-m_drawScore)/32;
	if (curDelta==0) curDelta=1;
	if (curDelta>6111) curDelta=6111;
	if (m_drawScoreDelta<curDelta)
		m_drawScoreDelta=curDelta;
	m_drawScore+=m_drawScoreDelta;
	// ReC98 th04/main/scoreupd.asm:150-158,267-295:
	// First tie or beat of hiscore during score step sets _hiscore_popup_shown
	// and enqueues POPUP_ID_HISCORE_ENTRY.
	if (m_drawScore>m_drawHighScore ||
	    (m_drawScore==m_drawHighScore && m_nContinueUsed>=m_drawHighScoreContinues))
	{
		m_drawHighScore=m_drawScore;
		m_drawHighScoreContinues=m_nContinueUsed;
		if (!m_hiscorePopupShown)
		{
			m_hiscorePopupShown=true;
			m_pFloatingText->SetTextType(FLOATING_TEXT_HISCORE);
		}
	}

	UpdateScoreExtend();
}

void CStage::UpdateScoreExtend()
{
	// ReC98 score_extend_update_and_render checks digits independently.
	// Internal scores omit the displayed trailing zero.
	const int millions=(m_drawScore/100000)%10;
	// scoreupd.asm leaves the most significant byte unnormalized at 100M.
	const int tenMillions=m_drawScore/1000000;
	bool extend=false;
	switch (m_extendsGained) {
	case 0: extend=millions>=3; break;
	case 1: extend=millions>=8; break;
	case 2: extend=tenMillions>=1 && millions>=5; break;
	case 3: extend=tenMillions>=2 && millions>=2; break;
	case 4: extend=tenMillions>=3; break;
	}
	if (!extend) return;
	ChangePlayerPerformance(4);
	++m_extendsGained;
	if (m_nCurLife>99) return;
	++m_nCurLife;
	m_pEnemyBullet->SetClearBulletTimeLeft(20);
	m_pFloatingText->SetTextType(FLOATING_TEXT_EXTEND);
	m_bPlaySound[7]=true;
}

void CStage::CheckMidBoss()
{
	//for stage 6(index 5), PC98 ver uses 30000. However, 30000 frame just lasts 9 minutes.
	//To be safe, it is changed to 300000 here.
	// TH04 midboss activation frames from ReC98 th04_main.asm:stage1..stagex_setup
	// Stage 4 spawns its midboss twice (2800 and 5600); Stages 5 & 6 have no midboss.
	const int midBossAppearFrame[]={3100,2600,1600,2800,300000,300000,5400};
	const int stg = CGame::GVar().m_playStage;
	if (stg == 3 && m_curFrame == 5600 && m_pMidBoss != NULL)
	{
		// ReC98 th04_main.asm:363-364,12427-12431: rearm Stage 4's second
		// midboss before StepEnemyTable so STD enemy spawns are suppressed on frame 5600.
		static_cast<CMidBossStage4*>(m_pMidBoss)->RearmSecondEncounter();
		m_pEnemy->m_noAddEnemy = true;
		return;
	}
	const bool stage4SecondMidboss = (stg == 3 && m_curFrame == 5600 && m_pMidBoss == NULL);
	if (m_curFrame==midBossAppearFrame[stg] || stage4SecondMidboss)
	{
		switch(CGame::GVar().m_playStage)
		{
		case 0:
			m_pMidBoss=new CMidBossStage1;
			break;
		case 1:
			m_pMidBoss=new CMidBossStage2;
			break;
		case 2:
			m_pMidBoss=new CMidBossStage3;
		    break;
		case 3:
			m_pMidBoss=new CMidBossStage4;
		    break;
		case 6:
			m_pMidBoss=new CMidBossStageEx;
			break;
		}
		if (m_pMidBoss!=NULL)
		{
			m_pMidBoss->m_pStage=this;
			m_pMidBoss->Initialize();
			m_pEnemy->m_noAddEnemy=true;
		}
	}
}

void CStage::CheckBoss(int stageFrame)
{
	if (stageFrame<0) stageFrame=m_curFrame; // Practice's explicit initialization call.
	if (m_pBackground->GetCurScrollSpeed()==0)
	{
		if (m_bInBossBattle==false)
		{
			// Native page_back starts at 1 and toggles once per completed body:
			// std_update enters the blocking dialog on EVEN stage frames. There
			// is no fixed pre-dialog delay, nor a wait for stage enemies to die.
			if (m_pChara->BombScrollFrozen() ||
				((!CGame::GVar().m_bPracticeMode || m_kurumiIntro) && (stageFrame&1))) return;
			m_bInBossBattle=true;
			m_pDialogue->Run();
			if (m_kurumiIntro) {
				m_kurumiIntro=false;
				if (!CGame::GVar().m_practiceConfig.dialogue)
					while (m_pDialogue->IsRunning()) m_pDialogue->StepWithInput(128);
			}
		}
		// dialog_animate returns to std_update, which activates the boss in
		// this same body, before the stage VM and all actor updates.
		if (m_pDialogue->IsRunning()==false&&m_pBoss==NULL)
			{
				switch(CGame::GVar().m_playStage)
				{
				case 0:
					m_pBoss=new CBossStage1;
					break;
				case 1:
					m_pBoss=new CBossStage2;
					break;
				case 2:
					m_pBoss=new CBossStage3;
					break;
				case 3:
					m_pBoss=new CBossStage4;
					break;
				case 4:
					m_pBoss=new CBossStage5;
					break;
				case 5:
					m_pBoss=new CBossStage6;
					break;
				case 6:
					m_pBoss=new CBossStageEx;
					break;
				}
				if (m_pBoss!=NULL)
				{
					m_pBoss->m_pStage=this;
					m_pBoss->Initialize();
				}
				m_pTextOverlay->SetMode(TEXT_OVERLAY_DRAW_STAGE_NAME_BGM_NAME,NULL,m_pStageRes->m_pStageStd->m_stageBossBGMName);
			}
	}
}

bool CStage::BrowserDialogue() const {return m_pDialogue&&m_pDialogue->IsRunning();}
int CStage::Step()
{
	return StepFrame(CCommonFunctionInput::GetAllKeyState());
}

// One host tick can wait in the menu or dialogue without advancing MAIN.
// If boss_update opened a dialogue, resume at items_update (MAIN:383-385).
// Replaying StepActors here would spend a second set of RNG draws.
int CStage::StepFrame(unsigned short liveInput)
{
	if (!BeginStageTick()) return 0;
	if (m_bQuit) return StepQuit();
	if (m_bLogo && !StepIntro(liveInput)) return 0;
	if (m_bPaused)
	{
		StepPause(liveInput);
		return 0;
	}

	if (m_bContinueScr)
	{
		StepContinue(liveInput);
		// An interactive continue resumes the suspended body only on acceptance.
		if (!m_bContinueScr && !m_bQuit) original::CompleteFrame();
		return 0;
	}

	if (!ReadFrameInput(liveInput) || !StepDialogue()) return 0;

	if (m_resumeAfterBossDialogue)
	{
		m_resumeAfterBossDialogue = false;
		if (m_pBoss && CGame::GVar().m_playStage == 6 && m_pBoss->GetCurPhase() == 0xff)
			static_cast<CBossStageEx*>(m_pBoss)->FinishDefeatDialogue();
		return FinishFrame();
	}
	CheckBoss(m_curFrame + 1);
	if (m_pDialogue->IsRunning())
	{
		TickBossBar();
		return 0;
	}

	StepActors();
	if (m_pDialogue->IsRunning())
	{
		// A defeat/Extra dialogue blocks inside boss_update, after the
		// preceding actors but before items/gather/scroll/frame completion.
		m_resumeAfterBossDialogue = true;
		TickBossBar();
		return 0;
	}
	return FinishFrame();
}

bool CStage::BeginStageTick()
{
	if (m_sePendingPostPresent)
	{
		UpdateSound();
		m_sePendingPostPresent = false;
	}
	original::BeginTimingFrame();
	if (practice::AdvancedOpen()) return false;
	const float fps = practice::GameFPS();
	CGame::s_pCurGame->m_fpsLimit = fps;
	CGame::s_pCurGame->SetVSYNC(fps == 56 && CGame::GVar().m_runTurboMode);
	if (practice::TakeFastRetryRequest()) RequestFastRetry();
	if (m_fastRetryCountdown > 0)
	{
		if (--m_fastRetryCountdown == 0)
		{
			PracticeResume();
			SetQuit(STAGE_END_RESTART);
			m_nQuitFrameLeft = 0;
			practice::SetQuickIntro();
		}
		return false;
	}
	return true;
}

bool CStage::ExitsToMaine() const
{
	const auto& g = CGame::GVar();
	return m_quitCode == STAGE_END_ALL_MISSED ||
	       (m_quitCode == STAGE_END_CLEAR &&
	        (g.m_playStage >= 5 || (g.m_playStage == 4 && (g.m_playDifficulty == 0 || m_nContinueUsed > 0))));
}

int CStage::StepQuit()
{
	if (m_quitFadeActive)
	{
		// palette_black_out.asm:49-66 waits for sync before showing
		// tone 100, then holds each of 17 levels for speed VSyncs.
		if (m_quitFadeClock < 0)
		{
			m_quitFadeClock = 0;
			return 0;
		}
		if (m_quitFadeSpeed > 0 && ++m_quitFadeClock < m_quitFadeSpeed) return 0;
		m_quitFadeClock = 0;
		m_curScrFade -= 6;
		if (m_curScrFade > 0) return 0;
		m_curScrFade = 0;
	}
	else if (m_nQuitFrameLeft > 0)
	{
		m_nQuitFrameLeft--;
		if (!original::DemoActive()) CPMDPlayer::SetVolume((float)(m_nQuitFrameLeft * 2));
		m_curScrFade -= 2;
		if (m_curScrFade <= 0) m_curScrFade = 0;
		return 0;
	}
	if (!original::DemoActive())
	{
		CPMDPlayer::Pause();
		CPMDPlayer::SetVolume(100);
	}
	// ReC98 th04_main.asm:3720-3747 (GameExecl -> sub_E7DE):
	// Transitions into MAINE.EXE copy the already-rolled _score (m_drawScore)
	// to resident->score_last without committing unrolled _score_delta remainder.
	if (ExitsToMaine()) m_curScore = m_drawScore;
	UploadVarToGlobal();
	original::EndStage(CGame::GVar().m_playStage, m_curScore, m_quitCode == STAGE_END_CLEAR,
	                   m_quitCode == STAGE_END_ALL_MISSED);
	// CloseStage reads the score uploaded above. DEMOs have no replay to close.
	if (!original::DemoActive()) CGame::GVar().m_replay.CloseStage(m_quitCode == STAGE_END_CLEAR);
	if (CGame::GVar().m_bReplayMode)
		if (m_quitCode != STAGE_END_RESTART &&
		    (CGame::GVar().m_bPracticeMode || m_quitCode != STAGE_END_CLEAR ||
		     CGame::GVar().m_playStage >= 5))
			m_quitCode = STAGE_END_REPLAY_END;
	PrepareNextStage();
	return m_quitCode;
}

// Native MAIN.EXE retains these fields across consecutive stages. Capture
// them after uploading the score and closing the current input stream.
void CStage::PrepareNextStage()
{
	auto& game = CGame::GVar();
	game.m_pendingStage = -1;
	if (m_quitCode != STAGE_END_CLEAR || game.m_playStage >= 5 || game.m_bPracticeMode ||
	    original::DemoActive() || original::TraceReplayActive()) return;

	const int next = game.m_playStage + 1;
	auto& c = game.m_pendingCarry;
	// MAIN clears the bullet pool on stage load, but retains DS:BCB7.
	game.m_pendingBulletSpecial = m_pEnemyBullet->SpecialTurnsMax();
	if (game.m_bReplayMode) {
		if (!game.m_replay.HasStage(next)) return;
		game.m_pendingStage = next;
		if (!game.m_replay.m_stageCarry[next].valid) {
			// Pre-TCR4: the counter controls spark creation and randring consumption.
			c = {};
			c.shotHitCounter = m_pCharaBullet->m_originalHitCounter;
			c.SetShotTailUsed(m_pCharaBullet->m_tailUsed);
		}
		return;
	}

	c = {};
	c.valid = 1;
	c.liveSeed = original::Demo().seed;
	c.bulletTemplateAngle = original::Demo().bulletTemplateAngle;
	c.midbossExplodeAngle = game.m_midbossExplodeAngle;
	c.shotHitCounter = m_pCharaBullet->m_originalHitCounter;
	c.sparkRingOffset = m_pSparkEffect ? static_cast<unsigned short>(m_pSparkEffect->m_nativeRingOffset & ~15) : 0;
	c.misses = original::Stats().misses;
	c.bombs = original::Stats().bombs;
	// MAIN: byte_256A2 survives stage loads. Reimu A level 8 never resets it.
	c.bombFrame = static_cast<unsigned char>(m_pChara->m_bombTimer);
	c.burstIndex = static_cast<unsigned char>(m_pCharaBullet->m_burstIndex);
	c.itemMissRankProgress = static_cast<unsigned char>(game.m_itemMissRankProgress);
	c.extendsGained = static_cast<unsigned char>(game.m_extendsGained);
	c.homingX = m_homingEnemyX;
	c.homingY = m_homingEnemyY;
	const bool optionValid = m_pChara && m_pChara->HasValidOptionPos();
	if (optionValid) {
		c.optionX = m_pChara->GetOptionX();
		c.optionY = m_pChara->GetOptionY();
	}
	c.flags = (m_bHomingEnemyExist ? 1 : 0) | (optionValid ? 2 : 0) | (m_hiscorePopupShown ? 4 : 0);
	c.SetShotTailUsed(m_pCharaBullet->m_tailUsed);
	c.SetLastDirection(m_pChara->m_originalLastDirection);
	c.scoreStep = static_cast<unsigned short>(m_drawScoreDelta);
	c.SetPendingScore(m_curScore-m_drawScore);
	game.m_pendingStage = next;
}

bool CStage::StepIntro(unsigned short liveInput)
{
	if (CGame::GVar().m_bReplayMode)
		if (CCommonFunctionInput::LCtrlKey(liveInput)) CGame::s_pCurGame->m_fpsLimit = 1000;
	if (StepLogo() == 0) return false;
	m_bLogo = false;

	if (!original::DemoActive() || original::Demo().number == 5)
	{
		char bgmFileName[16];
		if (CGame::GVar().m_playStage == 0)
			strcpy(bgmFileName, (CGame::GVar().m_playChara == 1) ? "ST10" : "ST00");
		else
			sprintf(bgmFileName, "ST0%d", CGame::GVar().m_playStage);
		CPMDPlayer::UnloadPMDData();
		CCommonFunctionMusicSE::LoadMusicToPMDFromDat(&CGame::s_pCurGame->m_th5Dat2, bgmFileName);
		CPMDPlayer::SetVolume(100);
		CPMDPlayer::Play();
	}

	m_bCanPause = true;
	return true;
}

bool CStage::ReadFrameInput(unsigned short liveInput)
{
	if (original::TraceReplayActive())
	{
		if (!original::LiveMirrorActive() && size_t(m_curFrame + 1) >= original::Trace().inputs.size())
		{
			SetQuit(STAGE_END_REPLAY_END);
			return false;
		}
		const auto input = original::TraceFrameInput(m_curFrame + 1);
		m_lastGameKeyState = m_curGameKeyState;
		m_curGameKeyState = (input.key & ~64) | (input.shift ? 64 : 0);
	}
	else if (original::DemoActive())
	{
		if (m_pDialogue->IsRunning())
		{
			if (original::Demo().extraPart2)
			{
				SetQuitPaletteBlackOut(STAGE_END_PLAYER_QUIT, 10, 0);
				return false;
			}
			// ReC98 th04_main.asm:351-362, dialog/shared.cpp:233-244:
			// Dialogue inside demo waits on live input instead of injecting Ctrl fast-forward.
			m_lastGameKeyState = m_curGameKeyState;
			m_curGameKeyState = liveInput;
		}
		else
		{
			m_lastGameKeyState = m_curGameKeyState;
			if (!original::DemoInput(liveInput, m_curGameKeyState, m_curFrame + 1))
			{
				SetQuitPaletteBlackOut(STAGE_END_PLAYER_QUIT, 10, 0);
				return false;
			}
			m_demoSavedKeyState = m_curGameKeyState;
		}
	}
	else if (CGame::GVar().m_bReplayMode == false)
	{
		m_lastGameKeyState = m_curGameKeyState;
		m_curGameKeyState = liveInput;
		m_lastMenuKeyState = m_lastGameKeyState;
		m_curMenuKeyState = m_curGameKeyState;
		if (CCommonFunctionInput::ESCPressed(m_curMenuKeyState, m_lastMenuKeyState))
		{
			if (Pause()) return false;
		}
	}
	else
	{
		m_lastMenuKeyState = m_curMenuKeyState;
		m_curMenuKeyState = liveInput;
		if (CCommonFunctionInput::ESCPressed(m_curMenuKeyState, m_lastMenuKeyState))
		{
			if (Pause()) return false;
		}

		m_lastGameKeyState = m_curGameKeyState;
		if (CGame::GVar().m_replay.GetNextData(&m_curGameKeyState) == false)
		{
			SetQuit(STAGE_END_REPLAY_END);
			return false;
		}
	}

	if (CGame::GVar().m_bReplayMode == false && !original::DemoActive() && !original::TraceReplayActive())
	{
		// Only live gameplay consumes short taps. Replays store the filtered result.
		if (CGame::GVar().m_options.shortPress && !BrowserDialogue() && !m_resumeAfterBossDialogue)
			m_curGameKeyState = web::ConsumeShortPress(m_curGameKeyState);
		m_curGameKeyState = practice::FilterGameplayInput(m_curGameKeyState, false);
#if defined(_WIN32)
		if (CGame::GVar().m_options.quickStates) m_stateHistory.Record(CGame::GVar().m_replay.ReadFrame());
#endif
		CGame::GVar().m_replay.PutNextdata(m_curGameKeyState);
	}

	if (CGame::GVar().m_bReplayMode)
		if (CCommonFunctionInput::LCtrlKey(m_curMenuKeyState))
		{
			CGame::s_pCurGame->SetVSYNC(false);
			CGame::s_pCurGame->m_fpsLimit = 1000;
		}
	return true;
}

bool CStage::StepDialogue()
{
	// Dialogue VSyncs are not stage bodies (ReC98 dialog_animate blocks
	// inside std_update / boss_update). Trace Run() completes the resource
	// VM synchronously, so no gameplay input is reused to drive a key wait.
	const bool wasInDemoDialogue = original::DemoActive() && m_pDialogue->IsRunning();
	if (m_pDialogue->Step() == 0)
	{
		TickBossBar();
		return false;
	}
	if (wasInDemoDialogue)
	{
		m_curGameKeyState = m_demoSavedKeyState;
		original::DemoDialogueEnded();
	}
	return true;
}

// ReC98 th04_main.asm:362-383. Keep the background snapshot before
// player/shot updates, and the midboss before the boss. FinishFrame
// continues the same body at line 384, possibly on a later host tick.
void CStage::StepActors()
{
	// ReC98 th04_main.asm:361-364,871-879: total_std_frames counts every frame before boss
	// dialogue starts (including an odd frame when scroll speed already reached 0).
	original::Frame(!m_bInBossBattle, m_curScore);
	m_curFrame++;

	CheckMidBoss();
	TH04_STAGE_AUDIT(BeginFrame);

	m_collisionOverlay.Begin(CGame::GVar().m_options.hitboxes == ExtraOptions::HitboxesAll);
	m_pEnemy->StepEnemyTable();

	m_pBackground->SnapshotPreActor();
	// ReC98 th04_main.asm:6654-6697: Bomb replaces stage_render with nullfunc
	// during frames 48..176, pausing Stage 6 background state/RNG progression.
	if (m_pBoss && !(m_bInCharaBomb && m_pChara->BombHidesBackground())) m_pBoss->StepBackgroundPreActor();
	m_pPopupNumber->Step();
	m_pCircle->Step();
	m_pSparkEffect->Step();
	if (m_bDebugInvuln && m_pChara && m_pChara->m_invulnerableTimeLeft < 100)
		m_pChara->m_invulnerableTimeLeft = 255;
	m_pChara->Step();
	m_pCharaBullet->Step();
	m_pLaser->Step();
	m_pEnemyBullet->Step();
	m_pEnemy->Step();
	GetPhaseTimeout(); // Capture a newly enabled F6 before the native attack advances.
	if (m_pMidBoss)
		if (m_pMidBoss->Step() != 0)
		{
			delete m_pMidBoss;
			m_pMidBoss = NULL;
			m_pEnemy->m_noAddEnemy = false;
		}
	if (m_pBoss)
	{
		TH04_STAGE_AUDIT(BeforeBoss);
		// TH04 main:14708,23010,29488. Count newly spawned beams on this tick.
		// The transition to 0xfe still runs this tail, later defeat ticks skip it.
		const int stage = CGame::GVar().m_playStage;
		const bool stepBeams =
		    m_pBoss->GetCurPhase() < 0xfe &&
		    (stage == 4 || stage == 5 || (stage == 6 && static_cast<CBossStageEx*>(m_pBoss)->m_gengetsu));
		m_pBoss->m_acceptsDamage = false;
		m_pBoss->Step();
		TH04_STAGE_AUDIT(AfterBoss);
		if (stepBeams) m_pLaser->StepTh04ThickLasers();
	}
}

int CStage::FinishFrame()
{
	// The bad ending starts only after the blocking defeat dialogue.
	if (m_pBoss && m_pBoss->m_badEndPending) {
		m_pBoss->m_badEndPending=false;
		SetQuitPaletteBlackOut(STAGE_END_CLEAR,16,4);
	}
	if (m_practiceDialoguePending && !m_pDialogue->IsRunning() && m_pBoss) ResumePracticeSection();
	m_pSummary->Step();
	m_pItem->Step();
	m_pGatherEffect->Step();
	TH04_STAGE_AUDIT(BeforeBomb);
	if (m_bInCharaBomb)
		m_pChara->StepBomb();
	// MAIN:387-389. The foreground explosion can supersede the bomb
	// tone. Apply it here even on logical frames without a GL draw.
	if (m_pBoss) m_pBoss->ApplyForegroundTone(m_curScrFade);
	m_pEnemy->PrepareRender();
	if (m_curScrFade!=100) m_pStageRes->m_holdDialoguePalette=false;
	TH04_STAGE_AUDIT(AfterForegroundTone);
	// MAIN:387-400,4252-4261,9803-9831. Boss clears already apply at
	// pellet render time. A score extend later in this body only affects
	// the next draw, even though the frame-end clear timer is already 20.
	m_pEnemyBullet->m_drawPelletsAsSprites =
		m_pEnemyBullet->m_noEnemyBullet || m_pEnemyBullet->GetClearBulletTimeLeft()!=0;
	// MAIN:418 is after player_update and boss_update. GameExecl exits
	// inside one of them, after std_frames but before total_frames.
	if (!m_bContinueScr && !(m_bQuit && ExitsToMaine())) original::CompleteFrame();
	m_pLaser->FinishFrame();
	m_pTextOverlay->Step();
	m_pFloatingText->Step();
	UpdatePracticeInfo();
	TickBossBar();
	m_pBackground->Step(); // Native end-of-frame scroll, including frame 0.
	// ReC98 th04_main.asm:403-432: defer snd_se_update until PostPresent (after Draw + swap).
	m_sePendingPostPresent=true;
	// TH04 main:434-476 tests the incremented frame before score extends.
	const int perfInterval=(m_nCurLife>=10)?1000:(6000-m_nCurLife*500);
	if (((m_curFrame+1)&0xffff)%perfInterval==0) ChangePlayerPerformance(1);
	// ReC98 th04_main.asm:432-476: score_update_and_render runs at the end of each frame body.
	StepScore();
 DumpTrace();

	return 0;
}

void CStage::PostPresent()
{
	if (m_sePendingPostPresent) {
		UpdateSound();
		m_sePendingPostPresent=false;
	}
}

bool CStage::MotionAllowed() const
{
	return !m_bLogo && !BrowserMenu() && !BrowserDialogue() && !m_bQuit &&
	       !m_pSummary->m_bRunning && (!m_pBoss || m_pBoss->GetCurPhase()<0xff);
}

void CStage::Draw()
{
	if (m_bLogo)
	{
		DrawLogo();
		return;
	}

	glClearColor(0,0,0,1);
	glClear(GL_COLOR_BUFFER_BIT);

	m_pStageRes->RefreshPatternColors();
#ifdef TH04_MOTION_AUDIT
	motion_audit::Stage(CGame::GVar().m_playStage, m_curFrame, m_playAreaUpperLeftX, m_playAreaUpperLeftY);
#endif
	TH04_STAGE_AUDIT(BeginDraw);
	if (m_pBoss==NULL)
	{
		m_pBackground->Draw();
	}
	else
		m_pBoss->DrawBackground();

	TH04_STAGE_AUDIT(Bomb);
	if (m_bInCharaBomb)
		m_pChara->DrawBomb();

	if (m_pBoss)
	{
		TH04_STAGE_AUDIT(Boss);
		m_pBoss->Draw();
		TH04_STAGE_AUDIT(ThickLasers);
		if (m_pBoss->GetCurPhase() < 0xff)
			m_pLaser->DrawTh04ThickLasers();
		TH04_STAGE_AUDIT(PostLaser);
		m_pBoss->DrawPostLaserForeground();
	}
	TH04_STAGE_AUDIT(Enemies);
	if (m_pMidBoss) {
		web::graphics::Motion mid(m_pMidBoss,m_pMidBoss->m_curX,m_pMidBoss->m_curY);
		m_pMidBoss->Draw();
	}
	m_pEnemy->Draw();

 // Keep health rings above large boss sprites (including Shinki wings),
 // while player shots, bullets and lasers remain in front of the indicator.
 if(practice::Options().ringBar)DrawBossRings();

	TH04_STAGE_AUDIT(Player);
	m_pCharaBullet->Draw();
	m_pChara->Draw();
	TH04_STAGE_AUDIT(SpecialBullets);
	if (m_pBoss)
		m_pBoss->DrawSpecialBullet();
	TH04_STAGE_AUDIT(Effects);
	m_pLaser->Draw();
	m_pGatherEffect->Draw();
	m_pSparkEffect->Draw();
	m_pItem->Draw();
	m_pPopupNumber->Draw();
	TH04_STAGE_AUDIT(EnemyBullets);
	web::graphics::BeginProjectileLayer();
	m_pEnemyBullet->Draw();
	web::graphics::EndProjectileLayer();
	m_pCircle->Draw();
	if (!BrowserDialogue() && !m_bContinueScr && !m_pSummary->m_bRunning && !m_bQuit &&
	    (!m_pBoss || m_pBoss->GetCurPhase() != 0xff))
		m_pChara->DrawCollisionArea();
	m_pTextOverlay->Draw();
	// TH04 boss.cpp:248-312, dialog/shared.cpp:168-174,378-385.
	// After the last explosion flip, dialog_pre writes to the FRONT page
	// before scanout. Only project the first box tile and DAC reset here.
	// Run(), input and the script clock still begin on the following update.
	const bool defeatFront=m_pBoss && m_pBoss->GetCurPhase()==0xff &&
		m_pBoss->GetCurPhaseFrame()==0 && !BrowserDialogue() && !m_bQuit;
	const bool allClearFront=defeatFront && CGame::GVar().m_playStage==5;
	const bool dialogFront=defeatFront && !allClearFront;
	if (dialogFront) m_pDialogue->DrawBoxBackground(0);
	else m_pDialogue->DrawGraphics();

	// ReC98 th04_main.asm:403, th04/main/playfld.cpp:58-92, midboss/defeat.cpp:47-55,
	// and boss/boss.cpp:224-234. Boss ±4px shake runs for the first 12 bodies of
	// PHASE_EXPLODE_BIG (m_curPhaseFrame 1..12 after Step increment); midboss timer
	// takes precedence (playfld.cpp:60-63). Presentation-only, also when paused.
	int shake = m_pBoss && m_pBoss->m_curPhase == 0xfe &&
		m_pBoss->m_curPhaseFrame >= 1 && m_pBoss->m_curPhaseFrame <= 12 ? 4 : 0;
	if (m_curFrame >= m_shakeFromFrame && m_curFrame < m_shakeUntilFrame) shake = 2;
	const int dialogueShakeY = m_pDialogue->ShakeOffsetY();
	if (shake || dialogueShakeY) {
		const int phase = m_curFrame;
		const int dx = shake ? ((phase & 1) ? shake : -shake) : 0;
		const int dy = (shake ? ((phase & 3) <= 1 ? -shake : shake) : 0) + dialogueShakeY;
		web::graphics::FramebufferEffect([this,dx,dy] {
			m_playfieldShake.Draw(m_playAreaUpperLeftX, m_playAreaUpperLeftY, dx, dy);
		});
	}
	// The unshaken TRAM border masks the shifted graphics. Keep the hidden
	// tile rows until after the EGC copy so no black seams enter the field.
	CCommonFunctionGraphic::DrawRectangle(0,0,639,(float)m_playAreaUpperLeftY-1,0,0,0);
	CCommonFunctionGraphic::DrawRectangle(0,(float)m_playAreaUpperLeftY+368,639,479,0,0,0);
	CCommonFunctionGraphic::DrawRectangle(0,0,(float)m_playAreaUpperLeftX-1,479,0,0,0);
	CCommonFunctionGraphic::DrawRectangle((float)m_playAreaUpperLeftX+384,0,639,479,0,0,0);
	// Boss explosions use the same global GVRAM palette as bombs.
	const int displayTone=allClearFront ? 60 : dialogFront ? 100 : int(m_curScrFade);
	const int bombTone=std::max(100,displayTone);
	if (displayTone<100)
		web::graphics::FramebufferEffect([this,displayTone] { PlayAreaFade(float(displayTone)); });
	// TRAM is not affected by the hardware palette (ReC98 th04_main.asm:420-423).
	if (bombTone<=100) {
		m_pTextOverlay->DrawDemoPlay();
		m_pDialogue->DrawText();
	}

	DrawStatistics();

	// ReC98 th04_main.asm:420-423 applies PaletteTone to all GVRAM, HUD too.
	if (bombTone>100) {
		web::graphics::FramebufferEffect([this,bombTone] { m_pStageRes->ApplyBombPaletteTone(bombTone); });
		m_pTextOverlay->DrawDemoPlay();
		m_pDialogue->DrawText();
	}

	// TH04 stage/bonus.hpp and MAIN:24933. Bonus rows are TRAM too.
	m_pSummary->Draw(allClearFront);
	// dialog_pre calls overlay_wipe before the first box tile.
	if (!dialogFront && !BrowserDialogue()) m_pFloatingText->Draw();
	if (m_bPaused)
		DrawPause();

	if (m_bContinueScr)
		DrawContinue();

	TH04_STAGE_AUDIT(EndDraw);
	//CCommonFunctionGraphic::ScreenFade((float)m_curScrFade);
}

#undef TH04_STAGE_AUDIT

void CStage::EnableContinueScreen()
{
 if(original::DemoActive()){SetQuitPaletteBlackOut(STAGE_END_PLAYER_QUIT,10,0);return;}
 // TH04 Stage 6 game over goes straight to the bad ending (end_game_bad: KAJA_SONG_FADE(4) + palette_black_out(16)).
 if(CGame::GVar().m_playStage==5){SetQuitPaletteBlackOut(STAGE_END_ALL_MISSED,16,4);return;}
	if (m_bContinueScr==false)
	{
		m_bContinueScr=true;
		m_continueScrCurPart=0;
		m_continueScrTimer=31; // Entry already draws the first cover frame.
		m_continueInputReleased=false;
		// MAIN:3455-3691 blocks inside player_update. The single-stage
		// recorder pulses SHOT in menu polls, outside the gameplay input log.
		if (original::TraceReplayActive() && original::Trace().carried.count("audit_menu_shot")
			&& original::Trace().carried.at("audit_menu_shot")==1) {
			m_nContinueLimit=3;
			for (int poll=0; m_bContinueScr && poll<512; ++poll)
				StepContinue((poll/3)&1 ? 32 : 0);
			if (m_bContinueScr) throw std::runtime_error("Trace continue did not terminate");
		}
	}
}

void CStage::CommitContinueAccept()
{
	// ReC98 th04_main.asm:3674-3691 & hiscore.cpp:23-94:
	// Immediately on Yes selection (before the 2-stage cover/uncover transitions):
	// record "CONTINUE" high score if Turbo, reset power/dream/lives/bombs,
	// increment continues_used, reset score AND score_extends_gained to 0.
	auto& g=CGame::GVar();
	if (g.m_runTurboMode && !(g.m_loadedState && practice::Assisted()) && !g.m_bPracticeMode && !g.m_bReplayMode &&
		!original::DemoActive() && !original::TraceReplayActive())
	{
		const int ch=g.m_playChara & 1;
		const int rk=std::clamp(g.m_playDifficulty,0,4);
		int place=10;
		for (int i=9;i>=0;--i) {
			// TH04 hiscore.cpp:23-49 compares the rolled digits. Ties
			// continue up the table, including a tie for the last place.
			if (m_drawScore>g.m_highScore[ch][rk][i] ||
				(m_drawScore==g.m_highScore[ch][rk][i] && m_nContinueUsed>=g.m_highScoreContinues[ch][rk][i])) place=i;
			else break;
		}
		if (place<10) {
			for (int i=8;i>=place;--i) {
				memcpy(g.m_highScoreName[ch][rk][i+1],g.m_highScoreName[ch][rk][i],10);
				g.m_highScore[ch][rk][i+1]=g.m_highScore[ch][rk][i];
				g.m_highScoreContinues[ch][rk][i+1]=g.m_highScoreContinues[ch][rk][i];
				g.m_highScoreFlag[ch][rk][i+1]=g.m_highScoreFlag[ch][rk][i];
			}
			static const unsigned char gContinue[10]={0xAC,0xB8,0xB7,0xBD,0xB2,0xB7,0xBE,0xAE,0,0};
			memcpy(g.m_highScoreName[ch][rk][place],gContinue,10);
			g.m_highScore[ch][rk][place]=m_drawScore;
			g.m_highScoreContinues[ch][rk][place]=static_cast<unsigned char>(m_nContinueUsed);
			g.m_highScoreFlag[ch][rk][place]=static_cast<unsigned char>(
				g.m_playStage!=6 ? (0xA1+g.m_playStage) : 0xA1);
			// ReC98 th04/main/hiscore.cpp:50-100 & scoredat/encode.cpp:7-23:
			// Writing CONTINUE draws 2 encoding keys via irand() without modifying current stage's ring.
			original::IRandom();
			original::IRandom();
			g.SaveHighScore();
		}
	}
	m_pChara->SetPower(1);
	// ReC98 th04_main.asm:3679,4305: continue clears _dream_items_collected (preserving cached _dream_score)
	// and resets _hiscore_popup_shown via sub_EEB0.
	ResetDreamCountOnly();
	m_nCurLife=m_nLifeOnContinue;
	m_nCurBomb=m_nBombOnMiss;
#if defined(_WIN32)
    if (g.m_options.quickStates && !QuickState::Restoring())
        m_stateHistory.continues.push_back({uint32_t(g.m_replay.ReadFrame()), original::Demo().seed});
#endif
	m_nContinueUsed++;
	m_curScore=0;
	m_drawScore=0;
	m_drawScoreDelta=0;
	m_extendsGained=0;
	m_hiscorePopupShown=false;
	CGame::GVar().DisableReplaySave();
}

void CStage::StepContinue(unsigned short liveInput)
{
	m_lastMenuKeyState=m_curMenuKeyState;
	m_curMenuKeyState=liveInput;
	const unsigned short sensed=liveInput&0x703f;
	const bool fresh=sensed!=0 && m_continueInputReleased;
	m_continueInputReleased=sensed==0;
	switch(m_continueScrCurPart)
	{
	case 0:
		if (m_continueScrTimer>0) {
			--m_continueScrTimer;
			break;
		}
		++m_continueScrCurPart;
		m_curScrFade=50;
		[[fallthrough]]; // sub_E461 starts on the same tick as overlay_black.
	case 1:
		// ReC98 th04_main.asm:3303-3372 (sub_E461): 36 frames (4 solid-black + 8x4 dissolve 0x3F..0x38).
		if (m_continueScrTimer<36)
			m_continueScrTimer++;
		else
		{
			m_continueScrCurPart++;
			m_continueStrX=50;
		}
		break;
	case 2:
		if (m_continueStrX>8)
			m_continueStrX-=2;
		else
		{
			m_continueScrCurPart++;
			m_continueStrX=8;
		}
		break;
	case 3:
		if (m_continueStrX<20)
			m_continueStrX+=2;
		else
		{
			m_continueScrCurPart++;
			m_continueStrX=20;
		}
		break;
	case 4:
		if (fresh)
		{
			m_continueScrCurPart++;
			m_continueCursorPos=0;
			m_continueScrTimer=31;
			if (CGame::GVar().m_playStage>=5||m_nContinueLimit-m_nContinueUsed<=0)
			{
				m_continueScrCurPart++;
				m_bContinued=false;
			}
		}
		break;
	case 5:
		if (!fresh) break;
		if (sensed&3) m_continueCursorPos=1-m_continueCursorPos;
		if (sensed&0x1000) {
			m_continueCursorPos=1;
			m_bContinued=false;
			m_continueScrCurPart++;
		} else if (sensed&0x2020) {
			m_bContinued=(m_continueCursorPos==0);
			if (m_bContinued) CommitContinueAccept();
			m_continueScrCurPart++;
		}
		break;
	case 6:
		// ReC98 th04_main.asm:3520-3558: run the full 32-frame cover animation on both
		// Yes and No/no-credits; on rejection, then trigger KAJA_SONG_FADE(4) + palette_black_out(4).
		if (m_continueScrTimer>0) {
			--m_continueScrTimer;
			break;
		}
		if (!m_bContinued) {
			m_bContinueScr=false;
			SetQuitPaletteBlackOut(STAGE_END_ALL_MISSED,4,4);
			break;
		}
		++m_continueScrCurPart;
		m_curScrFade=100;
		[[fallthrough]];
	case 7:
		// ReC98 th04_main.asm:3303-3372 (sub_E461): 36 frames (4 solid-black + 8x4 dissolve 0x3F..0x38).
		if (m_continueScrTimer<36)
			m_continueScrTimer++;
		else FinishContinue();
		break;
	}
}

void CStage::FinishContinue()
{
    m_bContinueScr=false;
    m_pChara->EnableDraw();
}

void CStage::DrawContinue()
{
	switch(m_continueScrCurPart)
	{
	case 0:
	case 6:
		{
			// ReC98 th04_main.asm:3379-3448 (sub_E4D1): timer counts 31..0.
			// 31..29 draw nothing; 28..5 draw 0x39..0x3E (4f each); 4..0 hold 0x3F (5f).
			if (m_continueScrTimer>=29)
				break;
			const int step=(m_continueScrTimer<=0) ? 1 : (m_continueScrTimer+3)/4;
			const int fontIdx=0x40-step;
			unsigned char s[25];
			for (int i=0;i<24;i++)
				s[i]=static_cast<unsigned char>(fontIdx);
			s[24]=0;
			for (int i=0;i<23;i++)
				CTh5ExtFont::DrawExtString(s,24,m_playAreaUpperLeftX,i*16+m_playAreaUpperLeftY,0,0,0);
		}
		break;
	case 1:
	case 7:
		{
			// ReC98 th04_main.asm:3303-3372 (sub_E461): 1..4 hold solid black;
			// 5..36 step 0x3F..0x38 (4f each).
			if (m_continueScrTimer<=4)
			{
				m_pStageRes->ClearPlayArea(0,0,0);
				break;
			}
			const int step=(m_continueScrTimer-1)/4;
			const int fontIdx=0x40-step;
			unsigned char s[25];
			for (int i=0;i<24;i++)
				s[i]=static_cast<unsigned char>(fontIdx);
			s[24]=0;
			for (int i=0;i<23;i++)
				CTh5ExtFont::DrawExtString(s,24,m_playAreaUpperLeftX,i*16+m_playAreaUpperLeftY,0,0,0);
		}
		break;
	case 2:
	case 3:
		CTh5ExtFont::DrawExtChar(0xb0,m_continueStrX*8-32+m_playAreaUpperLeftX,0x0c*16-16+m_playAreaUpperLeftY,1,1,1);
		break;
	case 4:
		{
			unsigned char extGameOver[]={0xb0,0xaa,0xb6,0xae,0xb8,0xbf,0xae,0xbb,0};
			CTh5ExtFont::DrawExtString(extGameOver,100,0x14*8-32+m_playAreaUpperLeftX,0x0c*16-16+m_playAreaUpperLeftY,1,1,1);
		}
		break;
	case 5:
		{
			unsigned char extContinue[]={0xac,0xb8,0xb7,0xbd,0xb2,0xb7,0xbe,0xae,0x8,0};
			CTh5ExtFont::DrawExtString(extContinue,100,0x13*8-32+m_playAreaUpperLeftX,0x0a*16-16+m_playAreaUpperLeftY,1,1,1);
			unsigned char extYes[]={0xc2,0xae,0xbc,0};
			unsigned char extNo[]={0xb7,0xb8,0};
			if (m_continueCursorPos==0)
			{
				CTh5ExtFont::DrawExtString(extYes,100,0x18*8-32+m_playAreaUpperLeftX,0x0d*16-16+m_playAreaUpperLeftY,0,1,0,1.0,true,true);
				CTh5ExtFont::DrawExtString(extNo,100,0x19*8-32+m_playAreaUpperLeftX,0x0f*16-16+m_playAreaUpperLeftY,1,1,1);
			}
			else
			{
				CTh5ExtFont::DrawExtString(extYes,100,0x18*8-32+m_playAreaUpperLeftX,0x0d*16-16+m_playAreaUpperLeftY,1,1,1);
				CTh5ExtFont::DrawExtString(extNo,100,0x19*8-32+m_playAreaUpperLeftX,0x0f*16-16+m_playAreaUpperLeftY,0,1,0,1.0,true,true);
			}
			unsigned char extCredit[]={0xac,0xbb,0xae,0xad,0xb2,0xbd,0};
			CTh5ExtFont::DrawExtString(extCredit,100,0x13*8-32+m_playAreaUpperLeftX,0x16*16-16+m_playAreaUpperLeftY,0,1,0);
			CTh5ExtFont::DrawExtChar(0xa0+m_nContinueLimit-m_nContinueUsed,0x21*8-32+m_playAreaUpperLeftX,0x16*16-16+m_playAreaUpperLeftY,0,1,0);
		}
		break;
	}
}

int CStage::StepLogo()
{
	m_logoFrame++;
	if (m_logoFrame>=128+17)
		return 1;
	if(!original::DemoActive()||original::Demo().number==5)CPMDPlayer::SetVolume(100.0f-m_logoFrame);else CPMDPlayer::SetVolume(100);
	return 0;
}

void CStage::DrawLogo()
{
	glClearColor(0,0,0,1);
	glClear(GL_COLOR_BUFFER_BIT);
	if (m_pStageRes->m_pImgLogo)
		m_pStageRes->m_pImgLogo->Draw((float)m_playAreaUpperLeftX,(float)112-16+m_playAreaUpperLeftY);
	if (m_logoFrame<17)
        PlayAreaFade((float)100-(16-m_logoFrame)*6);
	if (m_logoFrame>=128)
		PlayAreaFade((float)100-(m_logoFrame-128)*6);
	DrawStatistics();
}

bool CStage::CanSavePausedRun() const
{
 const auto& g=CGame::GVar();
 // The current stage is only flagged as recorded by CloseStage().
 return g.CanSaveReplay() &&
        (!g.m_replay.m_keyState[g.m_playStage].empty() || g.m_replay.HasRecordedStage());
}

void CStage::StepPause(unsigned short liveInput)
{
 m_lastMenuKeyState=m_curMenuKeyState;
 m_curMenuKeyState=liveInput;
 if(m_pauseOwner==PauseOwnerPractice){
  if(practice::UIReady())return;
  m_pauseOwner=PauseOwnerVanilla;
  m_pauseCursorPos=0;
  m_vPausePhase=VPauseInitialRelease;
  m_pauseExitCode=0;
 }
 if(m_pauseOwner!=PauseOwnerVanilla)return;
 const bool replay=CGame::GVar().m_bReplayMode;
 const int count=replay?2:4;
 const bool restart=!replay && CGame::s_pCurGame->m_input.GetKeyState(DIK_R);
 const bool sensed=(liveInput&0x703f)||restart;
 switch(m_vPausePhase){
 case VPauseInitialRelease:
 case VPauseMenuRelease:
  if(!sensed)m_vPausePhase=VPauseMenuPress;
  break;
 case VPauseMenuPress:
  if(!sensed)break;
  m_vPausePhase=VPauseMenuRelease;
  if(liveInput&0x1010)m_pauseExitCode=0;
  else if(restart)m_pauseExitCode=STAGE_END_RESTART;
  else if(liveInput&0x4000)m_pauseExitCode=replay?STAGE_END_REPLAY_END:STAGE_END_PLAYER_QUIT;
  else if(liveInput&0x2020){
   if(replay)m_pauseExitCode=m_pauseCursorPos?STAGE_END_REPLAY_END:0;
   else {
    static constexpr int actions[]={0,STAGE_END_RESTART,STAGE_END_SAVE_EXIT,STAGE_END_PLAYER_QUIT};
    if(actions[m_pauseCursorPos]==STAGE_END_SAVE_EXIT&&!CanSavePausedRun())break;
    m_pauseExitCode=actions[m_pauseCursorPos];
   }
  }else{
   if(liveInput&3)m_pauseCursorPos=(m_pauseCursorPos+((liveInput&1)?count-1:1))%count;
   break;
  }
  m_vPausePhase=VPauseExitRelease;
  break;
 case VPauseExitRelease:
  if(!sensed){
   if(m_pauseExitCode){
    SetQuit(m_pauseExitCode);
    m_nQuitFrameLeft=0;
   }
   PracticeResume();
  }
  break;
 }
}

void CStage::DrawPause()
{
 if (!m_bPaused)return;
 if (m_pauseOwner==PauseOwnerPractice){practice::DrawPause(*this);return;}
 if (m_pauseOwner!=PauseOwnerVanilla||m_vPausePhase==VPauseInitialRelease)return;
 const unsigned char extPause[]={0xf0,0xf1,0};
 const unsigned char extResume[]={0xf2,0xf3,0};
 const unsigned char extExit[]={0xf4,0xf5,0};
 const int x=m_playAreaUpperLeftX+0x1a*8-32;
 const int y=m_playAreaUpperLeftY-16;
 if(!CGame::GVar().m_bReplayMode){
  const char* labels[]={
   locale::Text(u8"\u7ee7\u7eed\u6e38\u620f"),locale::Text(u8"\u91cd\u65b0\u5f00\u59cb"),
   locale::Text(u8"\u4fdd\u5b58\u5f55\u50cf\u5e76\u9000\u51fa"),locale::Text(u8"\u4e0d\u4fdd\u5b58\u5e76\u9000\u51fa")
  };
  CTh5ExtFont::DrawExtString(extPause,100,x,y+160,1,1,0);
  for(int i=0;i<4;++i){
   const int width=locale::Pixels(labels[i]),left=x+16-width/2,top=y+192+i*20;
   const bool selected=i==m_pauseCursorPos,disabled=i==2&&!CanSavePausedRun();
   const float bright=disabled?.45f:1.f;
   locale::Print(labels[i],left+1,top+1,0,0,0);
   locale::Print(labels[i],left,top,bright,bright,selected||disabled?bright:0);
   if(selected)CCommonFunctionGraphic::DrawRectangle(left,top+16,left+width-1,top+16,bright,bright,bright);
  }
  return;
 }
 CTh5ExtFont::DrawExtString(extPause,100,x,y+0xc*16,1,1,0);
 CTh5ExtFont::DrawExtString(extResume,100,x,y+0xe*16,1,1,m_pauseCursorPos==0);
 CTh5ExtFont::DrawExtString(extExit,100,x,y+0xf*16,1,1,m_pauseCursorPos==1);
 const float lineX=float(m_playAreaUpperLeftX-32+26*8);
 const float lineY=float(m_playAreaUpperLeftY-16+(14+m_pauseCursorPos)*16+15);
 CCommonFunctionGraphic::DrawRectangle(lineX,lineY,lineX+31,lineY,1,1,1);
}

bool CStage::Pause()
{
 if(!m_bCanPause||(m_pDialogue&&m_pDialogue->IsRunning()))return false;
 m_bPaused=true;
 m_pauseOwner=(practice::PracticeRun()&&practice::UIReady())?PauseOwnerPractice:PauseOwnerVanilla;
 if(m_pauseOwner==PauseOwnerPractice)practice::FocusPause();
 else{
  m_pauseCursorPos=0;
  m_vPausePhase=VPauseInitialRelease;
  m_pauseExitCode=0;
 }
 return true;
}

void CStage::PlayAreaFade(float fadeScale)
{
	const int tone=static_cast<int>(fadeScale+0.5f);
	if (tone==100) return;
	CCommonFunctionGraphic::ApplyHardwarePaletteTone(tone,m_playAreaUpperLeftX,m_playAreaUpperLeftY,384,368);
}


void CStage::DrawStatistics()
{
	if (DrawPracticeOverlays()) return;
	const bool reimu=CGame::GVar().m_playChara==0;
	const auto label=[](int center,int row,int first,int cells) {
		for(int i=0;i<cells;++i)
			CTh5ExtFont::DrawExtChar(first+i,center-cells*8+i*16,row*16+40,1,1,0);
	};
	label(512,3,0xd6,4);
	label(512,5,0xd7,3);
	m_pStageRes->DrawNumber(0x38*8,4*16+40,m_drawHighScore*10+m_drawHighScoreContinues,8,true,false,1,1,1);
	m_pStageRes->DrawNumber(0x38*8,6*16+40,m_drawScore*10+m_nContinueUsed,8,true,false,1,1,1);
	label(472,11,reimu?0xda:0xe0,2);
	label(472,13,reimu?0xdc:0xe2,2);
	const bool numericPower = practice::Options().numericPower;
	label(numericPower?472:512,21,reimu?0xde:0xe4,2);

	// Both stocks occupy five icons. Life includes the current ship.
	const auto drawStock = [&](int row, int count, unsigned char icon, int digits) {
		const int y = row * 16 + 40;
		if (count > 5) {
			CPC98Font::DrawString((char*)m_pStageRes->m_crossRow, 100, 0x3e * 8, y, 1, 1, 1);
			m_pStageRes->DrawNumber(0x44 * 8, y, count, digits, false, true, 1, 1, 1);
			return;
		}
		for (int i = 0; i < count; ++i)
			CTh5ExtFont::DrawExtChar(icon, 0x3e * 8 + i * 16, y, 1, 1, 1);
	};
	drawStock(11, m_nCurBomb, 0xd3, m_nCurBomb > 99 ? 3 : 2);
	drawStock(13, m_nCurLife - 1, 0xd4, 2);

	// TH04 HUD: Point items (58,15)/(62,15), Dream numeric (58,17)/(62,17), Graze (58,19)/(62,19), Power bar (56,22)
	label(472,15,0xe6,1);
	m_pStageRes->DrawNumber(0x3e*8,15*16+40,m_curNPointItem,5,false,true,1,1,1);
	label(472,17,0xe7,1);
	m_pStageRes->DrawNumber(0x3e*8,17*16+40,m_dreamScore*10,5,false,true,1,1,1);
	label(472,19,0xe8,1);
	m_pStageRes->DrawNumber(0x3e*8,19*16+40,m_curNGraze,5,false,true,1,1,1);

	// TH04 power gauge color ramp by shot level 0..9: red/red/red/magenta/magenta/blue/green/cyan/yellow/white
	static constexpr float powerGaugeColor[][3]={{1,0,0},{1,0,0},{1,0,0},{1,0,1},{1,0,1},{0,0,1},{0,1,0},{0,1,1},{1,1,0},{1,1,1}};
	int pwrLv = m_pChara->m_powerLevel;
	if (pwrLv < 0) pwrLv = 0;
	if (pwrLv > 9) pwrLv = 9;
	if (numericPower)
		m_pStageRes->DrawNumber(0x3e*8,0x15*16+40,m_pChara->GetPower(),5,false,true,1,1,1);
	else m_pStageRes->DrawGauge(m_pChara->GetPower(),128,0x38*8,0x16*16+40,powerGaugeColor[pwrLv][0],
			  powerGaugeColor[pwrLv][1],powerGaugeColor[pwrLv][2]);

	//draw difficulty
	static constexpr unsigned char difficultyExtStr[][8]={{0xae,0xaa,0xbc,0xc2,2,2,2,0},				//"EASY"
										 {0xb7,0xb8,0xbb,0xb6,0xaa,0xb5,2,0},		//"NORMAL"
										 {0xb1,0xaa,0xbb,0xad,2,2,2,0},				//"HARD"
										 {0xb5,0xbe,0xb7,0xaa,0xbd,0xb2,0xac,0},	//"LUNATIC"
										 {0xae,0xc1,0xbd,0xbb,0xaa,2,2,0}};			//"EXTRA"
	static constexpr float color[][3]={{0,1,0},{0,1,1},{1,0,1},{1,0,0},{1,0,0}};
	int dif=CGame::GVar().m_playDifficulty;
	CTh5ExtFont::DrawExtString(difficultyExtStr[dif],100,0x39*8,0x17*16+40,color[dif][0],color[dif][1],color[dif][2]);

	if (m_pMidBoss)
		m_pMidBoss->DrawStatistics();
	if (m_pBoss)
		m_pBoss->DrawStatistics();
	if (CGame::GVar().m_options.bossInfo && !practice::Options().eosdBar && !practice::Options().ringBar && !original::DemoActive())
		DrawEnemyInfo(GetBossBarData(),false);

	//draw fps
	char str[20];
	if (CGame::s_pCurGame->m_fps>100)
        sprintf(str,"FPS:%.1lf",CGame::s_pCurGame->m_fps);
	else
		sprintf(str,"FPS: %.1lf",CGame::s_pCurGame->m_fps);
	CPC98Font::DrawString(str,9,564,460,1,1,1);
}

int CStage::AdjustDamageFromChara(int origDmg, bool isBoss)
{
	// TH04 uses raw shot/bomb/laser damage without TH05 character/stage multipliers.
	(void)isBoss;
	return origDmg;
}

namespace {
static constexpr unsigned char kSePriorities[17]={0,0,32,16,2,18,18,64,16,17,2,18,32,32,32,32,0};
static constexpr unsigned char kSePriorityFrames[17]={0,0,36,16,4,16,8,48,80,17,4,11,80,80,80,32,0};
}

void CStage::RequestSound(int id)
{
 if(id<1||id>15)return;
 if(m_sePlaying==0xff||kSePriorities[m_sePlaying]<=kSePriorities[id]){
  m_sePlaying=static_cast<unsigned char>(id);
  m_seFrame=0;
 }
}

void CStage::UpdateSound()
{
 if(m_sePlaying==0xff)return;
 if(m_seFrame==0)CGame::s_pCurGame->m_soundEffect.PlaySound(m_sePlaying);
 ++m_seFrame;
 if(m_seFrame>kSePriorityFrames[m_sePlaying])ResetSound();
}

void CStage::SetQuit(int quitCode)
{
	m_bQuit=true;
	m_quitFadeActive=false;
	m_quitFadeSpeed=0;
	m_quitFadeClock=0;
	m_nQuitFrameLeft=50;
	m_quitCode=quitCode;
	m_bCanPause=false;
}

void CStage::SetQuitPaletteBlackOut(int quitCode, int speed, int musicFadeSpeed)
{
	m_bQuit=true;
	m_quitFadeActive=true;
	m_quitFadeSpeed=std::max(0,speed);
	m_quitFadeClock=-1;
	m_nQuitFrameLeft=0;
	m_curScrFade=100;
	m_quitCode=quitCode;
	m_bCanPause=false;
	if (musicFadeSpeed>0)
		CPMDPlayer::FadeOut(musicFadeSpeed);
}

void CStage::SetDream(int newDream)
{
 if(practice::Enabled(practice::LockDream))return;
	// TH04 Dream count saturates at 0..7 and refreshes cached _dream_score.
	if (newDream>7) newDream=7;
	if (newDream<0) newDream=0;
	m_curDream=newDream;
	m_dreamScore=kDreamScoreTable[m_curDream];
}

int CStage::GetDamageFromChara(float ctrX,float ctrY,float halfWidth,float halfHeight,bool isBoss)
{
 if(m_practiceSeekDamage){
  return m_practiceSeekDamage==2?0:100000;
 }
	int totalDmg=m_pCharaBullet->GetDamage(ctrX,ctrY,halfWidth,halfHeight,isBoss);
	if (m_bInCharaBomb)
		totalDmg+=m_pChara->GetBombDamage(ctrX,ctrY,halfWidth,halfHeight,isBoss);
	totalDmg=AdjustDamageFromChara(totalDmg,isBoss);
	if (practice::Enabled(practice::EnemyInvincible)) totalDmg=0;
	AddScore(totalDmg);
	return totalDmg;//*10;
}

}
















