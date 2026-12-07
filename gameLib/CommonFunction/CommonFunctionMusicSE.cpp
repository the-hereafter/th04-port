#include ".\commonfunctionmusicse.h"
#include "../../Game/Game.h"
#include <stdio.h>
#include <string.h>

namespace th5w{

CCommonFunctionMusicSE::CCommonFunctionMusicSE(void)
{
}

CCommonFunctionMusicSE::~CCommonFunctionMusicSE(void)
{
}

bool CCommonFunctionMusicSE::LoadMusicToPMDFromDat(Cth5DatFile *pDatFile,char *musicFileName)
{
	if (!musicFileName || !musicFileName[0])
		return false;

	// Strip optional extension (.M2/.M/.M86/.M26) to build stem, then try preferred TH04 FM mode first.
	char stem[64];
	strncpy(stem, musicFileName, sizeof(stem) - 1);
	stem[sizeof(stem) - 1] = 0;
	char *dot = strrchr(stem, '.');
	if (dot) *dot = 0;

	const int bgmMode = CGame::s_pCurGame ? CGame::GVar().m_bgmMode : 2;
	if (bgmMode == 0)
	{
		th5w::CPMDPlayer::UnloadPMDData();
		return true;
	}

	const char *extOrder[2] = { bgmMode == 1 ? ".M26" : ".M86", bgmMode == 1 ? ".M86" : ".M26" };
	char candidates[3][80];
	snprintf(candidates[0], sizeof(candidates[0]), "%s%s", stem, extOrder[0]);
	snprintf(candidates[1], sizeof(candidates[1]), "%s%s", stem, extOrder[1]);
	strncpy(candidates[2], musicFileName, sizeof(candidates[2]) - 1);
	candidates[2][sizeof(candidates[2]) - 1] = 0;

	Cth5DatFile *packs[3] = {
		pDatFile,
		CGame::s_pCurGame ? &CGame::s_pCurGame->m_th5Dat1 : NULL,
		CGame::s_pCurGame ? &CGame::s_pCurGame->m_th5Dat2 : NULL
	};

	for (int p = 0; p < 3; p++)
	{
		if (!packs[p]) continue;
		for (int c = 0; c < 3; c++)
		{
			int musicFileIdx = packs[p]->GetChildFileIndex(candidates[c]);
			if (musicFileIdx >= 0)
			{
				return th5w::CPMDPlayer::LoadPMDData(
					packs[p]->GetChildFileContentPointer(musicFileIdx),
					packs[p]->GetChildFileLength(musicFileIdx));
			}
		}
	}
	return false;
}

}
