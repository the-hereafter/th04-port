#pragma once
#include "boss.h"

namespace th5w{

// TH04 Stage 1 Boss: Orange (ported from ReC98 th04_main.asm orange_*)
class CBossStage1 : public CBoss
{
protected:
	int m_lastMode;
	float m_targetX;
	float m_targetY;
	float m_p2Angle;
	float m_p2Speed;
	float m_p3SineAngle;
	float m_p3VelX;
	float m_p4SpiralAngle;
	float m_bgR, m_bgG, m_bgB;
	bool m_phase4Returned;

protected:
	void Phase0();
	void Phase1();
	void Phase2();
	void Phase2ShootMode(int mode);
	void Phase3();
	void Phase4();
	void Phase5();

public:
	virtual practice::PhaseTimeout GetPhaseTimeout() const override;
	virtual void Initialize();
	virtual void Step();
	virtual void DrawBoss();
	virtual void DrawStatistics();
	virtual void DrawBackground();

public:
	CBossStage1(void);
	virtual ~CBossStage1(void);
};

}
