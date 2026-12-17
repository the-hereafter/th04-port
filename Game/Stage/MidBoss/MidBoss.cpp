#include ".\midboss.h"
#include "../../Practice/Practice.h"
#include "../Stage.h"
#include "../../Game.h"

namespace th5w{

CMidBoss::CMidBoss(void)
{
	m_curPhase=0;
	m_curPhaseFrame=0;
	m_lastDrawnHP=0;
}

CMidBoss::~CMidBoss(void)
{
}

void CMidBoss::Initialize()
{
}

int CMidBoss::CheckHits(float dmgAreaHalfWidth,float dmgAreaHalfHeight,int soundIdx)
{
	return th04boss::HitDamage(*m_pStage, m_curX, m_curY, dmgAreaHalfWidth, dmgAreaHalfHeight, soundIdx);
}

void CMidBoss::AddDefeatScoreAndPopupNumbers(int bonusUnits)
{
	// The current midboss awards are at most 30 units. Keep score posting
	// separate from the shared popup loop and the boss timeout flag.
	m_pStage->AddScore(bonusUnits * 1280);
	th04boss::ShowDefeatNumbers(*m_pStage->m_pPopupNumber, m_pStage->m_pStageRes->m_palette,
	                            m_curX, m_curY, bonusUnits);
}

void CMidBoss::DrawEnemyGauge(int fullHP)
{
	th04boss::DrawActorGauge(*m_pStage->m_pStageRes, m_lastDrawnHP, m_curHP, fullHP, true);
}

int CMidBoss::DeathSequence()
{
	if (m_curPhase!=0xfe)
		return 1;

	// Native defeat.cpp:47-55 tests frame 0 before its INC. The port's
	// caller already incremented the phase frame, so test 1 here.
	if (m_curPhaseFrame == 1) m_pStage->StartPlayfieldShake(12);

	// ReC98 th04/main/midboss/defeat.cpp: in TH04, midboss_active stays true
	// through the entire explosion until midboss_reset() (when this object ends).
	if (m_curPhaseFrame%16==0)
	{
		m_curImage++;
		if (m_curImage>=12)
			m_curPhase=0xff;
	}
	// ReC98 th04_main.asm:7987-7992: angle_23212 increments once per render frame
	// once radius reaches 48px (frame >= 48) and persists across stages in the run.
	if (m_curPhase==0xfe && m_curPhaseFrame>=48)
		CGame::GVar().m_midbossExplodeAngle++;

	return 0;
}

void CMidBoss::DrawExplode()
{
	// ReC98 th04_main.asm:382,389,7984-8047 and th04/main/midboss/defeat.cpp:57-64:
	// _midboss_update increments phase_frame and advances sprite before
	// midboss_defeat_render draws the current body's 16 PAT_ENEMY_KILL cels.
	th04boss::Explosions::DrawMidboss(*m_pStage->m_pStageRes,
		m_curPhaseFrame, m_curImage, m_curX, m_curY, int(CGame::GVar().m_midbossExplodeAngle));
}

}
