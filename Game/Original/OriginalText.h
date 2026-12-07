#pragma once
#include "../../gameLib/Graphic/PC98Font.h"
#include <vector>
// Byte-for-byte CP932 from ReC98 th04_maine.asm, aB@... through aPicacovVVcvsfT.
// TH04 has no goal/comment line or stage-score page. Grade titles are the
// 26 fixed 30-byte records in _UDE.TXT, not strings embedded in MAINE.EXE.
namespace th5w { namespace original {
// Private, unlocalized font ROM atlases. Reproduce the horizontal row
// operations in th04/hardware/grppsafx.asm, including BOLD's preserved gaps.
class CutsceneFont {
 GLuint m_atlas[4]{};
public:
 CutsceneFont()=default;
 CutsceneFont(const CutsceneFont&)=delete;
 CutsceneFont& operator=(const CutsceneFont&)=delete;
 ~CutsceneFont(){for(auto id:m_atlas)if(id)glDeleteTextures(1,&id);}
 GLuint Atlas(int weight){
  if(m_atlas[weight])return m_atlas[weight];
  GLuint id=CPC98Font::LoadAuxiliaryAtlas("anex86.bmp");
  if(!id)return 0;
  if(weight){
   std::vector<unsigned char> pixels(2048*2048*4);
   glBindTexture(GL_TEXTURE_2D,id);glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
   for(int y=0;y<2048;++y){
    const int width=y>=2032?8:16;
    for(int x=0;x<2048;x+=width){
     unsigned row=0;
     for(int bit=0;bit<width;++bit)if(pixels[(y*2048+x+bit)*4+3])row|=1u<<(width-1-bit);
     if(weight==1||weight==3)row|=row<<1;
     if(weight>=2){const unsigned old=row;row|=row<<1;row&=~((old^row)<<1);}
     for(int bit=0;bit<width;++bit){
      auto* p=&pixels[(y*2048+x+bit)*4];p[0]=p[1]=p[2]=255;p[3]=(row&(1u<<(width-1-bit)))?255:0;
     }
    }
   }
   glTexSubImage2D(GL_TEXTURE_2D,0,0,0,2048,2048,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
  }
  return m_atlas[weight]=id;
 }
};
static const char* const VerdictLabels[]={
"\x81\x40\x81\x40\x81\x40\x81\x40\x81\x40\x81\x40\x81\x40\x20\x98\x72\x91\x4f\x94\xbb\x92\xe8",
"\x93\xef\x88\xd5\x93\x78",
"\x8d\xc5\x8f\x49\x93\xbe\x93\x5f",
"\x83\x7e\x83\x58\x89\xf1\x90\x94",
"\x83\x7b\x83\x80\x8e\x67\x97\x70\x89\xf1\x90\x94",
"\x83\x51\x81\x5b\x83\x80\x92\x42\x90\xac\x97\xa6",
"\x88\xab\x97\xec\x91\xde\x8e\xa1\x97\xa6",
"\x83\x41\x83\x43\x83\x65\x83\x80\x89\xf1\x8e\xfb\x97\xa6",
"\x93\xbe\x93\x5f\x83\x41\x83\x43\x83\x65\x83\x80\x8d\xc5\x8d\x82\x93\x5f\x97\xa6",
"\x8b\x43\x8d\x87\x82\xa2",
"\x8f\x88\x97\x9d\x97\x8e\x82\xbf\x97\xa6",
"\x82\xa0\x82\xc8\x82\xbd\x82\xcc\x98\x72\x91\x4f",
"\x8f\x88\x97\x9d\x97\x8e\x82\xbf\x82\xc9\x82\xe6\x82\xe9\x94\xbb\x92\xe8\x95\x73\x89\xc2"};
static const char VerdictPoint[]="\x93\x5f";
static const char VerdictTimes[]="\x89\xf1";
static const char VerdictPercent[]="\x81\x93";
static const char VerdictDecimal[]="\x81\x44";
static const char VerdictInvalid[]="\x81\x48\x81\x48\x81\x48\x81\x48\x81\x48\x81\x48\x93\x5f";
// th04/gaiji/verdict[data].asm: fixed seven-cell, right-aligned bold names.
static const unsigned char VerdictDifficulties[5][8]={
 {2,2,2,0xae,0xaa,0xbc,0xc2,0},
 {2,0xb7,0xb8,0xbb,0xb6,0xaa,0xb5,0},
 {2,2,2,0xb1,0xaa,0xbb,0xad,0},
 {0xb5,0xbe,0xb7,0xaa,0xbd,0xb2,0xac,0},
 {2,2,0xae,0xc1,0xbd,0xbb,0xaa,0}};
} }
