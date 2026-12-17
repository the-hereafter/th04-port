#include "BossCommon.h"
#include "../Stage.h"
#include "../Background/Background.h"
#include "../PopupNumber/PopupNumber.h"
#include "../../Game.h"
#include "../../Practice/Practice.h"
#include "../../../gameLib/Graphic/Th5ExtFont.h"
#include <algorithm>

namespace th5w::th04boss {
namespace {
constexpr int P = 16;
}

// ReC98 th04/main/boss/boss.cpp:44-112. TH04 has no lethal boss-body
// collision. Keep the phase clock at each caller: invulnerable passes
// also advance it, and some attacks already incremented it before testing.
int HitDamage(CStage& stage, float x, float y, float halfWidth, float halfHeight, int sound)
{
	const int damage = stage.GetDamageFromChara(x, y, halfWidth, halfHeight, true);
	if (damage != 0) stage.RequestSound(sound);
	return damage;
}

void ShowDefeatNumbers(CPopupNumber& popups, const unsigned char* palette, float x, float y, int count)
{
	// ReC98 th04/main/midboss/defeat.cpp:12-41. Consume X before Y
	// for each popup. Only X is clamped to the visible field.
	const auto* rgb = palette + 11 * 3;
	for (int i = 0; i < count; ++i) {
		const float drawX = std::clamp(x - 64 * P + float(original::Random() % 2048), 0.f, 384.f * P);
		const float drawY = y - 64 * P + float(original::Random() % 2048);
		popups.AddNumber(drawX, drawY, 1280 * 10, rgb[0] / 255.f, rgb[1] / 255.f, rgb[2] / 255.f);
	}
}

void DrawBackdrop(CStageResource& res, CBackground& background, int left, int top,
                  int imageY, float red, float blue, int dissolveFrame)
{
	auto* image = res.m_spriteArray.GetImagePtr(16);
	if (dissolveFrame < 0) {
		// Native color 0 fills outside the CDG: split above/below for Kurumi,
		// and below the CDG for Elly. The CDG itself is a no-alpha put.
		res.ClearPlayArea(red, 0, blue);
		if (image) image->Draw(float(left), float(top + imageY), 1, 1, true);
		return;
	}
	background.Draw();
	const auto* mask = res.m_pStageBB ? res.m_pStageBB->GetMaskPtr(std::min(15, dissolveFrame / 2)) : nullptr;
	if (!mask) return;

	// tiles_bb_invalidate_raw restores the old stage tiles for 0 bits. Draw
	// only the 1 bits, including the portion of the CDG inside each tile.
	const auto visible = [&](int x, int y) { return (mask[y * 4 + x / 8] & (0x80 >> (x % 8))) != 0; };
	const int bottom = CGame::s_pCurGame->m_gameWindow.m_height - top;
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
	glColor3f(red, 0, blue);
	glBegin(GL_QUADS);
	for (int y = 0; y < 23; ++y)
		for (int x = 0; x < 24; ++x)
			if (visible(x, y)) quad(x * 16, y * 16, (x + 1) * 16, (y + 1) * 16);
	glEnd();
	if (image && image->GetTexID()) {
		// C2DImage uploads a power-of-two texture with bottom-up rows.
		int w = 1, h = 1;
		while (w < image->m_width) w <<= 1;
		while (h < image->m_height) h <<= 1;
		const int imageBottom = imageY + image->m_height;
		const auto vertex = [&](int x, int y) {
			glTexCoord2d(double(x) / w, double(imageBottom - y) / h);
			glVertex2f(float(left + x), float(bottom - y));
		};
		glEnable(GL_TEXTURE_2D);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glBindTexture(GL_TEXTURE_2D, image->GetTexID());
		glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
		glColor4f(1, 1, 1, 1);
		glBegin(GL_QUADS);
		for (int y = 0; y < 23; ++y) {
			const int y0 = std::max(y * 16, imageY), y1 = std::min((y + 1) * 16, imageBottom);
			if (y0 >= y1) continue;
			for (int x = 0; x < 24; ++x) {
				const int x0 = x * 16, x1 = std::min(x0 + 16, image->m_width);
				if (!visible(x, y) || x0 >= x1) continue;
				vertex(x0, y0); vertex(x0, y1); vertex(x1, y1); vertex(x1, y0);
			}
		}
		glEnd();
	}
	glPopMatrix();
	glMatrixMode(GL_PROJECTION);
	glPopMatrix();
}

void DrawPattern(CStageResource& res, int pat, float x, float y, bool hit)
{
	if (auto* image = res.m_patternArray.LoadedImage(pat)) {
		// The ASM passes screen (boss.x, boss.y - 16). Remove the
		// PC-98 playfield origin (32,16) before the centered adapter.
		// Every super put (including super_large_put and the 48x48
		// PAT_EXPLOSION_BIG put) keeps that same top-left anchor, so the
		// offset must not depend on the cel size.
		x += (image->m_width / 2 - 32) * P;
		y += (image->m_height / 2 - 32) * P;
		if (hit) res.DrawStageObjectImageWhiteMask(image, x, y);
		else res.DrawStageObjectImage(image, x, y);
	}
}

namespace {
constexpr int GaugeX = 448, GaugeY = 184;

template<class DrawMarkers>
void DrawBar(CStageResource& res, int drawn, DrawMarkers markers)
{
	if (drawn <= 0 || practice::Options().eosdBar || practice::Options().ringBar) return;
	constexpr float colors[][3] = {{1, 0, 0}, {1, 0, 1}, {0, 1, 1}, {1, 1, 0}, {1, 1, 1}};
	const auto& c = colors[drawn / 32];
	res.DrawGauge(drawn, 128, GaugeX, GaugeY, c[0], c[1], c[2]);
	markers();
	unsigned char enemy[] = {0xea, 0xeb, 0xec, 0};
	CTh5ExtFont::DrawExtString(enemy, 100, 488, 168, 1, 1, 0);
}
}

void DrawActorGauge(CStageResource& res, int drawn, int hp, int fullHP, bool midboss)
{
	DrawBar(res, drawn, [&] {
		res.DrawHPPhaseMarkers(hp, fullHP, GaugeX, GaugeY, midboss);
	});
}

void DrawGauge(CStageResource& res, int hp, int fullHP, const int* gates, int gateCount)
{
	const int drawn = std::min(hp, 128);
	DrawBar(res, drawn, [&] {
		if (!practice::Options().hpPhaseMarkers) return;
		for (int i = 0; i < gateCount; ++i) {
			const int px = gates[i] * 128 / fullHP;
			if (px < drawn)
				CCommonFunctionGraphic::DrawRectangle(GaugeX + px, GaugeY + 4, GaugeX + px, GaugeY + 11, 0, 0, 0);
		}
	});
}

void Explosions::DrawMidboss(CStageResource& res, int frame, int pat, float cx, float cy, int baseAngle)
{
	// ReC98 th04_main.asm:7985-8046 (midboss_defeat_render): sixteen
	// PAT_ENEMY_KILL cels, expanding one pixel/body up to 48 pixels, then
	// rotating one angle unit/body via persistent angle_23212 (passed in baseAngle).
	const int radius = std::min(frame, 48) * P;
	const int angle = baseAngle & 255;
	for (int i = 0; i < 16; ++i) {
		const float x = cx + original::math::X(angle + i * 16, radius);
		const float y = cy + original::math::Y(angle + i * 16, radius);
		if (x > -16 * P && x < 400 * P && y > -16 * P && y < 384 * P)
			DrawPattern(res, pat, float(((int(x) >> 4) + 16) * P),
				float(((int(y) >> 4) + 16) * P), false);
	}
}

void Explosions::AddSmall(int type, float x, float y)
{
	m_small[m_small[0].age >= 32 ? 0 : 1] = {0, type, x, y};
}

void Explosions::AddBig(int type, float x, float y)
{
	m_big = {0, type, x, y};
}

void Explosions::Step()
{
	for (auto& ring : m_small) if (ring.age < 32) ++ring.age;
	if (m_big.age < 32) ++m_big.age;
}

void Explosions::ApplyBigTone(int& tone) const
{
	// th04/main/boss/explode.cpp:143-157. Only the live ring writes
	// PaletteTone. Its lifetime is shorter than the defeat animation.
	if (m_big.age >= 32) return;
	const int f = m_big.age + 1;
	tone = f < 8 && (f & 1) ? 150 :
		(f >= 8 && f < 16 ? 196 - f * 6 : 100);
}

void Explosions::Draw(CStageResource& res) const
{
	VisitSprites([&](int pat,int x,int y) {
		if (pat==3) DrawPattern(res,pat,float(x*P),float(y*P),false);
		else if (auto* image=res.m_patternArray.GetImagePtr(pat))
			res.DrawStageObjectImage(image,float(x*P),float(y*P));
	});
}

void Explosions::VisitSprites(const std::function<void(int,int,int)>& put) const
{
	// ReC98 th04/main/boss/explode.cpp:85-88,133-139 & th02/main/playfld.hpp:110-134
	const auto draw = [&](const Ring& ring, int count, int pat) {
		if (ring.age >= 32) return;
		const int rx = 8 + ring.age * (ring.type == 3 ? 13 : ring.type == 4 ? 7 : 11) * P;
		const int ry = 8 + ring.age * (ring.type == 3 ? 7 : ring.type == 4 ? 13 : 11) * P;
		const int tilt = ring.type == 1 ? 32 : ring.type == 2 ? -32 : 0;
		for (int a = 0; a < 256; a += 256 / count) {
			// Use the same whole-pixel center for clipping and the blit.
			const int x = (int(ring.x) + original::math::X(a, rx)) >> 4;
			const int y = (int(ring.y) + original::math::Y(a + tilt, ry)) >> 4;
			if (pat == 3) {
				const int left = x, top = y - 16;
				if (left < 0 || left > 384 || top < 0 || top > 336) continue;
				put(pat,x,y);
			} else {
				const int left = x + 32 - 8, top = y + 16 - 8;
				if (left <= 16 || left >= 416 || top <= 0 || top >= 384) continue;
				put(pat,x,y);
			}
		}
	};
	for (const auto& ring : m_small) draw(ring, 64, 68);
	draw(m_big, 16, 3);
}
}

// Kurumi: stage2_setup, kurumi_18A79..kurumi_update and kurumi_*_render. // namespace th5w::th04boss
