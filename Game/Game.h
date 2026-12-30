#pragma once
#include "Original/OriginalFeatures.h"
#include "../portable/Window.hpp"
#include "../portable/Input.hpp"
#include "../portable/Audio.hpp"
#include "../gameLib/th5DatFile/th5DatFile.h"

#include "Scheme.h"
#include "SchemeSwitcher.h"

#include "GlobalVariableAndStatistics.h"

namespace th5w{

class CGame
{
friend struct PracticeTests;
public:
	static CGame *s_pCurGame;
	__forceinline static CGlobalVariableAndStatistics& GVar() {return s_pCurGame->m_globalVar;}

	int m_windowWidth,m_windowHeight;
	RECT m_playArea;

	CScheme *m_pCurScheme;

	int m_curSchemeID;

public:
	CGameWindow m_gameWindow;
	CKeyInputDI m_input;
	CSoundEffect m_soundEffect;

	Cth5DatFile m_th5Dat1;
	Cth5DatFile m_th5Dat2;
	Cth5DatFile m_modDat;

	CGlobalVariableAndStatistics m_globalVar;

public:
	float m_fpsLimit;
	double m_fps;

protected:
	bool Initialize();
	void LoadModConfig();
public:
	Cth5DatFile* FindResource(const char *fileName);
public:
	void Run();

public:
	void OnDeactivate();
	void OnActivate();
	void OnGameEnd();

public:
	CGame(void);
	~CGame(void);
};

}