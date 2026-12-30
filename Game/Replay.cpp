#include ".\replay.h"
#include <stdio.h>
#include <time.h>
#include <cmath>
#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#ifndef __EMSCRIPTEN__
#include <iostream>
#endif
#include "game.h"

namespace th5w{

// Replay paths are UTF-8 at the game/host boundary. Use the same native
// path for opening the file and for the final atomic rename.
static FILE* OpenReplayFile(const std::filesystem::path& path, bool writing)
{
#ifdef _WIN32
    return _wfopen(path.c_str(), writing ? L"wb" : L"rb");
#else
    return fopen(path.c_str(), writing ? "wb" : "rb");
#endif
}

CReplay::CReplay(void)
{
	m_opStage=-1;
	Reset();
}

CReplay::~CReplay(void)
{
}

bool CReplay::Reset()
{
	if (m_opStage!=-1)
		return false;

	m_nInitLife=0;
	m_nInitBomb=0;
	m_playDifficulty=0;
	m_playChara=0;
	m_playShotType=0;
	m_bPracticeMode=false;
 m_turboMode=true;
 m_olderRecording=false;
 m_practiceConfig=practice::Config();
	memset(m_stageFlag,0,sizeof(m_stageFlag));
	memset(m_nCurLife,0,sizeof(m_nCurLife));
	memset(m_nCurBomb,0,sizeof(m_nCurBomb));
	memset(m_curPower,0,sizeof(m_curPower));
	memset(m_powerOverflowLevel,0,sizeof(m_powerOverflowLevel));
	memset(m_curDream,0,sizeof(m_curDream));
	memset(m_curScore,0,sizeof(m_curScore));
	memset(m_totalNPointItem,0,sizeof(m_totalNPointItem));
	memset(m_playerPerformance,0,sizeof(m_playerPerformance));
 memset(m_itemRankProgress,0,sizeof(m_itemRankProgress));
	memset(m_stageScore,0,sizeof(m_stageScore));
	memset(m_randSeed,0,sizeof(m_randSeed));
	for (int i=0;i<7;i++)
        {m_keyState[i].clear();m_touchMotion[i].clear();m_stageCarry[i]=StageCarryState();}

	memset(m_playerName,0,sizeof(m_playerName));

	m_opIdx=0;
	return true;
}

bool CReplay::HasStage(int stage) const
{
 return stage>=0 && stage<7 && m_stageFlag[stage] && !m_keyState[stage].empty();
}

bool CReplay::LoadStage(const char* path,int stage)
{
 return LoadFile(path) && HasStage(stage);
}

bool CReplay::HasRecordedStage() const
{
	for (int i=0;i<7;i++)
		if (HasStage(i))
			return true;
	return false;
}

namespace {
// The RPY version is independent of configuration and quick-state versions.
// Earlier files can imply different movement, bullet pool or stage carry rules.
constexpr int OldStoryReplay = 1;
constexpr int OldPracticeReplay = 2;
constexpr int StoryReplay = 3;
constexpr int PracticeReplay = 4;
constexpr unsigned RankLayout = 4;
constexpr unsigned CarryLayout = 3;

InfoResult ReadReplayHeader(FILE* fp, int& version)
{
	char signature[4];
	unsigned char mod[16];
	if (fread(signature, 1, 4, fp) != 4 || memcmp(signature, "RPY ", 4) ||
	    fread(&version, 4, 1, fp) != 1)
		return InfoRes_InvalidReplay;
	const auto& game = CGame::GVar();
	if (version != OldStoryReplay && version != OldPracticeReplay &&
	    version != StoryReplay && version != PracticeReplay)
		return InfoRes_GameVersionMismatch;
	if (fread(mod, 1, sizeof(mod), fp) != sizeof(mod)) return InfoRes_InvalidReplay;
	return memcmp(mod, game.m_modMD5, sizeof(mod)) ? InfoRes_ModFileMisMatch : InfoRes_ValidReplay;
}

// Older containers may omit whole sections. Decode only the data present,
// keeping reset defaults for missing fields. Never infer alternate physics.
enum class Chunk { None, Rank, Speed, Touch, Shot, Carry };
Chunk ChunkType(const char* tag)
{
	if (!memcmp(tag, "TSH5", 4)) return Chunk::Rank;
	if (!memcmp(tag, "TSP5", 4)) return Chunk::Speed;
	if (!memcmp(tag, "TCH5", 4)) return Chunk::Touch;
	if (!memcmp(tag, "TST4", 4)) return Chunk::Shot;
	if (!memcmp(tag, "TCR4", 4)) return Chunk::Carry;
	return Chunk::None;
}

// TCR4 stores fields in this order. Do not serialize compiler padding.
template<class State, class Transfer>
bool TransferCarry(State& c, Transfer transfer)
{
	static_assert(sizeof(int) == 4 && sizeof(unsigned int) == 4 && sizeof(float) == 4);
	return transfer(c.valid) && transfer(c.bulletTemplateAngle) &&
	       transfer(c.midbossExplodeAngle) && transfer(c.flags) && transfer(c.liveSeed) &&
	       transfer(c.shotHitCounter) && transfer(c.movement) && transfer(c.scoreStep) &&
	       transfer(c.sparkRingOffset) && transfer(c.misses) && transfer(c.bombs) &&
	       transfer(c.itemMissRankProgress) && transfer(c.burstIndex) && transfer(c.pendingLow) &&
	       transfer(c.extendsGained) && transfer(c.bombFrame) && transfer(c.pendingHigh) &&
	       transfer(c.homingX) && transfer(c.homingY) && transfer(c.optionX) && transfer(c.optionY);
}

bool ReadChunks(FILE* fp, CReplay& replay, bool older)
{
	Chunk previous = Chunk::None;
	for (;;)
	{
		const int first = fgetc(fp);
		if (first == EOF) return !ferror(fp) && (older || previous >= Chunk::Shot);
		char tag[4] = {char(first), 0, 0, 0};
		unsigned int version;
		if (fread(tag + 1, 1, 3, fp) != 3 || fread(&version, 4, 1, fp) != 1) return false;
		const Chunk chunk = ChunkType(tag);
		const auto layout = chunk == Chunk::Rank ? RankLayout : chunk == Chunk::Carry ? CarryLayout : 1u;
		if (chunk <= previous || version == 0 || version > layout) return false;
		if (!older && version != layout) return false;
		if (!older && previous == Chunk::None && chunk != Chunk::Rank) return false;
		if (!older && chunk == Chunk::Carry && previous != Chunk::Shot) return false;
		previous = chunk;
		switch (chunk)
		{
		case Chunk::Rank:
			if (version < 3) break; // Early TSH5 carried only a layout number.
			if (fread(replay.m_itemRankProgress, 1, 7, fp) != 7) return false;
			for (auto progress : replay.m_itemRankProgress)
				if (progress >= 32) return false;
			break;
		case Chunk::Speed:
		{
			unsigned int mode;
			if (fread(&mode, 4, 1, fp) != 1 || mode > 1) return false;
			replay.m_turboMode = mode != 0;
			break;
		}
		case Chunk::Touch:
			for (int stage = 0; stage < 7; stage++)
			{
				unsigned int count;
				const auto inputs = replay.m_keyState[stage].size();
				if (fread(&count, 4, 1, fp) != 1 || count > inputs) return false;
				auto& samples = replay.m_touchMotion[stage];
				samples.resize(count);
				unsigned nextFrame = 0;
				for (auto& s : samples)
				{
					if (fread(&s.frame, 4, 1, fp) != 1 || fread(&s.x, 4, 1, fp) != 1 ||
					    fread(&s.y, 4, 1, fp) != 1 || !s.Valid(nextFrame, inputs))
						return false;
					nextFrame = s.frame + 1;
				}
			}
			break;
		case Chunk::Shot:
		{
			unsigned int shot;
			if (fread(&shot, 4, 1, fp) != 1 || shot > 1) return false;
			replay.m_playShotType = int(shot);
			break;
		}
		case Chunk::Carry:
			for (int stage = 0; stage < 7; stage++)
			{
				auto& c = replay.m_stageCarry[stage];
				if (!TransferCarry(c, [fp](auto& field) {
					return fread(&field, sizeof(field), 1, fp) == 1;
				})) return false;
				if (version < 2 && (c.PendingScore() || c.misses || c.bombs)) return false;
				if (version < 3 && (c.burstIndex || c.bombFrame)) return false;
				if (!c.ValidScore(replay.m_curScore[stage]) || c.valid > 1 || !c.ValidCounters() || !std::isfinite(c.homingX) || !std::isfinite(c.homingY) ||
				    !std::isfinite(c.optionX) || !std::isfinite(c.optionY))
					return false;
			}
			break;
		case Chunk::None:
			return false;
		}
	}
}
} // namespace

bool CReplay::TouchSample::Valid(unsigned first, size_t inputs) const
{
	return frame >= first && frame < inputs && std::isfinite(x) && std::isfinite(y) &&
	       std::abs(x) <= 8192 && std::abs(y) <= 8192;
}

bool CReplay::GetRepFileInfo(REPLAY_BRIEF_INFO* pOut, const char *fileName)
{
	// Validate the entire file once. Listing and playback use the same
	// parser, including optional chunks and the original header error codes.
	CReplay parsed;
	pOut->infoRes = parsed.ReadFile(fileName);
	if (pOut->infoRes != InfoRes_ValidReplay) return false;
	memcpy(pOut->playerName, parsed.m_playerName, sizeof(pOut->playerName));
	pOut->saveTime = parsed.m_saveTime;
	pOut->olderRecording = parsed.m_olderRecording;
	pOut->playDifficulty = parsed.m_playDifficulty;
	pOut->playChara = parsed.m_playChara;
	pOut->playShotType = parsed.m_playShotType;
	memcpy(pOut->stageFlag, parsed.m_stageFlag, sizeof(pOut->stageFlag));
	memcpy(pOut->stageScore, parsed.m_stageScore, sizeof(pOut->stageScore));
	return true;
}

bool CReplay::SaveFile(const char *fileName)
{
 if(!fileName||!*fileName)return false;
 if(!HasRecordedStage())return false;
 if(m_practiceConfig.mode&&(!m_bPracticeMode||!m_practiceConfig.Valid(m_playDifficulty)))return false;
	const auto target = std::filesystem::u8path(fileName);
	auto tmpPath = target;
	tmpPath += ".tmp";
	std::error_code ec;
#define FAIL_CLOSE_RETURN(x) if (x) {fclose(fp);std::filesystem::remove(tmpPath, ec);return false;}
	FILE *fp=OpenReplayFile(tmpPath, true);
	if (fp==NULL)
		return false;

	FAIL_CLOSE_RETURN(fwrite("RPY ",1,4,fp)!=4)
	const int replayVersion=m_practiceConfig.mode ? PracticeReplay : StoryReplay;
	FAIL_CLOSE_RETURN(fwrite(&replayVersion,4,1,fp)!=1)
	FAIL_CLOSE_RETURN(fwrite(CGame::GVar().m_modMD5,1,16,fp)!=16)

	FAIL_CLOSE_RETURN(fwrite(&m_playerName,1,8,fp)!=8)
	m_saveTime=(unsigned int)time(NULL);
	FAIL_CLOSE_RETURN(fwrite(&m_saveTime,4,1,fp)!=1)

	FAIL_CLOSE_RETURN(fwrite(&m_nInitLife,4,1,fp)!=1)
	FAIL_CLOSE_RETURN(fwrite(&m_nInitBomb,4,1,fp)!=1)
	FAIL_CLOSE_RETURN(fwrite(&m_playDifficulty,4,1,fp)!=1)
	FAIL_CLOSE_RETURN(fwrite(&m_playChara,4,1,fp)!=1)
	FAIL_CLOSE_RETURN(fwrite(&m_bPracticeMode,1,1,fp)!=1)

	FAIL_CLOSE_RETURN(fwrite(m_stageFlag,1,7,fp)!=7)

	FAIL_CLOSE_RETURN(fwrite(m_nCurLife,4,7,fp)!=7)
	FAIL_CLOSE_RETURN(fwrite(m_nCurBomb,4,7,fp)!=7)
	FAIL_CLOSE_RETURN(fwrite(m_curPower,4,7,fp)!=7)
	FAIL_CLOSE_RETURN(fwrite(m_powerOverflowLevel,4,7,fp)!=7)
	FAIL_CLOSE_RETURN(fwrite(m_curDream,4,7,fp)!=7)
	FAIL_CLOSE_RETURN(fwrite(m_curScore,4,7,fp)!=7)
	FAIL_CLOSE_RETURN(fwrite(m_totalNPointItem,4,7,fp)!=7)
	FAIL_CLOSE_RETURN(fwrite(m_playerPerformance,4,7,fp)!=7)
	FAIL_CLOSE_RETURN(fwrite(m_stageScore,4,7,fp)!=7)

	FAIL_CLOSE_RETURN(fwrite(m_randSeed,4,7,fp)!=7)
	for (int i=0;i<7;i++)
		if (m_stageFlag[i]!=0)
		{
			int nkey=(int)m_keyState[i].size();
			FAIL_CLOSE_RETURN(fwrite(&nkey,4,1,fp)!=1)
			FAIL_CLOSE_RETURN(fwrite(m_keyState[i].data(),2,nkey,fp)!=nkey)
		}
 if(m_practiceConfig.mode){
  const unsigned int version=PracticeLayout;
  const unsigned int size=sizeof(practice::Config);
  FAIL_CLOSE_RETURN(fwrite("TPC5",1,4,fp)!=4)
  FAIL_CLOSE_RETURN(fwrite(&version,4,1,fp)!=1)
  FAIL_CLOSE_RETURN(fwrite(&size,4,1,fp)!=1)
  FAIL_CLOSE_RETURN(fwrite(&m_practiceConfig,1,size,fp)!=size)
 }
 FAIL_CLOSE_RETURN(fwrite("TSH5",1,4,fp)!=4)
 FAIL_CLOSE_RETURN(fwrite(&RankLayout,4,1,fp)!=1)
 FAIL_CLOSE_RETURN(fwrite(m_itemRankProgress,1,7,fp)!=7)
 // Turbo is the default. Slow records its timing explicitly.
 if(!m_turboMode){const unsigned int version=1,mode=0;
  FAIL_CLOSE_RETURN(fwrite("TSP5",1,4,fp)!=4)
  FAIL_CLOSE_RETURN(fwrite(&version,4,1,fp)!=1)
  FAIL_CLOSE_RETURN(fwrite(&mode,4,1,fp)!=1)
 }
 bool touch=false;for(int i=0;i<7;i++)touch=touch||!m_touchMotion[i].empty();
 if(touch){const unsigned int version=1;
  FAIL_CLOSE_RETURN(fwrite("TCH5",1,4,fp)!=4)
  FAIL_CLOSE_RETURN(fwrite(&version,4,1,fp)!=1)
  for(int i=0;i<7;i++){const unsigned int count=m_touchMotion[i].size();
   FAIL_CLOSE_RETURN(fwrite(&count,4,1,fp)!=1)
   for(const auto& s:m_touchMotion[i]){FAIL_CLOSE_RETURN(fwrite(&s.frame,4,1,fp)!=1) FAIL_CLOSE_RETURN(fwrite(&s.x,4,1,fp)!=1) FAIL_CLOSE_RETURN(fwrite(&s.y,4,1,fp)!=1)}
  }
 }
 {const unsigned int version=1,shot=(unsigned int)(m_playShotType&1);
  FAIL_CLOSE_RETURN(fwrite("TST4",1,4,fp)!=4)
  FAIL_CLOSE_RETURN(fwrite(&version,4,1,fp)!=1)
  FAIL_CLOSE_RETURN(fwrite(&shot,4,1,fp)!=1)
 }
 bool hasCarry=false;
 for(int i=0;i<7;i++) if(m_stageCarry[i].valid) hasCarry=true;
 if(hasCarry){
  const unsigned int version=CarryLayout;
  FAIL_CLOSE_RETURN(fwrite("TCR4",1,4,fp)!=4)
  FAIL_CLOSE_RETURN(fwrite(&version,4,1,fp)!=1)
  for(int i=0;i<7;i++){
   const bool written = TransferCarry(m_stageCarry[i], [fp](const auto& field) {
       return fwrite(&field, sizeof(field), 1, fp) == 1;
   });
   FAIL_CLOSE_RETURN(!written)
  }
 }
	const bool flushOk=(fflush(fp)==0);
	const bool closeOk=(fclose(fp)==0);
	if (!flushOk || !closeOk) {
		std::filesystem::remove(tmpPath, ec);
		return false;
	}
	if (std::filesystem::is_directory(target, ec)) {
		std::filesystem::remove(tmpPath, ec);
		return false;
	}
	std::filesystem::rename(tmpPath, target, ec);
	if (ec) {
		std::filesystem::remove(tmpPath, ec);
		return false;
	}
	return true;
#undef FAIL_CLOSE_RETURN
}

bool CReplay::LoadFile(const char* fileName)
{
	return ReadFile(fileName) == InfoRes_ValidReplay;
}

InfoResult CReplay::ReadFile(const char* fileName)
{
 for(int stage=0;stage<7;stage++){m_keyState[stage].clear();m_touchMotion[stage].clear();m_stageCarry[stage]=StageCarryState();}
 m_playShotType=0;
 m_turboMode=true;
 m_olderRecording=false;
 memset(m_itemRankProgress,0,sizeof(m_itemRankProgress));
 m_practiceConfig=practice::Config();
#define FAIL_CLOSE_RETURN(x) if (x) return InfoRes_InvalidReplay;
	std::unique_ptr<FILE, decltype(&fclose)> file(OpenReplayFile(std::filesystem::u8path(fileName), false), &fclose);
	FILE* fp = file.get();
	if (!fp) return InfoRes_FileNotExist;

	int replayVersion;
	const auto header = ReadReplayHeader(fp, replayVersion);
	if (header != InfoRes_ValidReplay) return header;
	m_olderRecording = replayVersion == OldStoryReplay || replayVersion == OldPracticeReplay;

	FAIL_CLOSE_RETURN(fread(&m_playerName,1,8,fp)!=8)
	FAIL_CLOSE_RETURN(fread(&m_saveTime,4,1,fp)!=1)

	FAIL_CLOSE_RETURN(fread(&m_nInitLife,4,1,fp)!=1)
	FAIL_CLOSE_RETURN(fread(&m_nInitBomb,4,1,fp)!=1)
	FAIL_CLOSE_RETURN(fread(&m_playDifficulty,4,1,fp)!=1)
	FAIL_CLOSE_RETURN(fread(&m_playChara,4,1,fp)!=1)
	FAIL_CLOSE_RETURN(fread(&m_bPracticeMode,1,1,fp)!=1)

	FAIL_CLOSE_RETURN(fread(m_stageFlag,1,7,fp)!=7)

	FAIL_CLOSE_RETURN(fread(m_nCurLife,4,7,fp)!=7)
	FAIL_CLOSE_RETURN(fread(m_nCurBomb,4,7,fp)!=7)
	FAIL_CLOSE_RETURN(fread(m_curPower,4,7,fp)!=7)
	FAIL_CLOSE_RETURN(fread(m_powerOverflowLevel,4,7,fp)!=7)
	FAIL_CLOSE_RETURN(fread(m_curDream,4,7,fp)!=7)
	FAIL_CLOSE_RETURN(fread(m_curScore,4,7,fp)!=7)
	FAIL_CLOSE_RETURN(fread(m_totalNPointItem,4,7,fp)!=7)
	FAIL_CLOSE_RETURN(fread(m_playerPerformance,4,7,fp)!=7)
	FAIL_CLOSE_RETURN(fread(m_stageScore,4,7,fp)!=7)

	FAIL_CLOSE_RETURN(fread(m_randSeed,4,7,fp)!=7)
	// RPY-06: validate core metadata symmetrically for both normal and TPC5 replays.
	FAIL_CLOSE_RETURN(m_playDifficulty<0||m_playDifficulty>4||m_playChara<0||m_playChara>3)
	bool anyStage=false;
	for (int i=0;i<7;i++)
	{
		FAIL_CLOSE_RETURN(m_stageFlag[i]>2)
		if (m_stageFlag[i]!=0)
		{
			anyStage=true;
			int nkey;
			FAIL_CLOSE_RETURN(fread(&nkey,4,1,fp)!=1)
			FAIL_CLOSE_RETURN(nkey<=0||nkey>10000000)
            const long dataStart=ftell(fp);fseek(fp,0,SEEK_END);const long bytesLeft=ftell(fp)-dataStart;fseek(fp,dataStart,SEEK_SET);
            FAIL_CLOSE_RETURN(nkey>bytesLeft/2)
			m_keyState[i].resize(nkey);
			FAIL_CLOSE_RETURN(fread(m_keyState[i].data(),2,nkey,fp)!=nkey)
		}
	}
	FAIL_CLOSE_RETURN(!anyStage)
 if(replayVersion==PracticeReplay || replayVersion==OldPracticeReplay){
  char sig[4];unsigned int version=0,size=0;
  FAIL_CLOSE_RETURN(fread(sig,1,4,fp)!=4||memcmp(sig,"TPC5",4)!=0)
  FAIL_CLOSE_RETURN(fread(&version,4,1,fp)!=1 || !version)
  // The two oldest practice layouts are prefixes of today's Config.
  FAIL_CLOSE_RETURN(m_olderRecording ? version>7 : version!=PracticeLayout)
  const auto expected = version==1 ? 14*4 : version==2 ? 18*4 : sizeof(practice::Config);
  FAIL_CLOSE_RETURN(fread(&size,4,1,fp)!=1 || size!=expected)
  FAIL_CLOSE_RETURN(fread(&m_practiceConfig,1,size,fp)!=size)
  if (m_olderRecording && m_practiceConfig.lockRank==1) {
   auto& rank=m_practiceConfig.rank;
   FAIL_CLOSE_RETURN(rank<0 || rank>64)
   rank=std::clamp(rank,practice::Config::RankMin(m_playDifficulty),practice::Config::RankMax(m_playDifficulty));
  }
  FAIL_CLOSE_RETURN(!m_bPracticeMode||m_practiceConfig.mode!=1||!m_practiceConfig.Valid(m_playDifficulty))
  for(int stage=0;stage<7;stage++)FAIL_CLOSE_RETURN((m_stageFlag[stage]!=0)!=(stage==m_practiceConfig.stage))
  FAIL_CLOSE_RETURN((m_practiceConfig.stage==6)!=(m_playDifficulty==4))
 }
	if (!ReadChunks(fp, *this, m_olderRecording)) return InfoRes_InvalidReplay;
 bool started = false;
 for (int stage = 0; stage < 7; ++stage) {
  if (!HasStage(stage)) continue;
  if (!m_olderRecording && started && !m_stageCarry[stage].valid) return InfoRes_InvalidReplay;
  started = true;
 }
	return InfoRes_ValidReplay;
#undef FAIL_CLOSE_RETURN
}

bool CReplay::OpenStage(int stageIdx,bool bRead)
{
	if (stageIdx<0||stageIdx>6)
		return false;
	if (m_opStage!=-1)
		return false;
	if (bRead&&m_stageFlag[stageIdx]==0)
		return false;
	if (bRead==false&&m_stageFlag[stageIdx]!=0)
		return false;

	if (!bRead)
	{
		m_nCurLife[stageIdx]=CGame::GVar().m_nCurLife;
		m_nCurBomb[stageIdx]=CGame::GVar().m_nCurBomb;
		m_curPower[stageIdx]=CGame::GVar().m_curPower;
		m_powerOverflowLevel[stageIdx]=CGame::GVar().m_powerOverflowLevel;
		m_curDream[stageIdx]=CGame::GVar().m_curDream;
		m_curScore[stageIdx]=CGame::GVar().m_curScore;
		m_totalNPointItem[stageIdx]=CGame::GVar().m_totalNPointItem;
		m_playerPerformance[stageIdx]=CGame::GVar().m_playerPerformance;
  m_itemRankProgress[stageIdx]=CGame::GVar().m_itemRankProgress;
		m_stageScore[stageIdx]=CGame::GVar().m_curScore;
		m_randSeed[stageIdx]=CGame::GVar().m_randomSeed[stageIdx];
	}

	m_opStage=stageIdx;
	m_opIdx=0;
	m_bOpRead=bRead;
	return true;
}

bool CReplay::CloseStage(bool bCleared)
{
	if (m_opStage==-1)
		return false;
	if (!m_bOpRead)
	{
		// RPY-04: do not mark a stage with 0 recorded input frames as playable.
		if (!m_keyState[m_opStage].empty())
		{
			m_stageFlag[m_opStage]=bCleared?2:1;
			m_stageScore[m_opStage]=CGame::GVar().m_curScore;
		}
		else
		{
			m_stageFlag[m_opStage]=0;
		}
	}
	m_opStage=-1;
	return true;
}

void CReplay::TouchMotion(float& x,float& y,bool playback){
 if(m_opStage<0||m_opStage>6||m_opIdx<=0){x=y=0;return;}
 const unsigned int frame=m_opIdx-1;auto& samples=m_touchMotion[m_opStage];
 if(playback){x=y=0;auto found=std::lower_bound(samples.begin(),samples.end(),frame,[](const TouchSample& s,unsigned int f){return s.frame<f;});if(found!=samples.end()&&found->frame==frame){x=found->x;y=found->y;}}
 else if(x!=0||y!=0)samples.push_back({frame,x,y});
}

bool CReplay::GetNextData(unsigned short *pOut)
{
	if (m_opStage==-1)
		return false;
	if (!m_bOpRead)
		return false;
	if (m_opIdx>=(int)m_keyState[m_opStage].size())
		return false;
	(*pOut)=m_keyState[m_opStage][m_opIdx];
	m_opIdx++;
	return true;
}

bool CReplay::PutNextdata(unsigned short data)
{
	if (m_opStage==-1)
		return false;
	if (m_bOpRead)
		return false;
	m_keyState[m_opStage].push_back(data);
	m_opIdx++;
	return true;
}

}
