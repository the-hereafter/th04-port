#include "Stage.h"
#include "../Game.h"
#include "Background/Background.h"
#include "Boss/BossStage6.h"
#include "Chara/Chara.h"
#include "CharaBullet/CharaBullet.h"
#include "Enemy/Enemy.h"
#include "EnemyBullet/EnemyBullet.h"
#include "GatherEffect/GatherEffect.h"
#include "Item/Item.h"
#include "MidBoss/MidBoss.h"
#include "PopupNumber/PopupNumber.h"
#include "SparkEffect/SparkEffect.h"
#include <algorithm>

namespace th5w
{

void CPlayfieldPages::Reset()
{
	m_previousScroll = 0;
	m_zapEnded = false;
	m_retainedPixels.clear();
	for (auto& page : m_entrancePages)
		page.frame = -3;
}

struct CPlayfieldPages::DirtyTiles
{
	static constexpr int Columns = 384 / 16;
	int scroll;
	bool dirty[400 / 8][Columns] = {};
	void Mark(float cx, float cy, int w, int h)
	{
		const int left = (int(cx) >> 4) - w / 2, top = (int(cy) >> 4) - h / 2;
		if (top >= 368 || top + h <= -16) return;
		const int x0 = std::max(0, left >> 4), x1 = std::min(Columns, (left + w + 15) >> 4);
		if (x0 >= x1) return;
		for (int y = (top + scroll) & ~7; y < top + scroll + h; y += 8)
			std::fill_n(dirty[((y + 400) % 400) / 8] + x0, x1 - x0, true);
	}
	bool Erased(int x, int y) const { return x < 0 || x >= 384 || dirty[((y + 400) % 400) / 8][x / 16]; }
};

CPlayfieldPages::Erasure CPlayfieldPages::BeginFrame(int frame, int renderScroll, bool endingZap,
                                                     bool allowZap)
{
	m_retainedPixels.clear();
	const Erasure pass{m_previousScroll, m_entrancePages[frame & 1].frame == frame - 2,
	                   m_zapEnded && allowZap};
	m_previousScroll = renderScroll;
	m_zapEnded = endingZap;
	return pass;
}

void CPlayfieldPages::EraseEntrance(int frame, const DirtyTiles& tiles)
{
	auto& page = m_entrancePages[frame & 1];
	for (int y = 0; y < page.height; y++)
		for (int x = 0; x < page.width; x++)
			if (tiles.Erased(page.left + x, page.top + y)) page.pixels[y * page.width + x] = 0xff;
}

void CPlayfieldPages::RetainZap(int left, int top, int scroll, const std::vector<unsigned char>& indices,
                                const DirtyTiles& tiles)
{
	if (indices.size() != 16 * 16) return;
	for (int y = 0; y < 16; y++)
		for (int x = 0; x < 16; x++)
		{
			const int color = indices[(15 - y) * 16 + x];
			if (color == 0xff || tiles.Erased(left + x, top + y)) continue;
			const int screenY = (top + y - scroll + 416) % 400 - 16;
			m_retainedPixels.push_back({left + x, screenY, color});
		}
}

void CPlayfieldPages::StampEntrance(int frame, int left, int top, int scroll, int w, int h, bool full,
                                    const std::vector<unsigned char>& indices)
{
	if (indices.size() != size_t(w * h)) return;
	auto& page = m_entrancePages[frame & 1];
	if (full || page.frame != frame - 2 || page.left != left || page.top != top + scroll || page.width != w ||
	    page.height != h)
		page.pixels.assign(w * h, 0xff);
	page.frame = frame;
	page.left = left;
	page.top = top + scroll;
	page.width = w;
	page.height = h;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
		{
			const int color = indices[(h - 1 - y) * w + x];
			auto& saved = page.pixels[y * w + x];
			if (color != 0xff)
				saved = static_cast<unsigned char>(color);
			else if (saved != 0xff)
				m_retainedPixels.push_back({left + x, top + y, saved});
		}
}

void CPlayfieldPages::DrawRetained(int originX, int originY, const unsigned char* palette) const
{
	for (const auto& p : m_retainedPixels)
	{
		const auto* rgb = palette + p.color * 3;
		const float x = float(originX + p.x), y = float(originY + p.y);
		CCommonFunctionGraphic::DrawRectangle(x, y, x, y, rgb[0] / 255.f, rgb[1] / 255.f, rgb[2] / 255.f);
	}
}

void CPlayfieldBorder::Reset()
{
	for (auto& page : m_border)
		for (auto& row : page)
			std::fill_n(row, Width, 0);
}

void CPlayfieldBorder::Blit(CStageResource& res, int frame, int x, int y, int slot, int tint, C2DImage* mask)
{
	auto& page = m_border[frame & 1];
	auto* img = mask ? mask : res.m_patternArray.LoadedImage(slot);
	if (!img) return;
	const int w = img->m_width, h = img->m_height;
	x -= w / 2;
	y -= h / 2;
	const auto& pixels = tint < 0 ? res.PatternIndices(static_cast<unsigned char>(slot)) : img->m_planeBits;
	if (pixels.size() != size_t(w * h)) return;
	for (int row = 0; row < 2 * Lines; row++)
	{
		const int v = (row < Lines ? row - Lines : Height + row - Lines) - y;
		if (v < 0 || v >= h) continue;
		for (int u = std::max(-x, 0); u < std::min(w, Width - x); u++)
		{
			const int c = pixels[(h - 1 - v) * w + u];
			if (tint < 0 ? c != 0xff : c != 0)
				page[row][x + u] = static_cast<unsigned char>(tint < 0 ? c : tint);
		}
	}
}

void CPlayfieldBorder::Draw(int frame, int originX, int originY, const unsigned char* palette) const
{
	const bool up = (frame & 3) <= 1;
	const int top = originY + (up ? Height : -Lines);
	for (int row = 0; row < Lines; row++)
	{
		const auto& pixels = m_border[frame & 1][row + (up ? Lines : 0)];
		for (int x = 0; x < Width;)
		{
			const int left = x;
			const auto color = pixels[x++];
			while (x < Width && pixels[x] == color)
				++x;
			const auto* rgb = palette + color * 3;

			CCommonFunctionGraphic::DrawRectangle(float(originX + left), float(top + row),
			                                      float(originX + x - 1), float(top + row), rgb[0] / 255.f,
			                                      rgb[1] / 255.f, rgb[2] / 255.f);
		}
	}
}

// Advance the presentation state once per logical body. Repeated draws
// while paused, and bodies skipped by the renderer, leave its timing intact.
// TH04 tile/tile.cpp:45-59 and tile/inv.asm. Only the 16x8 halves
// touched by the previous positions on the back page get restored.
void CStage::InvalidateTiles()
{
	const auto pass =
	    m_playfieldPages.BeginFrame(m_curFrame, m_pBackground->m_renderScrollLine,
	                                m_pEnemyBullet->m_noEnemyBullet == 16, !m_pBoss && !m_bInCharaBomb);
	if (!pass.entrance && !pass.zap) return;
	CPlayfieldPages::DirtyTiles tiles{pass.scroll};
	tiles.Mark(m_pChara->m_lastX, m_pChara->m_lastY, 32, 32);
	tiles.Mark(m_pChara->GetOptionX(), m_pChara->GetOptionY(), 64, 16);
	for (const auto& shot : m_pCharaBullet->m_bullets)
		if (shot.flag) tiles.Mark(shot.lastX, shot.lastY, 16, 16);
	for (const auto& e : m_pEnemy->m_enemy)
		if (e.flag) tiles.Mark(e.lastX, e.lastY, 32, 32);
	for (const auto& spark : m_pSparkEffect->m_spark)
		if (spark.flag) tiles.Mark(spark.lastX, spark.lastY, 8, 8);
	for (const auto& item : m_pItem->m_item)
		if (item.flag) tiles.Mark(item.lastX, item.lastY, 16, 16);
	for (const auto& p : m_pPopupNumber->m_numbers)
		if (p.flag) tiles.Mark(p.curX + (p.times2 ? 128 : 0), p.lastY, p.nDigit * 8 + (p.times2 ? 16 : 0), 8);
	if (m_pMidBoss) tiles.Mark(m_pMidBoss->m_lastX, m_pMidBoss->m_lastY, 64, 64);
	// TH04 bullets_gather_inv.asm and MAIN:6924-6956.
	m_pEnemyBullet->VisitEraseBoxes([&](float x, float y, int size) { tiles.Mark(x, y, size, size); });
	if (m_pCharaBullet->m_laserTime >= 32)
	{
		const int height = int(m_pCharaBullet->m_laserY) / 16;
		for (int side : {-1, 1})
			tiles.Mark(m_pCharaBullet->m_laserX + side * 24 * 16, m_pCharaBullet->m_laserY / 2, 8, height);
	}
	if (pass.entrance) m_playfieldPages.EraseEntrance(m_curFrame, tiles);
	// On the first body after a zap, pellet erasure shrinks to 8x8
	// while the back page still contains the final 16x16 zap cel.
	if (!pass.zap) return;
	m_pEnemyBullet->VisitZapRemnants([&](int left, int top, unsigned char pattern) {
		m_playfieldPages.RetainZap(left, top + pass.scroll, m_pBackground->m_scrollLine,
		                           m_pStageRes->PatternIndices(pattern), tiles);
	});
}

void CStage::PrepareEntrance()
{
	const int stage = CGame::GVar().m_playStage;
	if (stage > 1 || m_bInCharaBomb) return;
	int left = 0, top = 0, pattern = -1;
	bool full = false;
	if (stage == 0 && m_pBoss && m_pBoss->m_backgroundPhase == 0 && m_pBoss->m_backgroundFrame < 192)
	{
		// orange_bg_render (MAIN:8606) omits boss invalidation after frame 2.
		full = m_pBoss->m_backgroundFrame <= 2;
		left = (int(m_pBoss->m_curX) >> 4) - 16;
		top = (int(m_pBoss->m_curY) >> 4) - 24;
		pattern = m_pBoss->m_curImage + (m_curFrame & 7) / 4;
	}
	else if (stage == 1 && !m_pBoss)
	{
		// Kurumi's pre-dialogue 64x64 enemy uses a 32x32 erase box.
		for (int i = 0; i < m_pEnemy->m_visibleCount; i++)
		{
			const auto& e = m_pEnemy->m_visible[i];
			auto* image = m_pStageRes->m_patternArray.LoadedImage(e.image);
			if (!image || image->m_width != 64 || image->m_height != 64) continue;
			left = e.x - 16;
			top = e.y - 16;
			pattern = e.image;
			break;
		}
	}
	if (pattern < 0 || pattern > 255) return;
	auto* image = m_pStageRes->m_patternArray.LoadedImage(pattern);
	if (!image) return;
	const int w = image->m_width, h = image->m_height;
	const auto& indices = m_pStageRes->PatternIndices(static_cast<unsigned char>(pattern));
	m_playfieldPages.StampEntrance(m_curFrame, left, top, m_pBackground->m_scrollLine, w, h, full, indices);
}

// The Stage 6 procedural backdrop writes only inside the field. Sprites
// extending behind the stationary TRAM border persist until an EGC shake
// brings them into view. Keep palette indices, including during Bomb tone.
void CBossStage6::UpdateBorder()
{
	if (m_drawBombTiles || m_backgroundPhase < 2 || m_curPhase == 0xff) return;
	auto& res = *m_pStage->m_pStageRes;
	const int frame = m_pStage->GetCurFrameCount();
	const auto draw = [&](int x, int y, int slot, int tint = -1, C2DImage* mask = nullptr)
	{
		if (y >= 16 && y < 352) return;
		m_border.Blit(res, frame, x, y, slot, tint, mask);
	};
	if (m_pStage->m_bInCharaBomb && m_pStage->m_pChara->BombHidesBackground())
	{
		const int color = CGame::GVar().m_playChara == 1 ? 8 : 14;
		m_pStage->m_pChara->VisitBombStars([&](int x, int y) { draw(x, y, 120, color); });
	}
	else
	{
		for (unsigned i = 0; i < m_shapes.size(); i++)
		{
			const auto& sh = m_shapes[i];
			draw(sh.x >> 4, sh.y >> 4, m_bgPattern + (m_bgState == 17 ? i % 3 : 0),
			     m_bgDrawColor);
		}
	}
	if (m_curPhase < 0xfe)
		m_explosions.VisitSprites(
		    [&](int pat, int x, int y)
		    {
			    if (pat != 3) draw(x, y, pat);
		    });
	// MAIN:391-398. Later layers overwrite earlier border pixels too.
	// Preserve shot, gather, spark and bullet order even on a skipped draw.
	m_pStage->m_pCharaBullet->VisitShotSprites(draw);
	m_pStage->m_pGatherEffect->VisitBorderDots(4, 364, [&](int x, int y, float r, float g, float b) {
		for (int c = 0; c < 16; ++c)
		{
			const auto* rgb = res.m_palette + c * 3;
			if (r == rgb[0] / 255.f && g == rgb[1] / 255.f && b == rgb[2] / 255.f)
			{
				draw(x, y, 0, c, res.m_pImgDotBullet);
				break;
			}
		}
	});
	m_pStage->m_pSparkEffect->VisitSparks([&](int x, int y, int cel) {
		draw(x, y, 0, 12, res.m_pImgSpark[cel]);
	});
	m_pStage->m_pEnemyBullet->VisitBorderSprites(draw);
	// MAIN:9807-9812. All white pellets precede all blue shadows.
	for (int color : {15, 9})
	{
		auto* mask = color == 15 ? res.m_pImgDotBullet : res.m_pImgDotBulletShadow;
		m_pStage->m_pEnemyBullet->VisitPellets([&](int x, int y) { draw(x, y, 0, color, mask); });
	}
}

} // namespace th5w
