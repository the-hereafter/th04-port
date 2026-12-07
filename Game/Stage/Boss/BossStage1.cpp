#include "../../Practice/Practice.h"
#include ".\bossstage1.h"
#include "../Stage.h"
#include "../../Game.h"
#include "../../../gameLib/CommonFunction/CommonFunctionGraphic.h"
#include <math.h>

namespace th5w{

// TH04 Stage 1 Boss: Orange (ReC98 th04_main.asm: orange_195E4..orange_update)

CBossStage1::CBossStage1(void)
{
	m_lastMode=0xff;
	m_targetX=192.0f*16.0f;
	m_targetY=80.0f*16.0f;
	m_p2Angle=0;
	m_p2Speed=0;
	m_p3SineAngle=0;
	m_p3VelX=24.0f;
	m_p4SpiralAngle=0;
	m_bgR=0.0f; m_bgG=0.0f; m_bgB=96.0f/255.0f;
	m_phase4Returned=false;
}

CBossStage1::~CBossStage1(void)
{
}

void CBossStage1::Initialize()
{
	m_curX=192.0f*16.0f;
	m_curY=40.0f*16.0f;
	m_lastX=m_curX;
	m_lastY=m_curY;
	m_velX=0;
	m_velY=0;
	m_curHP=3050;
	m_curPhaseEndHP=1950;
	m_curPhase=0;
	m_curPhaseFrame=0;
	m_curImage=128; // TH04 ST00.BFT Orange base patnum 128
	m_bossDmgAreaHalfWidth=24.0f*16.0f;
	m_bossDmgAreaHalfHeight=16.0f*16.0f;
	m_imgStay=132;
	m_imgGoLeft=132;
	m_imgGoRight=132;
	m_lastMode=0xff;
	m_curMode=0;
	m_nModeChange=0;
	m_bgR=0.0f; m_bgG=0.0f; m_bgB=96.0f/255.0f;
	m_phase4Returned=false;
}

void CBossStage1::Phase0()
{
	// Intro: 0..352 frames
	GetDmgAndTestCrash(16.0f*16.0f, 16.0f*16.0f, 10);
	m_bHitThisFrame=false;

	if (m_curPhaseFrame == 192)
	{
		m_curImage = 130;
		m_pStage->m_bPlaySound[8] = true;
		// ReC98 only configures gather_template here; no gather is added.
		// The continuous hand rings are rendered by orange_fg_render.
	}
	if (m_curPhaseFrame > 320 && (m_curPhaseFrame % 8) == 0)
	{
		int pal = (m_curPhaseFrame >= 336) ? 6 : 7;
		float r = m_pStage->m_pStageRes->m_palette[pal*3]/255.0f;
		float g = m_pStage->m_pStageRes->m_palette[pal*3+1]/255.0f;
		float b = m_pStage->m_pStageRes->m_palette[pal*3+2]/255.0f;
		m_pStage->m_pGatherEffect->AddEffect(m_curX, m_curY, 320.0f*16.0f, 3.0f, r, g, b, 32);
	}
	if (m_curPhaseFrame >= 352)
	{
		m_curPhase = 1;
		m_curPhaseFrame = 0;
		m_pStage->m_bPlaySound[13] = true;
	}
}

void CBossStage1::Phase1()
{
	// 32-frame ST00.BB entrance dissolve
	GetDmgOffAndCrashChara();
	if (m_curPhaseFrame >= 32)
	{
		m_curImage = 132;
		// Three tuned 16-pellet rings at nominal speeds 4/3/2 with SE 6
		const float speeds[3] = {64.0f, 48.0f, 32.0f};
		for (int s = 0; s < 3; s++)
		{
			ENEMY_SHOOT_INFO shootInfo = {};
			shootInfo.shootOrigX = m_curX;
			shootInfo.shootOrigY = m_curY;
			shootInfo.bulletBornType = 0;
			shootInfo.bulletImg = 0;
			shootInfo.shootType = EST04_NWAY_ALLAROUND;
			shootInfo.nWay = 16;
			shootInfo.shootAngle = (float)(s * 5);
			shootInfo.bulletSpeed = speeds[s];
			m_pStage->m_pEnemyBullet->TuneEnemyShootInfo(&shootInfo);
			m_pStage->m_pEnemyBullet->Shoot(&shootInfo);
		}
		m_pStage->m_bPlaySound[6] = true;
		m_curPhase = 2;
		m_curPhaseFrame = 0;
		m_curMode = original::Random() % 4;
		m_lastMode = m_curMode;
		m_nModeChange = 0;
		m_p2Angle = 0;
		m_p2Speed = 24.0f;
	}
}

void CBossStage1::Phase2ShootMode(int mode)
{
	const int sf = m_pStage->GetCurFrameCount();
	ENEMY_SHOOT_INFO shootInfo = {};
	shootInfo.shootOrigX = m_curX;
	shootInfo.shootOrigY = m_curY;

	switch (mode)
	{
	case 0: // Mirrored two-pellet rings every 2 stage frames (1.875 / 1.25 px/f, sep 5, rotate +-11)
		if ((sf % 2) == 0)
		{
			shootInfo.bulletBornType = 0;
			shootInfo.bulletImg = 0;
			shootInfo.shootType = EST00_SINGLE;

			shootInfo.bulletSpeed = 30.0f;
			shootInfo.shootAngle = m_p2Angle;
			m_pStage->m_pEnemyBullet->TuneEnemyShootInfo(&shootInfo);
			m_pStage->m_pEnemyBullet->Shoot(&shootInfo);

			shootInfo.bulletSpeed = 20.0f;
			shootInfo.shootAngle = (float)((int)(m_p2Angle + 5) & 255);
			m_pStage->m_pEnemyBullet->TuneEnemyShootInfo(&shootInfo);
			m_pStage->m_pEnemyBullet->Shoot(&shootInfo);

			shootInfo.bulletSpeed = 30.0f;
			shootInfo.shootAngle = (float)((128 - (int)m_p2Angle) & 255);
			m_pStage->m_pEnemyBullet->TuneEnemyShootInfo(&shootInfo);
			m_pStage->m_pEnemyBullet->Shoot(&shootInfo);

			shootInfo.bulletSpeed = 20.0f;
			shootInfo.shootAngle = (float)((128 - (int)m_p2Angle - 5) & 255);
			m_pStage->m_pEnemyBullet->TuneEnemyShootInfo(&shootInfo);
			m_pStage->m_pEnemyBullet->Shoot(&shootInfo);

			m_p2Angle = (float)(((int)m_p2Angle + 11) & 255);
			m_pStage->m_bPlaySound[9] = true;
		}
		break;
	case 1: // Two white-outline forward-cloud spreads every 4 frames (pat 52, count 3, step 0x0C, offsets +-0x20, speed +6/burst)
		if ((sf % 4) == 0)
		{
			shootInfo.bulletBornType = 2; // forward cloud
			shootInfo.bulletImg = 52;
			shootInfo.shootType = EST03_NWAY_TO_CHARA;
			shootInfo.nWay = 3;
			shootInfo.nWayUnitAngle = 0x0C;
			shootInfo.bulletSpeed = m_p2Speed;

			shootInfo.shootAngle = 0x20;
			m_pStage->m_pEnemyBullet->TuneEnemyShootInfo(&shootInfo);
			m_pStage->m_pEnemyBullet->Shoot(&shootInfo);

			shootInfo.shootAngle = (float)(256 - 0x20);
			m_pStage->m_pEnemyBullet->TuneEnemyShootInfo(&shootInfo);
			m_pStage->m_pEnemyBullet->Shoot(&shootInfo);

			m_p2Speed += 6.0f;
			if (m_p2Speed > 80.0f) m_p2Speed = 24.0f;
			m_pStage->m_bPlaySound[3] = true;
		}
		break;
	case 2: // Aimed 16-ring every 8 frames (pat 52, speed 2)
		if ((sf % 8) == 0)
		{
			shootInfo.bulletBornType = 0;
			shootInfo.bulletImg = 52;
			shootInfo.shootType = EST05_NWAY_ALLAROUND_TO_CHARA;
			shootInfo.nWay = 16;
			shootInfo.shootAngle = 0;
			shootInfo.bulletSpeed = 32.0f;
			m_pStage->m_pEnemyBullet->TuneEnemyShootInfo(&shootInfo);
			m_pStage->m_pEnemyBullet->Shoot(&shootInfo);
			m_pStage->m_bPlaySound[9] = true;
		}
		break;
	case 3: // Two 8-pellet rings every 8 frames from x +- 32 (speed 1.875, angle +8/burst)
		if ((sf % 8) == 0)
		{
			shootInfo.bulletBornType = 0;
			shootInfo.bulletImg = 0;
			shootInfo.shootType = EST04_NWAY_ALLAROUND;
			shootInfo.nWay = 8;
			shootInfo.bulletSpeed = 30.0f;
			shootInfo.shootAngle = m_p2Angle;

			shootInfo.shootOrigX = m_curX - 32.0f * 16.0f;
			m_pStage->m_pEnemyBullet->TuneEnemyShootInfo(&shootInfo);
			m_pStage->m_pEnemyBullet->Shoot(&shootInfo);

			shootInfo.shootOrigX = m_curX + 32.0f * 16.0f;
			m_pStage->m_pEnemyBullet->TuneEnemyShootInfo(&shootInfo);
			m_pStage->m_pEnemyBullet->Shoot(&shootInfo);

			m_p2Angle = (float)(((int)m_p2Angle + 8) & 255);
			m_pStage->m_bPlaySound[9] = true;
		}
		break;
	}
}

void CBossStage1::Phase2()
{
	m_curImage = 132 + ((m_pStage->GetCurFrameCount() % 16) / 4);
	// Shared motion orange_195E4
	if (m_curPhaseFrame == 16)
	{
		m_targetX = (float)(32 + (original::Random() % 320)) * 16.0f;
		m_targetY = (float)(64 + (original::Random() % 96)) * 16.0f;
	}
	if (m_curPhaseFrame >= 16 && m_curPhaseFrame < 70)
	{
		m_lastX = m_curX;
		m_lastY = m_curY;
		m_curX += (m_targetX - m_curX) / 16.0f;
		m_curY += (m_targetY - m_curY) / 16.0f;
	}
	// orange_195E4: 96-pixel, 7/6/6 three-stack at 70/72/74.
	m_pStage->m_pGatherEffect->AddEffectTrailed(m_curX, m_curY, 6, 7,
		m_curPhaseFrame-70, 96*16, 2, 8);
	if (m_curPhaseFrame == 70)
	{
		const auto* white=m_pStage->m_pStageRes->m_palette+15*3;
		m_pStage->m_pCircle->AddCircle(m_curX, m_curY, white[0]/255.f, white[1]/255.f, white[2]/255.f, false);
		m_p2Speed = 24.0f;
		m_p2Angle = 0;
	}
	if (m_curPhaseFrame >= 86 && m_curPhaseFrame < 118)
	{
		Phase2ShootMode(m_curMode);
	}
	if (m_curPhaseFrame >= 128)
	{
		m_curPhaseFrame = 0;
		m_nModeChange++;
		int nextMode = original::Random() % 4;
		if (nextMode == m_lastMode) nextMode = (nextMode + 1) % 4;
		m_curMode = nextMode;
		m_lastMode = nextMode;
	}

	int hitEnd = GetDmgOnAndCrashChara();
	if (hitEnd || practice::AllowTimeout(m_nModeChange >= 16))
	{
		if (hitEnd)
		{
			AddDefeatScoreAndPopupNumbers(5);
		}
		EndPhase(450, 1);
		m_bgR = 112.0f/255.0f; m_bgG = 0.0f; m_bgB = 112.0f/255.0f;
		m_p3SineAngle = 0;
		m_p3VelX = 24.0f;
		m_curPhase = 3;
		m_curPhaseFrame = 0;
	}
}

void CBossStage1::Phase3()
{
	m_curImage = 132 + ((m_pStage->GetCurFrameCount() % 16) / 4);
	if (m_curPhaseFrame >= 128)
	{
		// orange_19878: horizontal bounce at x=32..352, y sine bounded around 48..96
		m_lastX = m_curX;
		m_lastY = m_curY;
		m_curX += m_p3VelX;
		if (m_curX <= 32.0f*16.0f) { m_curX = 32.0f*16.0f; m_p3VelX = fabsf(m_p3VelX); }
		if (m_curX >= 352.0f*16.0f) { m_curX = 352.0f*16.0f; m_p3VelX = -fabsf(m_p3VelX); }
		m_p3SineAngle += 2.0f;
		m_curY = 72.0f*16.0f + sinf(m_p3SineAngle * (float)(3.14159265 / 128.0)) * (24.0f * 16.0f);

		const int sf = m_pStage->GetCurFrameCount();
		const int diff = CGame::GVar().m_playDifficulty;
		bool fireTick = ((sf % 4) == 0);
		if (diff == 0 && (sf % 8) == 0) fireTick = false; // Easy skips multiples of 8
		if (fireTick)
		{
			int cnt = 1;
			if (m_curHP <= 700) cnt = (diff == 3) ? 4 : 2;
			for (int side = -1; side <= 1; side += 2)
			{
				ENEMY_SHOOT_INFO shootInfo = {};
				shootInfo.shootOrigX = m_curX + side * 32.0f * 16.0f;
				shootInfo.shootOrigY = m_curY;
				bool isCloud = ((original::Random() & 1) != 0);
				shootInfo.bulletBornType = isCloud ? 2 : 0;
				shootInfo.bulletImg = isCloud ? 52 : 0;
				shootInfo.shootType = EST12_RANDOM;
				shootInfo.nWay = (unsigned char)cnt;
				shootInfo.bulletSpeed = 32.0f;
				m_pStage->m_pEnemyBullet->TuneEnemyShootInfo(&shootInfo);
				m_pStage->m_pEnemyBullet->Shoot(&shootInfo);
			}
		}
	}

	int hitEnd = GetDmgOnAndCrashChara();
	if (hitEnd || practice::AllowTimeout(m_curPhaseFrame > 1500))
	{
		if (hitEnd)
		{
			AddDefeatScoreAndPopupNumbers(5);
		}
		EndPhase(0, 2);
		m_bgR = 144.0f/255.0f; m_bgG = 0.0f; m_bgB = 32.0f/255.0f;
		m_curImage = 136;
		m_phase4Returned = false;
		m_p4SpiralAngle = 0;
		m_curPhase = 4;
		m_curPhaseFrame = 0;
	}
}

void CBossStage1::Phase4()
{
	m_curImage = 136 + ((m_pStage->GetCurFrameCount() % 16) / 4);
	// Return to ~(192, 80)
	if (!m_phase4Returned)
	{
		float dx = 192.0f*16.0f - m_curX;
		float dy = 80.0f*16.0f - m_curY;
		if (fabsf(dx) <= 24.0f && fabsf(dy) <= 12.0f)
		{
			m_curX = 192.0f*16.0f;
			m_curY = 80.0f*16.0f;
			m_phase4Returned = true;
			m_curPhaseFrame = 0;
		}
		else
		{
			m_curX += dx / 12.0f;
			m_curY += dy / 12.0f;
		}
		GetDmgOnAndCrashChara();
		return;
	}

	// orange_1998B: fixed-speed pellet spiral angle -7 every 4 stage frames, speed 2 (32)
	const int sf = m_pStage->GetCurFrameCount();
	const float ox = m_curX + 8.0f*16.0f;
	const float oy = m_curY - 16.0f*16.0f;

	if (m_curPhaseFrame == 96 || m_curPhaseFrame == 160 || m_curPhaseFrame == 224 || m_curPhaseFrame == 288)
	{
		float r = m_pStage->m_pStageRes->m_palette[9*3]/255.0f;
		float g = m_pStage->m_pStageRes->m_palette[9*3+1]/255.0f;
		float b = m_pStage->m_pStageRes->m_palette[9*3+2]/255.0f;
		m_pStage->m_pGatherEffect->AddEffect(ox, oy, 96*16, 2.0f, r, g, b, 8);
	}
	if (m_curPhaseFrame == 112 || m_curPhaseFrame == 160 || m_curPhaseFrame == 240 || m_curPhaseFrame == 304)
	{
		const auto* white=m_pStage->m_pStageRes->m_palette+15*3;
		m_pStage->m_pCircle->AddCircle(ox, oy, white[0]/255.f, white[1]/255.f, white[2]/255.f, false);
	}

	if ((sf % 4) == 0)
	{
		int streams = 1;
		if (m_curPhaseFrame >= 256) streams = 4;
		else if (m_curPhaseFrame >= 192) streams = 3;
		else if (m_curPhaseFrame >= 128) streams = 2;

		for (int k = 0; k < streams; k++)
		{
			ENEMY_SHOOT_INFO shootInfo = {};
			shootInfo.shootOrigX = ox;
			shootInfo.shootOrigY = oy;
			shootInfo.bulletBornType = 0;
			shootInfo.bulletImg = 0;
			shootInfo.shootType = EST00_SINGLE;
			shootInfo.bulletSpeed = 32.0f;
			shootInfo.shootAngle = (float)(((int)m_p4SpiralAngle + k * 64) & 255);
			m_pStage->m_pEnemyBullet->Shoot(&shootInfo, false, false);
		}
		if (m_curPhaseFrame >= 320)
		{
			for (int k = 0; k < 2; k++)
			{
				ENEMY_SHOOT_INFO shootInfo = {};
				shootInfo.shootOrigX = ox;
				shootInfo.shootOrigY = oy;
				shootInfo.bulletBornType = 0;
				shootInfo.bulletImg = 52;
				shootInfo.shootType = EST00_SINGLE;
				shootInfo.bulletSpeed = 48.0f;
				shootInfo.shootAngle = (float)((128 - (int)m_p4SpiralAngle + k * 128) & 255);
				m_pStage->m_pEnemyBullet->Shoot(&shootInfo, false, false);
			}
		}
		m_p4SpiralAngle = (float)(((int)m_p4SpiralAngle - 7) & 255);
	}

	int hitEnd = GetDmgOnAndCrashChara();
	if (hitEnd || practice::AllowTimeout(m_curPhaseFrame > 600))
	{
		m_bSuccessDefeat = (hitEnd != 0);
		m_deathExplodeCenterX = m_curX;
		m_deathExplodeCenterY = m_curY;
		AddExplodeEffect(3,m_curX,m_curY); // Native horizontal small explosion (SE 15).
		m_curPhase = 0xfd;
		m_curPhaseFrame = 0;
	}
}

void CBossStage1::Phase5()
{
	if (m_curPhase!=0xfd) {
		DeathSequence(10);
		return;
	}
	// Orange has a dedicated defeat phase: no generic frame-1 SE 13.
	m_pStage->m_bHomingEnemyExist=false;
	if (m_curPhaseFrame==16) AddExplodeEffect(4,m_curX,m_curY);
	if (m_curPhaseFrame==32) {
		AddExplodeEffect(0,m_curX,m_curY); // Big explosion requests 15 before 12.
		m_pStage->m_bPlaySound[12]=true;
		m_deathExplodeCenterX=m_curX;
		m_deathExplodeCenterY=m_curY;
		m_curPhase=0xfe;
		m_pStage->m_pEnemyBullet->m_noEnemyBullet=m_bSuccessDefeat;
		if (m_bSuccessDefeat) AddDefeatScoreAndPopupNumbers(10);
		m_curImage=4;
		m_curPhaseFrame=0;
		m_pStage->m_pChara->m_invulnerableTimeLeft=255;
	}
}

void CBossStage1::Step()
{
	SnapshotBackground();
	m_curPhaseFrame++;
	m_bHitThisFrame=false;

	switch(m_curPhase)
	{
	case 0: Phase0(); break;
	case 1: Phase1(); break;
	case 2: Phase2(); break;
	case 3: Phase3(); break;
	case 4: Phase4(); break;
	default: Phase5(); break;
	}

	StepExplodeEffect();
	StepHPGauge(m_curHP, 3050);

	if (m_curPhase >= 2 && m_curPhase <= 4)
	{
		m_pStage->m_bHomingEnemyExist = true;
		m_pStage->m_homingEnemyX = m_curX;
		m_pStage->m_homingEnemyY = m_curY;
	}
}

void CBossStage1::DrawBoss()
{
	// super_put uses two cels before combat and four cels during combat.
	// Keep the actor's gameplay patnum untouched; animation is render-only.
	if (m_bDrawBoss)
	{
		const int pat = m_curPhase < 2 ? m_curImage + (m_pStage->GetCurFrameCount() & 7) / 4 : m_curImage;
		if (auto* image = m_pStage->m_pStageRes->m_patternArray.LoadedImage(pat))
		{
			if (m_bHitThisFrame) m_pStage->m_pStageRes->DrawStageObjectImageWhiteMask(image, m_curX, m_curY);
			else m_pStage->m_pStageRes->DrawStageObjectImage(image, m_curX, m_curY);
		}
	}
	if (m_curPhase == 0 && m_curPhaseFrame >= 192 && m_curPhaseFrame < 352)
	{
		// Intro shrinking rings radius 2*(352-f) in palette 15, +6/+12 in palette 9
		float rBase = (float)(2 * (352 - m_curPhaseFrame)) * 16.0f;
		float c15[3] = {
			m_pStage->m_pStageRes->m_palette[15*3]/255.0f,
			m_pStage->m_pStageRes->m_palette[15*3+1]/255.0f,
			m_pStage->m_pStageRes->m_palette[15*3+2]/255.0f
		};
		float c9[3] = {
			m_pStage->m_pStageRes->m_palette[9*3]/255.0f,
			m_pStage->m_pStageRes->m_palette[9*3+1]/255.0f,
			m_pStage->m_pStageRes->m_palette[9*3+2]/255.0f
		};
		// ASM screen center = (boss.x + 40, boss.y), i.e. the raised
		// hand at (+8, -16) after removing PLAYFIELD_LEFT/TOP.
		const float x = m_curX + 8*16, y = m_curY - 16*16;
		m_pStage->m_pCircle->DrawRing(x, y, rBase, c15[0], c15[1], c15[2]);
		m_pStage->m_pCircle->DrawRing(x, y, rBase + 6*16, c9[0], c9[1], c9[2]);
		m_pStage->m_pCircle->DrawRing(x, y, rBase + 12*16, c9[0], c9[1], c9[2]);
	}
}

void CBossStage1::DrawBackground()
{
	if (m_backgroundPhase == 0 || m_backgroundPhase >= 0xfe)
	{
		m_pStage->m_pBackground->Draw();
		return;
	}
	C2DImage *pImage = m_pStage->m_pStageRes->m_spriteArray.GetImagePtr(16);
	const unsigned char* c1 = m_pStage->m_pStageRes->m_palette + 1 * 3;
	if (m_backgroundPhase == 1 && m_pStage->m_pStageRes->m_pStageBB)
	{
		m_pStage->m_pBackground->Draw();
		int maskIdx = m_backgroundFrame / 2;
		if (maskIdx > 15) maskIdx = 15;
		unsigned char *pMask = m_pStage->m_pStageRes->m_pStageBB->GetMaskPtr(maskIdx);
		if (!pMask) return;

		const int left = m_pStage->m_playAreaUpperLeftX;
		const int top = m_pStage->m_playAreaUpperLeftY;
		const int bottom = CGame::s_pCurGame->m_gameWindow.m_height - top;
		const auto visible = [&](int x, int y) { return (pMask[y * 4 + x / 8] & (0x80 >> (x % 8))) != 0; };
		const auto quad = [&](int x0, int y0, int x1, int y1) {
			glVertex2f(float(left + x0), float(bottom - y0));
			glVertex2f(float(left + x0), float(bottom - y1));
			glVertex2f(float(left + x1), float(bottom - y1));
			glVertex2f(float(left + x1), float(bottom - y0));
		};

		glMatrixMode(GL_PROJECTION);
		glPushMatrix();
		glLoadIdentity();
		gluOrtho2D(0, CGame::s_pCurGame->m_windowWidth, 0, CGame::s_pCurGame->m_windowHeight);
		glMatrixMode(GL_MODELVIEW);
		glPushMatrix();
		glLoadIdentity();
		glDisable(GL_TEXTURE_2D);
		glDisable(GL_BLEND);
		glDisable(GL_DEPTH_TEST);
		glBegin(GL_QUADS);
		for (int y = 0; y < 23; ++y)
		{
			for (int x = 0; x < 24; ++x)
			{
				if (!visible(x, y)) continue;
				const int y0 = y * 16, y1 = y0 + 16;
				if (y1 <= 120)
				{
					glColor3f(c1[0] / 255.0f, c1[1] / 255.0f, c1[2] / 255.0f);
					quad(x * 16, y0, x * 16 + 16, y1);
				}
				else if (y0 >= 120)
				{
					glColor3f(m_bgR, m_bgG, m_bgB);
					quad(x * 16, y0, x * 16 + 16, y1);
				}
				else
				{
					glColor3f(c1[0] / 255.0f, c1[1] / 255.0f, c1[2] / 255.0f);
					quad(x * 16, y0, x * 16 + 16, 120);
					glColor3f(m_bgR, m_bgG, m_bgB);
					quad(x * 16, 120, x * 16 + 16, y1);
				}
			}
		}
		glEnd();
		if (pImage && pImage->GetTexID())
		{
			int w = 1, h = 1;
			while (w < pImage->m_width) w <<= 1;
			while (h < pImage->m_height) h <<= 1;
			const int imageY = 120;
			const int imageBottom = imageY + pImage->m_height;
			const auto vertex = [&](int x, int y) {
				glTexCoord2d(double(x) / w, double(imageBottom - y) / h);
				glVertex2f(float(left + x), float(bottom - y));
			};
			glEnable(GL_TEXTURE_2D);
			glEnable(GL_BLEND);
			glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
			glBindTexture(GL_TEXTURE_2D, pImage->GetTexID());
			glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
			glColor4f(1, 1, 1, 1);
			glBegin(GL_QUADS);
			for (int y = 0; y < 23; ++y)
			{
				const int y0 = std::max(y * 16, imageY), y1 = std::min((y + 1) * 16, imageBottom);
				if (y0 >= y1) continue;
				for (int x = 0; x < 24; ++x)
				{
					const int x0 = x * 16, x1 = std::min(x0 + 16, pImage->m_width);
					if (!visible(x, y) || x0 >= x1) continue;
					vertex(x0, y0); vertex(x0, y1); vertex(x1, y1); vertex(x1, y0);
				}
			}
			glEnd();
		}
		glPopMatrix();
		glMatrixMode(GL_PROJECTION);
		glPopMatrix();
		return;
	}
	// TH04 Orange backdrop (@orange_backdrop_colorfill):
	// Top 120 rows use palette[1] (black); rows 120..368 use palette[0] (m_bgR/G/B) behind ST00BK.CDG at y=120.
	m_pStage->m_pStageRes->ClearPlayArea(m_bgR, m_bgG, m_bgB);
	{
		const float x0 = (float)m_pStage->m_playAreaUpperLeftX;
		const float y0 = (float)m_pStage->m_playAreaUpperLeftY;
		CCommonFunctionGraphic::DrawRectangle(x0, y0, x0 + 384.0f, y0 + 120.0f,
			c1[0] / 255.0f, c1[1] / 255.0f, c1[2] / 255.0f);
	}
	if (pImage)
		pImage->Draw((float)m_pStage->m_playAreaUpperLeftX, (float)(m_pStage->m_playAreaUpperLeftY + 120));
}

void CBossStage1::DrawStatistics()
{
	DrawHPGaugeAndExtStrEnemy(3050);
}

practice::PhaseTimeout CBossStage1::GetPhaseTimeout() const {
	if (m_curPhase == 2) return practice::PhaseTimeout::WithCycles(practice::PhaseTimeout::Frames((16 - m_nModeChange) * 128, 0), 16 - m_nModeChange);
	if (m_curPhase == 3) return practice::PhaseTimeout::Frames(1500, m_curPhaseFrame);
	if (m_curPhase == 4) return practice::PhaseTimeout::Frames(600, m_curPhaseFrame);
	return practice::PhaseTimeout();
}

}
