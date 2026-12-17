#pragma once
#include <vector>

namespace th5w
{
class CStageResource;
class C2DImage;

// Only store pixels that outlive a normal playfield redraw. The entrance
// pages use scrolled VRAM coordinates, retained pixels use screen coordinates.
class CPlayfieldPages
{
	struct EntrancePage
	{
		int frame = -3, left = 0, top = 0, width = 0, height = 0;
		std::vector<unsigned char> pixels;
	} m_entrancePages[2];
	struct RetainedPixel
	{
		int x, y, color;
	};
	std::vector<RetainedPixel> m_retainedPixels;
	int m_previousScroll = 0;
	bool m_zapEnded = false;

  public:
	struct DirtyTiles;
	struct Erasure
	{
		int scroll;
		bool entrance, zap;
	};
	void Reset();
	Erasure BeginFrame(int frame, int renderScroll, bool endingZap, bool allowZap);
	void EraseEntrance(int frame, const DirtyTiles& tiles);
	void RetainZap(int left, int top, int scroll, const std::vector<unsigned char>& indices,
	               const DirtyTiles& tiles);
	void StampEntrance(int frame, int left, int top, int scroll, int w, int h, bool full,
	                   const std::vector<unsigned char>& indices);
	void Draw(int originX, int originY, const unsigned char* palette) const
	{
		if (!m_retainedPixels.empty()) DrawRetained(originX, originY, palette);
	}

  private:
	void DrawRetained(int originX, int originY, const unsigned char* palette) const;
};

// Stage 6 keeps only the four scanlines exposed on either side by the shake.
class CPlayfieldBorder
{
	static constexpr int Lines = 4, Width = 384, Height = 368;
	unsigned char m_border[2][2 * Lines][Width] = {};

  public:
	void Reset();
	void Blit(CStageResource& res, int frame, int x, int y, int slot, int tint, C2DImage* mask);
	void Draw(int frame, int originX, int originY, const unsigned char* palette) const;
};
} // namespace th5w
