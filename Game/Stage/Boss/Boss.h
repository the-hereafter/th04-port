#pragma once
#include "BossCommon.h"
#include "../../Practice/PhaseTimeout.h"
#include "../EnemyBullet/EnemyBullet.h"
#include "../Item/Item.h"
#include "../SparkEffect/SparkEffect.h"
#include "../GatherEffect/GatherEffect.h"
#include "../Chara/Chara.h"
#include "../PopupNumber/PopupNumber.h"
#include "../Enemy/Enemy.h"
#include "../Dialogue/Dialogue.h"
#include "../Summary/Summary.h"
#include "../TextOverlay/TextOverlay.h"
#include "../Laser/Laser.h"
#include "../Background/Background.h"
#include "../Circle/Circle.h"

namespace th5w{

#define EXPLODE_EFFECT_N_RECORD 2

typedef struct strEXPLODE_EFFECT{
	unsigned char flag;
	unsigned char age;
	float ctrX,ctrY;
	float xLen,yLen;
	float deltaXLen,deltaYLen;
	float angleOffset;
}EXPLODE_EFFECT;

class CStage;

class CBoss
{
friend struct PracticeTests;
friend class CStage;

protected:
	CStage *m_pStage;

protected:
	EXPLODE_EFFECT m_explodeEffect[EXPLODE_EFFECT_N_RECORD];
	EXPLODE_EFFECT m_bigExplodeEffect;

protected:
	int m_curPhase;
	int m_curPhaseFrame;
	// TH04 renders the backdrop before boss_update, unlike the portable
	// draw-after-tick loop. Keep that pre-update phase/frame for BB cels.
	int m_backgroundPhase=0,m_backgroundFrame=0;
	void SnapshotBackground() { m_backgroundPhase=m_curPhase; m_backgroundFrame=m_curPhaseFrame; }
	int m_curHP;
	int m_curPhaseEndHP;
	int m_curImage;
	float m_curX,m_curY;
	float m_lastX,m_lastY;
	float m_velX,m_velY;
	float m_bossDmgAreaHalfWidth;
	float m_bossDmgAreaHalfHeight;

	bool m_bHitThisFrame;

	// MAIN:8208-8240, 7555-7578, 10085-10126. The normal foreground
	// pass consumes a pending hit once. A skipped pass must not advance
	// parity, and repeated draws must not flash again.
	enum class FlashOn { Odd, Even };
	static bool ConsumeHitFlash(bool& pending, bool& parity, FlashOn phase)
	{
		if (!pending) return false;
		pending = false;
		parity = !parity;
		return parity == (phase == FlashOn::Odd);
	}
	int m_HPLostThisFrame;

	float m_deathExplodeCenterX,m_deathExplodeCenterY;

protected:
	bool m_bTimeoutPhaseEnd;
	bool m_badEndPending=false;
	int m_curMode;
	int m_nModeChange;

public:
	bool m_bSuccessDefeat;

protected:
	int m_lastDrawnHP;
	void StepHPGauge(int curHP, int fullHP)
	{
		m_lastDrawnHP = th04boss::NextGauge(m_lastDrawnHP, curHP, fullHP);
	}
	void DrawEnemyGauge(int fullHP);
	void AbsorbHits();
	bool ApplyDamageAndCheckPhaseEnd();
	int CheckHits(float dmgAreaHalfWidth,float dmgAreaHalfHeight,int soundIdx);
	void AddDefeatScoreAndPopupNumbers(int bonusUnits);
	void EndPhase(int nextPhaseEndHP,int explodeEffectIdx);
	void DropItem();
	void AddExplodeEffect(int explodeEffectIdx,float x,float y);
	void AddBigExplodeEffect(int explodeEffectIdx,float x,float y);
	void StepExplodeEffect();
	void DrawExplodeEffect();
	void DeathSequence(int bonusUnits);

protected:
	bool m_bDrawBoss;
public:
	virtual practice::PhaseTimeout GetPhaseTimeout() const {return practice::PhaseTimeout();}
	virtual void Initialize();
	// Native background callbacks run before actor updates, even on headless ticks.
	virtual void StepBackgroundPreActor() {}
	virtual void ApplyForegroundTone(int&) {}
	virtual void Step()=0;
	void Draw();
	virtual void DrawPostLaserForeground() {}
	virtual void DrawSpecialBullet();
	virtual void DrawBoss()=0;
	virtual void DrawStatistics()=0;
	virtual void DrawBackground()=0;
public:
	__forceinline int GetCurPhase(){return m_curPhase;}
	__forceinline int GetCurPhaseFrame(){return m_curPhaseFrame;}

public:
	CBoss(void);
	virtual ~CBoss(void);
};

}
