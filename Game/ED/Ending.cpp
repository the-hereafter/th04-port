#include "Ending.h"
#include "../Game.h"
#include "../Original/OriginalMath.h"
#include "../../gameLib/CommonFunction/CommonFunctionGraphic.h"
#include "../../gameLib/CommonFunction/CommonFunctionInput.h"
#include "../../gameLib/CommonFunction/CommonFunctionMusicSE.h"
#include "../../gameLib/Graphic/PC98Font.h"
#include "../../gameLib/Graphic/Th5ExtFont.h"
#include "../../gameLib/PMDPlayer/PMDPlayer.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace th5w {
namespace {
constexpr int ScreenTop=40;
constexpr int BoxLeft=80, BoxTop=320, BoxRight=560, BoxBottom=384;
constexpr int PicX=160, PicY=64, PicW=320, PicH=200;
constexpr int DissolveFrames=126; // th04_maine.asm: 63 distance steps, two VSYNCs each.
struct Card { int file,x,y,page; };
constexpr Card Cards[]={
	{1,352,160,0},{2,192,128,0},{3,288,200,0},
	{4,32,112,1},{5,32,184,1},{8,64,184,1},{9,64,184,1},{6,32,184,1},{7,32,336,1}
};
constexpr unsigned Bit(int i) { return 1u<<i; }
struct StaffCue { int measure,fallback; unsigned out; int in; bool pageChange; };
constexpr StaffCue Cues[]={
	{3,64,0,0,false},{7,160,Bit(0),1,false},{11,160,0,2,false},
	{19,160,Bit(1)|Bit(2),-1,true},{23,160,0,3,false},{27,160,0,4,false},
	{31,160,Bit(4),5,false},{35,160,Bit(5),6,false},{39,160,Bit(6),7,false},
	{43,160,Bit(3)|Bit(7),8,false},{48,160,0,-1,false}
};
constexpr int FadeFrames=68; // palette_*_(4): 17 six-percent steps.
// EGC masks are indexed by absolute VRAM scanline, not glyph-local rows.
void Mask(const unsigned short* rows)
{
 GLubyte bits[128]={};
 for(int y=0;y<32;++y)for(int x=0;x<32;++x)
  if(rows[(439-y)&3]&(0x8000>>(x&15)))bits[y*4+x/8]|=0x80>>(x&7);
 glPolygonStipple(bits);glEnable(GL_POLYGON_STIPPLE);
}
constexpr unsigned short PicMasks[4][4]={{0,0x1111,0,0x4444},{0x8888,0x1111,0x2222,0x4444},
 {0xaaaa,0x5555,0xaaaa,0x5555},{0xeeee,0x7777,0xbbbb,0xdddd}};
constexpr unsigned short BoxMasks[4][4]={{0x8888,0,0x2222,0},{0x8888,0x4444,0x2222,0x1111},
 {0xaaaa,0x4444,0xaaaa,0x1111},{0xaaaa,0x4444,0xaaaa,0x5555}};
int Lower(int c) { return c>='A' && c<='Z'?c+'a'-'A':c; }
int Pow2(int n) { int p=1; while (p<n) p*=2; return p; }
bool Separator(int c) { return (c>=0 && c<=32) || c==127; }

struct Member { unsigned char* data=nullptr; int size=0; };
Member ReadMember(const char* name)
{
	auto& pack=CGame::s_pCurGame->m_th5Dat1;
	const int idx=pack.GetChildFileIndex(name);
	if (idx<0) return {};
	const int bytes=pack.GetChildFileLength(idx);
	return bytes>0?Member{pack.GetChildFileContentPointer(idx),bytes}:Member{};
}

bool HasPIHeader(const Member& file)
{
	// The shared PI decoder expects a complete header. Reject empty or short
	// archive entries before passing them on to it.
	if (!file.data || file.size<20 || file.data[0]!='P' || file.data[1]!='i') return false;
	int i=2;
	while (i<file.size && file.data[i]!=0x1a) ++i;
	while (i<file.size && file.data[i]!=0) ++i;
	if (file.size-i<11 || file.data[i+4]!=4) return false;
	const bool hasPalette=(file.data[i+1]&128)==0;
	const int ext=i+9;
	const int dims=ext+2+(file.data[ext]<<8)+file.data[ext+1];
	if (file.size-dims<=4+(hasPalette?48:0)) return false;
	const int w=(file.data[dims]<<8)+file.data[dims+1];
	const int h=(file.data[dims+2]<<8)+file.data[dims+3];
	return w>=2 && w<=640 && !(w&1) && h>0 && h<=400;
}
}

CEnding::CEnding() = default;
CEnding::~CEnding() = default;

void CEnding::Initialize(int edType)
{
	// ReC98 end_animate(): _ED<character><shot><result>.TXT. TH04's result
	// digit is 0 for good and 1 for bad, unlike the caller's edType.
	Finish();
	CPMDPlayer::Pause(); CPMDPlayer::SetVolume(100);
	m_indexedImages.clear();
	m_loadedImage.reset(); m_background.reset();
	m_picture={}; m_previousPicture={};
	m_staffBackgrounds={}; m_staffCards={}; m_staffPlanes={}; m_staffAngle=0;
	m_palette.fill(0); m_palette[45]=m_palette[46]=m_palette[47]=255;
	m_picturePalette=m_palette;
	m_script=m_scriptEnd=nullptr;
	ClearText();
	m_color=15; m_textInterval=1; m_weight=2;
	m_tone=m_fadeTarget=100; m_fadeClock=0;
	m_wait=m_musicFade=m_shake=m_textFade=m_pictureFade=0;
	m_waitMeasure=-1; m_waitKey=m_clearAfterWait=false;
	m_lastKey=CCommonFunctionInput::GetAllKeyState();
	if (edType!=0 && edType!=1) return; // Extra has no TH04 scripted ending.
	const auto& gv=CGame::GVar();
	const int character=gv.m_playChara&1, shot=gv.m_playShotType&1;
	const bool good=edType==1 && gv.m_playDifficulty!=0;
	char name[16];
	std::snprintf(name,sizeof(name),"_ED%d%d%d.TXT",character,shot,good?0:1);
	auto file=ReadMember(name);
	if (!file.data) {
		// Also accept packs with the six scripts in a flat ED00..ED05 bank.
		const int flat=good?2+character*2+shot:character;
		std::snprintf(name,sizeof(name),"ED%02d.TXT",flat);
		file=ReadMember(name);
		if (!file.data) {
			std::snprintf(name,sizeof(name),"_ED%02d.TXT",flat);
			file=ReadMember(name);
		}
	}
	if (!file.data) return;
	m_script=file.data;
	m_scriptEnd=file.data+file.size;
	m_scene=Scene::Script;
}

int CEnding::Peek() const { return m_script && m_script<m_scriptEnd?*m_script:-1; }
int CEnding::Take() { const int c=Peek(); if (c>=0) ++m_script; return c; }

int CEnding::ReadNumber(int fallback)
{
	int n=0,count=0;
	while (count<3 && Peek()>='0' && Peek()<='9') { n=n*10+Take()-'0'; ++count; }
	return count?n:fallback;
}

int CEnding::ReadNumberComma(int fallback)
{
	if (Peek()!=',') return fallback;
	Take();
	return ReadNumber(fallback);
}

void CEnding::ReadFilename(char (&name)[64])
{
	int n=0;
	while (Peek()>=0 && Peek()!=0x1a && Peek()!='\\' && !Separator(Peek())) {
		const int c=Take();
		if (n<63) name[n++]=static_cast<char>(c);
	}
	name[n]=0;
}

CEnding::Image CEnding::LoadPI(char* name,Palette& palette)
{
	if (!HasPIHeader(ReadMember(name))) return {};
	op::IndexedPI indices;
	if (!indices.Load(CGame::s_pCurGame->m_th5Dat1,name,palette)) return {};
	auto* image=indices.Image(m_palette); if (!image) return {};
	Image owned(image,[](C2DImage* img) { img->Destroy(); });
	m_indexedImages.push_back({owned,std::move(indices)});
	return owned;
}

void CEnding::ApplyPalette()
{
 for(auto& image:m_indexedImages)image.indices.Recolor(*image.image,m_palette);
}

CEnding::Image CEnding::LoadCard(char* name,Palette& palette)
{
	const auto file=ReadMember(name);
	if (!file.data || file.size<16 || file.data[10]<1 || file.data[11]>1) return {};
	const auto word=[&file](int i) { return file.data[i]+(file.data[i+1]<<8); };
	const int w=word(2),h=word(4),plane=word(0);
	if (w<=0 || w>640 || h<=0 || h>400 || plane!=w*h/8 || file.size-16<plane*(file.data[11]?5:4)) return {};
	C2DImage* image=nullptr;
	if (!CCommonFunctionGraphic::LoadCD2CDGFromDat(&image,&CGame::s_pCurGame->m_th5Dat1,name,0,palette.data())) return {};
	return Image(image,[](C2DImage* img) { img->Destroy(); });
}

std::array<CEnding::Image,4> CEnding::LoadPlanes(char* name)
{
 std::array<Image,4> result{};
 const auto file=ReadMember(name);
 if (!file.data||file.size<16||file.data[11]>1) return result;
 const auto word=[&file](int i){return file.data[i]+(file.data[i+1]<<8);};
 const int plane=word(0),w=word(2),h=word(4);
 const int alpha=file.data[11]?plane:0;
 if(w<=0||w>640||h<=0||h>400||plane!=w*h/8||file.size-16<alpha+plane*4)return result;
 for(int p=0;p<4;++p){
  auto* image=C2DImage::Create2DImage(w,h);if(!image)continue;
  auto* pixels=image->GetDataPointer();
  const auto* bits=file.data+16+alpha+p*plane;
  for(int i=0;i<w*h;++i){
   pixels[4*i]=pixels[4*i+1]=pixels[4*i+2]=255;
   pixels[4*i+3]=(bits[i/8]&(0x80>>(i&7)))?255:0;
  }
  if(image->UploadToTexture())result[p]=Image(image,[](C2DImage* img){img->Destroy();});
  else image->Destroy();
 }
 return result;
}

void CEnding::PlayMusic(char* stem)
{
	CPMDPlayer::Pause();
	CPMDPlayer::UnloadPMDData();
	m_musicFade=0;
	m_musicLoaded=*stem && CGame::GVar().m_bgmMode!=0 &&
		CCommonFunctionMusicSE::LoadMusicToPMDFromDat(&CGame::s_pCurGame->m_th5Dat1,stem);
	if (m_musicLoaded) {
		CPMDPlayer::SetVolume(100);
		CPMDPlayer::FillSoftwareBuffer(10000);
		CPMDPlayer::Play();
	}
}

int CEnding::Finish()
{
	// STAFF continues through UDE/CONG; MAINE stops it only at name entry.
	m_musicLoaded=false;
	m_scene=Scene::Done;
	return 1;
}

void CEnding::ClearText()
{
	m_text.clear(); m_visibleText=m_revealText=0;
	m_x=BoxLeft; m_y=BoxTop;
}

void CEnding::ShowText(int wait,bool key,bool clear,bool fade)
{
	m_wait=wait;
	m_waitKey=key; m_waitReleased=false;
	m_clearAfterWait=clear;
	if (fade) {
		m_revealText=m_text.size();
		m_textFade=!m_fast && m_revealText>m_visibleText?4*m_textInterval:0;
		if (!m_textFade) m_visibleText=m_revealText;
	}
	if (m_fast && clear) { ClearText(); m_clearAfterWait=false; }
}

void CEnding::PutGlyph(int a,int b,bool gaiji)
{
	m_text.push_back({m_x,m_y,static_cast<unsigned char>(a),static_cast<unsigned char>(b),
	                  static_cast<unsigned char>(m_color),static_cast<unsigned char>(m_weight),gaiji});
	m_x+=16;
	if (m_x>=BoxRight) {
		m_x=BoxLeft+64;
		m_y+=16;
		if (m_y>=BoxBottom) ShowText(0,true,true);
	}
}

void CEnding::StartFade(int from,int to,int interval)
{
	m_tone=from;
	m_fadeTarget=to;
	m_fadeInterval=(std::max)(1,interval);
	m_fadeClock=0;
}

void CEnding::PictureOp()
{
	const int sub=Lower(Peek());
	if (sub==',') {
		Take();
		char name[64]; ReadFilename(name);
		m_picturePalette=m_palette;
		m_loadedImage=LoadPI(name,m_picturePalette); // The script supplies the exact END*.PI name.
	} else if (sub=='=' || sub=='@') {
		Take();
		if (sub=='=') { m_palette=m_picturePalette; ApplyPalette(); }
		m_background=m_loadedImage;
		m_picture={}; m_previousPicture={};
		ClearText();
	} else if (sub=='p') {
		Take(); m_palette=m_picturePalette; ApplyPalette();
	} else if (sub=='-') {
		Take(); m_loadedImage.reset();
	}
}

int CEnding::StepScript()
{
	// Each iteration consumes input, even for unknown commands. Length and
	// opcode checks are independent of how the archive member is terminated.
	for (int budget=0;budget<512;++budget) {
		const int c=Take();
		if (c<0 || c==0x1a || c==0) return StartStaff();
		if (Separator(c)) continue;
		if (c!='\\') {
			// The native interpreter consumes pairs, including paired ASCII.
			const int b=Take();
			if (b<0 || b==0x1a) return StartStaff();
			PutGlyph(c,b,false);
			if (m_clearAfterWait) return 0;
			continue;
		}
		const int op=Lower(Take());
		const int sub=Lower(Peek());
		switch (op) {
		case '$': case -1: return StartStaff();
		case '@': m_background.reset(); m_picture={}; m_previousPicture={}; ClearText(); break;
		case 'n':
			m_x=BoxLeft; m_y+=16;
			if (m_y<BoxBottom) break;
			[[fallthrough]];
		case 's':
			if (sub=='-') { Take(); ShowText(0,false,true); }
			else ShowText(ReadNumber(),true,true);
			return 0;
		case 'k': ShowText(ReadNumber(),true,false,false); return 0;
		case 'c': m_color=std::clamp(ReadNumber(15),0,15); break;
		case 'b': m_weight=std::clamp(ReadNumber(2),0,3); break;
		case 'v':
			if (sub=='p') { Take(); if (ReadNumber()==1) m_visibleText=m_text.size(); }
			else m_textInterval=ReadNumber(1);
			break;
		case 't': m_tone=m_fadeTarget=std::clamp(ReadNumber(100),0,200); return 0;
		case 'f': case 'w':
			if (sub=='i' || sub=='o') {
				Take();
				const int end=op=='f'?0:200;
				StartFade(sub=='i'?end:100,sub=='i'?100:end,ReadNumber(1));
				return 0;
			}
			if (op=='f') {
				if (sub=='m') {
					Take(); const int speed=ReadNumber(1)&255;
					// PMD fade speed is inverse: value 1 is approximately 4.7 seconds.
					if (speed) m_musicFade=m_musicFadeTotal=(std::max)(1,int(56*4.7/speed));
				}
				break;
			}
			if (sub=='m') {
				Take(); if (Lower(Peek())=='k') Take();
				m_waitMeasure=ReadNumber(64);
				const int fallback=ReadNumberComma(64);
				ShowText(fallback,false,false,true);
			} else {
				if (sub=='k') Take();
				ShowText(ReadNumber(64),false,false,true);
			}
			return 0;
		case 'g':
			if (sub=='a') { Take(); PutGlyph(ReadNumber(),0,true); if (m_clearAfterWait) return 0; }
			else { m_shake=1+ReadNumber(8); return 0; }
			break;
		case 'e': {
			const int se=ReadNumber(64);
			if (se>0 && se<16) CGame::s_pCurGame->m_soundEffect.PlaySound(se);
			break;
		}
		case 'p': PictureOp(); break;
		case '=': {
			const bool dissolve=sub=='=';
			if (dissolve) Take();
			const int q=std::clamp(ReadNumber(4),0,4);
			m_previousPicture=m_picture;
			m_picture={m_loadedImage,q};
			m_pictureFade=m_pictureFadeTotal=dissolve?4*ReadNumberComma(1):0;
			if (m_pictureFade) return 0;
			m_previousPicture={};
			break;
		}
		case 'm':
			if (sub==',') { Take(); char stem[64]; ReadFilename(stem); PlayMusic(stem); } // END1 / END2
			else if (sub=='$') { Take(); CPMDPlayer::Pause(); }
			else if (sub=='*') { Take(); if (m_musicLoaded) CPMDPlayer::Play(); }
			break;
		}
	}
	return 0;
}

int CEnding::StartStaff()
{
	m_script=m_scriptEnd=nullptr;
	ClearText();
	m_loadedImage.reset(); m_background.reset();
	m_picture={}; m_previousPicture={};
	char first[]="SFF1.PI", second[]="SFF2.PI";
	m_staffPalettes[0]=m_staffPalettes[1]=m_palette;
	m_staffBackgrounds[0]=LoadPI(first,m_staffPalettes[0]);
	m_staffBackgrounds[1]=LoadPI(second,m_staffPalettes[1]);
	if (!m_staffBackgrounds[0] && !m_staffBackgrounds[1]) return Finish();
	m_palette=m_staffPalettes[0]; ApplyPalette();
	for (int i=0;i<9;++i) {
		char name[16];
		std::snprintf(name,sizeof(name),"SFF%d.CDG",Cards[i].file);
		m_staffCards[i]=LoadCard(name,m_staffPalettes[Cards[i].page]);
		std::snprintf(name,sizeof(name),"SFF%dB.CDG",Cards[i].file);
		m_staffPlanes[i]=LoadPlanes(name);
	}
	char staff[]="STAFF";
	PlayMusic(staff);
	m_staffAge=-204; // palette_black_in(12)
	m_staffCue=m_staffWait=m_staffPage=0;
	m_staffVisible=0;
	m_scene=Scene::Staff;
	return 0;
}

int CEnding::StepStaff()
{
	if (m_staffAge<0) { ++m_staffAge; return 0; }
	const auto& cue=Cues[m_staffCue];
	const int out=cue.out?DissolveFrames:0;
	const int in=cue.in>=0?DissolveFrames:0;
	const bool last=cue.measure==48;
	const int transition=cue.pageChange?2*FadeFrames:last?FadeFrames:0;
	if (m_staffAge==0) {
		const int measure=m_musicLoaded?CPMDPlayer::Measure():-1;
		if (measure>=0 ? measure<cue.measure : ++m_staffWait<cue.fallback) return 0;
	}
	++m_staffAge;
	if (cue.pageChange && m_staffAge==out+FadeFrames) {
		m_staffPage=1; m_palette=m_staffPalettes[1]; ApplyPalette();
	}
	if (m_staffAge<=out+in+transition) return 0;
	if (cue.out) m_staffAngle+=(cue.out&(cue.out-1))?-504:504;
	if (cue.in>=0) m_staffAngle+=504;
	m_staffAngle&=255;
	m_staffVisible&=~cue.out;
	if (cue.in>=0) m_staffVisible|=Bit(cue.in);
	if (last) return Finish();
	++m_staffCue;
	m_staffWait=m_staffAge=0;
	return 0;
}

int CEnding::Step()
{
	if (m_scene==Scene::Done) return 1;
	const auto keys=CCommonFunctionInput::GetAllKeyState();
	const bool confirm=(keys&~m_lastKey)!=0;
	// INPUT_CANCEL fast-forwards the script; it does not skip the staffroll.
	m_fast=CCommonFunctionInput::ESCKey(keys);
	m_lastKey=keys;
	if (m_scene==Scene::Staff) return StepStaff();
	if (m_musicFade>0) CPMDPlayer::SetVolume(100.f*--m_musicFade/m_musicFadeTotal);
	if (m_tone!=m_fadeTarget) {
		// script_op_fade() does not consult fast_forward in GAME=4.
		if (++m_fadeClock>=m_fadeInterval) {
			m_fadeClock=0;
			m_tone+=std::clamp(m_fadeTarget-m_tone,-6,6);
		}
		return 0;
	}
	if (m_shake>0) { if (!m_fast) { --m_shake; return 0; } m_shake=0; }
	if (m_pictureFade>0) {
		if (m_fast || --m_pictureFade==0) { m_previousPicture={}; m_pictureFade=0; }
		if (!m_fast) return 0;
	}
	if (m_textFade>0) {
		if (!m_fast && --m_textFade>0) return 0;
		m_textFade=0; m_visibleText=m_revealText;
	}
	if (!m_fast && m_waitMeasure>=0 && m_musicLoaded) {
		const int measure=CPMDPlayer::Measure();
		if (measure>=0 && measure<m_waitMeasure) return 0;
		if (measure>=m_waitMeasure) m_wait=0;
	}
	if (m_waitKey && !keys) m_waitReleased=true;
	if (!m_fast && !(m_waitKey && m_waitReleased && confirm)) {
		if (m_waitKey && !m_waitReleased) return 0;
		if (m_wait>0) {
			if (--m_wait>0) return 0;
		} else if (m_waitKey) return 0;
	}
	m_wait=0; m_waitMeasure=-1; m_waitKey=false;
	if (m_clearAfterWait) { ClearText(); m_clearAfterWait=false; }
	return StepScript();
}

void CEnding::DrawPicture(const Picture& picture,int dy,float alpha)
{
	if (picture.quarter<0 || alpha<=0) return;
	if (picture.quarter>=4) {
		CCommonFunctionGraphic::DrawRectangle(PicX,PicY+dy,PicX+PicW-1,PicY+PicH+dy-1,0,0,0,alpha);
		return;
	}
	const auto& image=picture.image;
	if (!image) return;
	const int sx=(picture.quarter&1)*PicW, sy=(picture.quarter/2)*PicH;
	if (sx+PicW>image->m_width || sy+PicH>image->m_height) return;
	const float tw=float(Pow2(image->m_width)),th=float(Pow2(image->m_height));
	const float u0=sx/tw,u1=(sx+PicW)/tw;
	const float v1=(image->m_height-sy)/th,v0=v1-PicH/th;
	const auto* game=CGame::s_pCurGame;
	const float y1=float(game->m_gameWindow.m_height-PicY-dy),y0=y1-PicH;
	glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
	gluOrtho2D(0,game->m_windowWidth,0,game->m_windowHeight);
	glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
	glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,image->GetTexID());
	glTexEnvf(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
	glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
	glDisable(GL_DEPTH_TEST); glColor4f(1,1,1,alpha);
	glBegin(GL_QUADS);
	glTexCoord2f(u0,v0); glVertex2f(PicX,y0);
	glTexCoord2f(u1,v0); glVertex2f(PicX+PicW,y0);
	glTexCoord2f(u1,v1); glVertex2f(PicX+PicW,y1);
	glTexCoord2f(u0,v1); glVertex2f(PicX,y1);
	glEnd();
	glPopMatrix(); glMatrixMode(GL_PROJECTION); glPopMatrix();
}

void CEnding::DrawStaffCard(int card,int distance,int effect,int angle)
{
 const int x=Cards[card].x,y=Cards[card].y+ScreenTop;
 if(!distance){m_staffCards[card]->Draw(float(x),float(y));return;}
 // ReC98 sub_AED0 / sub_B02D / sub_B144: four white GRCG plane
 // silhouettes from SFF?B.CDG, not an opacity dissolve of SFF?.CDG.
 const auto polar=[](int radius,int a){return original::math::X(a,radius);};
 for(int p=0;p<4;++p){
  if(!m_staffPlanes[card][p])continue;
  int dx=0,dy=0;
  if(effect==0){dx=polar(distance/4,angle+p*64);dy=polar(distance/4,angle+p*64-64);}
  else if(effect==1){
   const int radius=(p&1)?distance/2:distance/4;
   const int a[4]={96,64,224,192},b[4]={32,0,160,128};
   dx=polar(radius,a[p]);dy=polar(radius,b[p]);
  }else{
   const int radius=(p&1)?distance/2:distance/4;
   dx=polar(radius,p*64);dy=polar(radius,p*64-64);
  }
  const auto* white=m_staffPalettes[Cards[card].page].data()+45;
  m_staffPlanes[card][p]->DrawColorScaled(float((x+dx)&~7),float(y+dy),white[0]/255.f,white[1]/255.f,white[2]/255.f);
 }
}

void CEnding::DrawStaff()
{
	const auto& cue=Cues[m_staffCue];
	const int out=cue.out?DissolveFrames:0;
	float tone=1;
	if (m_staffAge<0) tone=(std::min)(1.f,((204+m_staffAge)/12)*0.06f);
	else if (m_staffAge>0 && cue.pageChange && m_staffAge>=out) {
		const int t=m_staffAge-out;
		tone=std::clamp(t<FadeFrames?1.f-(t/4)*0.06f:((t-FadeFrames)/4)*0.06f,0.f,1.f);
	}
	else if (m_staffAge>0 && cue.measure==48) tone=(std::max)(0.f,1.f-(m_staffAge/4)*0.06f);
	if (const auto& bg=m_staffBackgrounds[m_staffPage]) bg->Draw(0,ScreenTop);
	for (int i=0;i<9;++i) {
		if (!m_staffCards[i] || Cards[i].page!=m_staffPage) continue;
		bool visible=(m_staffVisible&Bit(i))!=0;
		int distance=0,effect=0,angle=m_staffAngle;
		if (m_staffAge>0) {
			if (cue.out&Bit(i)) {
				visible=m_staffAge<=out;
				const int step=(std::min)(62,(m_staffAge-1)/2);
				distance=step+1;
				effect=m_staffCue==7?0:(m_staffCue==6||m_staffCue==9)?2:1;
				angle+=((cue.out&(cue.out-1))?-8:8)*(step+1);
			}
			if (cue.in==i && m_staffAge>out) {
				visible=true;
				const int step=(std::min)(62,(m_staffAge-out-1)/2);
				distance=m_staffAge-out>DissolveFrames?0:62-step;
				effect=(i==0||i==6)?0:i==4||i==7?1:2;
				angle+=(cue.out?((cue.out&(cue.out-1))?-504:504):0)+8*(step+1);
			}
		}
		if (visible) DrawStaffCard(i,distance,effect,angle&255);
	}
	CCommonFunctionGraphic::ScreenFade(100.f*tone);
}

void CEnding::Draw()
{
	glClearColor(0,0,0,1); glClear(GL_COLOR_BUFFER_BIT);
	if (m_scene==Scene::Done) return;
	if (m_scene==Scene::Staff) { DrawStaff(); return; }
	const int dy=ScreenTop+(m_shake?((m_shake&1)?4:-4):0);
	if (m_background) m_background->Draw(0,float(dy));
	if (m_pictureFade) DrawPicture(m_previousPicture,dy,1);
	if (m_pictureFade) Mask(PicMasks[std::clamp((m_pictureFadeTotal-m_pictureFade)*4/m_pictureFadeTotal,0,3)]);
	DrawPicture(m_picture,dy,1);
	glDisable(GL_POLYGON_STIPPLE);
	auto& cp=CGame::GVar().m_textCodePage;const auto old=cp;cp=932;
	const auto count=m_textFade?m_revealText:m_visibleText;
	for (std::size_t i=0;i<count;++i) {
		const auto& glyph=m_text[i];
		if (m_textFade && i>=m_visibleText) Mask(BoxMasks[std::clamp((4*m_textInterval-m_textFade)/(std::max)(1,m_textInterval),0,3)]);
		const auto* c=m_palette.data()+glyph.color*3;
		if (glyph.gaiji) CTh5ExtFont::DrawExtChar(glyph.a,glyph.x,glyph.y+dy,c[0]/255.f,c[1]/255.f,c[2]/255.f);
		else {
			char text[]={static_cast<char>(glyph.a),static_cast<char>(glyph.b),0};
			if(const auto atlas=m_font.Atlas(glyph.weight))
				CPC98Font::DrawStringFromAtlas(atlas,text,2,glyph.x,glyph.y+dy,c[0]/255.f,c[1]/255.f,c[2]/255.f);
			else CPC98Font::DrawString(text,2,glyph.x,glyph.y+dy,c[0]/255.f,c[1]/255.f,c[2]/255.f);
		}
		glDisable(GL_POLYGON_STIPPLE);
	}
	cp=old;
	CCommonFunctionGraphic::ScreenFade(float(m_tone));
}

}
