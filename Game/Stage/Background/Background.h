#pragma once
#include <vector>

namespace th5w{

class CStage;
class C2DImage;

class CBackground
{
friend class CStage;
friend struct PracticeTests;

protected:
	CStage *m_pStage;
#ifdef __EMSCRIPTEN__
 C2DImage* m_tileAtlas=nullptr;
#endif

protected:
	unsigned char *m_mapTileIdxArray;
	int m_curPos;
	int m_curSpeed;
	int m_curDeltaPixel;
	unsigned char m_scrollFraction;
	int m_scrollLine;
	int m_previousTileRow;
	int m_tileRowInSection;
	int m_speedCursor;
	bool m_bDraw;
	bool m_bForceDraw;
	// stage5_render()'s Q12.4 centers, advanced once per simulation frame.
	int m_stage5StarY[3];
	C2DImage* m_stage5StarComposite=nullptr;
	// UploadToTexture consumes its CPU buffer, so retain a separate tightly
	// packed 384x368 buffer for subsequent glTexSubImage2D updates.
	std::vector<unsigned char> m_stage5StarPixels;
public:
	__forceinline int GetLastScrollDeltaPixel() {return m_curDeltaPixel;}
	__forceinline int GetCurScrollSpeed() {return m_curSpeed;}
	__forceinline int GetScrollSubpixelLine() const {return m_scrollFraction;}
	__forceinline void SetDraw(bool enable) {m_bDraw=enable;}
	__forceinline void ForceDrawFirstScreen(bool enable) {m_bForceDraw=enable;}
	__forceinline void SetCurScrollSpeed(int speed) {m_curSpeed=speed;}
	void SetTileAtPlayfield(int localX, int localY, unsigned char tileIdx);
public:
	void Initialize();
	void Step();
	void Draw();
public:
	CBackground(CStage *pStage);
	~CBackground(void);
};

}
