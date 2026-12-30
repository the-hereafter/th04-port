#pragma once
#include "../../portable/Graphics.hpp"

namespace th5w{

class CPC98Font
{
protected:
	static bool s_bFontLoaded;
	static GLuint s_fontTex;

	static int ConvertCharToTexXY(float *outX,float *outY,unsigned char *str);

public:
	static GLuint LoadAuxiliaryAtlas(const char* path,bool simplifiedChinese=false);
	static bool DrawStringFromAtlas(GLuint atlas,char* text,int count,int x,int y,float r,float g,float b,float alpha=1);
	static bool LoadAnex86BMP(const char *fileName,bool simplifiedChinese=false);
	static bool DrawString(char *str,int nChar,int drawX,int drawY,float colorR,float colorG,float colorB,
						   float fadeInScale=1.0,bool coordIsUpperLeft=true,float glyphScale=1.f);	//the string must be in Shift-JIS code
	static void FinalizeCache();
public:
	CPC98Font(void);
	~CPC98Font(void);
};

}
