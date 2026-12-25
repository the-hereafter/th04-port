#ifdef TH04_DETAIL_AUDIT
#include "DetailAudit.h"
#endif
#include "Stage.h"
#include "../Game.h"
#include "Background/Background.h"
#include "Boss/BossStage1.h"
#include "Boss/BossStage2.h"
#include "Boss/BossStage3.h"
#include "Boss/BossStage4.h"
#include "Boss/BossStage5.h"
#include "Boss/BossStage6.h"
#include "Boss/BossStageEx.h"
#include "Chara/Chara.h"
#include "CharaBullet/CharaBullet.h"
#include "Circle/Circle.h"
#include "Enemy/Enemy.h"
#include "EnemyBullet/EnemyBullet.h"
#include "Item/Item.h"
#include "Laser/Laser.h"
#include "MidBoss/MidBossStage4.h"
#include "SparkEffect/SparkEffect.h"
#include "Summary/Summary.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace th5w
{
#ifdef TH04_DETAIL_AUDIT
// Keep the numeric palette and layer IDs stable for tools/audit/detail_compare.py.
void CStage::Audit(AuditPoint point) const
{
	switch (point)
	{
	case AuditPoint::BeginFrame:
		if (original::TraceReplayActive() && original::TraceDumpActive()) detail_audit::begin(m_curFrame);
		detail_audit::palette(1, int(m_curScrFade), m_pStageRes->m_palette);
		break;
	case AuditPoint::BeforeBoss:
		detail_audit::palette(2, int(m_curScrFade), m_pStageRes->m_palette);
		break;
	case AuditPoint::AfterBoss:
		detail_audit::palette(3, int(m_curScrFade), m_pStageRes->m_palette);
		break;
	case AuditPoint::BeforeBomb:
		detail_audit::palette(4, int(m_curScrFade), m_pStageRes->m_palette);
		break;
	case AuditPoint::AfterForegroundTone:
		detail_audit::palette(5, int(m_curScrFade), m_pStageRes->m_palette);
		if (detail_audit::output)
		{
			for (int i = 0; i < TH04_THICKLASER_COUNT; ++i)
			{
				const auto& l = m_pLaser->m_th04Laser[i];
				if (l.flag)
					detail_audit::emit(2, i, l.flag, l.origX, l.origY, l.curFlagFrame, l.lineFrames,
					                   l.staticFrames, l.colOutline, l.radiusMax, l.radiusCur, l.radiusSpeed);
			}
			if (m_pBoss && CGame::GVar().m_playStage == 5)
			{
				const auto* boss = static_cast<const CBossStage6*>(m_pBoss);
				detail_audit::emit(3, boss->m_bgState, boss->m_bgClock, boss->m_bgPattern, boss->m_bgSpeed,
				                   boss->m_checkerDrawOffset, boss->m_bgDrawColor, boss->m_backgroundPhase,
				                   boss->m_backgroundFrame);
				for (const auto& s : boss->m_shapes)
					detail_audit::emit(4, s.x, s.y, s.angle & 255, s.speed & 255);
			}
		}
		break;
	case AuditPoint::BeginDraw:
		detail_audit::drawBegin(m_pStageRes->m_patternArray);
		break;
	case AuditPoint::Bomb:
		detail_audit::layer = 2;
		break;
	case AuditPoint::Boss:
		detail_audit::layer = 3;
		break;
	case AuditPoint::ThickLasers:
		detail_audit::layer = 4;
		break;
	case AuditPoint::PostLaser:
		detail_audit::layer = 5;
		break;
	case AuditPoint::Enemies:
		detail_audit::layer = 6;
		break;
	case AuditPoint::Player:
		detail_audit::layer = 7;
		break;
	case AuditPoint::SpecialBullets:
		detail_audit::layer = 8;
		break;
	case AuditPoint::Effects:
		detail_audit::layer = 9;
		break;
	case AuditPoint::EnemyBullets:
		detail_audit::layer = 10;
		break;
	case AuditPoint::EndDraw:
		if (m_pStageRes->m_holdDialoguePalette)
			detail_audit::palette(9, int(m_curScrFade), m_pStageRes->DisplayPalette());
		detail_audit::palette(8, int(m_curScrFade), m_pStageRes->m_palette);
		detail_audit::end();
		break;
	}
}
#endif

void CStage::ApplyTraceStart()
{
	const auto& t = original::Trace();
	if (t.stage > 0 && !t.demo && t.carried.find("shot_hit_counter") == t.carried.end())
		fprintf(stderr,
		        "[trace] WARNING: shot-hit spark cycle (native byte_25980) is absent from this trace; "
		        "standalone carried-stage replay starts it at zero. Exact RNG parity cannot be certified.\n");
	m_bLogo = false;
	m_pChara->m_curX = m_pChara->m_lastX = float(t.px);
	m_pChara->m_curY = m_pChara->m_lastY = float(t.py);
	m_pChara->m_bMiss = t.hit != 0;
	m_pChara->m_invulnerableTimeLeft = t.invinc;
	// Recorder respawn is the movement/control countdown; miss_time is the death animation.
	m_pChara->m_cannotControlTimeLeft = t.respawn;
	m_drawScore = t.score / 10;
	m_curScore = m_drawScore + t.pendingScore;
	m_drawScoreDelta = 0;
	m_nContinueUsed = t.continues;
	m_nCurLife = t.lives;
	m_nCurBomb = t.bombs;
	// Explicit independent starts can carry a non-default Extra credit.
	if (!t.demo)
	{
		m_nLifeOnContinue = t.creditLives;
		m_nBombOnMiss = t.creditBombs;
	}
	if (t.carried.count("option_x") && t.carried.count("option_y"))
		m_pChara->SetCarriedOptionPos(float(t.carried.at("option_x")), float(t.carried.at("option_y")));
	m_playerPerformance = t.playperf;
	auto restore = [&](const char* key, int& target)
	{
		auto it = t.carried.find(key);
		if (it != t.carried.end()) target = it->second;
	};
	restore("playperf_min", m_playerPerformanceLowerBound);
	restore("playperf_max", m_playerPerformanceUpperBound);
	restore("score_delta_frame", m_drawScoreDelta);
	restore("stage_point_items", m_curNPointItem);
	restore("stage_graze", m_curNGraze);
	restore("dream", m_curDream);
	m_dreamScore = (m_curDream >= 0 && m_curDream <= 7) ? kDreamScoreTable[m_curDream] : 0;
	restore("dream_score", m_dreamScore);
	restore("item_playperf_raise", m_itemRankProgress);
	restore("item_playperf_lower", m_itemMissRankProgress);
	restore("power_overflow", m_powerOverflowLevel);
	int shotHit = 0;
	if (t.carried.find("shot_hit_counter") != t.carried.end())
	{
		restore("shot_hit_counter", shotHit);
		m_pCharaBullet->m_originalHitCounter = static_cast<unsigned char>(shotHit);
	}
	restore("miss_time", m_pChara->m_nextLifeComeTimeLeft);
	restore("bomb_frame", m_pChara->m_bombTimer);
	int bombing = 0;
	restore("bombing", bombing);
	m_bInCharaBomb = bombing != 0;
	m_bInCharaBombForItem = m_bInCharaBomb && m_pChara->m_bombTimer < 176;
	int angle = original::Demo().bulletTemplateAngle;
	restore("bullet_template_angle", angle);
	m_pEnemyBullet->SetTemplateAngle(static_cast<unsigned char>(angle));
	int direction = 0;
	restore("player_input_prev", direction);
	m_pChara->m_originalLastDirection = static_cast<unsigned short>(direction);
	CGame::GVar().m_runTurboMode = t.turbo != 0;
	if (t.residentTurbo >= 0) CGame::GVar().m_turboMode = t.residentTurbo != 0;
	// Undo only the 96 post-item-cycle IRand calls. Recover session-only state
	// without refilling or advancing the captured ring/LCG a second time.
	uint32_t seed = t.seed;
	for (int i = 0; i < 96; ++i)
		seed = (seed - 1u) * 0x2925141du;
	m_pEnemy->m_enemyDropTableIdx = int((seed >> 16) & 15);
	restore("item_drop_cycle", m_pEnemy->m_enemyDropTableIdx);
	original::Demo().itemDropIndex = static_cast<unsigned char>(m_pEnemy->m_enemyDropTableIdx);
	for (int i = 0; i < 96; ++i)
	{
		seed = seed * 0x015a4e35u + 1u;
		m_pSparkEffect->m_spark[i].angle = float((seed >> 16) & 255);
	}
	// All supplied live snapshots are below 8M points. The first extend was
	// already consumed when their starting score is >=3M, not earned anew.
	if (t.score < 8000000) m_extendsGained = t.score >= 3000000 ? 1 : 0;
	restore("extends_gained", m_extendsGained);
	original::RestoreTraceRng();
	DumpTrace(true);
}

void CStage::DumpTrace(bool initial) const
{
	if (QuickState::Restoring() || (!original::TraceDumpActive() && !original::LiveMirrorActive())) return;
	const auto& rng = original::Demo();
	const auto& stats = original::Stats();
	const bool replay = original::TraceReplayActive();
	const auto input = (!initial && replay) ? original::TraceFrameInput(m_curFrame) : original::TraceInput();
	const int key = initial ? 0 : (m_curGameKeyState & ~64);
	const int shift = initial ? 0 : ((m_curGameKeyState & 64) ? 1 : 0);
	char line[4096];
	snprintf(
	    line, sizeof(line),
	    "{\"type\":\"%s\",\"demo\":%d,\"stage\":%d,\"frame\":%d,\"key_det\":%d,\"shift\":%d,\"score\":%d,"
	    "\"score_delta\":%d,\"lcg_seed\":%u,\"ring_p\":%u,\"ring_crc32\":%u,\"px\":%d,\"py\":%d,\"power\":%d,"
	    "\"lives\":%d,\"bombs\":%d,\"misses\":%u,\"bombs_used\":%u,\"playperf\":%d,\"hit\":%d,\"invinc\":%d,"
	    "\"respawn\":%d,\"mb\":%d,\"boss\":%d,\"sum\":%d,\"cont\":%d,\"continues\":%d,\"interpolated\":%s,"
	    "\"trace_rng_active\":%s,\"initial_playperf_known\":%s,\"initial_turbo_known\":%s}",
	    initial ? "stage_init" : "frame", original::DemoActive() ? rng.number : 0, CGame::GVar().m_playStage,
	    initial ? 0 : m_curFrame, key, shift, m_drawScore * 10 + m_nContinueUsed, m_curScore - m_drawScore,
	    rng.seed, unsigned(rng.ringIndex), original::TraceRingCrc(), int(m_pChara->GetCurX()),
	    int(m_pChara->GetCurY()), m_pChara->GetPower(), m_nCurLife, m_nCurBomb, unsigned(stats.misses),
	    unsigned(stats.bombs), m_playerPerformance, int(m_pChara->m_bMiss), m_pChara->m_invulnerableTimeLeft,
	    m_pChara->m_cannotControlTimeLeft, m_pMidBoss ? m_pMidBoss->m_curPhase : -1,
	    m_pBoss ? m_pBoss->m_curPhase : -1, int(m_pSummary->m_bRunning), int(m_bContinueScr), m_nContinueUsed,
	    input.interpolated ? "true" : "false", original::traceRngActive ? "true" : "false",
	    (!replay || original::Trace().playperfKnown) ? "true" : "false",
	    (!replay || original::Trace().turboKnown) ? "true" : "false");
	const int dreamScore = m_dreamScore;
	const int optX = m_pChara->HasValidOptionPos() ? int(m_pChara->GetOptionX()) : 0;
	const int optY = m_pChara->HasValidOptionPos() ? int(m_pChara->GetOptionY()) : 0;
	const int scrollActive = int(!(m_bInCharaBomb && m_pChara->BombHidesBackground()));
	const int s0 = m_nContinueUsed;
	const int s1 = m_drawScore % 10;
	const int s2 = (m_drawScore / 10) % 10;
	const int s3 = (m_drawScore / 100) % 10;
	const int s4 = (m_drawScore / 1000) % 10;
	const int s5 = (m_drawScore / 10000) % 10;
	const int s6 = (m_drawScore / 100000) % 10;
	const int s7 = m_drawScore / 1000000;
	const size_t end = strlen(line) - 1; // Extend the existing v1 object, preserving all keys.
	snprintf(line + end, sizeof(line) - end,
	         ",\"schema_version\":2,\"rank\":%d,\"turbo_mode\":%d,\"resident_turbo_mode\":%d,\"playperf_"
	         "min\":%d,\"playperf_max\":%d,\"score_delta_frame\":%d,\"extends_gained\":%d,\"stage_point_"
	         "items\":%d,\"stage_graze\":%d,\"dream\":%d,\"dream_score\":%d,\"item_playperf_raise\":%d,"
	         "\"item_playperf_lower\":%d,\"bullet_template_angle\":%u,\"item_drop_cycle\":%d,\"miss_time\":%"
	         "d,\"bombing\":%d,\"bomb_frame\":%d,\"shot_hit_counter\":%u,\"power_overflow\":%d,\"input_key_"
	         "det\":%d,\"input_shift\":%d,\"input_source\":\"port_consumed\",\"input_missing\":%s,"
	         "\"options_x\":%d,\"options_y\":%d,\"std_frames\":%u,\"total_frames\":%u,\"slow_frames\":%u,"
	         "\"slowdown\":%d,\"scroll_active\":%d,\"shot_level\":%d,"
	         "\"score0\":%d,\"score1\":%d,\"score2\":%d,\"score3\":%d,\"score4\":%d,\"score5\":%d,"
	         "\"score6\":%d,\"score7\":%d}",
	         CGame::GVar().m_playDifficulty, int(CGame::GVar().m_runTurboMode),
	         int(CGame::GVar().m_turboMode), m_playerPerformanceLowerBound, m_playerPerformanceUpperBound,
	         m_drawScoreDelta, m_extendsGained, m_curNPointItem, m_curNGraze, m_curDream, dreamScore,
	         m_itemRankProgress, m_itemMissRankProgress, unsigned(rng.bulletTemplateAngle),
	         m_pEnemy->m_enemyDropTableIdx, m_pChara->m_nextLifeComeTimeLeft, int(m_bInCharaBomb),
	         m_pChara->m_bombTimer, unsigned(m_pCharaBullet->m_originalHitCounter), m_powerOverflowLevel, key,
	         shift, input.interpolated ? "true" : "false",
	         optX, optY, unsigned(stats.stdFrames), unsigned(stats.frames), unsigned(stats.slowFrames),
	         original::FrameDelay(), scrollActive, m_pChara->m_powerLevel,
	         s0, s1, s2, s3, s4, s5, s6, s7);
	// Optional audit snapshots use TH04 slot numbers even though the host
	// reserves a larger gap between the pellet and sprite pools.
	static const bool auditObjects = std::getenv("TH04_AUDIT_OBJECTS") != nullptr;
	if (auditObjects && original::TraceDumpActive() && m_pEnemyBullet)
	{
		std::string row(line);
		row.pop_back();
		AppendObjectTrace(row);
		original::WriteTraceLine(row.c_str());
	}
	else
	{
		original::WriteTraceLine(line);
	}
	if (original::LiveMirrorActive() && !initial)
	{
		std::string state(line);
		state.replace(state.find("\"frame\""), 7, "\"mirror_state\"");
		state.insert(state.size() - 1, ",\"segment\":" + std::to_string(original::Trace().segment));
		fputs(state.c_str(), stdout);
		fputc('\n', stdout);
		fflush(stdout);
	}
}

// Match the recorder's field order and numeric conventions byte for byte.
// The object lists are optional and never constructed during normal play.
void CStage::AppendObjectTrace(std::string& row) const
{
	row += ",\"bullets\":[";
	bool first = true;
	for (int slot = 0; slot < CEnemyBullet::NativeCount; ++slot)
	{
		const auto& b = m_pEnemyBullet->NativeBullet(slot);
		if (!b.flag) continue;
		char entry[256];
		snprintf(entry, sizeof(entry), "%s[%d,%d,%d,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%d,%d,%d]",
		         first ? "" : ",", slot, b.flag, b.age, b.curX, b.curY, b.velX, b.velY, b.curSpeed,
		         b.curAngle, b.bornStageAndGrazeFlag, b.dieStageAndMoveType, b.imgIdx);
		row += entry;
		first = false;
	}
	row += "],\"sparks\":[";
	first = true;
	for (int slot = 0; slot < SPARK_EFFECT_N_RECORD; ++slot)
	{
		const auto& s = m_pSparkEffect->m_spark[slot];
		if (!s.flag) continue;
		char entry[192];
		snprintf(entry, sizeof(entry), "%s[%d,%d,%d,%.9g,%.9g,%.9g,%.9g]", first ? "" : ",", slot, s.flag,
		         s.age, s.curX, s.curY, s.velX, s.velY);
		row += entry;
		first = false;
	}
	row += "],\"enemies\":[";
	first = true;
	for (int slot = 0; slot < ENEMY_N_RECORD; ++slot)
	{
		const auto& e = m_pEnemy->m_enemy[slot];
		if (!e.flag) continue;
		char entry[256];
		snprintf(entry, sizeof(entry), "%s[%d,%d,%d,%.9g,%.9g,%.9g,%.9g,%d,%d,%d,%d]", first ? "" : ",", slot,
		         e.flag, e.age, e.curX, e.curY, e.velX, e.velY, e.life, e.accumulator, e.loopCounter,
		         e.autoShootTimer);
		row += entry;
		first = false;
	}
	row += "],\"shots\":[";
	first = true;
	char extra[256];
	for (int slot = 0; slot < CHARA_BULLET_N_RECORD; ++slot)
	{
		const auto& o = m_pCharaBullet->m_bullets[slot];
		if (!o.flag) continue;
		snprintf(extra, sizeof(extra), "%s[%d,%d,%d,%.9g,%.9g,%.9g,%.9g,%d,%d]", first ? "" : ",", slot,
		         o.flag, o.age, o.curX, o.curY, o.velX, o.velY, o.imgIdx, o.damage);
		row += extra;
		first = false;
	}
	if (m_pCharaBullet->m_tailUsed) {
		row += "],\"shot_tail\":[";
		for (int i=0;i<m_pCharaBullet->m_tailUsed;++i) {
			const auto& o=m_pCharaBullet->m_tail[i];
			snprintf(extra,sizeof(extra),"%s[%d,%.9g,%.9g,%.9g,%.9g,%d,%d]",
			         i ? "," : "",i,o.curX,o.curY,o.velX,o.velY,o.imgIdx,o.damage);
			row += extra;
		}
	}
	row += "],\"items\":[";
	first = true;
	for (int slot = 0; slot < ITEM_N_RECORD; ++slot)
	{
		const auto& o = m_pItem->m_item[slot];
		if (!o.flag) continue;
		snprintf(extra, sizeof(extra), "%s[%d,%d,%.9g,%.9g,%.9g,%.9g,%d,%d,%d]", first ? "" : ",", slot,
		         o.flag, o.curX, o.curY, o.velX, o.velY, o.itemType, o.imgIdx, int(o.bLastFrameInBomb));
		row += extra;
		first = false;
	}
	row += "],\"midboss\":[";
	if (m_pMidBoss &&
	    !(CGame::GVar().m_playStage == 3 && static_cast<const CMidBossStage4*>(m_pMidBoss)->Dormant()))
	{
		const auto& m = *m_pMidBoss;
		snprintf(extra, sizeof(extra), "[0,%d,%d,%.9g,%.9g,%.9g,%.9g,%d]", m.m_curPhase, m.m_curPhaseFrame,
		         m.m_curX, m.m_curY, m.m_velX, m.m_velY, m.m_curHP);
		row += extra;
	}
	row += "],\"circles\":[";
	first = true;
	for (int slot = 0; slot < CIRCLE_N_RECORD; slot++)
	{
		const auto& o = m_pCircle->m_circle[slot];
		if (!o.flag) continue;
		snprintf(extra, sizeof(extra), "%s[%d,%d,%d,%d,%d,%d,%d]", first ? "" : ",", slot, o.flag, o.age,
		         int(o.ctrX) / 16 * 16, int(o.ctrY) / 16 * 16, int(o.radius) / 16, int(o.deltaRadius) / 16);
		row += extra;
		first = false;
	}
	row += "],\"boss_state\":[";
	if (m_pBoss)
	{
		const auto& boss = *m_pBoss;
		snprintf(extra, sizeof(extra), "[0,%d,%d,%.9g,%.9g,%.9g,%.9g,%d,%d,%d]", boss.m_curPhase,
		         boss.m_curPhaseFrame, boss.m_curX, boss.m_curY, boss.m_velX, boss.m_velY, boss.m_curHP,
		         boss.m_curImage, boss.m_curPhaseEndHP);
		row += extra;
	}
	row += "],\"enemy_lasers\":[";
	first = true;
	for (int slot = 0; slot < TH04_THICKLASER_COUNT; ++slot)
	{
		const auto& l = m_pLaser->m_th04Laser[slot];
		if (!l.flag) continue;
		snprintf(extra, sizeof(extra), "%s[%d,%d,%.9g,%.9g,%d,%d,%d,%d,%d,%d,%d]", first ? "" : ",", slot,
		         l.flag, l.origX, l.origY, l.curFlagFrame, l.lineFrames, l.staticFrames, l.colOutline,
		         l.radiusMax, l.radiusCur, l.radiusSpeed);
		row += extra;
		first = false;
	}
	row += "],\"boss_private\":{";
	AppendBossTrace(row);
	snprintf(extra, sizeof(extra), "},\"stage_exit\":%d,\"chase_crosses\":[", m_bQuit ? int(m_quitCode) : 0);
	row += extra;
	const auto* yuuka =
	    (m_pBoss && CGame::GVar().m_playStage == 5) ? static_cast<const CBossStage6*>(m_pBoss) : nullptr;
	if (yuuka)
	{
		first = true;
		for (size_t slot = 0; slot < yuuka->m_crosses.size(); ++slot)
		{
			const auto& c = yuuka->m_crosses[slot];
			if (c.hp <= 0 && c.deathFrame < 0) continue;
			const int flag = c.deathFrame >= 0 ? 16 + c.deathFrame : 1;
			snprintf(extra, sizeof(extra), "%s[%d,%d,%d,%.9g,%.9g,%d,%d]", first ? "" : ",", int(slot), flag,
			         c.angle, c.x, c.y, c.age, c.hp);
			row += extra;
			first = false;
		}
	}
	row += "],\"safety_circle\":[";
	if (yuuka && yuuka->m_safety.state != CBossStage6::SafetyCircle::Free)
	{
		const auto& c = yuuka->m_safety;
		snprintf(extra, sizeof(extra), "[0,%d,%d,%d,%d,%d,%d,%d]", int(c.state), c.x, c.y, c.frame, c.radius,
		         c.ring, c.color);
		row += extra;
	}
	row += "],\"shot_laser\":[";
	if (m_pCharaBullet->m_laserTime)
	{
		const auto& l = *m_pCharaBullet;
		snprintf(extra, sizeof(extra), "[0,%d,%d,%.9g,%.9g,%d]", l.m_laserStyle, l.m_laserTime, l.m_laserX,
		         l.m_laserY, l.m_ringCycle);
		row += extra;
	}
	snprintf(extra, sizeof(extra),
	         "],\"next_stage\":%d,\"scroll_line\":%d,\"scroll_speed\":%d,\"scroll_fraction\":%d,\"scroll_"
	         "delta\":%d}",
	         int(m_bQuit && m_quitCode == STAGE_END_CLEAR), m_pBackground->m_scrollLine,
	         m_pBackground->m_curSpeed, int(m_pBackground->m_scrollFraction),
	         m_pBackground->m_curDeltaPixel * 16);
	row += extra;
}

void CStage::AppendBossTrace(std::string& row) const
{
	char extra[256];
	// Raw counters only. The offline decoder assigns TH04 byte aliases by phase.

	if (m_pBoss)
	{
		const auto field = [&](const char* name, int value)
		{
			if (row.back() != '{') row += ',';
			snprintf(extra, sizeof(extra), "\"%s\":%d", name, value);
			row += extra;
		};
		field("mode", m_pBoss->m_curMode);
		field("turns", m_pBoss->m_nModeChange);
		switch (CGame::GVar().m_playStage)
		{
		case 0:
		{
			const auto& b = *static_cast<const CBossStage1*>(m_pBoss);
			field("lastMode", b.m_lastMode);
			field("bossAngle", b.m_bossAngle);
			field("phaseState", b.m_phaseState);
			break;
		}
		case 1:
		{
			const auto& b = *static_cast<const CBossStage2*>(m_pBoss);
			field("orbitAngle", b.m_orbitAngle);
			field("turnParity", b.m_turnParity);
			field("rightAngle", b.m_rightAngle);
			field("leftAngle", b.m_leftAngle);
			field("stackCount", b.m_stackCount);
			field("spreadInterval", b.m_spreadInterval);
			break;
		}
		case 2:
		{
			const auto& b = *static_cast<const CBossStage3*>(m_pBoss);
			field("tier", b.m_tier);
			field("moveFrame", b.m_moveFrame);
			field("moveAngle", b.m_moveAngle);
			break;
		}
		case 3:
		{
			const auto& b = *static_cast<const CBossStage4*>(m_pBoss);
			field("reimu", b.m_reimu);
			field("bitsAlive", b.m_bitsAlive);
			field("previousBits", b.m_previousBits);
			field("bitSpin", b.m_bitSpin);
			field("hpDrops", b.m_hpDrops);
			field("reflectTick", b.m_reflectTick);
			field("subpattern", b.m_subpattern);
			break;
		}
		case 4:
		{
			const auto& b = *static_cast<const CBossStage5*>(m_pBoss);
			field("warp", b.m_warp);
			field("laserRadius", b.m_laserRadius);
			field("pelletAngle", b.m_pelletAngle);
			break;
		}
		case 5:
		{
			const auto& b = *static_cast<const CBossStage6*>(m_pBoss);
			field("laserRadius", b.m_laserRadius);
			field("spinRing", b.m_spinRing);
			field("flyPath", b.m_flyPath);
			field("clone", b.m_clone);
			field("animFrame", b.m_animFrame);
			break;
		}
		case 6:
		{
			const auto& b = *static_cast<const CBossStageEx*>(m_pBoss);
			field("gengetsu", b.m_gengetsu);
			field("bombGuard", b.m_bombGuard);
			field("lane", b.m_lane);
			field("clusterAngle", b.m_clusterAngle);
			field("clusterOffset", b.m_clusterOffset);
			field("waveAmplitude", b.m_waveAmplitude);
			break;
		}
		}
	}
}
} // namespace th5w
