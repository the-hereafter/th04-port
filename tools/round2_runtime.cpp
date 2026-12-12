// Run th04-round2 in a scratch directory containing both archives.
// Access checks are disabled only for this translation unit to exercise the actual VM,
// scene transitions and OpenGL renderer without adding public test APIs.
#include "portable/Platform.hpp"
#include "Game/Game.h"
#include "Game/Stage/Stage.h"
#include "gameLib/th5DatFile/CD2CDG/CD2CDGFile.h"
#include "Game/Original/OriginalFeatures.h"
#include <cassert>
#include <cstdio>
#include "Game/TitleScreen/TitleScreen.h"
#include "Game/SelectCharaScreen/SelectCharaScreen.h"
#include "Game/Stage/Dialogue/Dialogue.h"
#include "Game/SchemeSwitcher.h"
#include "Game/MusicRoom/MusicRoom.h"
extern "C" void th05_key(int,int);
#include "Game/Stage/Enemy/Enemy.h"
#include "Game/Stage/PopupNumber/PopupNumber.h"
#include "Game/Stage/CharaBullet/CharaBullet.h"
#include "Game/Stage/Boss/BossStage6.h"
#include "Game/Stage/StageResource.h"
#include "portable/Graphics.hpp"

namespace th5w {
struct PracticeTests {
 static void test(){
    CGame g; CGame::s_pCurGame=&g; g.m_globalVar.m_playStage=0;
    CStage s;
    {
        CPopupNumber numbers(&s);
        numbers.Step();
        numbers.AddNumber(512,512,100,1,1,1);
        assert(numbers.m_visibleCount==0);
        numbers.Step();
        assert(numbers.m_visibleCount==1 && numbers.m_visibleSlots[0]==0);
        numbers.AddNumber(512,512,100,1,1,0);
        assert(numbers.m_visibleCount==1);
        numbers.Step();
        assert(numbers.m_visibleCount==2 && numbers.m_visibleSlots[1]==200);
        for(int i=0;i<35;++i) numbers.Step();
        assert(numbers.m_visibleCount==1 && numbers.m_visibleSlots[0]==200);
        numbers.Step();
        assert(numbers.m_visibleCount==0);
        CCharaBullet shots(&s);
        auto& shot=shots.m_bullets[0];
        shot.flag=1; shot.imgIdx=28; shot.curX=shot.curY=512;
        shots.ConvertToHitRecord(0);
        for(int i=0;i<=16;++i){
            assert(shot.flag==2+i && shot.imgIdx==40+i/4);
            shots.StepBullets();
        }
        assert(shot.flag==0);
        puts("popup render list and shot hit animation verified");
    }
    s.m_bContinueScr=false;
    s.EnableContinueScreen();
    for(int pass=0;pass<2;pass++) {
        if(pass) {
            s.m_continueScrCurPart=4;
            s.m_continueInputReleased=true;
            s.m_nContinueLimit=s.m_nContinueUsed=0;
            s.StepContinue(32);
            s.m_bContinued=true;
        }
        for(int i=31;i>=0;--i){
            assert(s.m_continueScrCurPart==6*pass && s.m_continueScrTimer==i);
            s.StepContinue(0);
        }
        for(int i=1;i<=36;i++) {
            assert(s.m_continueScrCurPart==1+6*pass && s.m_continueScrTimer==i);
            assert(s.m_curScrFade==(pass?100:50));
            if(i!=36)s.StepContinue(0);
        }
    }
    puts("cover=32, reveal=36 x2 verified");
    unsigned char raw[36]={4,0,32,0,1,0,0,0,1,0,1,1};
    raw[16]=0x40; raw[24]=0xc0;
    CCD2CDGFile cdg(raw,36); unsigned char out[128]{},pal[48]{};
    std::vector<unsigned char> mask;
    assert(cdg.ExtractImage(out,0,pal,&mask));
    assert(mask.size()==32 && mask[0]==2 && mask[1]==0 && out[3]==0 && out[7]==255);
    puts("CD2 clear and OR masks verified");
    original::Frame(true,0);
    original::RenderTiming(true);
    assert(original::Stats().slowFrames==1);
    original::RenderTiming(true);
    assert(original::Stats().slowFrames==1);
    puts("slow frame counted once");
    g.Run();
    assert(g.m_pCurScheme);
    auto &v=g.m_globalVar;
    v.m_playStage=3;
    v.m_playChara=v.m_playShotType=0;
    v.m_playDifficulty=1;
    v.OnBeginGame();
    CStage real;
    real.Initialize();
    ENEMY e{};
    unsigned char loop[769]{};
    for(int i=0;i<768;i+=3){loop[i]=0x81;loop[i+2]=255;}
    e.pScript=e.pScriptBase=loop;
    e.flag=1;
    real.m_pEnemy->StepEnemyScript(&e);
    assert(e.flag==2 && e.pScript==loop+768);
    puts("65536 finite loop instructions, same tick");
    auto& res=*real.m_pStageRes;
    auto sprite=res.m_patternArray.LoadedImage(128);
    assert(sprite && !sprite->GetDataPointer() && !sprite->m_planeBits.empty());
    web::graphics::BeginFrame();
    for(int i=0;i<16;i++){
      res.m_palette[i*3]=(i&2)?255:0;
      res.m_palette[i*3+1]=(i&4)?255:0;
      res.m_palette[i*3+2]=(i&1)?255:0;
    }
    const auto pixel=[&](int x,int y,int r,int b){
      web::graphics::Flush();
      unsigned char rgb[4]{};
      glReadPixels(x,479-y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,rgb);
      printf("pixel %d %d = %d %d %d\n",x,y,rgb[0],rgb[1],rgb[2]);
      assert(rgb[0]==r && rgb[1]==0 && rgb[2]==b);
    };
    glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);
    auto* img=C2DImage::Create2DImage(32,1);
    memcpy(img->GetDataPointer(),out,128);
    img->m_planeBits=mask;
    img->UploadToTexture();
    res.DrawDialogueFace(img,96,128);
    pixel(96,128,255,255);
    pixel(98,128,0,255);
    // Red plane preserves blue. Equal DAC colors prefer the original backdrop index.
    img->m_planeBits.assign(32,15);
    res.DrawStageObjectImagePlaneOR(img,80*16,90*16,2);
    pixel(real.m_playAreaUpperLeftX+80,real.m_playAreaUpperLeftY+90,255,255);
    glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
    res.m_palette[6]=0;
    std::vector<unsigned char> backdrop(384*368,2);
    res.DrawStageObjectImagePlaneOR(img,80*16,90*16,9,backdrop.data());
    pixel(real.m_playAreaUpperLeftX+80,real.m_playAreaUpperLeftY+90,255,255);
    img->Destroy();
    CDialogue& dlg=*real.m_pDialogue;
    dlg.m_bRunning=true;
    dlg.m_dialogBGFadeTimer=36;
    auto* stamp=C2DImage::Create2DImage(32,16);
    memset(stamp->GetDataPointer(),255,32*16*4);
    stamp->UploadToTexture();
    dlg.m_layerOps.push_back({CDialogue::LayerOp::Blit,-1,144,260,stamp});
    unsigned char script[]="\\=255";
    dlg.m_pScript=script; dlg.m_scriptEnd=script+5;
    dlg.m_activeChara=0;
    dlg.StepScript(false);
    glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
    dlg.DrawGraphics();
    pixel(150,304,0,0);
    unsigned char c[4]{};
    glReadPixels(166,479-304,1,1,GL_RGBA,GL_UNSIGNED_BYTE,c);
    assert(c[0]==255 && c[1]==255 && c[2]==255);
    dlg.m_layerOps.clear();
    stamp->Destroy();
    puts("partial 128x128 erase verified");
    real.ResetSound();
    real.RequestSound(3);
    real.m_sePendingPostPresent=true;
    assert(real.m_seFrame==0);
    real.PostPresent(); real.PostPresent();
    assert(real.m_seFrame==1);
    for(int i=0;i<128;i++) {
        assert(original::TramBlinkVisible()==(((i+2)&127)<96));
        original::RenderTiming(false);
    }
    puts("sound commit once and shared blink period verified");
    dlg.m_activeChara=1;
    unsigned char script2[]="\\=4";
    dlg.m_pScript=script2; dlg.m_scriptEnd=script2+3;
    dlg.StepScript(false);
    assert(dlg.m_face[1]==12);
    puts("extended portrait slot verified");
    dlg.m_bRunning=false;
    CTitleScreen t; t.m_fade=100; t.m_introFrame=1000;
    t.m_idleFrame=640;
    th05_key(40,1); t.Step(); th05_key(40,0);
    assert(t.m_quitCode==TITLESCREEN_END_DEMO);
    CTitleScreen t2; t2.m_fade=100; t2.m_introFrame=1000;
    unsigned seed=v.m_titleRandSeed;
    th05_key(90,1); t2.Step(); th05_key(90,0);
    assert(t2.m_quitCode==TITLESCREEN_END_START_GAME && v.m_titleRandSeed==seed);
    CSelectCharaScreen select; select.m_fade=100;
    th05_key(39,1); th05_key(90,1); select.Step();
    th05_key(39,0); th05_key(90,0);
    assert(!select.m_chooseShot && select.m_chara==1);
    select.Step();assert(!select.m_chooseShot);
    select.Step();assert(select.m_chooseShot);
    puts("idle, start seed and simultaneous direction+confirm verified");
    CMusicRoom::BeginOP();
    unsigned state=1;
    bool recreate=false;
    for(auto& row:v.m_scoreSegmentValid) for(bool valid:row) recreate |= !valid;
    if(recreate) for(int i=0;i<20;++i) state=state*0x015A4E35u+1;
    assert(CMusicRoom::Random()==(((state*0x015A4E35u+1)>>16)&32767));
    v.m_playStage=5;v.m_nContinueUsed=0;
    original::EndStage(5,0,false,true);
    CScheme* next=nullptr;int id=0;
    assert(CSchemeSwitcher::SwitchScheme(&next,&id,11,1) && id!=12);delete next;
    original::EndStage(5,0,true,false);
    assert(CSchemeSwitcher::SwitchScheme(&next,&id,11,1) && id==12);delete next;
    puts("OP RNG and ending verdict branches verified");
    real.SetQuitPaletteBlackOut(STAGE_END_ALL_MISSED,16,0);
    for(int i=1;i<=272;++i) {
        assert(real.StepFrame(0)==0);
        assert(real.m_curScrFade==100-6*((i-1)/16));
    }
    assert(real.StepFrame(0)==STAGE_END_ALL_MISSED);
    puts("black out alignment + 17 x 16 verified");
    CMusicRoom room;
    assert(room.Initialize());
    th05_key(90,1);
    for(int i=0;i<=8;i++) {
        room.Step();
        th05_key(90,0);
        assert(room.m_commentFadeStep==i);
        room.Draw();
        web::graphics::Flush();
    }
    puts("music room four mask steps verified");
    CBossStage6 boss;
    boss.m_pStage=&real;
    boss.Initialize();
    boss.m_curPhase=2;
    boss.m_bgState=1;
    boss.m_bgClock=15;
    boss.StepBackgroundPreActor();
    assert(res.m_palette[0]==15 && res.m_palette[2]==15);
    boss.m_curPhase=17;
    boss.m_curPhaseFrame=31;
    boss.Step();
    assert(boss.m_curPhase==0xfe && real.m_bHomingEnemyExist);
    boss.Step();
    assert(!real.m_bHomingEnemyExist);
    puts("palette slot zero and final homing target verified");
    puts("real uploaded BFNT alpha retained, CD2 1 OR 2 = 3");

 }
};
}
int RunRound2Tests(){th5w::PracticeTests::test();return 0;}
