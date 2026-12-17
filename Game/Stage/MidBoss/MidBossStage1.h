#pragma once
#include "midboss.h"

namespace th5w{

class CMidBossStage1 : public CMidBoss
{
protected:
	bool m_bHitThisFrame;
	unsigned char m_phase3ShootAngle;
	int m_bottomImage;

protected:
	void Phase0();
	void Phase1();
	void Phase2();
	void Phase3();
	void MutateHatchTiles(unsigned char tl, unsigned char tr, unsigned char bl, unsigned char br);
public:
	virtual practice::PhaseTimeout GetPhaseTimeout() const override;
	void Initialize() override;
	int Step() override;
	void Draw() override;
	void DrawStatistics() override;

public:
	CMidBossStage1(void);
	virtual ~CMidBossStage1(void);
};

}
