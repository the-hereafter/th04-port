#pragma once
#include "../th5DatFile/th5DatFile.h"
#include "../../portable/Audio.hpp"

namespace th5w{

class CCommonFunctionMusicSE
{
public:
	static bool LoadMusicToPMDFromDat(Cth5DatFile *pDatFile,char *musicFileName);
public:
	CCommonFunctionMusicSE(void);
	~CCommonFunctionMusicSE(void);
};

}
