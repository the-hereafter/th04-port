#include "Stage.h"
#include "../Game.h"
#include "../Practice/Practice.h"
#include "../../gameLib/PMDPlayer/PMDPlayer.h"
#include "Background/Background.h"
#include "Boss/BossHealth.h"
#include "Boss/BossStage3.h"
#include "Boss/BossStage4.h"
#include "Boss/BossStageEx.h"
#include "Chara/Chara.h"
#include "Circle/Circle.h"
#include "Dialogue/Dialogue.h"
#include "Enemy/Enemy.h"
#include "EnemyBullet/EnemyBullet.h"
#include "GatherEffect/GatherEffect.h"
#include "Item/Item.h"
#include "Laser/Laser.h"
#include "MidBoss/MidBoss.h"
#include "PopupNumber/PopupNumber.h"
#include "SparkEffect/SparkEffect.h"
#include "TextOverlay/TextOverlay.h"
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace th5w {
int CStage::PracticeBossVariant(int stage) const
{
	if (stage == 6 && m_pBoss) return static_cast<CBossStageEx*>(m_pBoss)->m_gengetsu ? 1 : 0;
	if (stage == 3 && m_pBoss) return static_cast<CBossStage4*>(m_pBoss)->m_reimu ? 1 : 0;
	return 0;
}

void CStage::ResumePracticeSection()
{
	const auto& config = CGame::GVar().m_practiceConfig;
	const auto* section = practice::SelectedSection(config.stage, config.warp, config.section);
	const int variant = PracticeBossVariant(config.stage);
	if (section && variant == section->variant)
	{
		m_practiceDialoguePending = false;
		ApplyPracticeSection();
		ResetSound();
	}
}

void CStage::SeekPracticePhase(int targetPhase, int targetVariant)
{
	const auto& p = CGame::GVar().m_practiceConfig;
	const auto actualReady = [&]()
	{
		return p.warp == 1 ? m_pMidBoss && m_pMidBoss->m_curPhase == targetPhase
		                   : m_pBoss && PracticeBossVariant(p.stage) == targetVariant &&
		                         m_pBoss->m_curPhase == targetPhase;
	};
	const auto branchDialogue = [&]()
	{
		return p.warp == 2 && p.stage == 6 && p.dialogue && targetVariant == 1 &&
		       PracticeBossVariant(p.stage) == 0 && m_pDialogue->IsRunning();
	};
	const auto ready = [&]() { return actualReady() || branchDialogue(); };
	const auto step = [&]()
	{
		++m_curFrame;
		if (m_pDialogue->IsRunning())
		{
			m_curGameKeyState = 128;
			const bool finished = m_pDialogue->Step() != 0;
			m_curGameKeyState = 0;
			// Seeking skips StepFrame's resume after Mugetsu's defeat dialogue.
			if (finished && p.stage == 6 && p.warp == 2 && targetVariant == 1 &&
			    PracticeBossVariant(p.stage) == 0 && m_pBoss->GetCurPhase() == 0xff)
				static_cast<CBossStageEx*>(m_pBoss)->FinishDefeatDialogue();
			return;
		}
		if (p.warp == 1)
		{
			if (!m_pMidBoss || m_pMidBoss->Step())
				throw std::runtime_error("Practice midboss phase ended before destination");
		}
		else
		{
			if (!m_pBoss) throw std::runtime_error("Practice boss is missing");
			m_pBoss->SnapshotBackground();
			m_pBoss->StepBackgroundPreActor();
			m_pBoss->Step();
		}
	};
	m_practiceSeekDamage = 1;
	int ticks = 0;
	while (!ready() && ticks++ < 20000)
		step();
	if (!ready())
	{
		m_practiceSeekDamage = 0;
		throw std::runtime_error("Practice phase destination was not reached");
	}
	m_practiceDialoguePending = branchDialogue();
	m_practiceSeekDamage = 2;
}

void CStage::ApplyPracticeWarp()
{
	const auto& game = CGame::GVar();
	const auto& p = game.m_practiceConfig;
	if (!game.m_bPracticeMode || !p.mode || !p.warp)
		return;
	auto midpoint = practice::StageMidpoint(p.stage);
	const bool wave = p.warp == 1 && midpoint.wave;
	// In older recordings this selection fell back to the stage start.
	if (wave && game.m_bReplayMode && game.m_replay.m_practiceVersion < CReplay::MidpointWaveVersion)
		return;
	// v6 recorded the gear wave (ST05.STD type 9) under the same menu entry.
	if (wave && p.stage == 5 && game.m_bReplayMode && game.m_replay.m_practiceVersion == CReplay::MidpointWaveVersion)
		midpoint.frame = 3700;
	// ST01.STD spawns Kurumi as its last enemy before the dialogue gate.
	m_kurumiIntro = p.stage == 1 && p.warp == 2 && (!p.section || (p.HasDialogue() && p.dialogue)) &&
	                (!game.m_bReplayMode || game.m_replay.m_practiceVersion >= CReplay::KurumiIntroVersion);
	const int target = m_kurumiIntro ? 6830
	                   : p.warp == 1 ? midpoint.frame
	                   : p.warp == 3 ? p.frame
	                                 : 60000;
	// Do not run combat, collect items, change resources or record fake inputs.
	// Advance the original background scroll.
	// Wave starts include the native scroll tick on frame 0.
	for (int frame = (m_kurumiIntro || wave) ? 0 : 1; frame < target; frame++)
	{
		m_curFrame = frame;
		if (m_pBackground->GetCurScrollSpeed() != 0) m_pBackground->Step();
		if (p.warp == 2 && m_pBackground->GetCurScrollSpeed() == 0)
		{
			m_curFrame = frame - 1;
			break;
		}
	}
	if (p.warp != 2) m_curFrame = target - 1;
	// Skip expired enemy-table records; leaving the cursor at stage start would
	// prevent all subsequent spawns because the native reader matches exact frames.
	unsigned char*& table = m_pEnemy->m_pEnemyTableReadPtr;
	while ((table[0] || table[1]) && (table[0] + table[1] * 256) <= m_curFrame)
		table += 3 + table[2] * 8;
	m_bLogo = false;
	m_pTextOverlay->SetMode(TEXT_OVERLAY_NONE);
	m_curScrFade = 100;
	char bgm[16];
	if (game.m_playStage == 0)
		strcpy(bgm, (game.m_playChara == 1) ? "ST10" : "ST00");
	else
		sprintf(bgm, "ST0%d", game.m_playStage);
	CPMDPlayer::UnloadPMDData();
	CCommonFunctionMusicSE::LoadMusicToPMDFromDat(&CGame::s_pCurGame->m_th5Dat2, bgm);
	CPMDPlayer::SetVolume(100);
	CPMDPlayer::Play();
	if (m_kurumiIntro)
	{
		m_practiceDialoguePending = p.section != 0;
		ResetSound();
		return;
	}
	if (p.warp == 2)
	{
		// Execute the original dialogue VM so boss graphics, palettes and music are
		// loaded in the original order. Holding Ctrl skips only its visible text.
		CheckBoss();
		const auto* section = practice::SelectedSection(p.stage, p.warp, p.section);
		if (p.dialogue && (!section || !section->variant))
		{
			m_practiceDialoguePending = p.section != 0;
			ResetSound();
			return;
		}
		m_curGameKeyState = 128;
		for (int i = 0; i < 10000 && m_pDialogue->IsRunning(); i++)
			m_pDialogue->Step();
		m_curGameKeyState = 0;
		CheckBoss();
		m_curScrFade = 100;
	}
	ApplyPracticeSection();
	ResetSound();
}

void CStage::ApplyPracticeSection()
{
	const auto& game = CGame::GVar();
	const auto& p = game.m_practiceConfig;
	const auto* selected = practice::SelectedSection(p.stage, p.warp, p.section);
	if (!selected) return;
	// Only initialization calls this path. It never records synthetic key frames.
	struct Guard
	{
		Guard() { practice::PreparingSection(true); }
		~Guard() { practice::PreparingSection(false); }
	} guard;
	const int score = m_curScore, high = m_highScore, rank = m_playerPerformance;
	if (p.warp == 1)
	{
		++m_curFrame;
		CheckMidBoss();
	}
	const int stageFrame = m_curFrame;
	// Stage 4 follows the boss selected by the current character.
	const bool stage4Boss = p.warp == 2 && p.stage == 3 && m_pBoss;
	const int targetVariant = stage4Boss ? PracticeBossVariant(p.stage) : selected->variant;
	const int targetPhase = targetVariant != selected->variant ? 2 : selected->phase;
	SeekPracticePhase(targetPhase, targetVariant);
	if (!m_practiceDialoguePending && selected->startHP >= 0 &&
	    (p.stage != 3 || PracticeBossVariant(p.stage) == selected->variant))
	{
		int hp = selected->startHP;
		if (p.startHP >= 0 && selected->continuous) hp = p.startHP;
		if (p.warp == 1)
			m_pMidBoss->m_curHP = hp;
		else
		{
			m_pBoss->m_curHP = hp;
			m_pBoss->m_curPhaseEndHP = selected->endHP;
			if (p.stage == 2)
			{
				auto& elly = *static_cast<CBossStage3*>(m_pBoss);
				int tier = 0;
				while (tier < 4 && hp <= health::stage3[tier + 1])
					++tier;
				elly.m_tier = tier;
				elly.m_nModeChange = tier * 8;
			}
		}
	}
	m_practiceSeekDamage = 0;
	m_curFrame = stageFrame;
	m_shakeFromFrame = -1;
	m_shakeUntilFrame = -1;
	if (m_pBoss)
	{
		m_pBoss->SnapshotBackground();
		m_pBoss->m_lastDrawnHP = 0;
		m_pBoss->m_bHitThisFrame = false;
		m_pBoss->m_HPLostThisFrame = 0;
	}
	if (m_pMidBoss) m_pMidBoss->m_lastDrawnHP = 0;
	// Discard expired attacks and rewards once, keeping the actor state,
	// palettes, background and RNG reached through the original transitions.
	m_pEnemyBullet->m_noEnemyBullet = false;
	memset(m_pEnemyBullet->m_bullets, 0, sizeof(m_pEnemyBullet->m_bullets));
	m_pEnemyBullet->m_clearEnemyBulletTimeLeft = 0;
	m_pLaser->Initialize();
	m_pItem->Initialize();
	m_pPopupNumber->Initialize();
	m_pGatherEffect->Initialize();
	m_pSparkEffect->Initialize();
	m_pCircle->Initialize();
	m_curScore = score;
	m_highScore = high;
	m_drawScore = score;
	m_drawHighScore = high;
	m_playerPerformance = rank;
	m_pChara->m_bMiss = false;
	m_pChara->m_invulnerableTimeLeft = 64;
	m_pChara->m_bBombDisabled = false;
	m_pChara->m_bCharaCanShoot = m_pChara->m_bCharaCanMove = true;
	m_curScrFade = 100;
	m_pTextOverlay->SetMode(TEXT_OVERLAY_NONE);
}
} // namespace th5w
