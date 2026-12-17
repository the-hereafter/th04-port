#pragma once
#include "Boss.h"

namespace th5w {
class CBossStage2 : public CBoss
{
	friend class CStage;
	struct SpawnRay {
		enum State { Free, Grow, Shrink } state = Free;
		float x = 0, y = 0, endX = 0, endY = 0, vx = 0, vy = 0;
	};
	std::array<SpawnRay, 6> m_rays{};
	th04boss::Explosions m_explosions;
	int m_orbitAngle = 192, m_turnParity = 0;
	int m_rightAngle = 0, m_leftAngle = 0, m_stackCount = 0, m_stackSpeed = 0;
	int m_spreadInterval = 128;

	void MoveOnEllipse(int direction);
	void MoveToCenter();
	void AddRay(int offset, int angle);
	bool StepRays();
	void RayAttack(bool repeated);
	void AttackCycle(bool repeated);
	void TurningRings();
	void FinalStacks();
	void Circle(float x, float y, int color, bool growing);
	void NextPhase(int nextHP, int explosion);
	void BeginDefeat(bool success);

public:
	CBossStage2() = default;
	~CBossStage2() override = default;
	void Initialize() override;
	void Step() override;
	void DrawBoss() override;
	void DrawSpecialBullet() override;
	void DrawBackground() override;
	void DrawStatistics() override;
	practice::PhaseTimeout GetPhaseTimeout() const override;
};

}
