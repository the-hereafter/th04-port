#pragma once
#include <array>
#include <functional>

namespace th5w {
class CBackground;
class CPopupNumber;
class CStage;
class CStageResource;

namespace th04boss {
// ReC98 th04/main/hud/hp.cpp:10-26. Rising HP fills one unit per
// frame. Damage shortens the bar immediately, including at zero.
constexpr int NextGauge(int drawn, int hp, int fullHP)
{
	const int target = hp <= 0 ? 0 : hp >= fullHP ? 128 :
	                   int(static_cast<long long>(hp) * 128 / fullHP) + 1;
	return drawn < target ? drawn + 1 : target;
}

int HitDamage(CStage& stage, float x, float y, float halfWidth, float halfHeight, int sound);
void ShowDefeatNumbers(CPopupNumber& popups, const unsigned char* palette, float x, float y, int count);
void DrawActorGauge(CStageResource& res, int drawn, int hp, int fullHP, bool midboss);
void DrawBackdrop(CStageResource& res, CBackground& background, int left, int top,
                  int imageY, float red, float blue, int dissolveFrame);
void DrawPattern(CStageResource& res, int pat, float x, float y, bool hit);
void DrawGauge(CStageResource& res, int hp, int fullHP, const int* gates = nullptr, int gateCount = 0);

class Explosions {
	struct Ring { int age = 32, type = 0; float x = 0, y = 0; };
	std::array<Ring, 2> m_small{};
	Ring m_big{};
public:
	void AddSmall(int type, float x, float y);
	void AddBig(int type, float x, float y);
	void Step();
	void ApplyBigTone(int& tone) const;
	void Draw(CStageResource& res) const;
	void VisitSprites(const std::function<void(int,int,int)>& put) const;
	static void DrawMidboss(CStageResource& res, int frame, int pat, float x, float y, int baseAngle = 0);
};
}
} // namespace th5w
