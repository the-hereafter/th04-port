#pragma once
#include "../Scheme.h"
#include "../OP/ScreenSupport.h"
#include "../Original/OriginalText.h"
#include "../../gameLib/Graphic/2DImage.h"
#include <array>
#include <memory>
#include <vector>

namespace th5w {

class CEnding : public CScheme
{
	using Image=std::shared_ptr<C2DImage>;
	using Palette=std::array<unsigned char,48>;
	struct Picture { Image image; int quarter=-1; };
	struct Glyph { int x,y; unsigned char a,b,color,weight; bool gaiji; };
	enum class Scene { Done, Script, Staff };

	Scene m_scene=Scene::Done;
	const unsigned char* m_script=nullptr;
	const unsigned char* m_scriptEnd=nullptr;
	unsigned short m_lastKey=0;
	bool m_fast=false;
	original::CutsceneFont m_font;
	Palette m_palette{},m_picturePalette{};
	Image m_loadedImage,m_background;
	struct IndexedImage { Image image; op::IndexedPI indices; };
	std::vector<IndexedImage> m_indexedImages;
	Picture m_picture,m_previousPicture;
	std::vector<Glyph> m_text;
	int m_x=80,m_y=320,m_color=15,m_textInterval=1,m_weight=2;
	std::size_t m_visibleText=0,m_revealText=0;
	int m_textFade=0,m_pictureFade=0,m_pictureFadeTotal=0;
	int m_wait=0,m_waitMeasure=-1,m_shake=0;
	bool m_waitKey=false,m_clearAfterWait=false,m_waitReleased=false;
	int m_tone=100,m_fadeTarget=100,m_fadeInterval=1,m_fadeClock=0;
	int m_musicFade=0,m_musicFadeTotal=0;
	bool m_musicLoaded=false;

	std::array<Image,2> m_staffBackgrounds;
	std::array<Palette,2> m_staffPalettes{};
	std::array<Image,9> m_staffCards;
	std::array<std::array<Image,4>,9> m_staffPlanes;
	int m_staffAngle=0;
	unsigned m_staffVisible=0;
	int m_staffPage=0,m_staffCue=0,m_staffAge=0,m_staffWait=0;

	int Peek() const;
	int Take();
	int ReadNumber(int fallback=0);
	int ReadNumberComma(int fallback=0);
	void ReadFilename(char (&name)[64]);
	void PlayMusic(char* stem);
	int Finish();
	int StepScript();
	void ClearText();
	void ShowText(int wait,bool key,bool clear,bool fade=true);
	void PutGlyph(int a,int b,bool gaiji);
	void StartFade(int from,int to,int interval);
	void PictureOp();
	int StartStaff();
	int StepStaff();
	void DrawStaff();
	void DrawStaffCard(int card,int distance,int effect,int angle);
	static std::array<Image,4> LoadPlanes(char* name);

	Image LoadPI(char* name,Palette& palette);
	void ApplyPalette();
	static Image LoadCard(char* name,Palette& palette);
	static void DrawPicture(const Picture& picture,int dy,float alpha);

public:
	void Initialize(int edType);
	int Step() override;
	void Draw() override;
	CEnding();
	~CEnding() override;
};

}
