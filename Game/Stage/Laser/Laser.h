#pragma once

namespace th5w{

#define TH04_THICKLASER_COUNT 2
#define TH04_TF_FREE 0
#define TH04_TF_LINE 1
#define TH04_TF_GROW 2
#define TH04_TF_STATIC 3
#define TH04_TF_SHRINK 4

typedef struct strTH04_THICK_LASER{
	unsigned char flag;
	float origX, origY;
	int curFlagFrame;
	int lineFrames;
	int staticFrames;
	unsigned char colOutline;
	int radiusMax;
	int radiusCur;
	int radiusSpeed;
}TH04_THICK_LASER;

class CStage;

class CLaser
{
friend class CStage;
friend struct PracticeTests;
protected:
	CStage *m_pStage;
	TH04_THICK_LASER m_th04Laser[TH04_THICKLASER_COUNT];

public:
	void AddTh04ThickLaser(int slot, float origX, float origY, int lineFrames, int staticFrames,
						   unsigned char colOutline, int radiusMax, int radiusSpeed=1);
	void ClearTh04ThickLasers();
	bool IsTh04ThickLaserActive(int slot) const;
	void Initialize();
	void StepTh04ThickLasers();
	void DrawTh04ThickLasers();
public:
	CLaser(CStage *pStage);
	~CLaser(void);
};

}
