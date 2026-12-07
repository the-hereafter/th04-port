#include ".\globalvariableandstatistics.h"
#include "Original/OriginalFeatures.h"
#include "Practice/Practice.h"
#include <string.h>
#include <time.h>
#include <stdlib.h>
#include <stdio.h>
#include <direct.h>
#include <windows.h>
#include "../gameLib/CommonFunction/CommonFunctionSystem.h"
#if !defined(__EMSCRIPTEN__) && defined(TH04_PORTABLE)
#include "../desktop/desktop_host.hpp"
#endif

namespace th5w{

CGlobalVariableAndStatistics::CGlobalVariableAndStatistics(void)
{
#if defined(__EMSCRIPTEN__)
 strcpy(m_workingPath,"/savesth04/");
#else
 if (!getcwd(m_workingPath,998)) strcpy(m_workingPath,".");
 if (m_workingPath[strlen(m_workingPath)-1]!='\\' && m_workingPath[strlen(m_workingPath)-1]!='/')
  strcat(m_workingPath,"\\");
#endif
	strcpy(m_replaySubDir,"replay");
	memset(m_modMD5,0,sizeof(m_modMD5));
	m_gameVersion=1;
	m_bgmMode=2;
	m_seMode=1;
	m_playChara=0;
	m_playShotType=0;
	m_playStage=0;
	m_playDifficulty=1;
	memset(m_clearFlags,0,sizeof(m_clearFlags));
 m_turboMode=m_runTurboMode=true;
	m_bReplayMode=false;
	m_bCanSaveReplay=false;
	memset(m_practiceUnlocked,0,sizeof(m_practiceUnlocked));
}

CGlobalVariableAndStatistics::~CGlobalVariableAndStatistics(void)
{
}

void CGlobalVariableAndStatistics::LoadProgramConfig()
{
	m_bUseMod=false;
	m_modFileName[0]=0;
	m_textCodePage=932;
	m_bUseSystemFont=false;
	m_fontCharset=134;
	FILE *fp=fopen("config.ini","r");
	if (fp==NULL)
		return;
	char curLine[1000];
	while(fgets(curLine,1000,fp)!=NULL)
	{
		if (strlen(curLine)>0&&curLine[strlen(curLine)-1]=='\n')		//replace trailing '\n' with 0
			curLine[strlen(curLine)-1]=0;

		char *ptr=curLine;

		while(ptr[0]==' ') ptr++;										//remove leading spaces

		if (strlen(ptr)<2)
			continue;

		if (curLine[0]=='/'&&curLine[1]=='/')							//commented line
			continue;

		if (strchr(ptr,'=')==NULL)										//'=' not found
			continue;
		
		char *value=strchr(ptr,'=');
		value[0]=0;														//cut the string to 2 parts

		value++;
		while(value[0]==' ') value++;									//remove leading spaces

		char variable[100];
		sscanf(ptr,"%s",variable);										//sscanf to remove trailing spaces

		if (strcmp(variable,"MOD_FILE")==0)
		{
			m_bUseMod=true;
			sscanf(value,"%s",m_modFileName);
			CCommonFunctionSystem::GetFileMD5(m_modMD5,m_modFileName);
			continue;
		}
		if (strcmp(variable,"CONSOLE_WINDOW")==0)
		{
			int console;
			sscanf(value,"%d",&console);
			if (console!=0)
				CCommonFunctionSystem::CreateConsoleWindow();
			continue;
		}
	}
	fclose(fp);
}

bool CGlobalVariableAndStatistics::ExtraUnlocked(int chara, int shot) const
{
	const int c = chara & 1;
	const int bit = 1 << (shot & 1);
	for (int d = 1; d <= 3; d++) // Normal, Hard, Lunatic (Easy does NOT unlock Extra in TH04)
	{
		if (m_clearFlags[c][d] & bit) return true;
	}
	return m_bExtraPlayable[c * 2 + (shot & 1)];
}

int CGlobalVariableAndStatistics::DreamScoreUnit() const
{
	static const int kDreamTable[8] = {0, 100, 200, 400, 600, 800, 1000, 1280};
	int d = m_curDream;
	if (d < 0) d = 0;
	if (d > 7) d = 7;
	return kDreamTable[d];
}

void CGlobalVariableAndStatistics::LoadConfig()
{
	m_nInitLife=3;
	m_nInitBomb=2;
	m_initDifficulty=1;
	m_bgmMode=2;
	m_seMode=1;
 m_turboMode=true;

	memset(m_defaultHighScoreName,0,sizeof(m_defaultHighScoreName));
	memset(m_defaultReplayName,0,sizeof(m_defaultReplayName));

	memset(m_bClear,0,sizeof(m_bClear));

	// Import native 10-byte TH04 MIKO.CFG if present in game directory
#if !defined(__EMSCRIPTEN__) && defined(TH04_PORTABLE)
	if (FILE *mfp = static_cast<FILE*>(th04_desktop::OpenAssetFile("MIKO.CFG", "rb")))
	{
		unsigned char buf[10];
		if (fread(buf, 1, 10, mfp) == 10)
		{
			unsigned char sum = 0;
			for (int i = 0; i < 6; i++) sum = (unsigned char)(sum + buf[i]);
			if (sum == buf[9])
			{
				if (buf[0] <= 3) m_initDifficulty = buf[0];
				if (buf[1] >= 1 && buf[1] <= 6) m_nInitLife = buf[1];
				if (buf[2] <= 2) m_nInitBomb = buf[2];
				if (buf[3] <= 2) m_bgmMode = buf[3];
				if (buf[4] <= 2) m_seMode = buf[4];
				m_turboMode = (buf[5] != 0);
			}
		}
		fclose(mfp);
	}
#endif

	FILE *fp=fopen(TH05_SAVE("th04_game.cfg"),"rb");
	if (fp==NULL)
		return;
	fseek(fp,0,SEEK_END);
	if (ftell(fp)<52)
	{
		fclose(fp);
		return;
	}
	fseek(fp,0,SEEK_SET);
	fread(&m_nInitLife,sizeof(int),1,fp);
	fread(&m_nInitBomb,sizeof(int),1,fp);
	fread(&m_initDifficulty,sizeof(int),1,fp);
	if (m_nInitLife<1||m_nInitLife>6) m_nInitLife=3;
	if (m_nInitBomb<0||m_nInitBomb>2) m_nInitBomb=2;
	if (m_initDifficulty<0||m_initDifficulty>3) m_initDifficulty=1;
	fread(&m_bClear,1,20,fp);
	fread(m_defaultHighScoreName,1,10,fp);
	fread(m_defaultReplayName,1,10,fp);
 unsigned char speed[9];fseek(fp,92,SEEK_SET);
 if(fread(speed,1,9,fp)==9&&!memcmp(speed,"TH4SPD1",8)&&speed[8]<=1)m_turboMode=speed[8]!=0;
 unsigned char aud[10];
 if(fread(aud,1,10,fp)==10&&!memcmp(aud,"TH4AUD1",8)&&aud[8]<=2&&aud[9]<=2){m_bgmMode=aud[8];m_seMode=aud[9];}
	fclose(fp);
}

void CGlobalVariableAndStatistics::SaveConfig()
{
	FILE *fp=fopen(TH05_SAVE("th04_game.cfg"),"wb");
	if (fp==NULL)
		return;
	fwrite(&m_nInitLife,sizeof(int),1,fp);
	fwrite(&m_nInitBomb,sizeof(int),1,fp);
	fwrite(&m_initDifficulty,sizeof(int),1,fp);
	fwrite(&m_bClear,1,20,fp);
	fwrite(m_defaultHighScoreName,1,10,fp);
	fwrite(m_defaultReplayName,1,10,fp);
	fwrite("TH4PRC1",1,8,fp);
	fwrite(m_modMD5,1,16,fp);
	fwrite(m_practiceUnlocked,1,16,fp);
 fwrite("TH4SPD1",1,8,fp);const unsigned char turbo=m_turboMode?1:0;fwrite(&turbo,1,1,fp);
 fwrite("TH4AUD1",1,8,fp);const unsigned char aud[2]={(unsigned char)m_bgmMode,(unsigned char)m_seMode};fwrite(aud,1,2,fp);
	fclose(fp);
}

bool CGlobalVariableAndStatistics::PracticeStageUnlocked(int stage) const
{
 const int style = PlayStyleIndex();
 return stage>=0 && stage<6 && style>=0 && style<4 &&
  m_playDifficulty>=0 && m_playDifficulty<4 &&
  (m_practiceUnlocked[style][m_playDifficulty] & (1<<stage))!=0;
}
void CGlobalVariableAndStatistics::LoadPracticeProgress()
{
 memset(m_practiceUnlocked,0,sizeof(m_practiceUnlocked));
 // Existing full-game clears are also evidence of completing all six stages.
 for(int c=0;c<4;c++) for(int d=0;d<4;d++)
  if(m_bClear[c][d]) m_practiceUnlocked[c][d]=63;
 // The extension follows the unchanged 52-byte native configuration prefix.
 FILE* f=fopen(TH05_SAVE("th04_game.cfg"),"rb");
 unsigned char embedded[40];
 if(f) {
  fseek(f,52,SEEK_SET);const size_t n=fread(embedded,1,40,f);fclose(f);
  if(n==40 && !memcmp(embedded,"TH4PRC1",8) && !memcmp(embedded+8,m_modMD5,16)) {
   bool valid=true;for(int i=0;i<16;i++)if(embedded[24+i]>63)valid=false;
   if(valid)for(int c=0;c<4;c++)for(int d=0;d<4;d++)m_practiceUnlocked[c][d]|=embedded[24+c*4+d];
  }
 }
 // Read the earlier sidecar only as an import; all new writes go to th04_game.cfg.
 f=fopen(TH05_SAVE("practice-progress.dat"),"rb"); if(!f) return;
 unsigned char data[40]; const size_t count=fread(data,1,sizeof(data),f);
 const int extra=fgetc(f); fclose(f);
 if(count!=sizeof(data)||extra!=EOF||memcmp(data,"TH4PRC1",8)||memcmp(data+8,m_modMD5,16)) return;
 for(int i=0;i<16;i++) if(data[24+i]>63) return;
 for(int c=0;c<4;c++) for(int d=0;d<4;d++) m_practiceUnlocked[c][d]|=data[24+c*4+d];
}
void CGlobalVariableAndStatistics::SavePracticeProgress()
{
 SaveConfig();
}
void CGlobalVariableAndStatistics::OnStageEnter()
{
 const int style = PlayStyleIndex();
 if(original::DemoActive() || m_bReplayMode || m_bPracticeMode || practice::Assisted() || m_playDifficulty<0 || m_playDifficulty>=4 ||
  style<0 || style>=4 || m_playStage<0 || m_playStage>=6) return;
 for(int i=0;i<practice::ToolCount;i++) if(practice::Enabled(practice::Tool(i))) return;
 m_practiceUnlocked[style][m_playDifficulty]|=1<<m_playStage;
 SavePracticeProgress();
}

void CGlobalVariableAndStatistics::OnClear()
{
	if (original::DemoActive() || m_bReplayMode || practice::Assisted() || m_bPracticeMode || m_nContinueUsed!=0) return;
	const int style = PlayStyleIndex();
	m_bClear[style][m_playDifficulty]=true;
	if (m_playDifficulty>=0 && m_playDifficulty<5)
		m_clearFlags[m_playChara & 1][m_playDifficulty] |= (unsigned char)(1 << (m_playShotType & 1));
	for (int i=0;i<4;i++)
		for (int j=1;j<4;j++)
			if (m_bClear[i][j])
				m_bExtraPlayable[i]=true;
}

void CGlobalVariableAndStatistics::Initialize()
{
	LoadProgramConfig();
	LoadConfig();
	LoadPracticeProgress();

	memset(m_bExtraPlayable,0,sizeof(m_bExtraPlayable));
	for (int i=0;i<4;i++)
		for (int j=1;j<4;j++)
			if (m_bClear[i][j])
				m_bExtraPlayable[i]=true;

	LoadHighScore();
}

void CGlobalVariableAndStatistics::LoadHighScore()
{
	memset(m_clearFlags, 0, sizeof(m_clearFlags));
	for (int i=0;i<4;i++)
		for (int j=0;j<5;j++)
			for (int k=0;k<10;k++)
			{
				memset(m_highScoreName[i][j][k], 0x02, 8);
				m_highScoreName[i][j][k][8]=0;
				m_highScoreName[i][j][k][9]=0;
				m_highScore[i][j][k]=(10-k)*10000;
				m_highScoreFlag[i][j][k]=(unsigned char)(j==4 ? 1 : (k<5 ? 5-k : 1));
			}

	// Decode native TH04 GENSOU.SCR (1960 bytes = 2 chars x 5 ranks x 196 bytes)
#if !defined(__EMSCRIPTEN__) && defined(TH04_PORTABLE)
	if (FILE *sfp = static_cast<FILE*>(th04_desktop::OpenAssetFile("GENSOU.SCR", "rb")))
	{
		unsigned char raw[1960];
		if (fread(raw, 1, 1960, sfp) == 1960)
		{
			for (int ch = 0; ch < 2; ch++)
			{
				for (int rk = 0; rk < 5; rk++)
				{
					const unsigned char *rec = raw + (ch * 5 + rk) * 196;
					const unsigned char key1 = rec[0];
					const unsigned char key2 = rec[1];
					const unsigned short expectedSum = (unsigned short)(rec[2] | (rec[3] << 8));
					unsigned char dec[192];
					unsigned short sum = 0;
					for (int b = 0; b < 192; b++)
					{
						unsigned char v;
						if (b < 191)
						{
							unsigned char nxt = rec[4 + b + 1];
							unsigned char ror3 = (unsigned char)((nxt >> 3) | (nxt << 5));
							v = (unsigned char)(rec[4 + b] + key1 + (ror3 ^ key2));
						}
						else
						{
							v = (unsigned char)(rec[4 + b] + key1);
						}
						dec[b] = v;
						sum = (unsigned short)(sum + v);
					}
					if (sum == expectedSum)
					{
						for (int r = 0; r < 10; r++)
						{
							memcpy(m_highScoreName[ch][rk][r], dec + r * 9, 9);
							m_highScoreName[ch][rk][r][9] = 0;
							// Score digits at dec + 90 + r*8, LSD first, gaiji base 0xA0
							int scoreVal = 0;
							int mul = 1;
							for (int d = 0; d < 8; d++)
							{
								unsigned char g = dec[90 + r * 8 + d];
								int digit = (g >= 0xA0 && g <= 0xA9) ? (g - 0xA0) : 0;
								scoreVal += digit * mul;
								mul *= 10;
							}
							// GENSOU.SCR stores all 8 visible digits; th04-port stores score in 10-point units
							m_highScore[ch][rk][r] = scoreVal / 10;
							m_highScoreFlag[ch][rk][r] = dec[172 + r];
						}
						m_clearFlags[ch][rk] = dec[170];
						if (rk >= 1 && rk <= 3)
						{
							if (dec[170] & 1) m_bExtraPlayable[ch * 2 + 0] = true;
							if (dec[170] & 2) m_bExtraPlayable[ch * 2 + 1] = true;
						}
					}
				}
			}
		}
		fclose(sfp);
	}
#endif

	// Overlay persisted port high scores from th04_score.dat if present
	if (FILE *fp = fopen(TH05_SAVE("th04_score.dat"), "rb"))
	{
		unsigned char names[2][5][10][10];
		int scores[2][5][10];
		unsigned char flags[2][5][10];
		bool ok = true;
		for (int i = 0; i < 2 && ok; i++)
			for (int j = 0; j < 5 && ok; j++)
				for (int k = 0; k < 10 && ok; k++)
				{
					if (fread(names[i][j][k], 1, 10, fp) != 10 ||
						fread(&scores[i][j][k], 4, 1, fp) != 1 ||
						fread(&flags[i][j][k], 1, 1, fp) != 1)
						ok = false;
				}
		fclose(fp);
		if (ok)
		{
			for (int i = 0; i < 2; i++)
				for (int j = 0; j < 5; j++)
					for (int k = 0; k < 10; k++)
					{
						memcpy(m_highScoreName[i][j][k], names[i][j][k], 10);
						m_highScoreName[i][j][k][9] = 0;
						m_highScore[i][j][k] = scores[i][j][k];
						m_highScoreFlag[i][j][k] = flags[i][j][k];
					}
		}
	}
}

void CGlobalVariableAndStatistics::SaveHighScore()
{
	FILE *fp=fopen(TH05_SAVE("th04_score.dat"),"wb");
	if (fp==NULL)
		return;
	for (int i=0;i<2;i++)
		for (int j=0;j<5;j++)
			for (int k=0;k<10;k++)
			{
				fwrite(m_highScoreName[i][j][k],1,10,fp);
				fwrite(&m_highScore[i][j][k],4,1,fp);
				fwrite(&m_highScoreFlag[i][j][k],1,1,fp);
			}
	fclose(fp);
}

void CGlobalVariableAndStatistics::OnBeginGame()
{
	practice::ResetRun();
 m_extendsGained=0;
 m_itemMissRankProgress=0;
 m_runTurboMode=m_bReplayMode?m_replay.m_turboMode:m_turboMode;
	//for replay mode
	if (m_bReplayMode)
	{
  m_practiceConfig=m_replay.m_practiceConfig;
		for (int i=0;i<7;i++)
			m_randomSeed[i]=m_replay.m_randSeed[i];
		m_curPower=m_replay.m_curPower[m_playStage];
		m_powerOverflowLevel=m_replay.m_powerOverflowLevel[m_playStage];
		m_curDream=m_replay.m_curDream[m_playStage];
		m_nCurLife=m_replay.m_nCurLife[m_playStage];
		m_nCurBomb=m_replay.m_nCurBomb[m_playStage];
		m_nLifeOnContinue=m_replay.m_nInitLife;
		m_nBombOnMiss=m_replay.m_nInitBomb;
		m_curScore=m_replay.m_curScore[m_playStage];
		m_totalNPointItem=m_replay.m_totalNPointItem[m_playStage];
		m_playerPerformance=m_replay.m_playerPerformance[m_playStage];
  m_itemRankProgress=m_replay.m_itemRankProgress[m_playStage];
		m_bPracticeMode=m_replay.m_bPracticeMode;
		m_playDifficulty=m_replay.m_playDifficulty;
		m_playChara=m_replay.m_playChara & 1;
		m_playShotType=m_replay.m_playShotType & 1;
		m_bCanSaveReplay=false;
		m_nContinueLimit=0;				//although not required, we set it here to avoid bug in replay.
										//which may cause game over in unexpected places
	}
	else
	{
		if(!m_bPracticeMode)m_practiceConfig=practice::Config();
		m_replay.Reset();
  m_replay.m_turboMode=m_runTurboMode;
		srand((unsigned int)time(NULL));
		for (int i=0;i<7;i++)
			m_randomSeed[i]=static_cast<unsigned int>(std::rand())*32768u+static_cast<unsigned int>(std::rand());
		m_replay.m_nInitLife=m_nInitLife;
		m_replay.m_nInitBomb=m_nInitBomb;
		m_replay.m_playDifficulty=m_playDifficulty;
		m_replay.m_playChara=m_playChara & 1;
		m_replay.m_playShotType=m_playShotType & 1;
		m_replay.m_bPracticeMode=m_bPracticeMode;
		m_curPower=1;
		m_powerOverflowLevel=0;
		m_curDream=0; // TH04 Dream count: 0..7
		m_nCurLife=m_nInitLife;
		m_nCurBomb=m_nInitBomb;
		m_nLifeOnContinue=m_nInitLife;
		m_nBombOnMiss=m_nInitBomb;
		m_nContinueLimit=3;
		if (m_playDifficulty==4)
		{
			m_nCurLife=3;
			m_nCurBomb=2; // TH04 Extra starts with 3 lives / 2 bombs
			m_nContinueLimit=0;
		}
		m_curScore=0;
		m_totalNPointItem=0;
		int initP[]={16,16,20,22,16};
		m_playerPerformance=initP[m_playDifficulty];
  m_itemRankProgress=0;
		if (m_bPracticeMode)
		{
			m_curPower=128;
			m_curDream=7;
			m_nCurLife=9; // Eight spare lives; the native HUD displays life - 1.
			m_nCurBomb=8;
			m_nBombOnMiss=8;
			m_replay.m_nInitLife=9;
			m_replay.m_nInitBomb=8;
			m_nContinueLimit=0;
		}
		m_bCanSaveReplay=true;
	}

	m_curNGraze=0;
	static const int kPerfMin[5]={4,11,20,22,16};
	static const int kPerfMax[5]={16,24,32,34,20};
	m_playerPerformanceLowerBound=kPerfMin[m_playDifficulty];
	m_playerPerformanceUpperBound=kPerfMax[m_playDifficulty];

 if(m_bPracticeMode&&m_practiceConfig.mode){
  if(!m_bReplayMode){
   m_practiceConfig.Clamp(m_playDifficulty);
   const auto& p=m_practiceConfig;
   m_nCurLife=p.lives+1;m_nCurBomb=p.bombs;m_curScore=p.score/10;
   m_curPower=p.power;m_curDream=p.dream;m_totalNPointItem=p.totalPoints;m_playerPerformance=p.rank;
   m_replay.m_practiceConfig=p;m_replay.m_nInitLife=p.lives+1;m_replay.m_nInitBomb=p.bombs;
   practice::MarkAssisted();
  }
  m_curNGraze=m_practiceConfig.graze;
  m_nBombOnMiss=m_practiceConfig.bombs;
  if(m_practiceConfig.lockRank)m_playerPerformanceLowerBound=m_playerPerformanceUpperBound=m_practiceConfig.rank;
 }
	m_curHighScore=m_highScore[m_playChara & 1][m_playDifficulty][0];
	m_nContinueUsed=0;
 original::BeginRun();

	int pScore[]={5120,5120,5120,5120,5120};
	m_pointItemMaxScore=pScore[m_playDifficulty];
	int grazeBonus[]={100,250,400,500,2560}; // TH04 per-rank graze score units
	m_grazeBonus=grazeBonus[m_playDifficulty];

}


}













