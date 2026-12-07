#include "StageResource.h"
#include "../Game.h"
#include "../Practice/Practice.h"
#include "Stage.h"
#include "TextOverlay/TextOverlay.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include "../../gameLib/Graphic/Th5ExtFont.h"
#include "../../gameLib/Graphic/PC98Font.h"

#define SAFE_DELETE(x) {if (x) delete x;x=NULL;}
#define SAFE_DESTROY(x) {if (x) x->Destroy();x=NULL;}
#define SAFE_ARRAY_DESTROY(x,y) {for (int i=0;i<y;i++) if (x[i]) {x[i]->Destroy();x[i]=NULL;}}

namespace th5w{
namespace {
struct Member { unsigned char* data=nullptr; int size=0; };
Member ReadMember(const char* name)
{
	auto& pack=CGame::s_pCurGame->m_th5Dat2;
	const int index=pack.GetChildFileIndex(name);
	if (index<0) return {};
	return {pack.GetChildFileContentPointer(index),pack.GetChildFileLength(index)};
}
int Word(const unsigned char* p) { return p[0]+256*p[1]; }
int StageIndex() { return std::clamp(CGame::GVar().m_playStage,0,6); }
bool Marisa() { return CGame::GVar().m_playChara==1; }

bool ValidSTD(Member file)
{
	if (!file.data || file.size<8) return false;
	const int end=2+Word(file.data);
	if (end>file.size || end<8) return false;
	const auto* p=file.data;
	int pos=3+p[2];
	if (pos>=end) return false;
	pos+=1+p[pos];
	if (pos>=end) return false;
	const int scripts=p[pos++];
	if (scripts>32) return false;
	for (int i=0;i<scripts;i++) {
		if (pos>=end || !p[pos]) return false;
		pos+=1+p[pos];
	}
	for (++pos;pos+2<=end;) {
		if (!Word(p+pos)) return true;
		if (pos+3>end) return false;
		const int count=p[pos+2];
		pos+=3;
		if (pos+8*count>end) return false;
		for (int i=0;i<count;i++,pos+=8) if (p[pos]>=scripts) return false;
	}
	return false;
}
}

void CStageImageArray::SetImage(int slot,C2DImage* image)
{
	while (NImage()<=slot) AddImage(nullptr);
	if (auto* old=LoadedImage(slot)) old->Destroy();
	m_vp2DImage[slot]=image;
}

C2DImage* CStageImageArray::TakeLastImage()
{
	auto* image=m_vp2DImage.back();
	m_vp2DImage.pop_back();
	return image;
}

CStageResource::CStageResource(CStage *pStage)
{
	m_pStage=pStage;

	m_pStageStd=NULL;
	m_stageMap=NULL;

	m_pImgDotBullet=NULL;
	m_pImgDotBulletShadow=NULL;
	for (int i=0;i<8;i++)
		m_pImgSpark[i]=NULL;
	for (int i=0;i<10;i++)
		m_pImgNumber[i]=NULL;
	m_pImgLogo=NULL;

	m_pCharaBombBB=NULL;
	m_pStageBB=NULL;

	Initialize();
}

CStageResource::~CStageResource(void)
{
#ifdef __EMSCRIPTEN__
 if(m_spriteAtlas)glDeleteTextures(1,&m_spriteAtlas);
#endif
	SAFE_DELETE(m_pStageStd);

	SAFE_DESTROY(m_pImgDotBullet);
	SAFE_DESTROY(m_pImgDotBulletShadow);
	SAFE_ARRAY_DESTROY(m_pImgSpark,8);
	SAFE_ARRAY_DESTROY(m_pImgNumber,10);
	SAFE_DESTROY(m_pImgLogo);

	SAFE_DELETE(m_pCharaBombBB);
	SAFE_DELETE(m_pStageBB);
	ReleaseDialoguePatterns();
	SAFE_DESTROY(m_emptyImage);
}

void CStageResource::InitTranslation()
{
	strcpy(m_crossRow,"\x81\x40\x81\x40\x81\x7e\x81\x40\x81\x40");
	for (int i=0;i<7;i++) {
		strcpy(m_translatedStageName[i],CTextOverlay::StageTitle(i,Marisa()));
		strcpy(m_translatedStageBGMName[i],CTextOverlay::MusicTitle(i,Marisa(),false));
		strcpy(m_translatedStageBossBGMName[i],CTextOverlay::MusicTitle(i,Marisa(),true));
	}
	strcpy(m_stage4BossPart2BGMNames[0],m_translatedStageBossBGMName[3]);
	strcpy(m_stage4BossPart2BGMNames[1],m_translatedStageBossBGMName[3]);
	// These pointers remain non-null for Stage.cpp and legacy encounters;
	// the captions come from the overlay tables, not the STD payload.
	m_pStageStd->m_stageName=m_translatedStageName[StageIndex()];
	m_pStageStd->m_stageBGMName=m_translatedStageBGMName[StageIndex()];
	m_pStageStd->m_stageBossBGMName=m_translatedStageBossBGMName[StageIndex()];
	if (!CGame::GVar().m_bUseMod) return;
	auto& mod=CGame::s_pCurGame->m_modDat;
	const int index=mod.GetChildFileIndex("marks.txt");
	if (index<0) return;
	mod.Childfseek(index,0,SEEK_SET);
	mod.Childfgets(m_crossRow,sizeof(m_crossRow),index);
	m_crossRow[strcspn(m_crossRow,"\r\n")]=0;
}

void CStageResource::Initialize()
{
	LoadStageDataFiles(); // The MPN supplies the stage palette.
	InitTranslation();
	InitImages();
	const auto loadBB=[this](const char* name) {
		const auto file=ReadMember(name);
		return new CBBFile(file.data && file.size>=2048 ? file.data : m_emptyBB,2048);
	};
	m_pCharaBombBB=loadBB(Marisa()?"BB1.BB":"BB0.BB");
	char stageBB[]="ST00.BB";
	stageBB[3]='0'+StageIndex();
	m_pStageBB=loadBB(stageBB);

}

void CStageResource::LoadStageDataFiles()
{
	const int stage=StageIndex();
	char mpnName[]="ST00.MPN",stdName[]="ST00.STD",mapName[]="ST00.MAP";
	mpnName[3]=stdName[3]=mapName[3]='0'+stage;
	if (stage==0 && Marisa()) mpnName[2]='1';
	memset(m_palette,0,sizeof(m_palette));
	memset(m_palette+45,255,3);
	m_stage5TileIndices.clear();
	m_stage5StarMask.fill(0);
	m_hasStage5StarMask=false;
	const auto mpn=ReadMember(mpnName);
	if (mpn.data && mpn.size>=54 && !memcmp(mpn.data,"MPTN",4)) {
		CMPNFile tiles(mpn.data,mpn.size);
		if (stage==4) m_stage5TileIndices.resize(tiles.NImage()*256);
		for (int i=0;i<tiles.NImage();i++) {
			auto* image=C2DImage::Create2DImage(16,16);
			tiles.ExtractImageAndPalette(image->GetDataPointer(),m_palette,i);
			if (stage==4) {
				const auto* planes=mpn.data+54+i*128;
				for (int y=0;y<16;y++) for (int x=0;x<16;x++) {
					unsigned char index=0;
					// Match CMPNFile: source MPN rows are top-down, GL rows bottom-up.
					for (int p=0;p<4;p++)
						index|=((planes[p*32+(15-y)*2+x/8]>>(7-x%8))&1)<<p;
					m_stage5TileIndices[i*256+y*16+x]=index;
				}
			}
			image->UploadToTexture();
			m_mpnArray.AddImage(image);
		}
	}
	if (stage==4) {
		const auto cdg=ReadMember("ST04.CDG");
		const auto* data=cdg.data;
		if (data && cdg.size>=16 && data[10]>=1 && data[11]<=2) {
			const int plane=Word(data),layout=data[11];
			const int stride=plane*(layout==2?1:layout==1?5:4);
			if (Word(data+2)==96 && Word(data+4)==80 && plane==96*80/8 &&
				Word(data+6)==80*79 && Word(data+8)==3 && stride<=cdg.size-16) {
				// seg_colors skips the optional alpha plane; PL_B is color plane 0.
				memcpy(m_stage5StarMask.data(),data+16+(layout==1?plane:0),plane);
				m_hasStage5StarMask=true;
			}
		}
	}

	const auto stdFile=ReadMember(stdName);
	m_pStageStd=ValidSTD(stdFile) ? new CSTDFile(stdFile.data,stdFile.size)
		: new CSTDFile(m_emptySTD,sizeof(m_emptySTD));
	const int speeds=m_pStageStd->m_nBGScroolSpeed;
	memcpy(m_safeScrollSpeeds,m_pStageStd->m_pBGScrollSpeedArray,speeds);
	m_pStageStd->m_pBGScrollSpeedArray=m_safeScrollSpeeds;

	const auto map=ReadMember(mapName);
	const int blocks=m_pStageStd->m_nBGBlockIdx;
	const int mapPayload=(map.data && map.size>=8) ? Word(map.data) : 0;
	if (map.data && map.size>=328 && mapPayload>=320 && (mapPayload%320)==0 && mapPayload<=map.size-8 && blocks>=5 && m_mpnArray.NImage()) {
		const int sections=std::min(32, mapPayload/320);
		// Pad missing sections with the first tile. Background still indexes a
		// full 32-section bank, even when a stage uses only a few sections.
		for (int offset=0;offset<int(sizeof(m_safeMap));offset+=2) {
			const int v=offset<sections*320 ? Word(map.data+8+offset) : 72;
			const int column=v%80-72, row=v/80;
			const int safe=(column>=0 && column%2==0 && row%16==0 && row/16<25 &&
				column/2*25+row/16<m_mpnArray.NImage()) ? v : 72;
			m_safeMap[offset]=static_cast<unsigned char>(safe);
			m_safeMap[offset+1]=static_cast<unsigned char>(safe>>8);
		}
		m_stageMap=m_safeMap;
		// Preserve the native speed stream, including its own zero terminator.
		// Background clamps renderer row access independently.
	} else {
		m_stageMap=nullptr;
		m_pStageStd->m_nBGScroolSpeed=0;
	}
}

void CStageResource::InitSpecificImages()
{
	//generate a dot bullet image and dot bullet shadow image
	//this image was obtained from screen shot of PC98 ver
	unsigned char img[]={0,0,1,1,1,1,0,0,
						 0,1,1,1,1,1,1,0,
						 1,1,1,1,1,1,1,1,
						 1,1,1,1,1,1,1,2,
						 1,1,1,1,1,1,1,2,
						 2,1,1,1,1,1,2,2,
						 0,2,2,2,2,2,2,0,
						 0,0,2,2,2,2,0,0};

	m_pImgDotBullet=C2DImage::Create2DImage(8,8);
	unsigned char *ptr=m_pImgDotBullet->GetDataPointer();
	for (int i=0;i<8;i++)
		for (int j=0;j<8;j++)
			if (img[(7-i)*8+j]>=1)
				ptr[i*8*4+j*4]=ptr[i*8*4+j*4+1]=ptr[i*8*4+j*4+2]=ptr[i*8*4+j*4+3]=255;
			else
				ptr[i*8*4+j*4]=ptr[i*8*4+j*4+1]=ptr[i*8*4+j*4+2]=ptr[i*8*4+j*4+3]=0;
	m_pImgDotBullet->UploadToTexture();

	m_pImgDotBulletShadow=C2DImage::Create2DImage(8,8);
	ptr=m_pImgDotBulletShadow->GetDataPointer();
	for (int i=0;i<8;i++)
		for (int j=0;j<8;j++)
			if (img[(7-i)*8+j]>=2)
				ptr[i*8*4+j*4]=ptr[i*8*4+j*4+1]=ptr[i*8*4+j*4+2]=ptr[i*8*4+j*4+3]=255;
			else
				ptr[i*8*4+j*4]=ptr[i*8*4+j*4+1]=ptr[i*8*4+j*4+2]=ptr[i*8*4+j*4+3]=0;
	m_pImgDotBulletShadow->UploadToTexture();

	//generate spark images
	//these bitmasks were obtained from data segment of main.exe
	unsigned char sparkImgBitmask[8][8]={0x10,0x10,0x10,0x1f,0xf8,0x8,0x8,0x8,
										 0x40,0x21,0x12,0x1c,0x38,0x48,0x84,0x2,
										 0,0x42,0x24,0x18,0x18,0x24,0x42,0,
										 0,0,0x24,0x18,0x18,0x24,0,0,
										 0x40,0x21,0x12,0x1c,0x38,0x48,0x84,0x2,
										 0,0x42,0x24,0x18,0x18,0x24,0x42,0,
										 0,0,0x24,0x18,0x18,0x24,0,0,
										 0x3c,0x42,0x81,0x99,0x99,0x81,0x42,0x3c};
	for (int i=0;i<8;i++)
	{
		m_pImgSpark[i]=C2DImage::Create2DImage(8,8);
		unsigned char *ptr=m_pImgSpark[i]->GetDataPointer();
		for (int j=0;j<8;j++)
			for (int k=0;k<8;k++)
			{
				if ((sparkImgBitmask[i][7-j]&(1<<(7-k)))!=0)
					ptr[0]=ptr[1]=ptr[2]=ptr[3]=255;
				else
					ptr[0]=ptr[1]=ptr[2]=ptr[3]=0;
				ptr+=4;
			}
		m_pImgSpark[i]->UploadToTexture();
	}

	//generate number images
	//these bitmasks were obtained from data segment of main.exe
	unsigned char numberImgBitMask[10][8]={0,0x38,0x44,0x82,0x82,0x82,0x44,0x38,
										   0,0,0,0x6,0x7e,0,0,0,
										   0,0x0c,0x3c,0,0,0x6,0x7e,0,
										   0x6,0x7e,0,0x6,0x3c,0,0x3,0xff,
										   0,0x7e,0x5a,0x7e,0x42,0x42,0x7e,0,
                                           0,0x7e,0x8,0x10,0x7c,0x24,0x44,0xff,
										   0,0x18,0x7e,0,0,0x24,0x42,0,
										   0,0x20,0x7e,0x20,0x20,0x3c,0,0,
										   0,0x4,0x24,0x22,0x42,0x41,0,0,
										   0,0x10,0x3e,0x24,0x26,0x4a,0x8e,0};
	for (int i=0;i<10;i++)
	{
		m_pImgNumber[i]=C2DImage::Create2DImage(8,8);
		unsigned char *ptr=m_pImgNumber[i]->GetDataPointer();
		for (int j=0;j<8;j++)
			for (int k=0;k<8;k++)
			{
				if ((numberImgBitMask[i][7-j]&(1<<(7-k)))!=0)
					ptr[0]=ptr[1]=ptr[2]=ptr[3]=255;
				else
					ptr[0]=ptr[1]=ptr[2]=ptr[3]=0;
				ptr+=4;
			}
		m_pImgNumber[i]->UploadToTexture();
	}

	//generate character fade out/in images from txtBB files.
	{
		unsigned char dataBuf[1024*3]{};
		const auto out=ReadMember("TXT.BB"),in=ReadMember("TXT2.BB");
		if (out.data && out.size>=2048) memcpy(dataBuf,out.data,2048);
		if (in.data && in.size>=1024) memcpy(dataBuf+2048,in.data,1024);
		for (int i=0;i<24;i++)
		{
			unsigned char *ptr=dataBuf+i*128;
			C2DImage *pImg=C2DImage::Create2DImage(32,32);
			unsigned char *outPtr=pImg->GetDataPointer();
			for (int j=0;j<32;j++)
				for (int k=0;k<32;k++)
				{
					unsigned char v=ptr[(31-j)*4+k/8]&(1<<(7-k%8));
					if (v!=0) v=255;
					outPtr[0]=outPtr[1]=outPtr[2]=outPtr[3]=v;
					outPtr+=4;
				}
			pImg->UploadToTexture();
			m_txtBBArray.AddImage(pImg);
		}
	}
}

void CStageResource::LoadPatterns(const char* name,int limit)
{
	const auto file=ReadMember(name);
	const auto* data=file.data;
	if (!data || file.size<32 || memcmp(data,"BFNT\x1a",5) || (data[5]&127)!=3) return;
	const int w=Word(data+8),h=Word(data+10),count=Word(data+14)-Word(data+12)+1;
	const int offset=32+Word(data+28)+((data[5]&128)?48:0);
	if (w<=0 || w>640 || w%2 || h<=0 || h>400 || count<=0 || offset>file.size) return;
	const int stride=w*h/2;
	if (count>(file.size-offset)/stride) return;
	for (int cel=0;cel<count && m_patternArray.NImage()<limit;cel++) {
		auto* image=C2DImage::Create2DImage(w,h);
		auto* out=image->GetDataPointer();
		const auto* pixels=data+offset+cel*stride;
		for (int y=0;y<h;y++) for (int x=0;x<w;x++) {
			const int packed=pixels[(y*w+x)/2];
			const int index=(x&1)?packed&15:packed>>4;
			auto* px=out+((h-1-y)*w+x)*4;
			if (m_patternArray.NImage()==120) memset(px,255,3); // Monochrome bomb star.
			else memcpy(px,m_palette+index*3,3);
			px[3]=index?255:0;
		}
		image->UploadToTexture();
		m_patternArray.AddImage(image);
	}
}

C2DImage* CStageResource::LoadSprite(const char* name,int cel,bool noAlpha)
{
	const auto file=ReadMember(name);
	const auto* data=file.data;
	if (!data || file.size<16 || cel<0 || cel>=data[10] || data[11]>2) return nullptr;
	const int w=Word(data+2),h=Word(data+4),plane=Word(data);
	if (!w || w>640 || w%32 || !h || h>400 || plane!=w*h/8 ||
		Word(data+6)!=80*(h-1) || Word(data+8)!=w/32) return nullptr;
	const int layout=data[11],stride=plane*(layout==2?1:layout==1?5:4);
	if (data[10]>(file.size-16)/stride) return nullptr;
	auto* image=C2DImage::Create2DImage(w,h);
	if (layout==1 && noAlpha) {
		// No-alpha puts ignore the mask but must skip it in the file.
		const auto* colors=data+16+cel*stride+plane;
		auto* px=image->GetDataPointer();
		for (int i=0;i<w*h;i++,px+=4) {
			int index=0;
			for (int p=0;p<4;p++) index|=((colors[p*plane+i/8]>>(7-i%8))&1)<<p;
			memcpy(px,m_palette+index*3,3);
			px[3]=255;
		}
	} else {
		CCD2CDGFile decoder(file.data,file.size);
		if (!decoder.ExtractImage(image->GetDataPointer(),cel,m_palette)) {
			image->Destroy();
			return nullptr;
		}
	}
	image->UploadToTexture();
	return image;
}

void CStageResource::LoadSpriteBank(const char* name,int first,int end)
{
	for (int slot=first;slot<end;slot++) m_spriteArray.SetImage(slot,LoadSprite(name,slot-first,false));
}

void CStageResource::AppendStagePatterns(const char* name)
{
	while (m_patternArray.NImage()<128) m_patternArray.AddImage(nullptr);
	LoadPatterns(name,256);
#ifdef __EMSCRIPTEN__
	RefreshSpriteAtlas();
#endif
}

void CStageResource::ClearStagePatterns()
{
	// Script blits already on the front page survive a bank reset.
	while (m_patternArray.NImage()>128) {
		if (auto* image=m_patternArray.TakeLastImage()) m_dialoguePatterns.push_back(image);
	}
#ifdef __EMSCRIPTEN__
	RefreshSpriteAtlas();
#endif
}

void CStageResource::ReleaseDialoguePatterns()
{
	for (auto* image:m_dialoguePatterns) image->Destroy();
	m_dialoguePatterns.clear();
}

void CStageResource::ClearStageSprites()
{
	m_spriteArray.UnloadRange(1);
#ifdef __EMSCRIPTEN__
	RefreshSpriteAtlas();
#endif
}

void CStageResource::LoadBossFaces(int extraSet)
{
	const int stage=StageIndex();
	char face[]="BSS0.CD2";
	face[3]='0'+stage+(stage==6?std::clamp(extraSet,0,2):0);
	LoadSpriteBank(stage==3 ? (Marisa()?"KAO2.CD2":"KAO3.CD2") : face,8,12);
}

void CStageResource::ReloadBombBackdrop()
{
	m_spriteArray.SetImage(0,LoadSprite(Marisa()?"BB1.CDG":"BB0.CDG",0,true));
#ifdef __EMSCRIPTEN__
	RefreshSpriteAtlas();
#endif
}

bool CStageResource::PlayMusic(const char* stem)
{
	char name[16]{};
	if (!stem || !*stem || strlen(stem)>=sizeof(name)) return false;
	strcpy(name,stem);
	CPMDPlayer::UnloadPMDData();
	if (!CCommonFunctionMusicSE::LoadMusicToPMDFromDat(&CGame::s_pCurGame->m_th5Dat2,name)) return false;
	CPMDPlayer::SetVolume(100);
	CPMDPlayer::Play();
	return true;
}

void CStageResource::StartStageMusic()
{
	char stem[]="ST00";
	stem[3]='0'+StageIndex();
	if (StageIndex()==0 && Marisa()) stem[2]='1';
	PlayMusic(stem);
}

void CStageResource::InitImages()
{
	m_emptyImage=C2DImage::Create2DImage(1,1);
	memset(m_emptyImage->GetDataPointer(),0,4);
	m_emptyImage->UploadToTexture();
	m_patternArray.m_emptyImage=m_spriteArray.m_emptyImage=m_emptyImage;

	LoadPatterns(Marisa()?"MARI.BFT":"MIKO.BFT",3);
	while (m_patternArray.NImage()<3) m_patternArray.AddImage(nullptr);
	LoadPatterns("MIKOD.BFT",4);
	while (m_patternArray.NImage()<4) m_patternArray.AddImage(nullptr);
	LoadPatterns("MIKO32.BFT",28);
	while (m_patternArray.NImage()<28) m_patternArray.AddImage(nullptr);
	LoadPatterns("MIKO16.BFT",128);
	while (m_patternArray.NImage()<128) m_patternArray.AddImage(nullptr);

	char bft[]="ST00.BFT",bmt[]="ST00.BMT",backdrop[]="ST00BK.CDG";
	bft[3]=bmt[3]=backdrop[3]='0'+StageIndex();
	LoadPatterns(bft,256);
	LoadPatterns(bmt,256);

	auto loadBackdropTransparent0=[this](const char* name) -> C2DImage* {
		// Emulate PC-98 hardware palette[0] background fill: make palette[0] pixels transparent
		// so each boss's ClearPlayArea(bgR,bgG,bgB) blends seamlessly behind ST0*BK.CDG / ST04.CDG.
		const auto file=ReadMember(name);
		const auto* data=file.data;
		if (data && file.size>=16 && data[10]>=1 && data[11]<=1) {
			const int w=Word(data+2),h=Word(data+4),plane=Word(data);
			const int layout=data[11],stride=plane*(layout==1?5:4);
			if (w>0 && w<=640 && h>0 && h<=400 && plane==w*h/8 && 16+stride<=file.size) {
				auto* img=C2DImage::Create2DImage(w,h);
				auto* out=img->GetDataPointer();
				const auto* colors=data+16+(layout==1?plane:0);
				for (int y=0;y<h;y++) for (int x=0;x<w;x++) {
					const int i=y*w+x;
					int index=0;
					for (int p=0;p<4;p++) index|=((colors[p*plane+i/8]>>(7-i%8))&1)<<p;
					auto* dst=out+i*4;
					memcpy(dst,m_palette+index*3,3);
					dst[3]=index?255:0;
				}
				img->UploadToTexture();
				return img;
			}
		}
		return LoadSprite(name,0,true);
	};

	m_spriteArray.SetImage(0,LoadSprite(Marisa()?"BB1.CDG":"BB0.CDG",0,true));
	LoadSpriteBank(Marisa()?"KAO1.CD2":"KAO0.CD2",2,8);
	LoadBossFaces();
	m_spriteArray.SetImage(16,loadBackdropTransparent0(StageIndex()==3 && !Marisa()?"ST03BK2.CDG":backdrop));
	if (StageIndex()==5) m_spriteArray.SetImage(17,loadBackdropTransparent0("ST05BK2.CDG"));
	m_spriteArray.SetImage(31,LoadSprite("EYE0.CDG",0,true));
	m_pImgLogo=LoadSprite("EYE0.CDG",0,true);
	if (!m_pImgLogo) {
		m_pImgLogo=C2DImage::Create2DImage(1,1);
		memset(m_pImgLogo->GetDataPointer(),0,4);
		m_pImgLogo->UploadToTexture();
	}
	InitSpecificImages();
#ifdef __EMSCRIPTEN__
	RefreshSpriteAtlas();
#endif
}

void CStageResource::DrawGauge(int curValue,int fullValue,int drawX,int drawY,float colorR,float colorG,float colorB)
{
	if (curValue<=0) return;
	if (curValue>fullValue) curValue=fullValue;
	unsigned char str[8];
	if (curValue==fullValue)
		for (int i=0;i<8;i++)
			str[i]=0x30+i;
	else
	{
		curValue=curValue*128/fullValue;
		for (int i=0;i<curValue/16;i++)
			str[i]=0x30;
		for (int i=curValue/16;i<8;i++)
			str[i]=2;
		if (curValue%16)
			str[curValue/16]=curValue%16+0x20-1;
	}
	CTh5ExtFont::DrawExtString(str,8,drawX,drawY,colorR,colorG,colorB);
}

// Native phase boundaries plus discrete HP-triggered changes; no time/cycle thresholds.
void CStageResource::DrawHPPhaseMarkers(int curHP,int fullHP,int drawX,int drawY,bool midBoss)
{
 if(!practice::Options().hpPhaseMarkers||curHP<=0||fullHP<=0)return;
 const int* marks=NULL;int count=0;
 const auto use=[&](const int* values,int n){marks=values;count=n;};
 const int stage=CGame::GVar().m_playStage;
 if(midBoss){
  return;
 }else{
  static const int stage1[]={1950,700,450};
  static const int stage2[]={3300,2050,550};
  static const int stage3[]={4700,3300,2100,700};
  static const int stage4Marisa[]={4500,2500,1000};
  static const int stage4Reimu[]={7900,6300,4500,2700,900};
  static const int stage5[]={7900,7100,6000,5200,4100,3300,2100,900};
  static const int stage6[]={10600,7600,5400,3400,1200};
  static const int extraMugetsu[]={3700};
  static const int extraGengetsu[]={14700,12700,8900,5500,3000};
  switch(stage){
   case 0:use(stage1,3);break;
   case 1:use(stage2,3);break;
   case 2:use(stage3,4);break;
   case 3:if(fullHP==9100)use(stage4Reimu,5);else use(stage4Marisa,3);break;
   case 4:use(stage5,8);break;
   case 5:use(stage6,5);break;
   case 6:if(fullHP==18700)use(extraGengetsu,5);else use(extraMugetsu,1);break;
  }
 }
 const int filled=(curHP<fullHP?curHP:fullHP)*128/fullHP;
 for(int i=0;i<count;i++){
  const int pixel=marks[i]*128/fullHP;
  if(pixel<=0||pixel>=filled)continue;
  // ZUN.COM's gauge glyph occupies rows 4..11. Inclusive rectangle = one pixel wide.
  const float x=float(drawX+pixel);
  CCommonFunctionGraphic::DrawRectangle(x,float(drawY+4),x,float(drawY+11),0,0,0);
 }
}

void CStageResource::DrawNumber(int numX,int numY,int number,int nDigit,bool leadingZero,bool rightAlign,float colorR,float colorG,float colorB)
{
	if (nDigit<=0 || nDigit>20) return;
	unsigned char digit[20];
	for (int i=0;i<nDigit;i++)
	{
		digit[i]=number%10;
		number/=10;
	}
	digit[nDigit-1]+=number*10;		//this is to simulate "score overflow to hex value" of PC98 ver
	int startDigit=nDigit-1;
	if (leadingZero==false)
	{
		startDigit=0;
		for (int i=0;i<nDigit;i++)
			if (digit[i]!=0)
				startDigit=i;
	}
	if (rightAlign)
		numX+=16*(nDigit-1-startDigit);
	for (int i=startDigit;i>=0;i--)
	{
		CTh5ExtFont::DrawExtChar(digit[i]+0xa0,numX,numY,colorR,colorG,colorB);
		numX+=16;
	}
}

void CStageResource::DrawCircle(float gameCoordX,float gameCoordY,float radius,float colorR,float colorG,float colorB,bool bSolid,float alpha)
{
	gameCoordX=gameCoordX/16.0f+m_pStage->m_playAreaUpperLeftX;
	gameCoordY=gameCoordY/16.0f+m_pStage->m_playAreaUpperLeftY;
	gameCoordY=CGame::s_pCurGame->m_gameWindow.m_height-1-gameCoordY;

	radius/=16.0f;

	glDisable(GL_TEXTURE_2D);
	glMatrixMode(GL_PROJECTION);
	glPushMatrix();
	glLoadIdentity();
	gluOrtho2D(0,CGame::s_pCurGame->m_windowWidth,
			   0,CGame::s_pCurGame->m_windowHeight);
	glMatrixMode(GL_MODELVIEW);
	glPushMatrix();
	glLoadIdentity();

	glColor4f(colorR,colorG,colorB,alpha);
	glDisable(GL_DEPTH_TEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
	if (bSolid==false)
		glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);
	else
		glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    glBegin(GL_POLYGON);
	int nSeg=(int)radius;
	if (nSeg<16) nSeg=16;
	for (int i=0;i<nSeg;i++)
	{
		float x=(float)(gameCoordX+cos(i*2*PI/nSeg)*radius);
		float y=(float)(gameCoordY+sin(i*2*PI/nSeg)*radius);
		glVertex2f(x,y);
	}
	glEnd();
	glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
	glPopMatrix();
	glMatrixMode(GL_PROJECTION);
	glPopMatrix();
}

void CStageResource::DrawLine(float gameCoordSrcX,float gameCoordSrcY,float gameCoordTarX,float gameCoordTarY,
							  float colorR,float colorG,float colorB,float width)
{
	gameCoordSrcX=gameCoordSrcX/16.0f+m_pStage->m_playAreaUpperLeftX;
	gameCoordSrcY=gameCoordSrcY/16.0f+m_pStage->m_playAreaUpperLeftY;
	gameCoordSrcY=CGame::s_pCurGame->m_gameWindow.m_height-1-gameCoordSrcY;
	gameCoordTarX=gameCoordTarX/16.0f+m_pStage->m_playAreaUpperLeftX;
	gameCoordTarY=gameCoordTarY/16.0f+m_pStage->m_playAreaUpperLeftY;
	gameCoordTarY=CGame::s_pCurGame->m_gameWindow.m_height-1-gameCoordTarY;
	glDisable(GL_TEXTURE_2D);
	glMatrixMode(GL_PROJECTION);
	glPushMatrix();
	glLoadIdentity();
	gluOrtho2D(0,CGame::s_pCurGame->m_windowWidth,
			   0,CGame::s_pCurGame->m_windowHeight);
	glMatrixMode(GL_MODELVIEW);
	glPushMatrix();
	glLoadIdentity();

	glColor4f(colorR,colorG,colorB,1);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_BLEND);
#ifdef __EMSCRIPTEN__
 // WebGL implementations commonly expose only 1 px hardware lines. Submit the
 // laser body as filled geometry so its colored edge and white core keep width.
 if(width>1){
  const float dx=gameCoordTarX-gameCoordSrcX,dy=gameCoordTarY-gameCoordSrcY;
  const float length=sqrtf(dx*dx+dy*dy);
  if(length>0){const float nx=-dy/length*width*.5f,ny=dx/length*width*.5f;
   glBegin(GL_QUADS);
   glVertex2f(gameCoordSrcX+nx,gameCoordSrcY+ny);glVertex2f(gameCoordTarX+nx,gameCoordTarY+ny);
   glVertex2f(gameCoordTarX-nx,gameCoordTarY-ny);glVertex2f(gameCoordSrcX-nx,gameCoordSrcY-ny);
   glEnd();
  }
 }else
#endif
 {
	glLineWidth(width);
    glBegin(GL_LINES);
		glVertex2f(gameCoordSrcX,gameCoordSrcY);
		glVertex2f(gameCoordTarX,gameCoordTarY);
	glEnd();
	glLineWidth(1);
 }
	glPopMatrix();
	glMatrixMode(GL_PROJECTION);
	glPopMatrix();
}

void CStageResource::DrawPoint(float gameCoordX,float gameCoordY,float colorR,float colorG,float colorB)
{
	gameCoordX=gameCoordX/16.0f+m_pStage->m_playAreaUpperLeftX;
	gameCoordY=gameCoordY/16.0f+m_pStage->m_playAreaUpperLeftY;
	gameCoordY=CGame::s_pCurGame->m_gameWindow.m_height-1-gameCoordY;

	glDisable(GL_TEXTURE_2D);
	glMatrixMode(GL_PROJECTION);
	glPushMatrix();
	glLoadIdentity();
	gluOrtho2D(0,CGame::s_pCurGame->m_windowWidth,
			   0,CGame::s_pCurGame->m_windowHeight);
	glMatrixMode(GL_MODELVIEW);
	glPushMatrix();
	glLoadIdentity();

	glColor4f(colorR,colorG,colorB,1);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_BLEND);
    glBegin(GL_POINTS);
		glVertex2f(gameCoordX,gameCoordY);
	glEnd();
	glPopMatrix();
	glMatrixMode(GL_PROJECTION);
	glPopMatrix();
}

void CStageResource::DrawRectangle(float gameCoordX,float gameCoordY,float width,float height,
						   float colorR,float colorG,float colorB,bool bSolid,float alpha)
{
	gameCoordX=gameCoordX/16.0f+m_pStage->m_playAreaUpperLeftX;
	gameCoordY=gameCoordY/16.0f+m_pStage->m_playAreaUpperLeftY;
	width/=16.0f;
	height/=16.0f;
	CCommonFunctionGraphic::DrawRectangle(gameCoordX,gameCoordY,gameCoordX+width-1,gameCoordY+height-1,
										  colorR,colorG,colorB,alpha,bSolid);
}

void CStageResource::DrawPlayAreaMask(unsigned char *pMask,float colorR,float colorG,float colorB)
{
	if (!pMask) return;
	for (int i=0;i<23;i++)
		for (int j=0;j<24;j++)
			if ((pMask[i*4+j/8]&(1<<(7-j%8)))!=0)
			{
				float x,y;
				x=(float)(m_pStage->m_playAreaUpperLeftX+j*16);
				y=(float)(m_pStage->m_playAreaUpperLeftY+i*16);
				CCommonFunctionGraphic::DrawRectangle(x,y,x+15,y+15,colorR,colorG,colorB);
			}
}

void CStageResource::DrawStageObjectImage(C2DImage *pImage,float gameCoordX,float gameCoordY)
{
	pImage->Draw(gameCoordX/16-pImage->m_width/2+m_pStage->m_playAreaUpperLeftX,
				 gameCoordY/16-pImage->m_height/2+m_pStage->m_playAreaUpperLeftY);
}
void CStageResource::DrawStageObjectImageColorScaled(C2DImage *pImage,float gameCoordX,float gameCoordY,
												   float colorR,float colorG,float colorB)
{
	pImage->DrawColorScaled(gameCoordX/16-pImage->m_width/2+m_pStage->m_playAreaUpperLeftX,
							gameCoordY/16-pImage->m_height/2+m_pStage->m_playAreaUpperLeftY,
							colorR,colorG,colorB);
}
void CStageResource::DrawStageObjectImageWhiteMask(C2DImage *pImage,float gameCoordX,float gameCoordY)
{
	pImage->DrawWhiteMask(gameCoordX/16-pImage->m_width/2+m_pStage->m_playAreaUpperLeftX,
						  gameCoordY/16-pImage->m_height/2+m_pStage->m_playAreaUpperLeftY);
}
void CStageResource::ClearPlayArea(float colorR,float colorG,float colorB)
{
	CCommonFunctionGraphic::DrawRectangle((float)(m_pStage->m_playAreaUpperLeftX),
										  (float)(m_pStage->m_playAreaUpperLeftY),
										  (float)(m_pStage->m_playAreaUpperLeftX+384),
										  (float)(m_pStage->m_playAreaUpperLeftY+368),
										  colorR,colorG,colorB);
}

}

#ifdef __EMSCRIPTEN__
void th5w::CStageResource::RefreshSpriteAtlas(){
 if(m_spriteAtlas){glDeleteTextures(1,&m_spriteAtlas);m_spriteAtlas=0;}
 std::vector<GLuint> sprites;
 for(auto* images:{&m_patternArray,&m_spriteArray})for(int i=0;i<images->NImage();i++)if(auto* image=images->GetImagePtr(i))sprites.push_back(image->GetTexID());
 sprites.push_back(m_pImgDotBullet->GetTexID());sprites.push_back(m_pImgDotBulletShadow->GetTexID());
 for(auto* image:m_pImgSpark)sprites.push_back(image->GetTexID());for(auto* image:m_pImgNumber)sprites.push_back(image->GetTexID());
 m_spriteAtlas=web::graphics::MakeSpriteAtlas(sprites.data(),int(sprites.size()));
}
#endif
