#include "BossHealth.h"
#include "BossStage2.h"
#include "../../Game.h"
#include "../../Practice/Practice.h"
#include "../Stage.h"
#include "../../../gameLib/Graphic/Th5ExtFont.h"
#include <algorithm>

namespace th5w{
namespace {
constexpr int P = 16;
constexpr int HP = health::stage2[0];
constexpr int OutlinedBlue = 55;
constexpr int DirectionalBlue = 76;
constexpr int FirstGate = health::stage2[1], SecondGate = health::stage2[2], ThirdGate = health::stage2[3];
constexpr int RingCycles = 11;

bool Inside(float x, float y)
{
	return x > 0 && x < 384 * P && y > 0 && y < 368 * P;
}

ENEMY_SHOOT_INFO Bullet(float x, float y, int group, int pat, int angle, int speed, int count = 1)
{
	ENEMY_SHOOT_INFO b{};
	b.shootOrigX = x;
	b.shootOrigY = y;
	b.shootType = group;
	b.bulletImg = pat;
	b.shootAngle = angle & 255;
	b.bulletSpeed = speed;
	b.nWay = count;
	b.fromStageScript = true;
	return b;
}
}

// Kurumi: stage2_setup, kurumi_18A79..kurumi_update and kurumi_*_render.
void CBossStage2::Initialize()
{
	m_curX = m_lastX = 192 * P;
	m_curY = m_lastY = 81 * P;
	m_velX = m_velY = 0;
	m_curHP = m_curPhaseEndHP = HP;
	m_curPhase = m_curPhaseFrame = m_curMode = m_nModeChange = 0;
	// Kurumi uses a relative pose in _boss_sprite until the big explosion.
	m_bossDmgAreaHalfWidth = m_bossDmgAreaHalfHeight = 24 * P;
	m_lastDrawnHP = m_HPLostThisFrame = 0;
	m_bTimeoutPhaseEnd = m_bDrawBoss = true;
	m_bHitThisFrame = m_bSuccessDefeat = false;
	m_explosions = {};
	m_rays = {};
	m_curImage = m_turnParity = 0;
	m_orbitAngle = 192;
	constexpr int intervals[] = {255, 128, 32, 8};
	m_spreadInterval = intervals[std::clamp(int(CGame::GVar().m_playDifficulty), 0, 3)];
}

void CBossStage2::Circle(float x, float y, int color, bool growing)
{
	auto& res = *m_pStage->m_pStageRes;
	m_pStage->m_pCircle->AddCircle(x, y, res.DisplayColorF(color, 0), res.DisplayColorF(color, 1), res.DisplayColorF(color, 2), growing);
}

void CBossStage2::MoveOnEllipse(int direction)
{
	m_curX = 192 * P + original::math::X(m_orbitAngle, 64 * P);
	m_curY = 91 * P + original::math::Y(m_orbitAngle, 20 * P);
	m_orbitAngle = (m_orbitAngle + direction) & 255;
}

void CBossStage2::MoveToCenter()
{
	if (m_curX < 191 * P) m_velX = 24;
	else if (m_curX > 193 * P) m_velX = -24;
	if (m_curY < 79 * P) m_velY = 12;
	else if (m_curY > 81 * P) m_velY = -12;
	m_curX += m_velX;
	m_curY += m_velY;
}

void CBossStage2::AddRay(int offset, int angle)
{
	for (auto& ray : m_rays) {
		if (ray.state != SpawnRay::Free) continue;
		ray.state = SpawnRay::Grow;
		ray.x = ray.endX = m_curX + offset * P;
		ray.y = ray.endY = m_curY - 10 * P;
		ray.vx = original::math::X(angle, 16 * P);
		ray.vy = original::math::Y(angle, 16 * P);
		m_pStage->m_bPlaySound[5] = true;
		return;
	}
}

bool CBossStage2::StepRays()
{
	bool allFree = true;
	for (auto& ray : m_rays) {
		if (ray.state == SpawnRay::Free) continue;
		allFree = false;
		if (ray.state == SpawnRay::Grow) {
			if (Inside(ray.endX, ray.endY)) {
				ray.endX += ray.vx;
				ray.endY += ray.vy;
			} else {
				const float x = ray.endX - ray.vx, y = ray.endY - ray.vy;
				// ReC98 th04_main.asm:18503-18518: reuse the shared _bullet_template,
				// overwriting only origin and speed.
				auto b = m_pStage->m_pEnemyBullet->SharedTemplate();
				b.shootOrigX = x;
				b.shootOrigY = y;
				b.bulletMoveType = EBMT03_SPEED_UP;
				b.specialMoveVar = 1;
				b.fromStageScript = true;
				// ReC98 th04_main.asm:18510-18511 writes BSM_SPEEDUP and delta=1 into
				// the shared template/speed_delta, while regular fixed-speed add ignores them.
				m_pStage->m_pEnemyBullet->SetSpecialTurnsMax(1);
				for (int speed : {32, 38, 44}) {
					b.bulletSpeed = speed;
					m_pStage->m_pEnemyBullet->Shoot(&b, false, false);
				}
				ray.state = SpawnRay::Shrink;
				m_pStage->m_bPlaySound[6] = true;
				Circle(x, y, 9, true);
			}
		} else if (Inside(ray.x, ray.y)) {
			ray.x += ray.vx;
			ray.y += ray.vy;
		} else {
			ray.state = SpawnRay::Free;
		}
	}
	return allFree;
}

void CBossStage2::RayAttack(bool repeated)
{
	const int f = m_curPhaseFrame;
	const bool left = m_curMode != 2, right = m_curMode != 1;
	if (f == 16) m_curImage = left && right ? 10 : left ? 8 : 9;
	if (f == 48) {
		// ReC98 th04_main.asm:18783 and 19075: repeated rays allocate circles in reverse order.
		if (right && !repeated) Circle(m_curX + 12 * P, m_curY - 10 * P, 15, false);
		if (left) Circle(m_curX - 12 * P, m_curY - 10 * P, 15, false);
		if (right && repeated) Circle(m_curX + 12 * P, m_curY - 10 * P, 15, false);
		m_pStage->m_bPlaySound[8] = true;
	}
	if (f == 64) {
		m_curImage = 0;
		const int offset = repeated ? 0 : (original::Random() & 15);
		// ReC98 th04_main.asm:18805: right ray before left in normal dual mode.
		if (!repeated) {
			if (right) AddRay(12, 0x68 + offset);
			if (left) AddRay(-12, 0x18 - offset);
		} else {
			if (left) AddRay(-12, 0x18 - offset);
			if (right) AddRay(12, 0x68 + offset);
		}
	} else if (f > 64) {
		if (repeated && (f == 80 || f == 96)) {
			const int offset = (f - 64) / 2;
			if (left) AddRay(-12, 0x18 - offset);
			if (right) AddRay(12, 0x68 + offset);
		}
		const int count = repeated ? (left && right ? 6 : 12) : (left && right ? 8 : 16);
		auto& bt = m_pStage->m_pEnemyBullet->SharedTemplate();
		bt = Bullet(m_curX, m_curY, EST05_NWAY_ALLAROUND_TO_CHARA, OutlinedBlue, 0, 32, count);
		m_pStage->m_pEnemyBullet->SetTemplateAngle(0); // th04_main.asm:18828
		m_pStage->m_pEnemyBullet->TuneEnemyShootInfo(&bt);
		if (StepRays()) {
			m_curPhaseFrame = 0;
			m_curMode = 0;
		}
	}
}

void CBossStage2::NextPhase(int nextHP, int explosion)
{
	if (explosion >= 0) {
		m_explosions.AddSmall(explosion, m_curX, m_curY);
		m_pStage->m_bPlaySound[15] = true;
		if (!m_bTimeoutPhaseEnd) {
			m_pStage->m_pEnemyBullet->SetClearBulletTimeLeft(20);
			DropItem();
		}
	}
	EndPhase(nextHP, 0xffff);
}

void CBossStage2::AttackCycle(bool repeated)
{
	const int next = repeated ? 0 : SecondGate;
	const int explosion = repeated ? 3 : 1;
	if (m_curMode) {
		RayAttack(repeated);
	} else {
		MoveOnEllipse(1);
		if (m_curPhaseFrame >= 96) {
			m_curPhaseFrame = 0;
			const int roll = original::Random();
			m_curMode = 1 + (repeated ? roll % 3 : (roll & 3));
			++m_nModeChange;
			if (practice::AllowTimeout(m_nModeChange >= RingCycles)) {
				NextPhase(next, explosion);
				return;
			}
			auto b = Bullet(m_curX, m_curY, EST04_NWAY_ALLAROUND, 0, original::Random(), 16, 22);
			b.pelletPatnum = OutlinedBlue; // th04_main.asm:19371,19492
			m_pStage->m_pEnemyBullet->TuneEnemyShootInfo(&b);
			for (int i = 0; i < std::min(m_nModeChange, 5); ++i) {
				m_pStage->m_pEnemyBullet->Shoot(&b, false, false);
				b.bulletSpeed += 8;
				b.shootAngle = (int(b.shootAngle) + (repeated ? 3 : -3)) & 255;
			}
			m_pStage->m_pEnemyBullet->SharedTemplate() = b;
			m_pStage->m_pEnemyBullet->SetTemplateAngle(static_cast<unsigned char>(int(b.shootAngle)));
		}
	}
	++m_curPhaseFrame;
	if (ApplyDamageAndCheckPhaseEnd()) {
		AddDefeatScoreAndPopupNumbers(10);
		NextPhase(next, explosion);
	}
}

void CBossStage2::TurningRings()
{
	MoveOnEllipse(-1);
	m_curImage = m_orbitAngle > 128 ? 4 : 6;
	if (m_pStage->GetCurFrameCount() % 57 != 0) return;
	auto b = Bullet(m_curX, m_curY, EST05_NWAY_ALLAROUND_TO_CHARA, OutlinedBlue, original::Random(), 48, 16);
	b.bulletMoveType = EBMT02_SLOW_DOWN_THEN_TURN;
	b.specialMoveVar = 1;
	b.specialBulletDelta = (m_turnParity++ & 1) ? 64 : -64;
	m_pStage->m_pEnemyBullet->TuneEnemyShootInfo(&b);
	m_pStage->m_pEnemyBullet->Shoot(&b, true);
	b.bulletSpeed = 32;
	b.shootAngle = original::Random() & 255;
	b.specialBulletDelta = -b.specialBulletDelta;
	m_pStage->m_pEnemyBullet->Shoot(&b, true);
}

void CBossStage2::FinalStacks()
{
	const int f = m_curPhaseFrame;
	if (f < 16) return;
	const auto resetAngles = [&] {
		m_rightAngle = -32 - (original::Random() & 15);
		m_leftAngle = -96 + (original::Random() & 15);
		m_stackCount = 0;
	};
	if (f == 16) resetAngles();
	if (f % 8 == 0) {
		m_stackSpeed = 16;
		m_rightAngle = (m_rightAngle + 16) & 255;
		m_leftAngle = (m_leftAngle - 16) & 255;
		if (++m_stackCount > 10) resetAngles();
		m_pStage->m_bPlaySound[15] = true;
	}
	auto* bullets = m_pStage->m_pEnemyBullet;
	const float x = m_curX - 12 * P, y = m_curY - 10 * P;
	auto b = Bullet(x + 24 * P, y, EST00_SINGLE, DirectionalBlue, m_rightAngle, m_stackSpeed);
	b.bulletBornType = 2;
	bullets->Shoot(&b, false, false);
	b.shootOrigX = x;
	b.shootAngle = m_leftAngle & 255;
	bullets->Shoot(&b, false, false);
	m_stackSpeed += 10;
	if (f % m_spreadInterval == 0) {
		m_stackSpeed = 32 + (original::Random() & 15);
		b = Bullet(x, y, EST03_NWAY_TO_CHARA, 0, 0, m_stackSpeed, 5);
		b.pelletPatnum = DirectionalBlue; // th04_main.asm:19168,19227
		b.nWayUnitAngle = 9;
		bullets->TuneEnemyShootInfo(&b);
		bullets->Shoot(&b, true);
	}
}

void CBossStage2::BeginDefeat(bool success)
{
	m_bSuccessDefeat = success;
	m_curPhase = 6;
	m_curPhaseFrame = 0;
	m_pStage->m_pSparkEffect->AddEffect(m_curX, m_curY, 8 * P, 48, true);
	m_explosions.AddSmall(4, m_curX, m_curY);
	m_pStage->m_bPlaySound[15] = true;
}

void CBossStage2::Step()
{
	SnapshotBackground();
	const int f = m_curPhaseFrame;
	m_lastX = m_curX;
	m_lastY = m_curY;
	// boss_hittest_shots writes the damage latch. Kurumi's renderer
	// reads it without clearing it (MAIN:7757-7767), so phase 6 keeps
	// the last hit until the enlarged explosion (MAIN:19613-19689).
	m_explosions.Step();
	switch (m_curPhase) {
	case 0:
		if (f == 0) m_pStage->m_pStageRes->SetGlobalPalette0(96, 0, 0);
		if (f == 128) m_pStage->m_bPlaySound[8] = true;
		if (f >= 288 && f % 8 == 0) {
			auto& res = *m_pStage->m_pStageRes;
			const int ci = f < 296 ? 15 : 9;
			m_pStage->m_pGatherEffect->AddEffect(m_curX, m_curY, 320 * P, -3,
				res.DisplayColorF(ci, 0), res.DisplayColorF(ci, 1), res.DisplayColorF(ci, 2), 32);
		}
		if (f == 320) {
			m_curPhase = 1;
			m_curPhaseFrame = 0;
			m_pStage->m_bPlaySound[13] = true;
		}
		++m_curPhaseFrame;
		AbsorbHits();
		break;
	case 1:
		AbsorbHits();
		if (++m_curPhaseFrame >= 32) {
			NextPhase(FirstGate, -1);
			m_curMode = 3;
			m_orbitAngle = 192;
			m_pStage->m_bPlaySound[6] = true;
		}
		break;
	case 2:
	case 4:
		AttackCycle(m_curPhase == 4);
		break;
	case 3:
		StepRays();
		if (m_curMode) TurningRings();
		else if (f >= 128) {
			m_curPhaseFrame = 0;
			m_curMode = 1;
		}
		if (practice::AllowTimeout(m_curPhaseFrame > 2000)) NextPhase(ThirdGate, 2);
		else {
			++m_curPhaseFrame;
			if (ApplyDamageAndCheckPhaseEnd()) {
				AddDefeatScoreAndPopupNumbers(10);
				NextPhase(ThirdGate, 2);
			}
		}
		break;
	case 5:
		StepRays();
		if (m_curMode) FinalStacks();
		else {
			if (f == 144) Circle(m_curX, m_curY, 15, false);
			if (f > 64) {
				m_curPhaseFrame = 0;
				m_curMode = 1;
				m_curImage = 12;
				m_orbitAngle = 128;
			}
			MoveToCenter();
		}
		++m_curPhaseFrame;
		if (ApplyDamageAndCheckPhaseEnd() || practice::AllowTimeout(m_curPhaseFrame >= 700))
			BeginDefeat(m_curPhaseFrame < 600);
		break;
	case 6:
		StepRays();
		MoveToCenter();
		if (++m_curPhaseFrame == 16) {
			m_explosions.AddSmall(4, m_curX, m_curY);
			m_pStage->m_bPlaySound[15] = true;
		} else if (m_curPhaseFrame == 32) {
			m_pStage->m_pStageRes->SetGlobalPalette0(0, 0, 0);
			m_explosions.AddBig(0, m_curX, m_curY);
			m_curPhase = 0xfe;
			m_curPhaseFrame = 0;
			m_curImage = 4;
			m_pStage->m_bPlaySound[15] = true;
			m_pStage->m_bPlaySound[12] = true;
			m_pStage->m_pChara->m_invulnerableTimeLeft = 255;
			m_pStage->m_curScrFade = 150;
			m_pStage->m_pEnemyBullet->m_noEnemyBullet = m_bSuccessDefeat;
			if (m_bSuccessDefeat) {
				AddDefeatScoreAndPopupNumbers(20);
			}
			// ReC98 th04_main.asm:19691-19701: write final HUD HP bar on the transition frame into 0xfe.
			StepHPGauge(m_curHP, HP);
		}
		break;
	case 0xfe: {
		original::RequestSlowdown(2);
		const int toneFrame = ++m_curPhaseFrame + 1;
		m_pStage->m_curScrFade = toneFrame < 8 && (toneFrame & 1) ? 150 :
			(toneFrame >= 8 && toneFrame < 16 ? 196 - toneFrame * 6 : 100);
		if (m_curPhaseFrame % 8 == 0 && ++m_curImage == 12) {
			m_curPhase = 0xff;
			m_curPhaseFrame = 0;
			m_bDrawBoss = false;
			m_pStage->m_pChara->m_bBombDisabled = true;
		}
		break;
	}
	default:
		++m_curPhaseFrame;
		DeathSequence(20);
		break;
	}
	if (m_curPhase < 0xfe) {
		StepHPGauge(m_curHP, HP);
		m_pStage->m_bHomingEnemyExist = true;
		m_pStage->m_homingEnemyX = m_curX;
		m_pStage->m_homingEnemyY = m_curY;
	} else {
		m_pStage->m_bHomingEnemyExist = false;
	}
}

void CBossStage2::DrawBoss()
{
	auto& res = *m_pStage->m_pStageRes;
	const int sf = m_pStage->GetCurFrameCount();
	// kurumi_fg_render (MAIN:7661,7718,7821) uses SAR 4 on the boss
	// center before placing either the normal or enlarged sprite.
	const int x = int(m_curX) >> 4, y = int(m_curY) >> 4;
	int pat = m_curPhase == 0xfe ? m_curImage : 146 + m_curImage;
	if (m_curPhase < 0xfe) {
		if (m_curPhase < 2 || m_curImage == 0 || m_curImage == 12) pat += (sf % 16) / 4;
		else if (m_curImage == 4 || m_curImage == 6) pat += (sf % 8) / 4;
	}
	if (m_curPhase == 0xfe) {
		// boss_defeat_update -> kurumi_fg_render's
		// super_large_put(left, top, boss.sprite): the PAT_ENEMY_KILL cels
		// (MIKO32.BFT, 32x32) are zoomed 2x around the very same
		// (boss.x, boss.y - 16) screen top-left the 64x64 boss cels use, so
		// the explosion stays centered on the boss instead of jumping 16
		// pixels up and to the left of it.
		// C2DImage::Draw subtracts the unscaled cel height from its Y
		// argument but grows the quad by m_height * drawScale, so add the
		// extra zoomed height back to keep the native top-left anchor.
		if (auto* image = res.m_patternArray.LoadedImage(pat))
			image->Draw(x - 32 + m_pStage->m_playAreaUpperLeftX,
			            y - 32 + m_pStage->m_playAreaUpperLeftY + image->m_height,
			            1.0f, 2.0f, true);
	} else {
		web::graphics::Motion body(this,m_curX,m_curY);
		th04boss::DrawPattern(res, pat, float(x * P), float(y * P), m_bHitThisFrame);
	}
	if (!m_curPhase && m_curPhaseFrame > 128) {
		const int radius = 2 * (320 - m_curPhaseFrame);
		for (int i = 0; i < 3; ++i) {
			const int ci = i == 0 ? 7 : 6;
			// ASM center (boss.x+32,boss.y+8) is screen-relative.
			m_pStage->m_pCircle->DrawRing(m_curX, m_curY - 8 * P, (radius + i * 6) * P,
			                            res.DisplayColorF(ci, 0), res.DisplayColorF(ci, 1), res.DisplayColorF(ci, 2));
		}
	}
	// MAIN:7780-7814 divides with IDIV (toward zero even offscreen)
	// and calls grcg_line from the target back to the origin.
	if (m_curPhase >= 2 && m_curPhase < 0xfe) {
		const auto* c = res.m_palette + 9 * 3;
		for (const auto& ray : m_rays)
			if (ray.state != SpawnRay::Free)
				res.DrawGrcgLine(int(ray.endX) / 16, int(ray.endY) / 16,
				                 int(ray.x) / 16, int(ray.y) / 16, c);
	}
	m_explosions.Draw(res);
}

void CBossStage2::DrawSpecialBullet()
{
}

void CBossStage2::DrawBackground()
{
	if (m_backgroundPhase == 0 || m_backgroundPhase >= 0xfe) {
		m_pStage->m_pBackground->Draw();
		return;
	}
	th04boss::DrawBackdrop(*m_pStage->m_pStageRes, *m_pStage->m_pBackground,
		m_pStage->m_playAreaUpperLeftX, m_pStage->m_playAreaUpperLeftY, 80, m_pStage->m_pStageRes->DisplayColorF(0, 0), 0,
		m_backgroundPhase == 1 ? m_backgroundFrame : -1);
}

void CBossStage2::DrawStatistics()
{
	// ReC98 th04_main.asm:19613-19701 & boss.cpp:224-246:
	// Timeout defeat leaves positive HP on TRAM during big explosion (0xfe); clean defeat has m_lastDrawnHP==0.
	if (m_curPhase < 0xff || m_lastDrawnHP > 0)
		m_pStage->m_pStageRes->DrawEnemyGauge(m_lastDrawnHP);
}

practice::PhaseTimeout CBossStage2::GetPhaseTimeout() const
{
	if (m_curPhase == 2 || m_curPhase == 4) {
		// Ray travel varies with the current orbit position, angle and selection.
		const int left = RingCycles - m_nModeChange;
		const int moves = left > 0 ? left * 96 + (left - 1) * (m_curPhase == 2 ? 110 : 140) : 0;
		return practice::PhaseTimeout::WithCycles(practice::PhaseTimeout::Frames(moves + (m_curMode ? 110 : 0), m_curPhaseFrame, true), left);
	}
	if (m_curPhase == 3) return practice::PhaseTimeout::Frames(m_curMode ? 2001 : 2129, m_curPhaseFrame);
	if (m_curPhase == 5) return practice::PhaseTimeout::Frames(m_curMode ? 700 : 764, m_curPhaseFrame);
	return {};
}

}
