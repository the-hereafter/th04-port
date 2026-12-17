#pragma once
#include "../EnemyBullet/EnemyBullet.h"
#include <stdio.h>

namespace th5w{
#define GATHER_EFFECT_N_RECORD 16

typedef struct strGATHER_EFFECT{
	unsigned char flag;
	float colorR,colorG,colorB;
	float curX;
	float curY;
	float lastX;
	float lastY;
	float velX;
	float velY;
	float radius;
	int nDots;
	float baseAngle;
	float deltaAngle;
	float lastRadius;
	float deltaRadius;
	ENEMY_SHOOT_INFO shootInfo;
}GATHER_EFFECT;

class CStage;

class CGatherEffect
{
friend class CStage;

protected:
	CStage *m_pStage;

protected:
	GATHER_EFFECT m_gather[GATHER_EFFECT_N_RECORD];
	float m_templateColorR,m_templateColorG,m_templateColorB;
public:
	void AddEffect(float ctrX,float ctrY,float initR,float deltaAngle,float colorR,float colorG,float colorB,
				   int nDots,ENEMY_SHOOT_INFO *pShootInfo=NULL,float velX=0.0f,float velY=0.0f);
	void AddEffectTrailed(float ctrX,float ctrY,unsigned char bodyColorIdx,unsigned char headColorIdx,
						  int frameIdx,float initR=1024.0f,float deltaAngle=2.0f,int nDots=8,
						  float velX=0.0f,float velY=0.0f);
	void Initialize();
	void Step();
	static bool Point(const GATHER_EFFECT& effect,int dot,int& x,int& y);
	void Draw();
	// Reject a whole ring before computing the individual dot positions.
	template<class Visit> void VisitBorderDots(int top, int bottom, const Visit& visit) const
	{
		for (const auto& g : m_gather)
		{
			if (g.flag != 1 || (g.curY - g.radius >= top * 16 && g.curY + g.radius < bottom * 16)) continue;
			for (int i = 0; i < g.nDots; ++i)
			{
				int x, y;
				if (Point(g, i, x, y) && (y < top || y >= bottom))
					visit(x, y, g.colorR, g.colorG, g.colorB);
			}
		}
	}
public:
	CGatherEffect(CStage *pStage);
	~CGatherEffect(void);
};

}
