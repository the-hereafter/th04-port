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

namespace th5w {

// Advance the presentation state once per logical body. Repeated draws
// while paused, and bodies skipped by the renderer, leave its timing intact.
// TH04 tile/tile.cpp:45-59 and tile/inv.asm. Only the 16x8 halves
// touched by the previous positions on the back page get restored.
void CStage::InvalidateTiles()
{
	m_retainedPixels.clear();
	auto& page=m_entrancePages[m_curFrame&1];
	const int scroll=m_previousScroll;
	m_previousScroll=m_pBackground->m_renderScrollLine;
	const bool eraseZap=m_zapEnded && !m_pBoss && !m_bInCharaBomb;
	m_zapEnded=m_pEnemyBullet->m_noEnemyBullet==16;
	const bool entrance=page.frame==m_curFrame-2;
	if (!entrance && !eraseZap) return;
	bool dirty[50][24]={};
	const auto erase=[&](float cx,float cy,int w,int h) {
		const int left=(int(cx)>>4)-w/2,top=(int(cy)>>4)-h/2;
		if (top>=368 || top+h<=-16) return;
		const int x0=std::max(0,left>>4),x1=std::min(24,(left+w+15)>>4);
		if (x0>=x1) return;
		for (int y=(top+scroll)&~7;y<top+scroll+h;y+=8)
			std::fill_n(dirty[((y+400)%400)/8]+x0,x1-x0,true);
	};
	erase(m_pChara->m_lastX,m_pChara->m_lastY,32,32);
	erase(m_pChara->GetOptionX(),m_pChara->GetOptionY(),64,16);
	for (const auto& shot:m_pCharaBullet->m_bullets)
		if (shot.flag) erase(shot.lastX,shot.lastY,16,16);
	for (const auto& e:m_pEnemy->m_enemy)
		if (e.flag) erase(e.lastX,e.lastY,32,32);
	for (const auto& spark:m_pSparkEffect->m_spark)
		if (spark.flag) erase(spark.lastX,spark.lastY,8,8);
	for (const auto& item:m_pItem->m_item)
		if (item.flag) erase(item.lastX,item.lastY,16,16);
	for (const auto& p:m_pPopupNumber->m_numbers)
		if (p.flag) erase(p.curX+(p.times2?128:0),p.lastY,p.nDigit*8+(p.times2?16:0),8);
	if (m_pMidBoss) erase(m_pMidBoss->m_lastX,m_pMidBoss->m_lastY,64,64);
	// TH04 bullets_gather_inv.asm and MAIN:6924-6956.
	for (int i=0;i<440;i++) {
		const auto& b=m_pEnemyBullet->m_bullets[i<240 ? i : ENEMY_BULLET_N_RECORD_DOT+i-240];
		if (!b.flag) continue;
		const int size=i<240 && !m_pEnemyBullet->m_drawPelletsAsSprites ? 8 :
			b.bornStageAndGrazeFlag>2 ? 32 : 16;
		erase(b.lastX,b.lastY,size,size);
	}
	if (m_pCharaBullet->m_laserTime>=32) {
		const int height=int(m_pCharaBullet->m_laserY)/16;
		for (int side:{-1,1})
			erase(m_pCharaBullet->m_laserX+side*24*16,m_pCharaBullet->m_laserY/2,8,height);
	}
	const auto erased=[&](int x,int y) {
		return x<0 || x>=384 || dirty[((y+400)%400)/8][x/16];
	};
	if (entrance) {
		for (int y=0;y<page.height;y++) for (int x=0;x<page.width;x++)
			if (erased(page.left+x,page.top+y)) page.pixels[y*page.width+x]=0xff;
	}
	// On the first body after a zap, pellet erasure shrinks to 8x8
	// while the back page still contains the final 16x16 zap cel.
	if (!eraseZap) return;
	for (int i=239;i>=0;--i) {
		const auto& b=m_pEnemyBullet->m_bullets[i];
		if (b.flag!=2 || b.imgIdx!=75) continue;
		const auto& indices=m_pStageRes->PatternIndices(b.imgIdx);
		if (indices.size()!=16*16) continue;
		const int left=(int(b.curX)>>4)-8,top=(int(b.curY)>>4)-8+scroll;
		for (int y=0;y<16;y++) for (int x=0;x<16;x++) {
			const int color=indices[(15-y)*16+x];
			if (color==0xff || erased(left+x,top+y)) continue;
			const int screenY=(top+y-m_pBackground->m_scrollLine+416)%400-16;
			m_retainedPixels.push_back({left+x,screenY,color});
		}
	}
}

void CStage::PrepareEntrance()
{
	const int stage=CGame::GVar().m_playStage;
	if (stage>1 || m_bInCharaBomb) return;
	int left=0,top=0,pattern=-1;
	bool full=false;
	if (stage==0 && m_pBoss && m_pBoss->m_backgroundPhase==0 &&
	    m_pBoss->m_backgroundFrame<192) {
		// orange_bg_render (MAIN:8606) omits boss invalidation after frame 2.
		full=m_pBoss->m_backgroundFrame<=2;
		left=(int(m_pBoss->m_curX)>>4)-16;
		top=(int(m_pBoss->m_curY)>>4)-24;
		pattern=m_pBoss->m_curImage+(m_curFrame&7)/4;
	} else if (stage==1 && !m_pBoss) {
		// Kurumi's pre-dialogue 64x64 enemy uses a 32x32 erase box.
		for (int i=0;i<m_pEnemy->m_visibleCount;i++) {
			const auto& e=m_pEnemy->m_visible[i];
			auto* image=m_pStageRes->m_patternArray.LoadedImage(e.image);
			if (!image || image->m_width!=64 || image->m_height!=64) continue;
			left=e.x-16; top=e.y-16; pattern=e.image;
			break;
		}
	}
	if (pattern<0 || pattern>255) return;
	auto* image=m_pStageRes->m_patternArray.LoadedImage(pattern);
	if (!image) return;
	const int w=image->m_width,h=image->m_height;
	const auto& indices=m_pStageRes->PatternIndices(static_cast<unsigned char>(pattern));
	if (indices.size()!=size_t(w*h)) return;
	auto& page=m_entrancePages[m_curFrame&1];
	const int scroll=m_pBackground->m_scrollLine;
	if (full || page.frame!=m_curFrame-2 || page.left!=left || page.top!=top+scroll ||
	    page.width!=w || page.height!=h) page.pixels.assign(w*h,0xff);
	page.frame=m_curFrame; page.left=left; page.top=top+scroll;
	page.width=w; page.height=h;
	for (int y=0;y<h;y++) for (int x=0;x<w;x++) {
		const int color=indices[(h-1-y)*w+x];
		auto& saved=page.pixels[y*w+x];
		if (color!=0xff) saved=static_cast<unsigned char>(color);
		else if (saved!=0xff) m_retainedPixels.push_back({left+x,top+y,saved});
	}
}

// The Stage 6 procedural backdrop writes only inside the field. Sprites
// extending behind the stationary TRAM border persist until an EGC shake
// brings them into view. Keep palette indices, including during Bomb tone.
void CStage::UpdateYuukaBorder(CBossStage6& boss)
{
	if (boss.m_drawBombTiles || boss.m_backgroundPhase<2 || boss.m_curPhase==0xff) return;
	auto& page=boss.m_border[m_curFrame&1];
	const auto draw=[&](int x,int y,int slot,int tint=-1,C2DImage* mask=nullptr) {
		if (y>=16 && y<352) return;
		auto* img=mask ? mask : m_pStageRes->m_patternArray.LoadedImage(slot);
		if (!img) return;
		const int w=img->m_width,h=img->m_height;
		x-=w/2; y-=h/2;
		const auto& pixels=tint<0 ? m_pStageRes->PatternIndices(static_cast<unsigned char>(slot)) : img->m_planeBits;
		if (pixels.size()!=size_t(w*h)) return;
		for (int row=0;row<8;row++) {
			const int v=(row<4 ? row-4 : 364+row)-y;
			if (v<0 || v>=h) continue;
			for (int u=std::max(-x,0);u<std::min(w,384-x);u++) {
				const int c=pixels[(h-1-v)*w+u];
				if (tint<0 ? c!=0xff : c!=0) page[row][x+u]=static_cast<unsigned char>(tint<0 ? c : tint);
			}
		}
	};
	if (m_bInCharaBomb && m_pChara->BombHidesBackground()) {
		for (const auto& star:m_pChara->m_bombStars)
			draw(star.x>>4,star.y>>4,120,CGame::GVar().m_playChara==1?8:14);
	} else {
		for (unsigned i=0;i<boss.m_shapes.size();i++) {
			const auto& sh=boss.m_shapes[i];
			draw(sh.x>>4,sh.y>>4,boss.m_bgPattern+(boss.m_bgState==17 ? i%3 : 0),boss.m_bgDrawColor);
		}
	}
	if (boss.m_curPhase<0xfe) boss.m_explosions.VisitSprites([&](int pat,int x,int y) {
		if (pat!=3) draw(x,y,pat);
	});
	for (int i=CHARA_BULLET_N_RECORD-1;i>=0;i--) {
		const auto& b=m_pCharaBullet->m_bullets[i];
		const int pat=CCharaBullet::DrawPattern(b);
		if (pat>=0) draw(int(b.curX)>>4,int(b.curY)>>4,pat);
	}
	for (const auto& g:m_pGatherEffect->m_gather) {
		if (g.flag!=1 || (g.curY-g.radius>=64 && g.curY+g.radius<364*16)) continue;
		for (int i=0;i<g.nDots;i++) {
			int x,y;
			if (!CGatherEffect::Point(g,i,x,y) || (y>=4 && y<364)) continue;
			for (int c=0;c<16;c++) {
				const auto* rgb=m_pStageRes->m_palette+c*3;
				if (g.colorR==rgb[0]/255.f && g.colorG==rgb[1]/255.f && g.colorB==rgb[2]/255.f) {
					draw(x,y,0,c,m_pStageRes->m_pImgDotBullet);
					break;
				}
			}
		}
	}
	for (const auto& spark:m_pSparkEffect->m_spark)
		if (spark.flag==1) draw(int(spark.curX)>>4,int(spark.curY)>>4,0,12,m_pStageRes->m_pImgSpark[spark.age%8]);
	for (int i=439;i>=0;i--) {
		if (i<240 && !m_pEnemyBullet->m_drawPelletsAsSprites) break;
		const auto& b=m_pEnemyBullet->m_bullets[i<240 ? i : ENEMY_BULLET_N_RECORD_DOT+i-240];
		if (b.flag==1 && b.bornStageAndGrazeFlag<=3 && b.imgIdx>=20)
			draw(int(b.curX)>>4,int(b.curY)>>4,b.imgIdx);
	}
	// MAIN:9807-9812. All white pellets precede all blue shadows.
	if (!m_pEnemyBullet->m_drawPelletsAsSprites) for (int color:{15,9}) {
		auto* mask=color==15 ? m_pStageRes->m_pImgDotBullet : m_pStageRes->m_pImgDotBulletShadow;
		for (int i=0;i<m_pEnemyBullet->m_pelletRenderCount;i++) {
			const auto& b=m_pEnemyBullet->m_bullets[m_pEnemyBullet->m_pelletRenderSlots[i]];
			draw(int(b.curX)>>4,int(b.curY)>>4,0,color,mask);
		}
	}
}

} // namespace th5w
