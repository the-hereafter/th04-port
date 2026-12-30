#include ".\laser.h"
#include "../Stage.h"
#include "../Chara/Chara.h"
#include <string.h>

namespace th5w{

CLaser::CLaser(CStage *pStage)
{
	m_pStage=pStage;
	Initialize();
}

CLaser::~CLaser(void)
{
}

void CLaser::Initialize()
{
	memset(m_th04Laser,0,sizeof(m_th04Laser));
}

void CLaser::AddTh04ThickLaser(int /*slot*/, float origX, float origY, int lineFrames, int staticFrames,
							   unsigned char colOutline, int radiusMax, int radiusSpeed)
{
	// ReC98 th04_main.asm:13446-13477 (sub_15DBD): allocate first free slot; no-op if full.
	for (int i = 0; i < TH04_THICKLASER_COUNT; i++)
	{
		if (m_th04Laser[i].flag != TH04_TF_FREE) continue;
		auto &l = m_th04Laser[i];
		web::graphics::Forget(&l);
		l.flag = TH04_TF_LINE;
		l.origX = origX;
		l.origY = origY;
		l.curFlagFrame = 0;
		l.lineFrames = lineFrames;
		l.staticFrames = staticFrames;
		l.colOutline = colOutline;
		l.radiusMax = radiusMax > 1 ? radiusMax : 1;
		l.radiusCur = 1;
		l.radiusSpeed = radiusSpeed > 0 ? radiusSpeed : 1;
		m_pStage->m_bPlaySound[5] = true;
		return;
	}
}

void CLaser::ClearTh04ThickLasers()
{
	memset(m_th04Laser, 0, sizeof(m_th04Laser));
}

bool CLaser::IsTh04ThickLaserActive(int slot) const
{
	if (slot < 0 || slot >= TH04_THICKLASER_COUNT) return false;
	return m_th04Laser[slot].flag != TH04_TF_FREE;
}

// ReC98 th04_main.asm:13484-13591 (sub_15DE8), called at the end of boss_update.
void CLaser::StepTh04ThickLasers()
{
	for (int i = 0; i < TH04_THICKLASER_COUNT; i++)
	{
		auto &l = m_th04Laser[i];
		if (l.flag == TH04_TF_FREE) continue;
		if (l.flag == TH04_TF_LINE)
		{
			if (l.curFlagFrame >= l.lineFrames)
			{
				l.flag = TH04_TF_GROW;
				l.curFlagFrame = 0;
				m_pStage->m_bPlaySound[6] = true;
			}
		}
		else if (l.flag == TH04_TF_GROW)
		{
			l.radiusCur += l.radiusSpeed;
			if (l.radiusCur >= l.radiusMax)
			{
				l.flag = TH04_TF_STATIC;
				l.curFlagFrame = 0;
				l.radiusCur = l.radiusMax;
			}
		}
		else if (l.flag == TH04_TF_STATIC)
		{
			if (l.curFlagFrame >= l.staticFrames)
			{
				l.flag = TH04_TF_SHRINK;
				l.curFlagFrame = 0;
			}
		}
		else if (l.flag == TH04_TF_SHRINK)
		{
			l.radiusCur -= l.radiusSpeed;
			if (l.radiusCur <= 1)
			{
				l.flag = TH04_TF_FREE;
			}
		}
		l.curFlagFrame++;
		if (l.flag > TH04_TF_LINE)
		{
			// Unconditionally set m_bMiss on overlap; CChara::Step decrements invincibility first.
			const int px = (int)m_pStage->m_pChara->GetCurX();
			const int py = (int)m_pStage->m_pChara->GetCurY();
			const int ox = (int)l.origX;
			const int oy = (int)l.origY;
			const int topY = oy + (l.radiusCur << 3);
			int inset = l.radiusCur << 2;
			if (inset >= (16 << 4)) inset = (16 << 4);
			const int halfX = (l.radiusCur << 4) - inset;
			m_pStage->m_collisionOverlay.Bounds(ox - halfX, topY, ox + halfX, 368 * 16, &l);
			if (topY <= py && (ox - halfX) <= px && (ox + halfX) >= px)
			{
				m_pStage->m_pChara->m_bMiss = true;
			}
		}
	}
}

void CLaser::DrawTh04ThickLasers()
{
	// ReC98 th04_main.asm:3131-3296 (sub_E2C3)
	for (int i = 0; i < TH04_THICKLASER_COUNT; i++)
	{
		const auto &l = m_th04Laser[i];
		if (l.flag == TH04_TF_FREE) continue;
		web::graphics::Motion beam(&l,l.origX,l.origY);
		const int cxPx = ((int)l.origX) >> 4;
		const int oyPx = ((int)l.origY) >> 4;
		const float cx = (float)cxPx * 16.0f;
		if (l.flag == TH04_TF_LINE)
		{
			const unsigned char *w = m_pStage->m_pStageRes->m_palette + 15 * 3;
			m_pStage->m_pStageRes->DrawWarningColumn(cxPx,oyPx,w);
			continue;
		}
		const int r = l.radiusCur;
		const int capYPx = oyPx + r;
		const float capY = (float)capYPx * 16.0f;
		const float rectH = (float)(368 - capYPx) * 16.0f;
		int d = r / 4;
		if (d > 16) d = 16;
		const int halfD = d / 2;
		// grcg_boxfill includes both endpoints. DrawRectangle takes a span in subpixels.
		constexpr float onePixel = 16.0f;

		const unsigned char c0 = l.colOutline & 15;
		const unsigned char c1 = (l.colOutline + 1) & 15;
		auto& res = *m_pStage->m_pStageRes;
		const float p0[3] = {res.DisplayColorF(c0, 0), res.DisplayColorF(c0, 1), res.DisplayColorF(c0, 2)};
		const float p1[3] = {res.DisplayColorF(c1, 0), res.DisplayColorF(c1, 1), res.DisplayColorF(c1, 2)};
		const float pw[3] = {res.DisplayColorF(15, 0), res.DisplayColorF(15, 1), res.DisplayColorF(15, 2)};

		if (halfD != 0)
		{
			const float rad = (float)r * 16.0f;
			res.DrawCircle(cx, capY, rad, p0[0], p0[1], p0[2], true);
			if (rectH > 0)
				res.DrawRectangle(cx - rad, capY, rad * 2.0f + onePixel, rectH, p0[0], p0[1], p0[2], true, 1.0f);
		}
		if (d != 0)
		{
			const float rad = (float)(r - halfD) * 16.0f;
			res.DrawCircle(cx, capY, rad, p1[0], p1[1], p1[2], true);
			if (rectH > 0)
				res.DrawRectangle(cx - rad, capY, rad * 2.0f + onePixel, rectH, p1[0], p1[1], p1[2], true, 1.0f);
		}
		{
			const float rad = (float)(r - d) * 16.0f;
			res.DrawCircle(cx, capY, rad, pw[0], pw[1], pw[2], true);
			if (rectH > 0)
				res.DrawRectangle(cx - rad, capY, rad * 2.0f + onePixel, rectH, pw[0], pw[1], pw[2], true, 1.0f);
		}
	}
}

}
