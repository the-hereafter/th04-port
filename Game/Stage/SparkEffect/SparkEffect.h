#pragma once

namespace th5w{

#define SPARK_EFFECT_N_RECORD 96

typedef struct strSPARK_EFFECT{
	unsigned char flag;
	unsigned char age;
	float curX,curY;
	float lastX,lastY;
	float velX,velY;
	float angle;
}SPARK_EFFECT;

class CStage;

class CSparkEffect
{
friend class CStage;

protected:
	float m_clipXLow,m_clipXHigh,m_clipYLow,m_clipYHigh;

protected:
	CStage *m_pStage;

protected:
	SPARK_EFFECT m_spark[SPARK_EFFECT_N_RECORD];
 int m_nativeRingOffset;

public:
	void AddEffect(float origX,float origY,float baseSpeed,int nTrail,bool isExplode);
	void Initialize();
	void Step();
	void Draw();
	template<class Visit> void VisitSparks(const Visit& visit) const
	{
		for (const auto& spark : m_spark)
			if (spark.flag == 1) visit(int(spark.curX) >> 4, int(spark.curY) >> 4, spark.age % 8);
	}

public:
	CSparkEffect(CStage *pStage);
	~CSparkEffect(void);
};

}
