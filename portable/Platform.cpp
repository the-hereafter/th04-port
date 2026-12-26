#include "Platform.hpp"
#include "Window.hpp"
#include "Audio.hpp"
#include "../Game/Game.h"
#include "../Game/MusicRoom/MusicTracks.h"
#include "../Game/Practice/Practice.h"
#include "../Game/Practice/QuickState.h"
#include "../gameLib/CommonFunction/CommonFunctionSystem.h"
#include "../gameLib/Misc/md5.h"
#ifdef __EMSCRIPTEN__
#include "eagler/input/BrowserGamepad.hpp"
#include <emscripten/html5.h>
#endif
#include "../third_party/imgui/imgui.h"
#include <fstream>
#include <filesystem>
#include <sstream>
#include <cmath>
#include <map>
#include <vector>
#include <string>
namespace {
#ifdef __EMSCRIPTEN__
EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context=0;
#endif
#if defined(_WIN32)
// While seeking, defer song changes so only the final track reaches the mixer.
struct DeferredMusic {
 std::vector<unsigned char> song;
 std::string stem;
 double volume=100;
 int action=0;
} deferredMusic;
#endif
bool physical[256]{};
bool suppressed[256]{};

// Keep only edges since the last logic tick. Direction keys are one chord,
// not a union: two separate taps must never synthesize a diagonal.
struct ShortPress {
    static constexpr unsigned movement = 0x0f0f, shift = 0x40;
    unsigned buttons = 0;
    unsigned direction = 0;
    unsigned slowDirections = 0;

    void press(int key) {
        if (key == 'Z' || key == VK_SPACE) { buttons |= 0x20; return; }
        if (key == 'X') { buttons |= 0x10; return; }
        const bool modifier = key == VK_SHIFT || key == VK_LSHIFT || key == VK_RSHIFT;
        if (!modifier && !(key >= VK_LEFT && key <= VK_DOWN) &&
            key != 103 && key != 105 && key != 97 && key != 99) return;

        const unsigned held = physical[VK_UP] | (physical[VK_DOWN] << 1) |
            (physical[VK_LEFT] << 2) | (physical[VK_RIGHT] << 3) |
            (physical[103] << 8) | (physical[105] << 9) |
            (physical[97] << 10) | (physical[99] << 11);
        if (modifier) {
            buttons |= shift;
            slowDirections |= held;
            return;
        }
        // Leave conflict resolution for held keys to the original movement code.
        const bool keypad = (held & 0xf00) != 0;
        if (keypad ? (held & (held - 1)) != 0 : (held & 3) == 3 || (held & 12) == 12) return;
        direction = held;
        slowDirections = physical[VK_SHIFT] || physical[VK_LSHIFT] || physical[VK_RSHIFT] ? held : 0;
    }

    unsigned short merge(unsigned live) const {
        // For a finished tap use its own speed, even if Shift went down later.
        // Held directions keep priority and the game's normal conflict rules.
        if (!(live & movement) && direction)
            live = (live & ~shift) | direction;
        const unsigned move = live & movement;
        const bool focused = move ? (move & slowDirections) != 0 : (buttons & shift) != 0;
        return static_cast<unsigned short>(live | (buttons & ~shift) | (focused ? shift : 0));
    }
};
ShortPress pendingPress;
bool replayViewer=false;double touchX=0,touchY=0;bool touchUnlimited=false;
}
namespace th5w {
bool gl::CGLContext::Init(HWND){
#ifdef __EMSCRIPTEN__
 EmscriptenWebGLContextAttributes attributes;emscripten_webgl_init_context_attributes(&attributes);attributes.alpha=false;attributes.depth=true;attributes.stencil=true;attributes.antialias=false;attributes.majorVersion=1;context=emscripten_webgl_create_context("#canvas",&attributes);if(context<=0)return false;MakeCurrent();return web::graphics::Initialize();
#else
 return web::graphics::Initialize();
#endif
}
bool gl::CGLContext::MakeCurrent(){
#ifdef __EMSCRIPTEN__
 return emscripten_webgl_make_context_current(context)==EMSCRIPTEN_RESULT_SUCCESS;
#else
 return true;
#endif
}
bool gl::CGLContext::SwapBuffers(){
#ifdef __EMSCRIPTEN__
 return true;
#else
 th04_desktop::SwapWindowBuffers();return true;
#endif
}
bool CGameWindow::Create(bool,int w,int h){
 m_width=w;m_height=h;
#ifndef __EMSCRIPTEN__
 if(!th04_desktop::CreateWindowAndGL("Touhou 04: Lotus Land Story (th04-port)",w,h))return false;
#endif
 m_pGLContext=new gl::CGLContext;return m_pGLContext->Init(nullptr);
}
void CGameWindow::Destroy(){
 delete m_pGLContext;m_pGLContext=nullptr;
#ifdef __EMSCRIPTEN__
 if(context)emscripten_webgl_destroy_context(context);context=0;
#else
 th04_desktop::DestroyWindowAndGL();
#endif
}
void CGameWindow::ToggleFullScreen(){
#ifdef __EMSCRIPTEN__
 EM_ASM({Module.canvas.requestFullscreen?.();});
#else
 th04_desktop::ToggleFullscreen();
#endif
}
bool CPMDPlayer::AkyuAvailable(){
#ifdef __EMSCRIPTEN__
 return EM_ASM_INT({return Module['eaglerAudio']?.akyuAvailable ? 1 : 0;});
#else
 return th04_desktop::AkyuAvailable();
#endif
}
bool CPMDPlayer::LoadPMDData(unsigned char* data,int size,const char* stem){
 if(!CGame::s_pCurGame||!data||size<=0)return false;
#if defined(_WIN32)
 if(QuickState::Restoring()){
  deferredMusic.song.assign(data,data+size);
  deferredMusic.stem=stem;
  return true;
 }
#endif
 int album=0;
 if(CGame::GVar().m_bgmMode==3){
  for(int i=0;i<MusicTrackCount;++i)
   if(!_stricmp(stem,MusicTracks[i].stem)){album=i+1;break;}
 }
 const float gain=CGame::GVar().m_options.musicVolume/100.f;
#ifdef __EMSCRIPTEN__
 if(size>65536)return false;
 return EM_ASM_INT({
  const audio=Module['eaglerAudio'];
  if(!audio)return 0;
  audio.song(HEAPU8.slice($0,$0+$1),$2,$3,!!$4);
  return 1;
 },data,size,album,gain,int(CGame::GVar().m_bgmMode==1))!=0;
#else
 return th04_desktop::LoadPmdSong(data,size,album,gain,CGame::GVar().m_bgmMode==1);
#endif
}
void CCommonFunctionSystem::CreateConsoleWindow(){}
bool CCommonFunctionSystem::GetFileMD5(unsigned char* result,const char* path){
#ifdef __EMSCRIPTEN__
 FILE* file=fopen(path,"rb");
#else
 FILE* file=static_cast<FILE*>(th04_desktop::OpenAssetFile(path,"rb"));
#endif
 if(!file)return false;MD5_CTX state;MD5Init(&state);unsigned char bytes[8192];size_t n;while((n=fread(bytes,1,sizeof(bytes),file)))MD5Update(&state,bytes,n);fclose(file);MD5Final(result,&state);return true;
}
namespace web {
void SetKey(int key,bool down){if(key<0||key>=256)return;bool repeated=down&&physical[key];physical[key]=down;
 if(!down)suppressed[key]=false;
 if(down && !repeated && !replayViewer && !suppressed[key] && !practice::AdvancedOpen())pendingPress.press(key);
 if(ImGui::GetCurrentContext())ImGui::GetIO().KeysDown[key]=down && !suppressed[key];
#if defined(_WIN32)
 // Read the modifier at key-down, before the next UI sample. Keep physical keys
 // available to the Music Room, which polls F4/F5 separately.
 if(down && key>=VK_F1 && key<=VK_F7 && CGame::s_pCurGame && CGame::GVar().m_options.quickStates &&
    !physical[VK_CONTROL] && !physical[VK_LCONTROL] && !physical[VK_RCONTROL]) {
    if(!repeated && !replayViewer) QuickState::Key(key);
    return;
 }
#endif
 practice::WindowMessage(nullptr,down?WM_KEYDOWN:WM_KEYUP,key,repeated?(1L<<30):0);
}
void SuppressKeyUntilRelease(int key){
 if(key<0||key>=256)return;
 if(physical[key])suppressed[key]=true;
 DiscardShortPress();
 if(ImGui::GetCurrentContext())ImGui::GetIO().KeysDown[key]=false;
}
void TouchMotion(float& x,float& y,float speed){x=float(touchX);y=float(touchY);touchX=touchY=0;const float length=sqrtf(x*x+y*y);if(!touchUnlimited&&length>speed){x*=speed/length;y*=speed/length;}}
void DiscardShortPress(){pendingPress={};}
unsigned short ConsumeShortPress(unsigned short live){
 const auto result=pendingPress.merge(live);
 DiscardShortPress();
 return result;
}
void ClearKeys(){DiscardShortPress();touchX=touchY=0;memset(physical,0,sizeof(physical));memset(suppressed,0,sizeof(suppressed));practice::WindowMessage(nullptr,WM_KILLFOCUS,0,0);}
namespace {
void ReadKeys(BYTE* keys){memset(keys,0,256);if(replayViewer)return;for(int i=0;i<256;i++)keys[i]=(physical[i]&&!suppressed[i])?128:0;
#ifdef __EMSCRIPTEN__
 eagler::input::ApplyGamepadVirtualKeys(keys,eagler::input::BrowserGamepadState());
#endif
}
}
// Legacy ImGui snapshots KeyMods in NewFrame(). Gameplay sampling may call
// back into the Launcher, so only publish UI keys before that frame begins.
void SampleUIKeys(){if(!ImGui::GetCurrentContext())return;BYTE keys[256];ReadKeys(keys);auto& io=ImGui::GetIO();
 for(int i=0;i<256;i++)io.KeysDown[i]=keys[i]!=0;
 io.KeyShift=keys[VK_SHIFT]||keys[VK_LSHIFT]||keys[VK_RSHIFT];io.KeyCtrl=keys[VK_CONTROL]||keys[VK_LCONTROL]||keys[VK_RCONTROL];
 io.KeyAlt=io.KeySuper=false;
}
void SampleKeys(BYTE* scans){BYTE keys[256];ReadKeys(keys);
 memset(scans,0,256);
 scans[DIK_TAB]=keys[VK_TAB];
 scans[DIK_F4]=keys[VK_F4];
 scans[DIK_F5]=keys[VK_F5];
 scans[DIK_NUMPAD7]=keys[103];scans[DIK_NUMPAD9]=keys[105];
 scans[DIK_NUMPAD1]=keys[97];scans[DIK_NUMPAD3]=keys[99];
 scans[DIK_UP]=keys[VK_UP];scans[DIK_DOWN]=keys[VK_DOWN];scans[DIK_LEFT]=keys[VK_LEFT];scans[DIK_RIGHT]=keys[VK_RIGHT];scans[DIK_Z]=keys['Z']|keys[VK_SPACE];scans[DIK_X]=keys['X'];scans[DIK_LSHIFT]=keys[VK_SHIFT]|keys[VK_LSHIFT]|keys[VK_RSHIFT];scans[DIK_LCONTROL]=keys[VK_CONTROL]|keys[VK_LCONTROL]|keys[VK_RCONTROL];scans[DIK_ESCAPE]=keys[VK_ESCAPE];scans[DIK_RETURN]=keys[VK_RETURN];scans[DIK_Q]=keys['Q'];scans[DIK_R]=keys['R'];scans[DIK_P]=keys['P'];
}
void MusicTrack(const char* name){
#ifdef __EMSCRIPTEN__
 EM_ASM({Module.eaglerAudio?.select(UTF8ToString($0));},name);
#else
 (void)name;
#endif
}
void MusicRoomTrack(const char* name,const char* label){
#ifdef __EMSCRIPTEN__
 EM_ASM({
  const title=new TextDecoder('shift_jis').decode(HEAPU8.subarray($1,$1+$2));
  Module.eaglerAudio?.select(UTF8ToString($0),title);
 },name,label,strlen(label));
#else
 (void)name;(void)label;
#endif
}
#if defined(_WIN32)
void FinishStateAudio(bool loaded){
 auto music=std::move(deferredMusic);
 deferredMusic={};
 if(!loaded)return;
 MusicAction(0);
 if(!music.song.empty()&&CPMDPlayer::LoadPMDData(music.song.data(),int(music.song.size()),music.stem.c_str())){
  MusicAction(5,music.volume);
  if(music.action==1||music.action==3)MusicAction(1);
 }
}
#endif
void MusicAction(int action,double value){
#if defined(_WIN32)
 if(QuickState::Restoring()){
  if(action==0)deferredMusic={};
  else if(action==5)deferredMusic.volume=value;
  else if(action!=8)deferredMusic.action=action;
  return;
 }
#endif
 if(action==5)value*=CGame::GVar().m_options.musicVolume/100.;
#ifdef __EMSCRIPTEN__
 EM_ASM({Module.eaglerAudio?.action($0,$1);},action,value);
#else
 switch(action){
  case 0: th04_desktop::AudioStop(); break;
  case 1: th04_desktop::AudioPlay(); break;
  case 2: th04_desktop::AudioPause(); break;
  case 3: th04_desktop::AudioResume(); break;
  case 5: th04_desktop::AudioSetVolume(float(value)); break;
  case 6: th04_desktop::AudioFadeOut(int(value)); break;
  case 8: th04_desktop::AudioSetEffectVolume(float(value)); break;
  default: break;
 }
#endif
}
void PlaySound(int index){
 if(QuickState::Restoring())return;
 const int mode=CGame::s_pCurGame?CGame::GVar().m_seMode:1;
 if(mode==0)return;
 const bool beep=mode==2;
#ifdef __EMSCRIPTEN__
 EM_ASM({Module.eaglerAudio?.sound($0,$1);},index,beep);
#else
 th04_desktop::AudioPlaySe(index,beep);
#endif
}
void ReportError(const char* text){
#ifdef __EMSCRIPTEN__
 EM_ASM({Module.eaglerError?.(UTF8ToString($0));},text);
#else
 th04_desktop::ReportError(text);
#endif
}
}}
namespace {
using Ini=std::map<std::string,std::map<std::string,std::string>>;
Ini ReadIni(const char* path){std::ifstream file(path);Ini data;std::string line,section;while(std::getline(file,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();if(line.size()>1&&line[0]=='['&&line.back()==']')section=line.substr(1,line.size()-2);else{auto at=line.find('=');if(at!=std::string::npos)data[section][line.substr(0,at)]=line.substr(at+1);}}return data;}
}
int GetPrivateProfileIntA(const char* section,const char* key,int fallback,const char* path){auto data=ReadIni(path);auto s=data.find(section);if(s==data.end()||!s->second.count(key))return fallback;char* end;long n=strtol(s->second[key].c_str(),&end,10);return *end?fallback:int(n);}
BOOL WritePrivateProfileStringA(const char* section,const char* key,const char* value,const char* path){
 if(!path||!*path)return FALSE;
 auto data=ReadIni(path);data[section][key]=value;
 std::string tmp=std::string(path)+".tmp";
 {
  std::ofstream file(tmp,std::ios::binary|std::ios::trunc);
  if(!file)return FALSE;
  for(const auto& s:data){file<<'['<<s.first<<"]\n";for(const auto& pair:s.second)file<<pair.first<<'='<<pair.second<<'\n';}
  file.flush();
  if(!file.good())return FALSE;
 }
 std::error_code ec;
 if(std::filesystem::is_directory(path,ec)){remove(tmp.c_str());return FALSE;}
 std::filesystem::rename(tmp,path,ec);
 if(ec){remove(tmp.c_str());return FALSE;}
 return TRUE;
}

extern "C" EMSCRIPTEN_KEEPALIVE void th05_touch_motion(double x,double y,int unlimited){touchX=x*16;touchY=y*16;touchUnlimited=unlimited!=0;}

extern "C" EMSCRIPTEN_KEEPALIVE void th05_viewer(int enabled){pendingPress={};replayViewer=enabled!=0;}
