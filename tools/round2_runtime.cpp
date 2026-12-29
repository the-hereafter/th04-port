// Run th04-round2 in a scratch directory containing both archives.
// Access checks are disabled only for this translation unit to exercise the actual VM,
// scene transitions and OpenGL renderer without adding public test APIs.
#include "portable/Platform.hpp"
#include "Game/Game.h"
#include "Game/Stage/Stage.h"
#include "Game/Stage/Chara/Chara.h"
#include "Game/Practice/Practice.h"
#include "gameLib/th5DatFile/CD2CDG/CD2CDGFile.h"
#include "Game/Original/OriginalFeatures.h"
#include "Game/Original/OriginalScenes.h"
#include <algorithm>
#include <cassert>
#include <iterator>
#include <memory>
#include <cstring>
#include <cstdio>
#include "Game/TitleScreen/TitleScreen.h"
#include "Game/HighScoreScreen/HighScoreScreen.h"
#include "Game/SelectCharaScreen/SelectCharaScreen.h"
#include "Game/Stage/Dialogue/Dialogue.h"
#include "Game/SchemeSwitcher.h"
#include "Game/ED/Ending.h"
#include "efs_beeper.hpp"
#include "frame_pacer.hpp"
#include "pmd_synth.hpp"
#include "Game/MusicRoom/MusicRoom.h"
extern "C" void th05_key(int,int);
#include "Game/Stage/Summary/Summary.h"
#include "Game/Stage/Item/Item.h"
#include "Game/Stage/Circle/Circle.h"
#include "Game/Stage/GatherEffect/GatherEffect.h"
#include "Game/Stage/Laser/Laser.h"
#include "Game/Stage/Enemy/Enemy.h"
#include "Game/Stage/PopupNumber/PopupNumber.h"
#include "Game/Stage/CharaBullet/CharaBullet.h"
#include "Game/Stage/SparkEffect/SparkEffect.h"
#include "Game/Stage/Boss/BossCommon.h"
#include "Game/Stage/Boss/BossStage1.h"
#include "Game/Stage/MidBoss/MidBossStage4.h"
#include "third_party/imgui/imgui.h"
#include "Game/Stage/MidBoss/MidBossStage2.h"
#include "Game/Stage/MidBoss/MidBossStage3.h"
#include "Game/Stage/Boss/BossStage3.h"
#include "Game/Stage/FloatingText/FloatingText.h"
#include "Game/Stage/Boss/BossStage2.h"
#include "Game/Stage/Boss/BossStage4.h"
#include "Game/Stage/Boss/BossStage5.h"
#include "Game/Stage/Boss/BossStage6.h"
#include "Game/Stage/Boss/BossStageEx.h"
#include "Game/Stage/EnemyBullet/EnemyBullet.h"
#include "Game/Stage/StageResource.h"
#include "portable/Graphics.hpp"
#include "display_viewport.hpp"
#include "portable/GameText.hpp"

namespace th5w {
struct PracticeTests {
 static std::vector<unsigned char> dialoguePixels(CStage& stage, CDialogue& box, int side,
                                                  const char* reference = nullptr) {
    glClearColor(0,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT);
    const int x = stage.m_playAreaUpperLeftX + (side ? 16 : 128);
    const int y = stage.m_playAreaUpperLeftY + (side ? 176 : 304);
    if (reference) locale::Print(reference,x,y,1,1,1);
    else box.DrawText();
    web::graphics::Flush();
    std::vector<unsigned char> pixels(240*48*4);
    glReadPixels(x,480-y-48,240,48,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    return pixels;
 }
 static void checkDialogueScripts(CStage& stage) {
    auto& v = CGame::GVar();
    const auto language = locale::GameLanguage();
    v.m_playDifficulty = 1;
    stage.m_nContinueUsed = 0;
    for (int lang : {0, 1, 2, 3}) {
        locale::GameLanguage() = locale::Languages[lang];
        int checked = 0;
        for (int player : {0, 1}) for (int route = 0; route < 8; ++route) {
            v.m_playChara = player;
            v.m_playStage = route == 7 ? 4 : route;
            CDialogue box(&stage);
            if (route == 7) box.LoadScript(true);
            assert(box.m_pScript && box.m_pScript < box.m_scriptEnd);
            std::string lastBox[2];
            std::string pending[2];
            for (int tick = 0; tick < 30000; ++tick) {
                if (!box.IsRunning()) {
                    box.Run();
                    if (!box.IsRunning()) break;
                }
                // A real confirm on the wait boundary can also skip the next line.
                // Expire the wait instead to exercise every typewriter step.
                if (box.m_waiting) {
                    box.m_waitReleased = true;
                    box.m_charDelay = 1;
                }
                box.StepWithInput(0);
                // A final gaiji can close the box and switch speakers in the same tick.
                for (int side : {0,1}) {
                    const auto& words = box.m_words[side];
                    const auto& key = box.m_boxKey[side];
                    if (words.empty() || lastBox[side] == key) continue;
                    const char* line = locale::Line(key);
                    if (!lang) {
                        assert(!line && box.m_boxGlyphs == 0);
                    } else {
                        assert(line && *line);
                        // In stage 6 the VM reopens Yuuka's last line while swapping
                        // patterns. No draw occurs between these identical lines.
                        if (!pending[side].empty() && pending[side] != key) {
                            assert(std::strcmp(locale::Line(pending[side]), line) == 0);
                            ++checked;
                        }
                        pending[side] = key;
                        if (box.m_inBox && box.m_activeChara == side) {
                            assert(int(words.size()) <= box.m_boxGlyphs);
                            if (int(words.size()) != box.m_boxGlyphs) continue;
                        }
                        assert(dialoguePixels(stage, box, side) == dialoguePixels(stage, box, side, line));
                        pending[side].clear();
                    }
                    lastBox[side] = key;
                    ++checked;
                }
            }
            assert(pending[0].empty() && pending[1].empty());
            assert(!box.IsRunning());
        }
        std::printf("Dialogue language %d: %d boxes\n", lang, checked);
        assert(checked == 301);
    }
    locale::GameLanguage() = language;
 }
 static void checkAudioFocus() {
    using namespace th04_desktop;
    auto& pack=CGame::s_pCurGame->m_th5Dat2;
    const int song=pack.GetChildFileIndex("ST00.M86");
    assert(song>=0);
    auto play=[&] {
        assert(LoadPmdSong(pack.GetChildFileContentPointer(song),
                           pack.GetChildFileLength(song),0,1.f,false));
        AudioPlay();
    };
    auto audible=[](int blocks=4) {
        std::array<std::int16_t,2048> pcm;
        bool heard=false;
        for (int i=0;i<blocks;++i) {
            pcm.fill(123);
            RenderAudioForTest(pcm.data(),pcm.size()/2);
            for (auto sample:pcm) heard|=sample!=0;
        }
        return heard;
    };
    AudioSetVolume(1.f);
    AudioSetEffectVolume(1.f);
    play();
    assert(audible());
    CPMDPlayer::OnDeactivate();
    assert(!audible());
    play(); // Background track changes must not bypass the focus mute.
    assert(!audible());
    CPMDPlayer::OnActivate();
    assert(audible());
    AudioPause();
    CPMDPlayer::OnDeactivate();
    assert(!audible(16));
    CPMDPlayer::OnActivate();
    assert(!audible()); // Restoring focus must not unpause playback.
    AudioResume();
    assert(audible());
    AudioStop();
    for (bool beep:{false,true}) {
        CPMDPlayer::OnDeactivate();
        AudioPlaySe(1,beep);
        assert(!audible(48));
        CPMDPlayer::OnActivate();
        assert(!audible()); // No backlog of effects.
        AudioPlaySe(1,beep);
        assert(audible());
        audible(48);
    }
    puts("Audio focus: PMD, paused music, FM and beeper effects verified");
 }
 static void checkBeeper() {
    auto& pack=CGame::s_pCurGame->m_th5Dat2;
    const int id=pack.GetChildFileIndex("MIKO.EFS");
    assert(id>=0);
    const auto* bytes=pack.GetChildFileContentPointer(id);
    const auto size=pack.GetChildFileLength(id);
    for (int rate:{44100,48000}) {
        th04::EfsBeeper beeper(rate);
        assert(beeper.load(bytes,size));
        assert(!beeper.load(bytes,0));
        std::array<std::int16_t,256> pcm{};
        for (int effect=1;effect<=15;++effect) {
            beeper.play(effect);
            bool heard=false;
            for (int i=0;i<16;++i) {
                pcm.fill(0);
                beeper.mix(pcm.data(),128);
                for (int j=0;j<256;j+=2) {
                    assert(pcm[j]==pcm[j+1]);
                    heard|=pcm[j]!=0;
                }
            }
            assert(heard);
        }
        beeper.volume(0);
        pcm.fill(0);
        beeper.play(1);
        for (int i=0;i<8;++i) beeper.mix(pcm.data(),128);
        for (auto sample:pcm) assert(!sample);
    }
    puts("MIKO.EFS effects 1-15 at 44.1/48 kHz and mute verified");
 }
 static void checkPmdRhythmAndBoard() {
    auto& pack=CGame::s_pCurGame->m_th5Dat2;
    const int m86Id=pack.GetChildFileIndex("ST00.M86");
    const int m26Id=pack.GetChildFileIndex("ST00.M26");
    assert(m86Id>=0 && m26Id>=0);
    th04::PmdSynth synth86(44100);
    assert(synth86.load_pmd(pack.GetChildFileContentPointer(m86Id),
                            static_cast<std::size_t>(pack.GetChildFileLength(m86Id)), nullptr, false));
    assert(!synth86.board_26_ && synth86.se_channel_==5 && synth86.fm_down_==0 && synth86.rhythm_volume_==48);
    // Advance until multi-drum OPNA ADPCM-A rhythm hits occur in ST00.M86.
    int maxSimultaneous=0;
    unsigned seenDrums=0;
    std::array<std::int16_t,512> pcm{};
    for (int block=0;block<2500;++block) {
        synth86.render_stereo_i16(pcm.data(),256);
        int active=0;
        for (unsigned d=0;d<6;++d) {
            if (synth86.chip_.rhythm_[d].playing) { ++active; seenDrums|=1u<<d; }
        }
        if (active>maxSimultaneous) maxSimultaneous=active;
    }
    assert(seenDrums!=0 && maxSimultaneous>=2);
    // Lowering BGM volume must increase chip_.rhythm_level_ (attenuation) and mute must key off.
    const unsigned fullAtten=synth86.chip_.rhythm_level_;
    assert(synth86.chip_.psg_gain_num_*2==synth86.chip_.psg_gain_den_);
    synth86.set_bgm_volume(0.5f);
    assert(synth86.chip_.rhythm_level_>fullAtten);
    assert(synth86.chip_.psg_gain_num_*4==synth86.chip_.psg_gain_den_);
    synth86.set_bgm_volume(0.0f);
    assert(synth86.chip_.psg_gain_num_==0);
    for (unsigned d=0;d<6;++d) assert(!synth86.chip_.rhythm_[d].playing);
    synth86.set_bgm_volume(1.0f);
    assert(synth86.chip_.rhythm_level_==fullAtten);
    assert(synth86.chip_.psg_gain_num_*2==synth86.chip_.psg_gain_den_);

    // Verify built-in 8 KiB YM2608 ADPCM-A ROM (default), external ROM override,
    // and fallback synthetic PCM drums when ROM is explicitly cleared.
    {
        th04::PmdSynth drumSynth(44100);
        assert(drumSynth.has_rhythm_rom() && drumSynth.chip_.rom_present_);
        drumSynth.chip_.write_low(0x11, 48);
        constexpr std::int32_t kExpectedRomPeaks[6] = {8152, 7720, 7976, 6600, 7200, 7664};
        for (unsigned d=0;d<6;++d) {
            drumSynth.chip_.write_low(static_cast<std::uint8_t>(0x18+d), 0xdf);
            drumSynth.chip_.write_low(0x10, static_cast<std::uint8_t>(1u<<d));
            std::int32_t peak=0;
            for (int s=0;s<16384;++s) {
                std::int32_t l=0, r=0;
                drumSynth.chip_.generate_stereo(l, r);
                peak=std::max(peak, std::abs(l));
            }
            assert(std::abs(peak - kExpectedRomPeaks[d]) <= 64);
            drumSynth.chip_.write_low(0x10, 0xff);
        }
        // Invalid ROM size must be rejected without losing the active ROM.
        std::array<std::uint8_t, 16> badRom{};
        assert(!drumSynth.load_rhythm_rom(badRom.data(), badRom.size()));
        assert(drumSynth.has_rhythm_rom());
        // External 8 KiB ROM overrides the built-in bank cleanly.
        std::array<std::uint8_t, 0x2000> customRom{};
        customRom.fill(0x88);
        assert(drumSynth.load_rhythm_rom(customRom.data(), customRom.size()));
        assert(drumSynth.has_rhythm_rom() && drumSynth.chip_.rhythm_rom_[0] == 0x88);
        // Clearing ROM falls back cleanly to calibrated synthetic PCM drums.
        assert(drumSynth.load_rhythm_rom(nullptr, 0));
        assert(!drumSynth.has_rhythm_rom() && !drumSynth.chip_.rom_present_);
        drumSynth.chip_.write_low(0x11, 48);
        for (unsigned d=0;d<6;++d) {
            drumSynth.chip_.write_low(static_cast<std::uint8_t>(0x18+d), 0xdf);
            drumSynth.chip_.write_low(0x10, static_cast<std::uint8_t>(1u<<d));
            std::int32_t peak=0;
            for (int s=0;s<4096;++s) {
                std::int32_t l=0, r=0;
                drumSynth.chip_.generate_stereo(l, r);
                peak=std::max(peak, std::abs(l));
            }
            assert(peak>=5500 && peak<=9000);
            drumSynth.chip_.write_low(0x10, 0xff);
        }
    }

    // Verify box-filter resampler + DC high-pass filter at both 44.1 kHz and 48 kHz.
    for (int rate : {44100, 48000}) {
        th04::PmdSynth dcSynth(rate);
        dcSynth.loaded_=true;
        dcSynth.paused_=true; // Freeze sequencer so direct SSG registers stay constant.
        dcSynth.chip_.set_psg_gain(16384, 32768);
        dcSynth.chip_.write_low(0x07, 0x3e); // Enable SSG tone A only.
        dcSynth.chip_.write_low(0x00, 100);
        dcSynth.chip_.write_low(0x01, 0);
        dcSynth.chip_.write_low(0x08, 15);
        std::array<std::int16_t,2048> dcBuf{};
        // Let 23 Hz high-pass filter settle (~0.25s).
        for (int b=0;b<12;++b) dcSynth.render_stereo_i16(dcBuf.data(), 1024);
        std::int64_t sum=0;
        int peak=0;
        for (int b=0;b<4;++b) {
            dcSynth.render_stereo_i16(dcBuf.data(), 1024);
            for (std::size_t i=0;i<dcBuf.size();i+=2) {
                sum+=dcBuf[i];
                peak=std::max(peak, std::abs(int(dcBuf[i])));
            }
        }
        const double mean=static_cast<double>(sum)/4096.0;
        assert(std::abs(mean)<60.0 && peak>=1800 && peak<=2800);
    }

    // .M26 (PC-9801-26K) uses FM3 SE, default /DF16, and no OPNA ADPCM-A rhythm.
    th04::PmdSynth synth26(44100);
    assert(synth26.load_pmd(pack.GetChildFileContentPointer(m26Id),
                            static_cast<std::size_t>(pack.GetChildFileLength(m26Id)), nullptr, true));
    assert(synth26.board_26_ && synth26.se_channel_==2 && synth26.fm_down_==16);
    for (int block=0;block<200;++block) {
        synth26.render_stereo_i16(pcm.data(),256);
        for (unsigned d=0;d<6;++d) assert(!synth26.chip_.rhythm_[d].playing);
    }
    puts("PMD86 polyphonic OPNA rhythm, 0x11 attenuation and PMD26 board mode verified");
 }
 static void checkClearBonus() {
    auto stage=std::make_unique<CStage>();
    stage->Initialize();
    auto& g=CGame::GVar();
    const int rank=g.m_playDifficulty;
    assert(!stage->m_pBoss);
    stage->m_pBoss=new CBossStage4;
    stage->m_pBoss->m_pStage=stage.get();
    CSummary::Snapshot bonus{};
    bonus.raw=123457;
    // MAIN 24783-24903 multiplies and truncates separately after each modifier.
    constexpr int lives[]={10,7,5,3}, credit[]={10,8,6,4}, difficulty[]={5,10,12,14,10};
    for (int l=0;l<4;++l) for (int c=0;c<4;++c) for (int d=0;d<5;++d) {
        stage->m_nLifeOnContinue=l+3;
        stage->m_nContinueUsed=c;
        g.m_playDifficulty=d;
        stage->m_pBoss->m_bSuccessDefeat=true;
        const auto expected=bonus.raw*lives[l]/10*credit[c]/10*difficulty[d]/10;
        assert(stage->m_pSummary->ApplyModifiers(bonus)==expected);
        stage->m_pBoss->m_bSuccessDefeat=false;
        assert(stage->m_pSummary->ApplyModifiers(bonus)==0);
    }
    g.m_playDifficulty=rank;
    auto scores=std::make_unique<CGlobalVariableAndStatistics>();
    std::memset(scores->m_bExtraPlayable,0,sizeof(scores->m_bExtraPlayable));
    for (int r=0;r<5;++r) for (int bits=0;bits<=3;++bits) {
        std::memset(scores->m_clearFlags,0,sizeof(scores->m_clearFlags));
        scores->m_clearFlags[1][r]=bits;
        for (int shot=0;shot<2;++shot) {
            assert(!scores->ExtraUnlocked(0,shot));
            assert(scores->ExtraUnlocked(1,shot)==(r>=1 && r<=3 && (bits&(1<<shot))));
        }
    }
    puts("clear bonus modifiers, timeout and per-shot unlocks verified");
 }
 static void checkEndings() {
    auto& g=CGame::GVar();
    const int bgm=g.m_bgmMode, ch=g.m_playChara, shot=g.m_playShotType, rank=g.m_playDifficulty;
    g.m_playDifficulty=1;
    for (int style=0;style<4;++style) for (int good=0;good<2;++good) {
        g.m_playChara=style/2;
        g.m_playShotType=style%2;
        g.m_bgmMode=0;
        CEnding ending;
        ending.Initialize(good);
        assert(ending.m_scene==CEnding::Scene::Script);
        int steps=0;
        while (ending.m_scene==CEnding::Scene::Script && steps<30000) {
            th05_key(90,(steps++/3)&1);
            ending.Step();
        }
        th05_key(90,0);
        assert(ending.m_scene==CEnding::Scene::Staff);
        int cues=0;
        while (ending.m_scene==CEnding::Scene::Staff && steps<40000) {
            cues|=1<<ending.m_staffCue;
            if (ending.m_staffAge==1) ending.Draw();
            ending.Step();
            ++steps;
        }
        assert(cues==0x7ff && ending.m_scene==CEnding::Scene::Done);
        assert(ending.m_staffPage==1 && ending.m_staffVisible==(1u<<8));
    }
    {
        // input_s.asm keeps Shift separate and never puts Ctrl into key_det.
        CEnding text;
        text.Initialize(1);
        text.m_waitKey=true;
        text.m_waitReleased=false;
        text.m_wait=10;
        th05_key(17,1);
        th05_key(16,1);
        text.Step();
        assert(text.m_waitReleased && text.m_wait==10);
        th05_key(16,0);
        th05_key(17,0);
        text.Step();
        th05_key(17,1);
        text.Step();
        th05_key(17,0);
        assert(text.m_wait==8);
    }
    // Simulate an unavailable PMD device despite a nonzero BGM setting.
    CEnding silent;
    silent.Initialize(1);
    g.m_bgmMode=1;
    silent.m_waitMeasure=3;
    silent.m_wait=3;
    silent.Step();
    assert(silent.m_wait==2);
    g.m_bgmMode=0;
    assert(silent.StartStaff()==0);
    g.m_bgmMode=1;
    assert(!silent.m_musicLoaded);
    int frames=0;
    while (frames<5000 && silent.m_scene!=CEnding::Scene::Done) {
        silent.Step();
        ++frames;
    }
    // Initial fade, 11 waits sharing a transition tick, 15 dissolves, three fades.
    assert(frames==205+64+10*160-11+15*126+3*69);
    assert(silent.m_scene==CEnding::Scene::Done);
    g.m_bgmMode=bgm;
    g.m_playChara=ch;
    g.m_playShotType=shot;
    g.m_playDifficulty=rank;
    puts("all eight endings, eleven staff cues and unavailable audio verified");
 }
 static void checkBossAttackLimits() {
    auto stage=std::make_unique<CStage>();
    stage->Initialize();
    auto& g=CGame::GVar();
    const int player=g.m_playChara, rank=g.m_playDifficulty;
    stage->m_curFrame=101;
    auto setup=[&](CBoss& boss,int phase,int frame,int mode) {
        stage->m_pCharaBullet->Initialize();
        stage->m_pEnemyBullet->Initialize();
        stage->m_pItem->Initialize();
        boss.m_pStage=stage.get();
        boss.Initialize();
        boss.m_curMode=mode;
        boss.m_curPhase=phase;
        boss.m_curPhaseFrame=frame;
        boss.m_curPhaseEndHP=0;
        boss.m_curHP=1;
        boss.m_bSuccessDefeat=false;
    };
    auto addShot=[&](CBoss& boss) {
        auto* shot=stage->m_pCharaBullet->Allocate(boss.m_curX,boss.m_curY,0,1);
        assert(shot);
        shot->inHitSnapshot=true;
    };
    CBossStage1 orange;
    CBossStage2 kurumi;
    CBossStage3 elly;
    CBossStage4 duel;
    CBossStage5 yuuka5;
    CBossStage6 yuuka6;
    CBossStageEx extra;
    // Each sample starts just before the original hit-test increment.
    const auto lastHit=[&](CBoss& boss,int phase,int lastAward,int mode=0) {
        for (int f:{lastAward-1,lastAward}) {
            setup(boss,phase,f,mode);
            if (&boss==&extra) extra.m_gengetsu=phase==8;
            addShot(boss);
            boss.Step();
            assert(boss.m_curHP==0 && boss.m_curPhase==phase+1);
            assert(boss.m_bSuccessDefeat==(f<lastAward));
        }
    };
    g.m_playChara=1;
    // Both ring openers explicitly write the outlined blue pattern.
    for (int phase:{2,4}) {
        setup(kurumi,phase,96,0);
        kurumi.m_curHP=4800;
        stage->m_pEnemyBullet->SharedTemplate().bulletImg=52;
        kurumi.Step();
        assert(stage->m_pEnemyBullet->TemplatePatnum()==55);
    }
    lastHit(orange,4,600,1);     // MAIN 20542-20555
    lastHit(kurumi,5,599,1);     // MAIN 19616-19629
    lastHit(duel,11,999);        // MAIN 27802-27814
    lastHit(yuuka5,17,999);      // MAIN 14648-14660
    lastHit(yuuka6,16,2499);     // MAIN 22950-22962
    lastHit(extra,6,3999);       // MAIN 18309-18321
    lastHit(extra,8,4999);       // MAIN 29424-29436
    setup(kurumi,5,698,1);
    kurumi.Step();
    assert(kurumi.m_curPhase==5 && kurumi.m_curPhaseFrame==699);
    kurumi.Step();
    assert(kurumi.m_curPhase==6 && !kurumi.m_bSuccessDefeat);

    // MAIN 24362-24442. Cycle 32 sets HP to zero and falls through
    // to the hit test. Cycle 40 bypasses it after the fourth HP gate.
    for (int tier=0;tier<=4;++tier) {
        setup(elly,3,32,-1);
        elly.m_tier=tier;
        elly.m_nModeChange=8*(tier+1)-1;
        elly.m_curHP=6000-1500*tier;
        elly.Step();
        assert(elly.m_curPhase==(tier>=3?4:3));
        assert(elly.m_bSuccessDefeat==(tier==3));
        if (tier<4) assert(elly.m_curHP==6000-1500*(tier+1));
    }
    constexpr int spread[] = {255,128,32,8};
    constexpr int orbs[] = {4,6,8,12};
    constexpr int radius5[] = {144,160,168,180};
    constexpr int radius6[] = {48,64,80,96};
    constexpr int spins[] = {1,1,2,4};
    for (int d=0;d<4;++d) {
        g.m_playDifficulty=d;
        // MAIN 20070-20133. Easy skips every other volley.
        stage->m_playerPerformance=16;
        for (int sf:{100,104}) for (int hp:{700,701}) {
            setup(orange,3,1,1);
            stage->m_curFrame=sf;
            orange.m_curX=192*16;
            orange.m_curY=64*16;
            orange.m_curHP=hp;
            orange.Step();
            int count=0;
            for (const auto& b:stage->m_pEnemyBullet->m_bullets) count+=b.flag!=0;
            // Counts after bullet_template_tune and the minimum one spawn.
            constexpr int highHP[]={1,1,1,2}, lowHP[]={1,2,3,8};
            const int perSide=hp>700 ? highHP[d] : lowHP[d];
            assert(count==((d==0 && sf==104) ? 0 : perSide*2));
        }
        stage->m_curFrame=101;
        setup(kurumi,5,16,1);
        assert(kurumi.m_spreadInterval==spread[d]);
        setup(duel,4,32,0);
        duel.Step();
        int active=0;
        for (const auto& orb:duel.m_orbs) active+=orb.active;
        assert(active==orbs[d]);
        setup(yuuka5,2,1,1);
        assert(yuuka5.m_laserRadius==radius5[d]);
        // MAIN 1B694 and 1B710. Both clone phases start a new sequence.
        // A first draw equal to the previous phase's last mode must be accepted.
        for (int phase : {7,11}) {
            setup(yuuka6,phase,0,0);
            yuuka6.m_lastTwinMode=1;
            yuuka6.Step();
            assert(yuuka6.m_curPhase==phase+1 && yuuka6.m_curMode==-1);
            auto& rng=original::Demo();
            const auto cursor=rng.ringIndex;
            const auto a=rng.ring[1], b=rng.ring[2], c=rng.ring[3];
            rng.ringIndex=0;
            rng.ring[1]=1; rng.ring[2]=0; rng.ring[3]=2;
            yuuka6.m_curPhaseFrame=128;
            yuuka6.Step();
            assert(yuuka6.m_curMode==1 && rng.ringIndex==2);
            rng.ring[1]=a; rng.ring[2]=b; rng.ring[3]=c;
            rng.ringIndex=cursor;
        }
        setup(yuuka6,14,48,0);
        assert(yuuka6.m_laserRadius==radius6[d] && yuuka6.m_spinRing==spins[d]);
        yuuka6.m_pose=CBossStage6::Shield;
        original::Demo().ringIndex=0;
        yuuka6.ShieldAttack();
        assert(original::Demo().ringIndex==(d==0?0:1));
        const int end=d>=2?156:144;
        yuuka6.m_curPhaseFrame=end-1;
        yuuka6.ShieldAttack();
        assert(yuuka6.m_curMode==0);
        yuuka6.m_curPhaseFrame=end;
        yuuka6.ShieldAttack();
        assert(yuuka6.m_curMode==-1 && yuuka6.m_curPhaseFrame==0);
    }

    // Only Mugetsu drops items on the cycle limit.
    for (bool gengetsu:{false,true}) {
        setup(extra,2,gengetsu?64:17,-1);
        extra.m_gengetsu=gengetsu;
        extra.m_nModeChange=gengetsu?21:35;
        extra.m_curPhaseEndHP=gengetsu?14700:3700;
        extra.m_curHP=gengetsu?18700:9400;
        const auto before=stage->m_curScore;
        extra.Step();
        assert(extra.m_curPhase==3 && stage->m_curScore==before);
        assert(bool(stage->m_pItem->m_item[0].flag)==!gengetsu);
        assert(bool(stage->m_pItem->m_item[4].flag)==!gengetsu);
        assert(!stage->m_pItem->m_item[5].flag);
        assert(stage->m_pEnemyBullet->GetClearBulletTimeLeft()==(gengetsu?0:20));
    }
    // MAIN 29392-29406. At 1500 phase advancement skips the hit.
    for (int f:{1499,1500}) {
        setup(extra,7,f,-1);
        extra.m_gengetsu=true;
        extra.m_curPhaseEndHP=3000;
        extra.m_curHP=3001;
        const auto before=stage->m_curScore;
        addShot(extra);
        extra.Step();
        assert(extra.m_curPhase==8 && extra.m_curHP==3000);
        assert((stage->m_curScore!=before)==(f<1500));
        assert(bool(stage->m_pItem->m_item[0].flag)==(f<1500));
    }
    g.m_playChara=0;
    setup(duel,2,64,-1);
    duel.m_nModeChange=51;
    duel.m_curHP=6000;
    addShot(duel);
    duel.Step();
    assert(duel.m_curHP==6000 && duel.m_curPhase==3 && !duel.m_bSuccessDefeat);
    g.m_playChara=player;
    g.m_playDifficulty=rank;
    puts("final attacks: last eligible hit, timeout and cycle boundaries");
 }
 static void checkBossDefeatZap() {
    auto stage=std::make_unique<CStage>();
    stage->Initialize();
    auto& zap=stage->m_pEnemyBullet->m_noEnemyBullet;
    CBossStageEx extra;
    const auto run=[&](CBoss& boss,int phase,int units) {
        boss.m_pStage=stage.get();
        for (bool success:{false,true}) {
            stage->m_pEnemyBullet->Initialize();
            boss.Initialize();
            if (&boss==&extra) extra.m_gengetsu=phase==9;
            boss.m_curPhase=phase;
            boss.m_curPhaseFrame=31;
            boss.m_bSuccessDefeat=success;
            // MAIN writes the phase result even when it is zero. Seed a
            // nonzero zap frame to distinguish overwriting from doing nothing.
            zap=7;
            stage->m_bHomingEnemyExist=false;
            const int score=stage->m_curScore;
            boss.Step();
            assert(boss.m_curPhase==0xfe && boss.m_curPhaseFrame==0);
            assert(zap==int(success));
            // The next player update still aims at the boss on entry to 0xfe.
            assert(stage->m_bHomingEnemyExist);
            assert(stage->m_homingEnemyX==boss.m_curX && stage->m_homingEnemyY==boss.m_curY);
            assert(stage->m_curScore-score==(success ? (units*1280)&65535 : 0));
        }
    };
    CBossStage1 orange; run(orange,5,10);
    CBossStage2 kurumi; run(kurumi,6,20);
    CBossStage3 elly; run(elly,4,40);
    CBossStage4 duel;
    auto& game=CGame::GVar();
    const int player=game.m_playChara;
    game.m_playChara=0; run(duel,3,40);
    game.m_playChara=1; run(duel,12,40);
    game.m_playChara=player;
    CBossStage5 yuuka5; run(yuuka5,18,60);
    CBossStage6 yuuka6; run(yuuka6,17,70);
    run(extra,7,200);
    run(extra,9,200);
    puts("boss defeat writes the zap result and awards only a successful clear");
 }
 static void checkBossDamageAndDrops() {
    auto stage=std::make_unique<CStage>();
    stage->Initialize();
    CBossStage6 boss;
    boss.m_pStage=stage.get();
    boss.m_curX=192*16;
    boss.m_curY=96*16;
    boss.m_bossDmgAreaHalfWidth=boss.m_bossDmgAreaHalfHeight=16*16;
    boss.m_curHP=101;
    boss.m_curPhaseEndHP=100;
    auto& shots=*stage->m_pCharaBullet;
    // Synthetic overflow. Score takes the word, boss.damage_this_frame a byte.
    for (int extra:{1,2}) {
        shots.Initialize();
        for (int damage:{255,extra*2}) {
            auto* shot=shots.Allocate(boss.m_curX,boss.m_curY,0,damage);
            assert(shot);
            shot->inHitSnapshot=true;
        }
        const int score=stage->m_curScore;
        const bool ended=boss.ApplyDamageAndCheckPhaseEnd();
        assert(stage->m_curScore-score==255+extra);
        assert(boss.m_HPLostThisFrame==extra-1 && boss.m_curHP==102-extra);
        assert(ended==(extra==2) && boss.m_bHitThisFrame==ended);
    }
    stage->m_practiceSeekDamage=1;
    boss.m_curHP=2400;
    const bool skipped=boss.ApplyDamageAndCheckPhaseEnd();
    assert(skipped);
    stage->m_practiceSeekDamage=0;
    auto& items=*stage->m_pItem;
    for (int power:{123,124,127,128}) {
        items.Initialize();
        stage->m_pChara->SetPower(power);
        stage->m_pEnemyBullet->ResetClearBulletTimeLeft(0);
        original::Demo().ringIndex=0;
        boss.m_curPhaseFrame=39;
        boss.m_curMode=boss.m_nModeChange=4;
        boss.m_bTimeoutPhaseEnd=true;
        boss.EndPhase(80,0);
        assert(!items.m_item[0].flag && original::Demo().ringIndex==0);
        assert(!stage->m_pEnemyBullet->GetClearBulletTimeLeft());
        assert(boss.m_curPhaseFrame==0 && boss.m_curMode==0 && boss.m_nModeChange==0);
        const int score=stage->m_curScore;
        boss.AddDefeatScoreAndPopupNumbers(60);
        assert(stage->m_curScore-score==11264 && original::Demo().ringIndex==120);
        boss.EndPhase(40,0);
        assert(original::Demo().ringIndex==130 && boss.m_bTimeoutPhaseEnd);
        assert(boss.m_curHP==80 && boss.m_curPhaseEndHP==40);
        assert(stage->m_pEnemyBullet->GetClearBulletTimeLeft()==20);
        for (int i=0;i<5;++i) {
            const int kind=power==128 ? ITEM_POINT : power==123 && i==2 ? ITEM_BIGPOWER : ITEM_POWER;
            assert(items.m_item[i].flag && items.m_item[i].itemType==kind);
        }
        assert(!items.m_item[5].flag);
    }
    puts("boss damage width, timeout, score and drop thresholds");
 }
 static void checkFontCells() {
    // Compare actual masks with the same glyphs rendered in their native mode.
    // No font-specific bitmaps or installed-font assumptions.
    for (int size : {12,16}) for (bool ui : {false,true}) {
        const auto render=[&](const char* text,int cells,bool chinese) {
            const int width=cells*size/2;
            std::vector<unsigned char> pixels(width*16*4);
            th04_desktop::RasterTextRgba(text,int(strlen(text)),65001,pixels.data(),width,chinese,ui,size);
            return pixels;
        };
        const auto english=render("Bomb",4,false);
        assert(render("Bomb",4,true)==english);
        assert(render("Alice Maestra",13,true)==render("Alice Maestra",13,false));
        const auto han=render(u8"\u5e7b",2,true);
        const auto kana=render(u8"\u30ec",2,false);
        const auto mixed=render(u8"Bomb\u5e7b\u30ecBomb",12,true);
        for (int row=0;row<16;++row) {
            const auto* line=mixed.data()+row*6*size*4;
            const auto* latin=english.data()+row*2*size*4;
            assert(!memcmp(line,latin,2*size*4));
            assert(!memcmp(line+2*size*4,han.data()+row*size*4,size*4));
            assert(!memcmp(line+3*size*4,kana.data()+row*size*4,size*4));
            assert(!memcmp(line+4*size*4,latin,2*size*4));
        }
    }
    puts("mixed-script glyph faces and cell positions verified");
 }
 static void checkShortPress(CGlobalVariableAndStatistics& v) {
    static_assert(ExtraOptions{}.shortPress);
    const auto saved=v.m_options;
    v.m_options.shortPress=true;
    v.m_playStage=0;
    v.OnBeginGame();
    auto stage=std::make_unique<CStage>();
    stage->Initialize();
    web::ClearKeys();
    const auto tap=[](int key){th05_key(key,1);th05_key(key,0);};
    const auto frame=[&](int expected) {
        const auto raw=CCommonFunctionInput::GetAllKeyState();
        assert(stage->ReadFrameInput(raw));
        web::DiscardShortPress(); // Same boundary as th05_tick, even when disabled.
        assert(stage->m_curGameKeyState==expected);
        assert(v.m_replay.m_keyState[0].back()==expected);
    };
    tap(VK_RIGHT);frame(8);frame(0);
    th05_key(VK_LEFT,1);frame(4);frame(4);
    th05_key(VK_LEFT,1);th05_key(VK_LEFT,0);frame(0); // Ignore auto-repeat.
    tap(VK_LEFT);tap(VK_UP);frame(1); // No overlap: last tap only.
    th05_key(VK_LEFT,1);th05_key(VK_UP,1);th05_key(VK_LEFT,0);th05_key(VK_UP,0);frame(5);
    th05_key(VK_LEFT,1);th05_key(VK_UP,1);th05_key(VK_LEFT,0);frame(1);th05_key(VK_UP,0);
    th05_key(VK_UP,1);tap(VK_RIGHT);th05_key(VK_UP,0);frame(9);
    tap(VK_LEFT);th05_key(VK_RIGHT,1);frame(8);th05_key(VK_RIGHT,0);
    th05_key(VK_LSHIFT,1);tap(VK_RIGHT);th05_key(VK_LSHIFT,0);frame(0x48);
    tap(VK_SHIFT);tap(VK_RIGHT);frame(8);
    tap(VK_RIGHT);th05_key(VK_SHIFT,1);frame(8);frame(0x40);th05_key(VK_SHIFT,0);
    tap(VK_SHIFT);frame(0x40);frame(0);
    th05_key(VK_RIGHT,1);tap(VK_RSHIFT);frame(0x48);frame(8);th05_key(VK_RIGHT,0);
    tap(103);frame(0x100);tap(105);frame(0x200);tap(97);frame(0x400);tap(99);frame(0x800);
    tap('X');tap('X');tap('Z');frame(0x30);frame(0);
    tap(VK_SPACE);frame(0x20);frame(0);
    tap(VK_ESCAPE);tap(VK_CONTROL);tap(VK_RETURN);frame(0);
    tap('X');web::ClearKeys();frame(0);
    tap('Z');web::DiscardShortPress();frame(0);
    v.m_options.shortPress=false;
    tap(VK_LEFT);tap('X');frame(0);th05_key('Z',1);frame(0x20);th05_key('Z',0);
    v.m_options.shortPress=true;
    frame(0);
    assert(v.m_replay.CloseStage());
    assert(v.m_replay.OpenStage(0,true));
    v.m_bReplayMode=true;
    tap('X');assert(stage->ReadFrameInput(0));
    assert(stage->m_curGameKeyState==8); // Only the recorded right tap.
    web::ClearKeys();
    v.m_bReplayMode=false;
    v.m_options=saved;
    puts("short taps: held, repeats, chords, Shift, keypad, Bomb, focus, toggle and replay verified");
 }
 static void checkDisplayAspect(const ExtraOptions& options) {
    using th04_desktop::DisplayViewport;
    constexpr auto native=DisplayViewport::fit(1920,1080,0);
    static_assert(native.width==1728 && native.height==1080 && native.left==96 && native.top==0);
    static_assert(DisplayViewport::fit(1920,1080,1).width==1440);
    static_assert(DisplayViewport::fit(1280,800,2).top==40);
    static_assert(DisplayViewport::fit(960,720,3).height==720);
    double x=0,y=0;
    const auto odd=DisplayViewport::fit(1280,801,2);
    assert(odd.top==40 && odd.height==720);
    assert(!odd.mapPointer(0,39,x,y) && !odd.mapPointer(0,760,x,y));
    assert(odd.mapPointer(640,400,x,y) && x==320 && y==240);
    assert(!native.mapPointer(95,0,x,y) && !native.mapPointer(1824,0,x,y));
    assert(native.mapPointer(96,0,x,y) && x==0 && y==0);

    // A red margin must never reach the window. The top and bottom game
    // scanlines have distinct colors to catch clipping or a vertical flip.
    int w,h;
    th04_desktop::GetDrawableSize(&w,&h);
    const auto pixel=[](int x,int y,int r,int g,int b) {
        unsigned char c[4]{};
        glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,c);
        assert(c[0]==r && c[1]==g && c[2]==b);
    };
    auto display=options;
    for(int mode=0;mode<4;++mode) {
        display.aspect=mode;
        display.ApplyAspect();
        const auto vp=DisplayViewport::fit(w,h,mode);
        web::graphics::BeginFrame();
        glDisable(GL_SCISSOR_TEST);
        glClearColor(1,0,0,1);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);
        glScissor(0,40,640,400);
        glClearColor(0,1,0,1);
        glClear(GL_COLOR_BUFFER_BIT);
        glScissor(0,439,640,1);
        glClearColor(0,0,1,1);
        glClear(GL_COLOR_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
        web::graphics::Present();
        pixel(vp.left,h-vp.top-1,0,0,255);
        pixel(vp.left+vp.width-1,h-vp.top-vp.height,0,255,0);
        if(vp.left) pixel(vp.left-1,h/2,0,0,0);
        if(vp.top) pixel(w/2,h-vp.top,0,0,0);
    }
    options.ApplyAspect();
    web::graphics::BeginFrame();
    glClearColor(0,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT);
    puts("desktop aspect ratios, crop and pointer bounds verified");
 }
 static void test(){
    checkFontCells();
    CGame g; CGame::s_pCurGame=&g; g.m_globalVar.m_playStage=0;
    static_assert(th04boss::NextGauge(0, 128, 128) == 1);
    static_assert(th04boss::NextGauge(128, 64, 128) == 65);
    static_assert(th04boss::NextGauge(128, 127, 128) == 128);
    static_assert(th04boss::NextGauge(128, 0, 128) == 0);
    static_assert(th04boss::NextGauge(128, -1, 128) == 0);
    static_assert(original::math::SnapToPixel(-17)==-32);
    static_assert(original::math::SnapToPixel(-1)==-16);
    static_assert(original::math::SnapToPixel(15)==0);
    static_assert(original::math::SnapToPixel(16)==16);
    static_assert(CEnemyBullet::HostSlot(239)==239);
    static_assert(CEnemyBullet::HostSlot(240)==ENEMY_BULLET_N_RECORD_DOT);
    static_assert(CEnemyBullet::HostSlot(439)==ENEMY_BULLET_N_RECORD_DOT+199);
    CStage s;
    {
        CPopupNumber numbers(&s);
        numbers.Step();
        numbers.AddNumber(512,512,100,CPopupNumber::Color::White);
        assert(numbers.m_visibleCount==0);
        numbers.Step();
        assert(numbers.m_visibleCount==1 && numbers.m_visibleSlots[0]==0);
        numbers.AddNumber(512,512,100,CPopupNumber::Color::Yellow);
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
    original::CompleteFrame();
    original::RenderTiming(true);
    assert(original::Stats().slowFrames==1);
    original::RenderTiming(true);
    assert(original::Stats().slowFrames==1);
    puts("slow frame counted once");
    g.Run();
    assert(g.m_pCurScheme);
    checkDisplayAspect(g.m_globalVar.m_options);
    auto &v=g.m_globalVar;
    // ReC98 th04/formats/scoredat/recreate.cpp, OP and MAINE.
    for (int ch=0;ch<2;++ch) for (int rank=0;rank<5;++rank) {
        if (v.m_scoreSegmentValid[ch][rank]) continue;
        for (int row=0;row<10;++row) {
            assert(v.m_highScore[ch][rank][row]*10==(10-row)*10000);
            assert(v.m_highScoreFlag[ch][rank][row]==5-row/2);
        }
    }
    if (!v.m_scoreSegmentValid[0][1]) {
        v.m_playChara=v.m_playShotType=v.m_playStage=0;
        v.m_playDifficulty=1;
        v.m_runTurboMode=true;
        for (int units:{999,1000,10000}) {
            v.m_curScore=units;
            CHighScoreScreen screen;
            screen.Initialize(false,false);
            assert(screen.m_entryRow==(units<1000 ? -1 : units==1000 ? 9 : 0));
        }
        puts("native default score cutoffs and equal-score placement verified");
    }
    {
        const bool turbo=v.m_runTurboMode;
        for (int rank=0;rank<4;++rank) for (int perf:{4,16,32}) {
            const int limit=24+perf+rank*8;
            for (bool fast:{false,true}) for (int frame:{100,101}) for (int count:{limit-1,limit}) {
                v.m_runTurboMode=fast;
                original::BeginTimingFrame();
                original::BulletSlowdown(count,frame,rank,perf);
                assert(original::FrameDelay()==(!fast && frame==100 && count>=limit ? 2 : 1));
            }
        }
        v.m_runTurboMode=turbo;
        original::BeginTimingFrame();
    }
    v.m_playChara=v.m_playShotType=0;
    v.m_playDifficulty=1;
    checkShortPress(v);
    {
        v.m_bPracticeMode=true;
        v.m_playStage=3;
        v.m_practiceConfig=practice::Config();
        auto& preset=v.m_practiceConfig;
        preset.mode=1;
        preset.stage=3;
        preset.lives=3;
        int passed=0;
        for (int threshold : {3000000,8000000,15000000,22000000,30000000}) {
            preset.score=threshold-10;
            v.OnBeginGame();
            assert(v.m_extendsGained==passed && v.m_nCurLife==4);
            {
                auto stage=std::make_unique<CStage>();
                stage->Initialize();
                ++stage->m_curScore;
                stage->StepScore();
                assert(stage->m_extendsGained==passed+1 && stage->m_nCurLife==5);
                v.m_replay.CloseStage();
            }
            preset.score=threshold;
            v.OnBeginGame();
            ++passed;
            assert(v.m_extendsGained==passed && v.m_nCurLife==4);
        }
        // Start ten points below 60M. At 68M the old digit check
        // could award several skipped extends on consecutive score steps.
        for (bool playback : {false,true}) {
            v.m_bReplayMode=playback;
            if (!playback) preset.score=59999990;
            v.OnBeginGame();
            auto stage=std::make_unique<CStage>();
            stage->Initialize();
            assert(stage->m_drawScore==5999999 && stage->m_nCurLife==4);
            assert(stage->m_extendsGained==5);
            stage->m_curScore=6800004;
            stage->m_drawScore=6800000;
            const int rank=stage->m_playerPerformance;
            for (int i=0;i<4;++i) stage->StepScore();
            assert(stage->m_nCurLife==4 && stage->m_playerPerformance==rank);
            if (!playback) v.m_replay.PutNextdata(0);
            v.m_replay.CloseStage();
        }
        v.m_bPracticeMode=v.m_bReplayMode=false;
        puts("practice and replay skip preset extends and award newly crossed thresholds");
    }
    {
        // MAIN keeps the unpaid part of the tally for the next stage.
        v.m_playStage=0;
        v.OnBeginGame();
        {
            auto first=std::make_unique<CStage>();
            first->Initialize();
            first->SetDream(7);
            first->m_curScore=450000;
            first->m_drawScore=299999;
            first->m_drawScoreDelta=6111;
            first->m_extendsGained=0;
            first->SetQuit(STAGE_END_CLEAR);
            first->m_nQuitFrameLeft=0;
            const int result=first->StepQuit();
            assert(result==STAGE_END_CLEAR);
        }
        v.m_playStage=1;
        auto next=std::make_unique<CStage>();
        next->Initialize();
        assert(next->GetDream()==0 && next->GetDreamScore()==0 && v.m_replay.m_curDream[1]==0);
        assert(next->m_curScore==450000 && next->m_drawScore==299999);
        const int lives=next->m_nCurLife;
        next->StepScore();
        assert(next->m_drawScore==306110 && next->m_nCurLife==lives+1);
        puts("pending stage bonus rolls into an extend after transition");
    }
    {
        // CONTINUE ranks the rolled digits, including a tie at the cutoff.
        v.m_playStage=0;
        v.OnBeginGame();
        v.m_runTurboMode=true;
        auto stage=std::make_unique<CStage>();
        stage->Initialize();
        const int last=v.m_highScore[0][1][9];
        assert(last>0);
        stage->m_drawScore=last-1;
        stage->m_curScore=last+1;
        const auto seed=original::Demo().seed;
        stage->CommitContinueAccept();
        assert(original::Demo().seed==seed && v.m_highScore[0][1][9]==last);
        stage->m_drawScore=stage->m_curScore=last;
        // Match the units digit as well, even with scores from a prior test run.
        stage->m_nContinueUsed=v.m_highScoreContinues[0][1][9];
        stage->CommitContinueAccept();
        assert(original::Demo().seed==seed*0x015a4e35u+1u);
        assert(v.m_highScoreName[0][1][9][0]==0xac);
        puts("continue uses rolled score, awards ties and draws both score keys in one PRNG call");
    }
    {
        // _continues_used aliases _score[0]. MAINE ranks all eight digits.
        v.m_playStage=0;
        v.OnBeginGame();
        v.m_runTurboMode=true;
        auto stage=std::make_unique<CStage>();
        stage->Initialize();
        const int top=v.m_highScore[0][1][0];
        stage->m_drawScore=stage->m_curScore=top+1;
        stage->m_nContinueUsed=1;
        stage->CommitContinueAccept();
        v.LoadHighScore();
        v.m_curScore=top+1;
        v.m_nContinueUsed=0;
        CHighScoreScreen lower;
        lower.Initialize(false,false);
        assert(lower.m_entryRow==1);
        assert(CHighScoreScreen::Points(lower.m_table[0][1][0])==(top+1)*10+1);
        v.m_nContinueUsed=2;
        const auto stats=original::Stats();
        original::EndStage(0,v.m_curScore,false,true);
        assert(original::Stats().finalScore==(top+1)*10+2);
        original::Stats()=stats;
        CHighScoreScreen higher;
        higher.Initialize(false,false);
        assert(higher.m_entryRow==0);
        higher.SaveEntry();
        v.LoadHighScore();
        CHighScoreScreen saved;
        saved.Initialize(true,false);
        assert(CHighScoreScreen::Points(saved.m_table[0][1][0])==(top+1)*10+2);
        assert(CHighScoreScreen::Points(saved.m_table[0][1][1])==(top+1)*10+1);
        v.OnBeginGame();
        stage=std::make_unique<CStage>();
        stage->Initialize();
        assert(stage->m_drawHighScore==top+1 && stage->m_drawHighScoreContinues==2);
        stage->m_drawScore=top;
        stage->m_curScore=top+1;
        stage->StepScore();
        assert(!stage->m_hiscorePopupShown);
        stage->m_drawScore=top;
        stage->m_nContinueUsed=2;
        stage->StepScore();
        assert(stage->m_hiscorePopupShown);
        puts("continue digit ranks and survives score save/reload");
    }
    for (int late:{0,1}) {
        v.m_playStage=0;
        v.OnBeginGame();
        auto stage=std::make_unique<CStage>();
        stage->Initialize();
        auto& player=*stage->m_pChara;
        auto& bullets=*stage->m_pEnemyBullet;
        stage->m_curGameKeyState=0;
        stage->m_nCurLife=3;
        stage->m_nCurBomb=1;
        stage->m_playerPerformance=24;
        stage->SetDream(3);
        player.SetPower(120);
        assert(player.m_invulnerableTimeLeft==64);
        player.m_bMiss=true;
        player.m_invulnerableTimeLeft=2;
        player.Step();
        assert(!player.m_bMiss && player.m_nextLifeComeTimeLeft==0);
        player.m_bMiss=true;
        for (int i=0;i<7+late;++i) player.Step();
        assert(player.m_nextLifeComeTimeLeft==33-late);
        if (!late) bullets.SetClearBulletTimeLeft(220);
        stage->m_curGameKeyState=16;
        player.Step();
        assert(stage->m_bInCharaBomb==!late && stage->m_nCurBomb==late);
        stage->m_curGameKeyState=0;
        if (!late) {
            assert(player.m_nextLifeComeTimeLeft==0 && player.m_cannotControlTimeLeft==0);
            assert(player.m_invulnerableTimeLeft==255 && stage->m_nMiss==0);
            assert(bullets.GetClearBulletTimeLeft()==192);
            assert(stage->m_bInCharaBombForItem);
            for (int i=0;i<176;++i) player.StepBomb();
            assert(stage->m_bInCharaBombForItem);
            player.StepBomb();
            assert(!stage->m_bInCharaBombForItem && stage->m_bInCharaBomb);
            while (player.m_bombTimer<226) player.StepBomb();
            assert(stage->m_bInCharaBomb);
            player.StepBomb();
            assert(!stage->m_bInCharaBomb && stage->GetDream()==3);
        } else {
            assert(stage->m_nMiss==1 && stage->m_playerPerformance==17);
            assert(stage->GetDream()==2 && player.GetPower()==104);
            bullets.SetClearBulletTimeLeft(90);
            for (int i=0;i<31;++i) player.Step();
            assert(player.m_nextLifeComeTimeLeft==0 && player.m_cannotControlTimeLeft==32);
            assert(stage->m_nCurLife==2 && stage->m_nCurBomb==stage->m_nBombOnMiss);
            assert(player.m_invulnerableTimeLeft==153);
            assert(bullets.GetClearBulletTimeLeft()==32);
        }
    }
    puts("deathbomb boundary, miss, respawn and bomb timers");
    {
        v.m_playStage=0;
        v.OnBeginGame();
        auto stage=std::make_unique<CStage>();
        stage->Initialize();
        auto& player=*stage->m_pChara;
        auto& pool=*stage->m_pEnemyBullet;
        player.m_invulnerableTimeLeft=0;
        stage->m_curNGraze=998;
        auto pellet=[&](int slot,int x,int y) {
            auto& b=pool.m_bullets[slot];
            b.flag=1;
            b.dieStageAndMoveType=2;
            b.curX=player.m_curX+x;
            b.curY=player.m_curY+y;
        };
        pellet(239,-256,352);
        pellet(238,320,-352);
        pellet(237,-257,0);
        pellet(236,321,0);
        pellet(235,0,353);
        pellet(234,64,64);
        const int before=stage->m_curScore;
        pool.Step();
        assert(stage->m_curNGraze==999 && stage->m_curScore==before+250);
        assert(pool.m_bullets[239].bornStageAndGrazeFlag==1 && pool.m_bullets[238].bornStageAndGrazeFlag==1);
        for (int i=235;i<=237;++i) assert(pool.m_bullets[i].bornStageAndGrazeFlag==0);
        assert(!player.m_bMiss && pool.m_bullets[234].bornStageAndGrazeFlag==1);
        pool.Step();
        assert(player.m_bMiss && pool.m_bullets[234].flag==2);
        assert(stage->m_curScore==before+250);
        for (int rank:{0,1,2,3,4}) {
            v.m_playDifficulty=rank;
            pool.Initialize();
            for (int i=0;i<60;++i) pellet(i,0,0);
            pool.m_noEnemyBullet=1;
            const int start=stage->m_curScore;
            for (int i=1;i<16;++i) pool.Step();
            assert(stage->m_curScore==start && pool.m_noEnemyBullet==16);
            int expected=0, reward=1, step=1;
            const int cap=rank==0 ? 1000 : rank==4 ? 2000 : 1600;
            for (int i=0;i<60;++i) {
                expected+=reward;
                reward=(std::min)(reward+step,cap);
                step+=3;
            }
            pool.Step();
            assert(stage->m_curScore==start+expected && pool.m_noEnemyBullet==0);
        }
        v.m_playDifficulty=1;
        stage->m_playerPerformance=16;
        stage->m_itemRankProgress=31;
        stage->m_itemMissRankProgress=63;
        stage->m_bInCharaBombForItem=true;
        player.CaughtItem(100,52*16,ITEM_POINT);
        assert(stage->m_playerPerformance==17 && stage->m_itemRankProgress==7);
        stage->m_pItem->OnMissItem(ITEM_POINT);
        assert(stage->m_playerPerformance==16 && stage->m_itemMissRankProgress==17);
        v.m_replay.CloseStage();
        puts("graze bounds, delayed hit, all five zap caps and item rank thresholds");
    }
    v.m_playStage=3;
    v.m_playChara=v.m_playShotType=0;
    v.m_playDifficulty=1;
    v.OnBeginGame();
    checkBeeper();
    checkPmdRhythmAndBoard();
    checkAudioFocus();
    checkClearBonus();
    checkEndings();
    checkBossAttackLimits();
    v.OnBeginGame();
    checkBossDefeatZap();
    v.OnBeginGame();
    checkBossDamageAndDrops();
    v.OnBeginGame();
    CStage real;
    real.Initialize();
    {
        // The last midboss callback still supplies the next Search Shot.
        const auto savedDemo=original::Demo();
        CMidBossStage2 second;
        CMidBossStage3 third;
        auto checkTarget=[&](CMidBoss& enemy,int phase) {
            enemy.m_pStage=&real;
            enemy.Initialize();
            enemy.m_curPhase=phase;
            enemy.m_curX=180*16;
            enemy.m_curY=phase==3 ? -16 : 64*16;
            real.m_pCharaBullet->Initialize();
            real.m_bHomingEnemyExist=false;
            real.m_pEnemy->m_noAddEnemy=true;
            const auto result=enemy.Step();
            assert(result==1 && !real.m_pEnemy->m_noAddEnemy);
            original::Demo().ringIndex=0;
            // Level 2 also draws once for the main shot, independent of targeting.
            real.m_pCharaBullet->FireReimu(2,false,18,96*16,320*16);
            assert(original::Demo().ringIndex==3);
            assert(real.m_bHomingEnemyExist && real.m_homingEnemyX==enemy.m_curX && real.m_homingEnemyY==enemy.m_curY);
        };
        checkTarget(second,3);
        checkTarget(third,3);
        checkTarget(third,0xff);
        real.m_pCharaBullet->Initialize();
        original::Demo()=savedDemo;
        puts("final midboss target consumed by next Reimu A volley");
    }
    {
        // MAIN:12884,12917. The template fields are bytes before tuning.
        ENEMY actor{};
        unsigned char code[]={
            0x24, 2, 0x25, 249, 0x26, 1, 0x27, 254, 0x06, 0,
            0x25, 7, 0x27, 3, 0x06, 0
        };
        actor.pScript=actor.pScriptBase=code;
        real.m_pEnemy->StepEnemyScript(&actor);
        assert(actor.shootInfo.shootAngle==251 && actor.shootInfo.bulletSpeed==255);
        real.m_pEnemy->StepEnemyScript(&actor);
        assert(actor.shootInfo.shootAngle==2 && actor.shootInfo.bulletSpeed==2);
    }
    {
        CBossStage6 boss;
        boss.m_bSuccessDefeat=true;
        auto* saved=real.m_pBoss;
        const int lives=real.m_nCurLife;
        real.m_pBoss=&boss;
        v.m_playStage=5;
        real.m_nCurLife=1;
        assert(real.m_pSummary->BuildSnapshot().components[4]==0);
        real.m_nCurLife=0;
        assert(real.m_pSummary->BuildSnapshot().components[4]==64536);
        v.m_playStage=6;
        v.m_playDifficulty=4;
        assert(real.m_pSummary->BuildSnapshot().components[4]==62536);
        real.m_nCurLife=lives;
        real.m_pBoss=saved;
        v.m_playStage=3;
        v.m_playDifficulty=1;
        puts("all-clear life bonus uses unsigned word arithmetic");
    }
    {
        const auto savedDemo=original::Demo();
        auto& rng=original::Demo();
        rng.ringIndex=0;
        CEnemy enemies(&real);
        for (auto& enemy:enemies.m_enemy) enemy.flag=2;
        enemies.AddEnemy(0,0,999*16,999*16,0);
        assert(rng.ringIndex==0);
        enemies.Step();
        enemies.m_enemy[0].th04BulletPat=76;
        enemies.AddEnemy(0,0,999*16,999*16,0);
        const auto& spawned=enemies.m_enemy[0];
        assert(rng.ringIndex==3 && spawned.flag==3 && spawned.autoShootTimer==rng.ring[2]);
        assert(spawned.curX==(rng.ring[0]+256*rng.ring[1])%(384*16));
        assert(spawned.curY==(rng.ring[1]+256*rng.ring[2])%(368*16));
        assert(spawned.shootInfo.pelletPatnum==76);
        // Stage 4 stops automatic animation while the script sets each sprite.
        unsigned char anim[]={0x85,0,0,0x06,0,0x85,3,4,0x06,0};
        auto& actor=enemies.m_enemy[0];
        actor.pScript=actor.pScriptBase=anim;
        actor.flag=1;
        actor.animCurCel=1;
        actor.lastY=actor.curY=64*16;
        enemies.StepEnemyScript(&actor);
        enemies.PrepareRender();
        assert(!actor.nImage && !actor.imgChangeInterval && actor.animCurCel==1);
        enemies.StepEnemyScript(&actor);
        enemies.PrepareRender();
        assert(actor.nImage==3 && actor.imgChangeInterval==4 && actor.animCurCel==2);
        original::Demo()=savedDemo;

        CCircle circles(&real);
        CGatherEffect gathers(&real);
        for (int i=0;i<17;++i) {
            circles.AddCircle(100+i,200,true);
            gathers.AddEffect(100+i,200,1024,2,1,1,1,8);
        }
        assert(circles.m_circle[0].ctrX==100 && circles.m_circle[15].ctrX==115);
        assert(gathers.m_gather[0].curX==100 && gathers.m_gather[15].curX==115);
        for (int i=0;i<17;++i) circles.Step();
        for (int i=0;i<32;++i) gathers.Step();
        assert(circles.m_circle[0].flag==2 && gathers.m_gather[0].flag==2);
        circles.Step();
        gathers.Step();
        assert(circles.m_circle[0].flag==0 && gathers.m_gather[0].flag==0);

        CLaser lasers(&real);
        for (int i=0;i<3;++i) lasers.AddTh04ThickLaser(1,100+i,200,32,48,8,64,6);
        assert(lasers.m_th04Laser[0].origX==100 && lasers.m_th04Laser[1].origX==101);
        lasers.m_th04Laser[0].flag=TH04_TF_SHRINK;
        lasers.m_th04Laser[0].radiusCur=7;
        lasers.StepTh04ThickLasers();
        assert(!lasers.IsTh04ThickLaserActive(0) && lasers.IsTh04ThickLaserActive(1));
        real.ResetSound();
        puts("enemy reuse, effect retirement and thick laser admission");
    }
    {
        const auto savedDemo=original::Demo();
        CPopupNumber numbers(&real);
        // MAIN uses the yellow ring even if the palette maps both colors to white.
        auto& blue=real.m_pStageRes->m_palette[11*3+2];
        const auto savedBlue=blue;
        blue=255;
        numbers.AddNumber(512,512,100,CPopupNumber::Color::White);
        th04boss::ShowDefeatNumbers(numbers,100*16,100*16,201);
        blue=savedBlue;
        assert(numbers.m_whiteCursor==1 && numbers.m_yellowCursor==1);
        assert(numbers.m_numbers[0].curX==512 && numbers.m_numbers[399].flag==1);
        original::Demo()=savedDemo;
        puts("independent white and yellow popup rings");
    }
    {
        const auto savedDemo=original::Demo();
        const auto savedStats=original::Stats();
        auto& rng=original::Demo();
        rng.ringIndex=255;
        rng.ring[255]=0x37;
        rng.ring[0]=0x12;
        const int tail=original::Random();
        assert(tail==0xff37 && rng.ringIndex==0);

        CItem items(&real);
        for (auto& item:items.m_item) item.flag=2;
        items.AddMissItems(100,200,1,1,true);
        assert(rng.ringIndex==0);
        items.m_item[5].flag=items.m_item[31].flag=0;
        items.AddMissItems(100,200,1,1,true);
        assert(rng.ringIndex==1 && items.m_item[5].itemType==ITEM_FULLPOWER);
        assert(items.m_item[31].itemType==ITEM_FULLPOWER && items.m_item[31].velX==-12);
        items.m_itemSplash[0].flag=2;
        items.AddSplash(100,200);
        assert(items.m_splashLastId==1 && items.m_itemSplash[0].flag==2);
        items.Step();
        items.AddItem(100,200,ITEM_POINT,0,0);
        assert(items.m_item[0].flag==1 && items.m_itemSplash[1].flag==1);

        CSparkEffect sparks(&real);
        sparks.m_nativeRingOffset=95;
        sparks.m_spark[95].flag=2;
        sparks.AddEffect(-1,0,32,2,false);
        assert(sparks.m_nativeRingOffset==95);
        sparks.AddEffect(384*16,368*16,32,2,false);
        assert(sparks.m_nativeRingOffset==1 && sparks.m_spark[0].flag==1);
        assert(rng.ringIndex==2);
        sparks.AddEffect(0,0,32,8,true);
        assert(rng.ringIndex==2);

        auto& pool=*real.m_pEnemyBullet;
        for (int i=0;i<240;i++) pool.m_bullets[i].flag=2;
        ENEMY_SHOOT_INFO sp{};
        sp.shootOrigX=96*16; sp.shootOrigY=80*16;
        sp.shootType=EST13_RANDOM_BASE_SPEED_32;
        sp.bulletSpeed=64; sp.nWay=4;
        pool.Shoot(&sp,false,false);
        assert(rng.ringIndex==2);
        pool.m_bullets[17].flag=pool.m_bullets[29].flag=0;
        pool.Shoot(&sp,false,false);
        assert(rng.ringIndex==6 && pool.m_bullets[29].curAngle==rng.ring[2]);
        assert(pool.m_bullets[17].curAngle==rng.ring[4]);
        pool.Initialize();
        original::Demo()=savedDemo;
        original::Stats()=savedStats;
        puts("ring wrap and RNG consumption under pool pressure");
    }
    {
        auto& pool=*real.m_pEnemyBullet;
        ENEMY_SHOOT_INFO sp{};
        sp.shootOrigX=96*16; sp.shootOrigY=80*16;
        sp.bulletImg=64; sp.bulletSpeed=48;
        sp.bulletMoveType=EBMT03_SPEED_UP;
        sp.specialMoveVar=1;
        pool.Shoot(&sp,true,false);
        auto& live=pool.m_bullets[pool.HostSlot(439)];
        assert(live.flag==1);
        pool.SetClearBulletTimeLeft(10);
        sp.bulletMoveType=EBMT01_SLOW_DOWN_THEN_TURN_TO_CHARA;
        sp.specialMoveVar=3;
        pool.Shoot(&sp,true,false);
        assert(pool.m_bullets[pool.HostSlot(438)].flag==0);
        pool.SpecialMove(pool.HostSlot(439));
        assert(live.curSpeed==51);
        pool.Initialize();
        puts("clipped special volley still updates shared speed delta");
    }
    {
        auto& pool=*real.m_pEnemyBullet;
        const int score=real.m_curScore;
        auto& pellet=pool.m_bullets[239];
        pellet.flag=1;
        pellet.curX=pellet.curY=100*16;
        pellet.dieStageAndMoveType=4;
        pellet.imgIdx=108;
        pool.SetClearBulletTimeLeft(1);
        pool.Step();
        assert(pool.GetClearBulletTimeLeft()==0 && pellet.flag==1);
        assert(pool.m_pelletRenderCount==0 && real.m_curScore==score);
        pool.Step();
        assert(pool.m_pelletRenderCount==1 && pool.m_pelletRenderSlots[0]==239);
        pool.Initialize();
        puts("last clear frame skips normal pellet list");
    }
    {
        // TH04 selects a directional sprite at spawn and keeps it on turns.
        auto& pool=*real.m_pEnemyBullet;
        ENEMY_SHOOT_INFO sp{};
        sp.shootOrigX=96*16; sp.shootOrigY=80*16;
        sp.bulletImg=76; sp.bulletSpeed=48; sp.shootAngle=16;
        sp.bulletMoveType=EBMT02_SLOW_DOWN_THEN_TURN;
        sp.specialBulletDelta=64; sp.specialMoveVar=2;
        pool.Shoot(&sp,true,false);
        const int slot=pool.HostSlot(439);
        auto& b=pool.m_bullets[slot];
        assert(b.flag==1 && b.imgIdx==78);
        b.curSpeed=0;
        pool.SpecialMove(slot);
        assert(b.curAngle==80 && b.imgIdx==78 && b.velX<0 && b.velY>0);
        b.specialMoveType=EBMT05_BOUNCE_X;
        b.curX=0;
        pool.SpecialMove(slot);
        assert(b.curAngle==48 && b.imgIdx==78 && b.velX>0);
        pool.Initialize();
        puts("TH04 directional sprite survives a turn and a bounce");
    }
    {
        // Play both scripts through their white fade and first Yuuka face.
        // The MPN and the dialogue BB2 bank assign different colors to 14.
        auto* saved=real.m_pStageRes;
        const auto oldFade=real.m_curScrFade;
        web::graphics::BeginFrame();
        for (int stage:{4,5}) for (int player:{0,1}) {
            v.m_playStage=stage;
            v.m_playChara=player;
            CStageResource bank(&real);
            real.m_pStageRes=&bank;
            CDialogue box(&real);
            box.Run();
            for (int tick=0;tick<5000 && box.m_face[1]!=8;++tick) {
                if (box.m_waiting) { box.m_waitReleased=true; box.m_charDelay=1; }
                box.StepWithInput(0);
            }
            assert(box.m_face[1]==8);
            bank.RefreshPatternColors();
            const unsigned char pink[]={bank.DisplayPalette()[42],bank.DisplayPalette()[43],bank.DisplayPalette()[44]};
            assert(pink[0]==0xf0 && pink[1]==(stage==4?0xb0:0xa0) && pink[2]==(stage==4?0xc0:0xb0));
            const auto countPink=[&](C2DImage* face) {
                assert(face && face->m_width==128 && face->m_height==128);
                glClearColor(0,0,0,1);
                glClear(GL_COLOR_BUFFER_BIT);
                bank.DrawDialogueFace(face,96,128);
                web::graphics::Flush();
                std::vector<unsigned char> pixels(128*128*4);
                glReadPixels(96,480-128-128,128,128,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                int count=0;
                for (size_t i=0;i<pixels.size();i+=4)
                    if (pixels[i]==255 && pixels[i+1]==CStageResource::Palette4To8(pink[1]>>4) &&
                        pixels[i+2]==CStageResource::Palette4To8(pink[2]>>4)) ++count;
                return count;
            };
            // Count opaque index-14 pixels in each BSS4/BSS5 cel.
            constexpr int counts[][4]={{1868,1874,2181,2051},{2958,2955}};
            for (int i=0;i<(stage==4?4:2);++i) {
                auto* face=bank.m_spriteArray.LoadedImage(8+i);
                assert(countPink(face)==counts[stage-4][i]);
            }
            auto* face=bank.m_spriteArray.LoadedImage(8);
            bank.ClearStageSprites(); // the front page keeps the last portrait
            const int expected=counts[stage-4][0];
            bank.m_palette[43]=255;
            bank.m_palette[44]=255;
            if (stage==5) {
                assert(bank.m_holdDialoguePalette && countPink(face)==expected);
                bank.m_holdDialoguePalette=false;
            }
            assert(countPink(face)==0);
            bank.m_palette[43]=stage==4?0xb0:0xa0;
            bank.m_palette[44]=stage==4?0xc0:0xb0;
            assert(countPink(face)==expected);
            std::printf("Yuuka stage %d player %d: all portrait palettes verified\n",stage+1,player);
            real.m_pStageRes=saved;
        }
        v.m_playStage=3;
        v.m_playChara=0;
        real.m_curScrFade=oldFade;
    }
    {
        // Real shots stay bounded even when the native cursor runs past 68.
        CCharaBullet pool(&real);
        v.m_playShotType=1;
        for (auto& b:pool.m_bullets) b.flag=1;
        pool.ShootOriginal(0,9,18,3072,5632);
        assert(!pool.m_tailUsed && !pool.m_allocated);
        for (int i=59;i<68;++i) pool.m_bullets[i].flag=0;
        pool.ShootOriginal(0,9,18,3072,5632);
        assert(pool.m_tailUsed==2 && pool.m_allocated==11);
        assert(pool.m_tail[0].velX==18 && pool.m_tail[1].velX==37);
        assert(pool.m_tail[1].damage==8 && pool.m_tail[1].imgIdx==28);
        pool.StepBullets();
        assert(pool.m_tail[0].age==0 && !pool.m_tail[1].inHitSnapshot);
        for (auto& b:pool.m_bullets) b.flag=1;
        pool.m_bullets[0].flag=0;
        pool.ShootOriginal(0,9,18,3072,5632);
        assert(pool.m_tailUsed==2 && pool.m_allocated==1);
        CBossStage6 bg;
        auto* oldBoss=real.m_pBoss;
        real.m_pBoss=&bg;
        v.m_playStage=5;
        CCharaBullet fresh(&real);
        for (int i=0;i<67;++i) fresh.m_bullets[i].flag=1;
        bg.m_shapes[11].speed=77;
        bg.m_bgClock=123;
        fresh.ShootOriginal(0,9,18,3072,5632);
        assert(fresh.m_tailUsed==10 && fresh.m_allocated==11);
        assert(bg.m_bgState==8 && bg.m_bgClock==123 && bg.m_shapes[0].x==1);
        assert(bg.m_shapes[11].speed==77 && bg.m_shapes[11].angle==8);
        real.m_pBoss=oldBoss;
        v.m_playStage=3;
        v.m_playShotType=0;
        CReplay::StageCarryState carry{};
        carry.flags=7;
        carry.SetShotTailUsed(10);
        for(unsigned short key:{0x0004,0x000a,0x0100,0x0800}) {
            carry.SetLastDirection(key);
            assert(carry.LastDirection()==key);
        }
        carry.scoreStep=6112;
        assert(!carry.ValidCounters());
        carry.scoreStep=6111;
        assert(carry.ValidCounters() && sizeof(carry)==40);
        assert(carry.ShotTailUsed()==10 && (carry.flags&7)==7);
        puts("bounded shot allocation and background overlap verified");
    }
    ENEMY e{};
    unsigned char loop[769]{};
    for(int i=0;i<768;i+=3){loop[i]=0x81;loop[i+2]=255;}
    e.pScript=e.pScriptBase=loop;
    e.flag=1;
    real.m_pEnemy->StepEnemyScript(&e);
    assert(e.flag==2 && e.pScript==loop+768);
    puts("65536 finite loop instructions, same tick");
    {
        auto& enemies=*real.m_pEnemy;
        auto& actor=enemies.m_enemy[0];
        actor.flag=1; actor.age=4; actor.nImage=4; actor.imgChangeInterval=4;
        actor.imgIdx=4; actor.curX=actor.curY=actor.lastY=64*16;
        actor.hitThisFrame=true;
        enemies.PrepareRender();
        assert(enemies.m_visibleCount==1 && !actor.hitThisFrame);
        for(int redraw=0;redraw<127;++redraw) {
            enemies.Draw();
            assert(actor.animCurCel==1 && enemies.m_visible[0].image==5 && enemies.m_visible[0].flash);
        }
        actor.age=5;
        enemies.PrepareRender();
        assert(actor.animCurCel==1 && !enemies.m_visible[0].flash);
        actor.age=8; actor.curX=-16*16; actor.hitThisFrame=true;
        enemies.PrepareRender();
        assert(!enemies.m_visibleCount && actor.animCurCel==2 && actor.hitThisFrame);
        actor.lastY=-16*16; actor.curX=64*16;
        enemies.PrepareRender();
        assert(!enemies.m_visibleCount && actor.animCurCel==2 && actor.hitThisFrame);
        actor=ENEMY{};
        puts("enemy animation and hit flash stable across 127 redraws");
    }
    {
        CBossStage4 duel;
        duel.m_pStage=&real;
        duel.m_reimu=true;
        duel.m_rank=1;
        duel.m_shotX=duel.m_curX=192*16;
        duel.m_shotY=duel.m_curY=80*16;
        auto& bullets=*real.m_pEnemyBullet;
        bullets.SharedTemplate().bulletImg=61;
        duel.m_curPhase=6;
        duel.m_curMode=1;
        duel.m_curPhaseFrame=46;
        duel.ReimuAttack();
        assert(bullets.TemplatePatnum()==61 && bullets.TemplateAngle()==duel.m_angle);
        duel.m_curPhase=9;
        duel.m_speed=32;
        duel.m_curPhaseFrame=48;
        duel.ReimuAttack();
        assert(bullets.TemplateAngle()==208);
        int count=0;
        for(const auto& b:bullets.m_bullets) if(b.flag==1) {
            assert(b.dieStageAndMoveType==1);
            ++count;
        }
        assert(count==5*8);
        bullets.Initialize();
        puts("stage 4 pellet template and five fixed-speed amulet stacks verified");
    }
    auto& res=*real.m_pStageRes;
    {
        const bool saved=v.m_options.reduceFlashes;
        const auto sample=[&](int tone,bool reduced){
            v.m_options.reduceFlashes=reduced;
            web::graphics::BeginFrame();
            glClearColor(0,.4f,1,1);
            glClear(GL_COLOR_BUFFER_BIT);
            res.ApplyBombPaletteTone(tone);
            web::graphics::Flush();
            std::array<unsigned char,4> rgba{};
            glReadPixels(100,200,1,1,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
            return rgba;
        };
        const auto base=sample(100,false);
        assert(sample(100,true)==base);
        for(int tone:{150,196,200}){
            const auto normal=sample(tone,false),reduced=sample(tone,true);
            for(int i=0;i<3;++i){
                if(tone==200)assert(normal[i]==255);
                assert(std::abs(2*reduced[i]-normal[i]-base[i])<=1);
            }
        }
        v.m_options.reduceFlashes=saved;
        puts("white flash blends with the original playfield at half opacity");
    }
    {
        auto& sparks=*real.m_pSparkEffect;
        auto& shots=*real.m_pCharaBullet;
        const auto saved=v.m_options.reduceFlashes;
        res.m_palette[36]=255;
        res.m_palette[37]=res.m_palette[38]=0;
        sparks.AddEffect(40*16,80*16,32,1,false);
        sparks.AddEffect(80*16,80*16,64,1,false);
        sparks.AddEffect(160*16,80*16,128,1,true);
        shots.m_originalHitCounter=0;
        auto* shot=shots.Allocate(120*16,80*16,28,8);
        shot->inHitSnapshot=true;
        assert(shots.GetDamage(120*16,80*16,128,128,true)==8);
        const auto check=[&](int x,bool translucent){
            unsigned char pixels[8*8*4];
            glReadPixels(real.m_playAreaUpperLeftX+x-4,480-real.m_playAreaUpperLeftY-84,8,8,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
            int count=0;
            for(int i=0;i<8*8*4;i+=4)if(pixels[i]){
                ++count;
                assert(std::abs(int(pixels[i])-(translucent?128:255))<=1);
                assert(std::abs(int(pixels[i+2])-(translucent?128:0))<=1);
            }
            assert(count>0);
        };
        for(bool reduced:{false,true}){
            v.m_options.reduceFlashes=reduced;
            web::graphics::BeginFrame();
            glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);
            sparks.Draw();
            web::graphics::Flush();
            check(40,reduced);
            check(80,reduced);
            check(120,reduced);
            check(160,reduced);
        }
        const auto render=[&](bool reduced,auto draw){
            v.m_options.reduceFlashes=reduced;
            web::graphics::BeginFrame();
            glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
            draw();
            web::graphics::Flush();
            std::array<unsigned char,32*32*4> pixels{};
            glReadPixels(real.m_playAreaUpperLeftX+104,480-real.m_playAreaUpperLeftY-96,
                         32,32,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            return pixels;
        };
        const auto empty=render(false,[]{});
        const auto impact=[&]{shots.DrawBullets();};
        const auto hit=render(false,impact);
        assert(hit!=empty && hit==render(true,impact));
        auto& player=*real.m_pChara;
        const auto oldX=player.m_curX,oldY=player.m_curY;
        const int oldFrame=real.m_curFrame,oldInv=player.m_invulnerableTimeLeft;
        player.m_curX=120*16;player.m_curY=80*16;
        player.m_invulnerableTimeLeft=30;
        const auto drawPlayer=[&]{player.Draw();};
        real.m_curFrame=4;
        const auto white=render(false,drawPlayer);
        assert(white!=empty && white==render(true,drawPlayer));
        real.m_curFrame=5;
        const auto normal=render(false,drawPlayer);
        assert(normal!=empty && normal!=white && normal==render(true,drawPlayer));
        player.m_curX=oldX;player.m_curY=oldY;
        player.m_invulnerableTimeLeft=oldInv;real.m_curFrame=oldFrame;
        v.m_options.reduceFlashes=saved;
        puts("all sparks blend at 50%; impact and invulnerability frames unchanged");
    }
    {
        CBossStage1 orange;
        const int stage=v.m_playStage;
        const bool logo=real.m_bLogo;
        auto* originalBoss=real.m_pBoss;
        real.m_bLogo=false;v.m_playStage=0;
        real.m_pBoss=&orange;orange.m_pStage=&real;
        orange.m_curPhase=3;orange.m_curHP=1350;orange.m_lastDrawnHP=56;
        const auto bar=real.GetBossBarData();
        assert(bar.present && bar.index==1 && bar.count==3 && bar.end==450);
        for(bool detailed:{false,true}){
            web::graphics::BeginFrame();
            glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
            real.DrawEnemyInfo(bar,detailed);
            web::graphics::Flush();
            const int width=detailed?160:128;
            unsigned char row[160*4];
            glReadPixels(detailed?432:448,479-(detailed?150:168)-29,width,1,GL_RGBA,GL_UNSIGNED_BYTE,row);
            for(int i=0;i<width;++i){
                const bool tick=i==450*width/3050 || i==1950*width/3050;
                assert((row[i*4] || row[i*4+1] || row[i*4+2])==tick);
            }
        }
        real.m_pBoss=originalBoss;real.m_bLogo=logo;v.m_playStage=stage;
        puts("stage 1 HUD and Tab show only the two phase boundaries");
    }
    {
        // Stage 1 MidBoss (妖莲花) countdown matches scroll-speed exit in both story and Practice warp.
        const int savedStage=v.m_playStage;
        const bool savedPractice=v.m_bPracticeMode;
        const auto savedConfig=v.m_practiceConfig;
        for (bool practiceWarp : {false, true}) {
            v.m_playStage=0;
            v.m_bPracticeMode=practiceWarp;
            v.m_practiceConfig={};
            if (practiceWarp) {
                v.m_practiceConfig.mode=1;
                v.m_practiceConfig.stage=0;
                v.m_practiceConfig.warp=1;
                v.m_practiceConfig.section=1;
            }
            v.OnBeginGame();
            auto s1=std::make_unique<CStage>();
            s1->Initialize();
            s1->m_bLogo=false;
            if (!practiceWarp) {
                for (int f=0;f<3100;++f) {
                    s1->m_curFrame=f+1;
                    if (s1->m_pBackground->GetCurScrollSpeed()!=0) s1->m_pBackground->Step();
                }
                s1->CheckMidBoss();
                assert(s1->m_pMidBoss && s1->m_pMidBoss->m_curPhase==0);
                assert(s1->GetPhaseTimeout(true).unit==practice::PhaseTimeout::None);
            } else {
                assert(s1->m_pMidBoss && s1->m_pMidBoss->m_curPhase==2);
            }
            int prevFrames=-1;
            bool sawPhase3=false;
            for (int tick=0;tick<4000;++tick) {
                s1->m_curFrame++;
                s1->m_pMidBoss->Step();
                if (s1->m_pBackground->GetCurScrollSpeed()!=0) s1->m_pBackground->Step();
                const int phase=s1->m_pMidBoss->m_curPhase;
                const auto timer=s1->GetPhaseTimeout(true);
                if (phase==0) {
                    assert(timer.unit==practice::PhaseTimeout::None);
                } else if (phase>=1 && phase<=3) {
                    if (phase==3) sawPhase3=true;
                    assert(timer.unit==practice::PhaseTimeout::Seconds && timer.frames>0);
                    if (prevFrames>=0) assert(timer.frames==prevFrames-1);
                    prevFrames=timer.frames;
                } else {
                    assert(phase==0xfe && sawPhase3 && prevFrames==1);
                    assert(timer.unit==practice::PhaseTimeout::None);
                    break;
                }
            }
            assert(sawPhase3 && prevFrames==1);
            v.m_replay.CloseStage();
        }
        v.m_playStage=savedStage;
        v.m_bPracticeMode=savedPractice;
        v.m_practiceConfig=savedConfig;
        puts("stage 1 midboss exact scroll-speed countdown verified in story and practice");
    }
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
    {
        // Reversed endpoints, clipping at x=0 and a half-pixel DDA step.
        const unsigned char red[]={255,0,0};
        const int ox=real.m_playAreaUpperLeftX,oy=real.m_playAreaUpperLeftY;
        glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
        res.DrawGrcgLine(4,16,-4,12,red);
        pixel(ox,oy+14,255,0);
        pixel(ox+1,oy+14,0,0);
        pixel(ox+1,oy+15,255,0);
        pixel(ox+4,oy+16,255,0);
    }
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
    {
        // Each half of each Yuuka keeps its own image until the last redraw.
        auto& smooth=CGame::GVar().m_options.smoothMotion;
        const bool saved=smooth;
        smooth=true;
        web::graphics::BeginFrame();
        web::graphics::MotionPhase(0,false);
        web::graphics::BeginMotion(true);
        glClear(GL_COLOR_BUFFER_BIT);
        res.m_palette[6]=255;
        for(unsigned part=0;part<4;++part) {
            web::graphics::Motion path(web::graphics::Offset{0,0,2,0});
            res.DrawStageObjectImagePlaneOR(img,(40+part*48)*16,90*16,
                                            part%2 ? 1 : 2,nullptr,part);
        }
        web::graphics::Flush();
        web::graphics::EndMotion();
        for(int phase : {64,128,192,256}) {
            assert(web::graphics::MotionPhase(phase,true));
            for(int part=0;part<4;++part)
                pixel(real.m_playAreaUpperLeftX+40+part*48,real.m_playAreaUpperLeftY+90,
                      part%2 ? 0 : 255,part%2 ? 255 : 0);
        }
        web::graphics::BeginMotion(false);
        web::graphics::EndMotion();
        smooth=saved;
        res.m_palette[6]=0;
        puts("smooth: two-part boss and clone flashes preserve intermediate frames");
    }
    img->Destroy();
    {
        // A nearest sample exactly on the upper UV bound must see the last
        // texel of this sprite, including corners, never the next sprite.
        GLuint ids[2];
        glGenTextures(2,ids);
        const unsigned char cell[]={11,0,0,255,22,0,0,255,33,0,0,255,44,0,0,255};
        for(auto id:ids) {
            glBindTexture(GL_TEXTURE_2D,id);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,2,2,0,GL_RGBA,GL_UNSIGNED_BYTE,cell);
        }
        const GLuint page=web::graphics::MakeSpriteAtlas(ids,2,true);
        glBindTexture(GL_TEXTURE_2D,page);
        GLint size=0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&size);
        assert(size>=8);
        std::vector<unsigned char> rgba(size_t(size)*size*4);
        glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
        for(int y=0;y<4;++y) for(int x=0;x<8;++x)
            assert(rgba[(y*size+x)*4]==cell[((y/2)*2+(x%4)/2)*4]);
        glBindTexture(GL_TEXTURE_2D,0);
        glDeleteTextures(1,&page);
        glDeleteTextures(2,ids);
        puts("smooth: atlas edge and corner samples stay within each sprite");
    }
    {
        // A shorter archive script must still show the whole translation at
        // the input wait, including while the other speaker starts talking.
        const auto saved=locale::GameLanguage();
        for (int language : {1,2,3}) {
            locale::GameLanguage()=locale::Languages[language];
            for (const char* key : {"D00-9","D01-1","D02-16","D03-4","D04-5","D04B-8","D05-13","D06-5",
                                    "D10-3","D11-4","D12-12","D13-7","D14-13","D14B-11","D15-6","D16-6"}) {
                CDialogue box(&real);
                box.m_bRunning=true;
                const auto split=std::string(key).find('-')+1;
                box.m_scriptKey=std::string(key,split);
                box.m_boxIndex=std::atoi(key+split);
                unsigned char text[]="1\x82\xa0\x82\xa2\\$0\x82\xa4\\$";
                box.m_pScript=text;
                box.m_scriptEnd=text+sizeof(text)-1;
                box.StepScript(false);
                assert(box.m_boxKey[1]==key);
                const auto sample=[&](bool reference){
                    return dialoguePixels(real, box, 1, reference ? locale::Line(key) : nullptr);
                };
                const auto full=sample(true);
                assert(sample(false)!=full);
                box.StepScript(false);
                assert(box.m_inBox && !box.m_waiting && sample(false)==full);
                box.StepScript(true);
                assert(box.m_waiting && !box.m_inBox && sample(false)==full);
                box.m_waiting=false;
                box.StepScript(false);
                assert(box.m_activeChara==0 && box.m_inBox && sample(false)==full);
            }
        }
        locale::GameLanguage()=saved;
        const unsigned char controls[]="\\=2\x81\x5c\\n\\ga12\\k30\x82\xa0\\#0\x82\xa2\\$";
        assert(CDialogue::BoxGlyphCount(controls,controls+sizeof(controls)-1)==3);
        assert(CDialogue::BoxGlyphCount(controls,controls+4)==0);
        puts("Translated dialogue completes on the last glyph across all routes");
    }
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
    constexpr double scanMs=1000.0*848*440/21052600;
    for(int scan : {0,31,32,63,95,96,127,128,159,160,1450,11228,11315}) {
        original::SampleDisplayTime((scan+0.5)*scanMs);
        assert(original::TramBlinkVisible()==((scan%128)>=32));
    }
    puts("master GDC blink across refresh boundaries and skipped scans verified");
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
    {
        const auto savedStats=original::Stats();
        const auto savedSeed=original::Demo().seed;
        const auto titleSeed=v.m_titleRandSeed;
        v.m_titleRandSeed=10;
        original::Stats().itemsSpawned=2;
        original::Stats().itemsCollected=1;
        original::Demo().seed=42;
        COriginalEnd congratulations(COriginalEnd::Congratulations);
        assert(original::Demo().seed==42);
        COriginalEnd evaluation(COriginalEnd::VerdictOnly);
        assert(original::Demo().seed==10u*0x015a4e35u+1u);
        original::Demo().seed=savedSeed;
        original::Stats()=savedStats;
        v.m_titleRandSeed=titleSeed;
    }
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
    {
        // L-1: OOB ChaseCross killed by a shot on the same frame still awards +3000 & explosion.
        boss.Initialize();
        auto& cross=boss.m_crosses[0];
        cross={1, 0, 128, -1, -1, -15*16, 100*16, false}; // Moves left by 32 subpx -> -17*16 (OOB)
        auto& shots=*real.m_pCharaBullet;
        shots.Initialize();
        auto* shot=shots.Allocate(-17*16, 100*16, 28, 10);
        shot->inHitSnapshot=true;
        const int scoreBefore=real.m_curScore;
        boss.StepCrosses();
        assert(cross.deathFrame==0 && cross.age==1 && real.m_curScore==scoreBefore+3010);
        shots.Initialize();
        // L-2: Stage 4 MidBoss Attack uses <= Sp(192) for left-side mirror (ReC98 jle).
        CMidBossStage4 mb4;
        mb4.m_pStage=&real;
        mb4.Initialize();
        mb4.m_curX=192*16;
        mb4.m_mode=2;
        mb4.m_curPhaseFrame=24;
        mb4.Attack();
        assert(mb4.m_angle==0x36);
        // L-3: Kurumi ray wall-hit writes BSM_SPEEDUP + delta=1 into shared template/speed_delta.
        CBossStage2 kurumiRay;
        kurumiRay.m_pStage=&real;
        kurumiRay.Initialize();
        real.m_pEnemyBullet->Initialize();
        real.m_pEnemyBullet->SetSpecialTurnsMax(9);
        kurumiRay.m_rays[0]={CBossStage2::SpawnRay::Grow, 100*16, 100*16, -16*16, 100*16, -32, 0};
        kurumiRay.StepRays();
        assert(real.m_pEnemyBullet->SharedTemplate().bulletMoveType==EBMT03_SPEED_UP);
        assert(real.m_pEnemyBullet->m_globalSpecialTurnsMax==1);
        real.m_pEnemyBullet->Initialize();
        puts("chasecross OOB kill, midboss4 x==192 jle, and Kurumi ray template verified");
    }
    {
        // F-2: Returning to title from Music Room or High Score View advances resident->rand.
        const unsigned savedSeed=v.m_titleRandSeed;
        CScheme* next=nullptr; int id=0;
        assert(CSchemeSwitcher::SwitchScheme(&next,&id,8,1) && id==2);
        delete next; next=nullptr;
        assert(v.m_titleRandSeed==savedSeed+1);
        assert(CSchemeSwitcher::SwitchScheme(&next,&id,7,HIGHSCORESCREEN_END_VIEW_END) && id==2);
        delete next; next=nullptr;
        assert(v.m_titleRandSeed==savedSeed+2);
        v.m_titleRandSeed=savedSeed;

        // R-7: Stage 5 Practice Section 1 starts with clean post-transition backgroundPhase==2.
        const int savedStage=v.m_playStage;
        const bool savedPractice=v.m_bPracticeMode;
        const auto savedConfig=v.m_practiceConfig;
        v.m_playStage=4;
        v.m_bPracticeMode=true;
        v.m_practiceConfig={};
        v.m_practiceConfig.mode=1;
        v.m_practiceConfig.stage=4;
        v.m_practiceConfig.warp=2;
        v.m_practiceConfig.section=1;
        v.OnBeginGame();
        auto s5p=std::make_unique<CStage>();
        s5p->Initialize();
        assert(s5p->m_pBoss && s5p->m_pBoss->m_curPhase==2 && s5p->m_pBoss->m_backgroundPhase==2);
        v.m_replay.CloseStage();
        v.m_playStage=savedStage;
        v.m_bPracticeMode=savedPractice;
        v.m_practiceConfig=savedConfig;
        puts("title seed return increment and practice boss background snapshot verified");
    }
    {
        // F12 Advanced Settings: ESC returns cleanly to normal interface without leaking ESC/X.
        assert(!practice::AdvancedOpen());
        th05_key(VK_F12, 1); th05_key(VK_F12, 0);
        assert(practice::AdvancedOpen());
        // Pressing ESC while held closes F12 and suppresses ESC until key release.
        th05_key(VK_ESCAPE, 1);
        assert(!practice::AdvancedOpen());
        BYTE scans[256]{};
        web::SampleKeys(scans);
        assert(scans[DIK_ESCAPE] == 0);
        web::SampleUIKeys();
        if (ImGui::GetCurrentContext()) assert(!ImGui::GetIO().KeysDown[VK_ESCAPE]);
        // Releasing and pressing ESC again reaches the normal interface as expected.
        th05_key(VK_ESCAPE, 0);
        th05_key(VK_ESCAPE, 1);
        web::SampleKeys(scans);
        assert(scans[DIK_ESCAPE] != 0);
        th05_key(VK_ESCAPE, 0);
        // Fast ESC tap (press + release before tick) still closes F12 without leaking.
        th05_key(VK_F12, 1); th05_key(VK_F12, 0);
        assert(practice::AdvancedOpen());
        th05_key(VK_ESCAPE, 1); th05_key(VK_ESCAPE, 0);
        assert(!practice::AdvancedOpen());
        web::SampleKeys(scans);
        assert(scans[DIK_ESCAPE] == 0);
        // Closing F12 while X is held suppresses X until release (prevents bomb/menu leak).
        th05_key(VK_F12, 1); th05_key(VK_F12, 0);
        assert(practice::AdvancedOpen());
        th05_key('X', 1);
        practice::SetAdvancedOpen(false);
        web::SampleKeys(scans);
        assert(scans[DIK_X] == 0);
        assert(web::ConsumeShortPress(0) == 0);
        th05_key('X', 0);
        puts("F12 advanced settings ESC return and held cancel-key suppression verified");
        const int scene=g.m_curSchemeID;
        g.m_curSchemeID=4;
        const bool details=practice::InGameInfoOpen();
        th05_key(VK_TAB,1); th05_key(VK_TAB,0);
        th05_key(192,1); th05_key(192,0); // backquote
        assert(practice::InGameInfoOpen()==details);
        th05_key('I',1); th05_key('I',1); th05_key('I',0);
        assert(practice::InGameInfoOpen()!=details);
        th05_key('I',1); th05_key('I',0);
        g.m_curSchemeID=scene;
        const auto previous=practice::Options();
        practice::Options()=practice::AdvancedOptions{};
        practice::SetAdvancedOpen(true);
        const auto tapPage=[](int key){
            for(int down : {1,0}){
                th05_key(key,down);
                web::graphics::BeginFrame();
                practice::BeginFrame();
                practice::DrawAdvanced();
                practice::EndFrame(false);
            }
        };
        tapPage(VK_UP); // first row -> page title
        tapPage(VK_RIGHT);
        tapPage(VK_DOWN);
        tapPage('Z');
        assert(practice::Options().nativeBossInfo);
        assert(!practice::Options().noContinue);
        tapPage(VK_UP);
        tapPage(VK_LEFT); // back to gameplay
        tapPage(VK_LEFT); // wrap to About
        tapPage(VK_DOWN);
        tapPage('Z');
        tapPage(VK_DOWN);
        tapPage(VK_ESCAPE);
        assert(practice::AdvancedOpen()); // closes only the license
        practice::Options()=previous;
        practice::SetAdvancedOpen(false);
        puts("I key, keyboard page navigation, native boss info and license scrolling verified");
    }
    {
        // Practice Setup numeric keyboard input: top-row 0-9, numpad, Backspace/Delete, direct typing and ESC cancel.
        practice::OpenSetup(0);
        auto& cfg=practice::MenuConfig();
        cfg.mode=1;
        cfg.warp=0;
        cfg.power=1;
        const auto tickSetup=[&](int age=20){
            web::graphics::BeginFrame();
            practice::BeginFrame();
            const int r=practice::DrawSetup(age);
            practice::EndFrame(false);
            return r;
        };
        const auto tapSetup=[&](int vk){
            th05_key(vk, 1); tickSetup();
            th05_key(vk, 0); tickSetup();
        };
        // Select Stage 1 to enter Parameters page.
        tickSetup();
        tapSetup(VK_RETURN);
        // Move focus down to Power row (starts at footer count -> 0:Diff, 1:Mode, 2:Warp, 3:Lives, 4:Bomb, 5:Score, 6:Power).
        for (int i=0;i<7;++i) tapSetup(VK_DOWN);
        // Direct digit typing without pressing Enter first: type 1, 2, 8 then Enter.
        for (int d : {'1', '2', '8'}) { th05_key(d, 1); th05_key(d, 0); tickSetup(); }
        assert(practice::EditingSetupNumber());
        tapSetup(VK_RETURN);
        assert(!practice::EditingSetupNumber() && cfg.power==128);
        // Enter edit mode explicitly, type 6, 4, Backspace, 5 (fast without ticks between keys!), Enter -> 65.
        tapSetup(VK_RETURN);
        assert(practice::EditingSetupNumber());
        for (int k : {int('6'), int('4'), int(VK_BACK), int('5')}) { th05_key(k, 1); th05_key(k, 0); }
        tapSetup(VK_RETURN);
        assert(!practice::EditingSetupNumber() && cfg.power==65);
        // Numpad VK codes (96..105) + Delete + ESC cancel keeps previous Power=65.
        th05_key(96+9, 1); th05_key(96+9, 0); tickSetup();
        assert(practice::EditingSetupNumber());
        th05_key(VK_DELETE, 1); th05_key(VK_DELETE, 0);
        th05_key(96+3, 1); th05_key(96+3, 0);
        tapSetup(VK_ESCAPE);
        assert(!practice::EditingSetupNumber() && cfg.power==65);
        puts("practice setup numeric keyboard input (0-9, numpad, Backspace, Delete, ESC) verified");
    }
    puts("real uploaded BFNT alpha retained, CD2 1 OR 2 = 3");
    {
        CBossStage2 kurumi;
        CBossStage3 elly;
        const auto checkDefeat=[&](CBoss& target,int phase) {
            target.m_pStage=&real;
            target.Initialize();
            for(bool hit:{false,true}) {
                target.m_curPhase=phase;
                target.m_curPhaseFrame=0;
                target.m_bHitThisFrame=hit;
                for(int i=1;i<32;++i) {
                    target.Step();
                    assert(target.m_curPhaseFrame==i && target.m_bHitThisFrame==hit);
                }
            }
        };
        checkDefeat(kurumi,6);
        checkDefeat(elly,4);
        puts("Kurumi and Elly retain the final hit or timeout through defeat");
    }
    {
        // scoreupd.asm enqueues high score first, then the 3M extend.
        auto& popup=*real.m_pFloatingText;
        real.m_extendsGained=0;
        real.m_hiscorePopupShown=false;
        real.m_drawScore=299999;
        real.m_curScore=real.m_drawHighScore=300000;
        real.m_drawHighScoreContinues=real.m_nContinueUsed=0;
        real.m_nCurLife=3;
        real.StepScore();
        assert(real.m_hiscorePopupShown && real.m_drawScore==300000);
        assert(real.m_nCurLife==4 && real.m_extendsGained==1);
        assert(real.m_pEnemyBullet->GetClearBulletTimeLeft()>=20);
        for(int i=0;i<128;++i) {
            if(i==40) popup.SetTextType(FLOATING_TEXT_BONUS,100);
            if(i==50 || i==110) popup.SetTextType(FLOATING_TEXT_EXTEND);
            popup.Step();
            assert(popup.m_popup==FLOATING_TEXT_EXTEND && popup.m_popupFrame==i);
        }
        popup.Step();
        assert(popup.m_popup==FLOATING_TEXT_NONE);
        popup.SetTextType(FLOATING_TEXT_BONUS,100);
        popup.Step();
        popup.SetTextType(FLOATING_TEXT_BONUS,200);
        popup.Step();
        assert(popup.m_popupNumber==200 && popup.m_popupFrame==1);
        popup.SetTextType(FLOATING_TEXT_FULLPOWER);
        for(int i=2;i<64;++i) {
            popup.Step();
            assert(popup.m_popup==FLOATING_TEXT_BONUS);
        }
        popup.Step();
        assert(popup.m_popup==FLOATING_TEXT_FULLPOWER && !popup.m_popupFrame);
        real.m_extendsGained=4;
        real.m_drawScore=10000000;
        real.UpdateScoreExtend();
        assert(real.m_extendsGained==5 && real.m_nCurLife==5);
        puts("same-frame score extend, popup replacement and expiry verified");
    }
    checkDialogueScripts(real);
    {
        // Stage 2 retail #7030: scripted Kurumi is still an enemy, not the boss.
        v.m_playStage=1; v.m_playChara=v.m_playShotType=0; v.m_playDifficulty=3;
        v.OnBeginGame();
        auto scene=std::make_unique<CStage>();
        scene->Initialize();
        scene->m_bLogo=false; scene->m_bCanPause=true; scene->m_curFrame=7030;
        auto& enemies=*scene->m_pEnemy;
        auto& actor=enemies.m_enemy[0];
        actor.flag=1; actor.age=200; actor.nImage=4; actor.imgChangeInterval=8;
        actor.imgIdx=146; actor.curX=176*16; actor.curY=actor.lastY=61*16;
        enemies.PrepareRender();
        const auto redraw=[&](){
            for(int i=0;i<33;++i){
                scene->StepFrame(0);
                scene->Draw();
                assert(scene->m_curFrame==7030 && actor.age==200 && actor.animCurCel==1);
                assert(enemies.m_visibleCount==1 && enemies.m_visible[0].image==147);
            }
        };
        assert(scene->Pause());
        redraw();
        scene->StepFrame(0x20); scene->StepFrame(0);
        assert(!scene->m_bPaused);
        scene->m_pDialogue->Run();
        assert(scene->BrowserDialogue());
        redraw();
        assert(scene->BrowserDialogue());
        puts("stage 2 Kurumi stable across pause and dialogue redraws");
    }
    {
        v.m_replay.CloseStage();
        v.m_bPracticeMode=v.m_bReplayMode=false;
        v.m_playStage=0;
        v.OnBeginGame();
        auto scene=std::make_unique<CStage>();
        scene->Initialize();
        scene->m_bLogo=false;
        const auto key=[&](int input){scene->StepFrame(input);scene->StepFrame(0);};
        key(0x1000);
        key(1);
        assert(scene->m_pauseCursorPos==3);
        key(1);
        key(32);
        assert(scene->m_bPaused && !scene->m_bQuit);
        key(16);
        assert(!scene->m_bPaused && !scene->m_bInCharaBomb);
        scene->StepFrame(0);
        const auto frames=v.m_replay.m_keyState[0].size();
        key(0x1000);
        key(2);key(2);
        key(0x2000);
        assert(scene->StepFrame(0)==STAGE_END_SAVE_EXIT);
        assert(v.m_replay.HasRecordedStage() && v.m_replay.m_keyState[0].size()==frames);
        assert(v.CanSaveReplay() && v.m_replay.SaveFile("eligible.rpy"));
        CReplay recorded;
        assert(recorded.LoadFile("eligible.rpy"));
        scene->CommitContinueAccept();
        assert(!scene->CanSavePausedRun() && !v.m_replay.SaveFile("eligible.rpy"));
        assert(recorded.LoadFile("eligible.rpy"));
        std::remove("eligible.rpy");
        puts("pause wrap, empty replay, cancel and partial recording verified");
    }
    {
        v.OnBeginGame();
        assert(v.CanSaveReplay());
        practice::Toggle(practice::Invincible);
        assert(!v.CanSaveReplay());
        v.OnBeginGame();
        assert(!v.CanSaveReplay());
        practice::Toggle(practice::Invincible);
        assert(!v.CanSaveReplay());
        v.OnBeginGame();
        assert(v.CanSaveReplay());
        puts("continue and cheats disable replay saving until a clean restart");
    }
    {
        v.m_playStage=1;
        for(bool practiceRun:{false,true}){
            v.m_bPracticeMode=practiceRun;
            v.m_bReplayMode=false;
            v.OnBeginGame();
            v.m_curDream=5; // Previous stage's final value or a practice preset.
            const int expected=practiceRun?5:0;
            {
                auto stage=std::make_unique<CStage>();
                stage->Initialize();
                assert(stage->GetDream()==expected && stage->GetDreamScore()==(practiceRun?800:0));
                assert(v.m_replay.m_curDream[1]==expected);
                v.m_replay.PutNextdata(0);
                v.m_replay.CloseStage();
            }
            // Older recordings captured Dream before the stage reset.
            v.m_replay.m_curDream[1]=5;
            v.m_bReplayMode=true;
            v.OnBeginGame();
            auto replay=std::make_unique<CStage>();
            replay->Initialize();
            assert(!replay->m_bQuit && replay->GetDream()==expected);
            assert(replay->GetDreamScore()==(practiceRun?800:0));
            v.m_replay.CloseStage();
        }
        v.m_bReplayMode=false;
        v.m_playStage=0;
        puts("stage 2 story and legacy replay reset Dream; practice preserves its preset");
    }
    for(int mode=0;mode<4;++mode){
        v.m_bPracticeMode=true;
        v.OnBeginGame();
        auto scene=std::make_unique<CStage>();
        scene->Initialize();
        auto& player=*scene->m_pChara;
        const int lives=scene->m_nCurLife;
        assert(practice::HitCount()==0);
        if(mode==2)practice::Toggle(practice::AutoBomb);
        if(mode==3)practice::Toggle(practice::Invincible);
        player.m_invulnerableTimeLeft=2;
        player.m_bMiss=true;
        player.Step();
        assert(practice::HitCount()==0);
        player.m_bMiss=true;
        player.Step();
        assert(practice::HitCount()==1 && original::Stats().misses==0);
        if(mode==1)scene->m_curGameKeyState=16;
        player.m_bMiss=true;
        player.Step();
        scene->m_curGameKeyState=0;
        for(int i=0;i<40;++i)player.Step();
        assert(practice::HitCount()==1 && original::Stats().misses==(mode==0));
        assert(scene->m_nCurLife==lives-(mode==0));
        assert(original::Stats().bombs==(mode==1||mode==2));
        if(mode==2)practice::Toggle(practice::AutoBomb);
        if(mode==3)practice::Toggle(practice::Invincible);
        v.m_replay.CloseStage();
    }
    puts("practice hit count: death, deathbomb, auto bomb and invincibility verified");
    {
        v.m_bPracticeMode=v.m_bReplayMode=v.m_bDebugSession=false;
        v.m_playDifficulty=1;
        v.m_playStage=0;
        v.m_playChara=v.m_playShotType=0;
        v.m_turboMode=true;
        v.OnBeginGame();
        v.m_loadedState=true;
        v.m_practiceUnlocked[0][1]=0;
        v.m_bClear[0][1]=false;
        v.m_clearFlags[0][1]=0;
        auto stage=std::make_unique<CStage>();
        stage->Initialize();
        assert(!practice::Assisted() && !v.CanSaveReplay());
        assert(!v.m_practiceUnlocked[0][1]);
        v.OnClear();
        assert(!v.m_bClear[0][1] && !v.m_clearFlags[0][1]);
        const int top=v.m_highScore[0][1][0];
        stage->m_curScore=stage->m_drawScore=top+1000;
        stage->CommitContinueAccept();
        assert(v.m_highScore[0][1][0]==top+1000);
        v.m_replay.CloseStage();
        v.m_curScore=top+2000;
        original::Stats().endSequence=3;
        for(bool clear:{false,true}){
            CHighScoreScreen scores;
            scores.Initialize(false,clear);
            assert(scores.m_storeHighScore && scores.m_entryRow==0);
            scores.m_age=100;
            scores.Step();
            assert(!v.m_clearFlags[0][1]);
            scores.SaveEntry();
            v.m_highScore[0][1][0]=0;
            v.LoadHighScore();
            assert(v.m_highScore[0][1][0]==top+2000);
            assert(v.m_highScoreFlag[0][1][0]==1 && !v.m_clearFlags[0][1]);
        }
        assert(!v.CanSaveReplay());
        practice::MarkAssisted();
        CHighScoreScreen blocked;
        blocked.Initialize(false,false);
        assert(!blocked.m_storeHighScore && blocked.m_entryRow==-1);
        v.OnBeginGame();
        assert(v.CanSaveReplay() && !practice::Assisted() && !v.m_loadedState);
        puts("quick state: scores persisted, assists, unlocks, clears and replays isolated");
    }
    {
        // FramePacer: verify 300 Hz jitter rejection, zero long-term drift,
        // dropped-VSync handling, VRR passthrough, and driver-forced VSync-off detection.
        th04_desktop::FramePacer pacer;
        const double true_period = 1.0 / 299.76; // slight hardware clock skew vs 300 Hz nominal
        double wall_sum = 0.0, paced_sum = 0.0, max_step_err = 0.0;
        double prev_jitter = 0.0;
        for (int i = 0; i < 6000; ++i) {
            // Alternating +/-0.45 ms DWM wakeup jitter around the true 299.76 Hz VSync edge.
            const double jitter = ((i & 1) ? 0.00045 : -0.00045) * ((i % 3 == 0) ? 0.5 : 1.0);
            const double raw_dt = true_period + (jitter - prev_jitter);
            prev_jitter = jitter;
            const double paced_dt = pacer.Advance(raw_dt, true, 300.0);
            wall_sum += raw_dt;
            paced_sum += paced_dt;
            if (i >= 10) max_step_err = std::max(max_step_err, std::abs(paced_dt - true_period));
        }
        assert(pacer.IsVsyncLocked());
        assert(!pacer.DriverForcedVsyncOff());
        assert(max_step_err < 0.00010); // <0.10 ms vs 0.90 ms raw peak-to-peak jitter
        assert(std::abs(paced_sum - wall_sum) < 0.002); // bounded zero drift over 20 s
        assert(std::abs(pacer.EstimatedPeriodSeconds() - true_period) < 0.00002);

        // Dropped VSync (2x refresh) stays locked without drifting.
        const double drop_dt = pacer.Advance(2.0 * true_period + 0.0002, true, 300.0);
        assert(pacer.IsVsyncLocked() && std::abs(drop_dt - 2.0 * true_period) < 0.00015);

        // Non-grid VRR interval (56.4 Hz on a 300 Hz nominal mode) unlocks cleanly.
        const double vrr_dt = pacer.Advance(1.0 / 56.423, true, 300.0);
        assert(!pacer.IsVsyncLocked() && std::abs(vrr_dt - 1.0 / 56.423) < 0.002);

        // Driver-forced VSync OFF (<0.5 * period twice in a row) is flagged so host won't spin.
        pacer.Reset();
        pacer.Advance(0.0002, true, 300.0);
        assert(!pacer.DriverForcedVsyncOff());
        pacer.Advance(0.0002, true, 300.0);
        assert(pacer.DriverForcedVsyncOff());
        puts("desktop FramePacer: 300 Hz jitter rejection, zero drift, VRR and VSync-off fallback verified");
    }
    {
        // Previous-position first-frame tracking (TrackFrom):
        // 1. No-op when smooth motion recording is disabled.
        int slotA = 0, slotB = 0;
        web::graphics::BeginMotion(false);
        const auto off = web::graphics::TrackFrom(&slotA, 160 * 16.f, 200 * 16.f, 160 * 16.f, 212 * 16.f);
        assert(off.x0 == 0 && off.y0 == 0 && off.x1 == 0 && off.y1 == 0);
        web::graphics::EndMotion();

        // 2. Frame 1 seeds from (prevX, prevY) -> (curX, curY) instead of freezing.
        web::graphics::BeginMotion(true);
        const auto f1 = web::graphics::TrackFrom(&slotA, 100 * 16.f + 4.f, 200 * 16.f, 100 * 16.f + 4.f, 212 * 16.f);
        assert(std::abs(f1.x0 - 0.25f) < 1e-4f && std::abs(f1.x1 - 0.25f) < 1e-4f);
        assert(std::abs(f1.y0 - 12.0f) < 1e-4f && std::abs(f1.y1 - 0.0f) < 1e-4f);
        // Same-frame lookup returns cached delta.
        const auto f1dup = web::graphics::TrackFrom(&slotA, 0, 0, 0, 0);
        assert(f1dup.y0 == f1.y0 && f1dup.x1 == f1.x1);
        // Huge >64 px jump clamps safely to zero motion (no streak).
        const auto tele = web::graphics::TrackFrom(&slotB, 300 * 16.f, 300 * 16.f, 100 * 16.f, 100 * 16.f);
        assert(tele.x0 == 0 && tele.y0 == 0);
        web::graphics::EndMotion();

        // 3. Frame 2 seamlessly continues from Frame 1's recorded position (not stale prev).
        web::graphics::BeginMotion(true);
        const auto f2 = web::graphics::TrackFrom(&slotA, 100 * 16.f + 4.f, 188 * 16.f, 999 * 16.f, 999 * 16.f);
        assert(std::abs(f2.y0 - 12.0f) < 1e-4f && std::abs(f2.y1 - 0.0f) < 1e-4f);
        web::graphics::EndMotion();

        // 4. Slot reuse after Forget() never interpolates from old dead bullet; seeds cleanly from new bullet.
        web::graphics::Forget(&slotA);
        web::graphics::BeginMotion(true);
        const auto f3 = web::graphics::TrackFrom(&slotA, 250 * 16.f, 150 * 16.f, 246 * 16.f, 158 * 16.f);
        assert(std::abs(f3.x0 - (-4.0f)) < 1e-4f && std::abs(f3.y0 - 8.0f) < 1e-4f);
        web::graphics::EndMotion();

        // 5. Check the actual stage objects, including shots drawn before their first update.
        auto stage = std::make_unique<CStage>();
        stage->Initialize();
        auto* shot = stage->m_pCharaBullet->Allocate(192 * 16.f, 300 * 16.f, 28, 10); // Reimu ofuda
        auto* needle = stage->m_pCharaBullet->Allocate(180 * 16.f, 300 * 16.f, 32, 10);
        assert(shot && needle);
        stage->m_pCharaBullet->Step();
        web::graphics::BeginMotion(true);
        stage->m_pCharaBullet->Draw();
        const auto shotDelta = web::graphics::Follow(shot);
        assert(!shotDelta.x0 && !shotDelta.y0 && !shotDelta.x1 && !shotDelta.y1);
        const auto needleDelta = web::graphics::Follow(needle);
        assert(std::abs(needleDelta.y0 - 12.f)<1e-4f && std::abs(needleDelta.y1)<1e-4f);
        web::graphics::EndMotion();

        ENEMY_SHOOT_INFO info{};
        info.bulletBornType = 0;
        info.bulletSpeed = 96; // 6 px/tick
        info.shootType = EST00_SINGLE;
        info.shootOrigX = 192 * 16.f;
        info.shootOrigY = 120 * 16.f;
        info.shootAngle = 64; // straight down
        // Boss shots can be visible after the bullet update, before their first Step.
        auto& bullets = *stage->m_pEnemyBullet;
        info.bulletImg = 54;
        bullets.Shoot(&info, false, false);
        auto* sprite = std::find_if(std::begin(bullets.m_bullets) + ENEMY_BULLET_N_RECORD_DOT,
                                    std::end(bullets.m_bullets), [](const auto& b) { return b.flag == 1; });
        assert(sprite != std::end(bullets.m_bullets));
        assert(sprite->age == 0 && sprite->velY > 0 && sprite->dieStageAndMoveType != 0);
        const auto birthPixels = [&](bool smooth, int phase) {
            web::graphics::BeginFrame();
            web::graphics::MotionPhase(phase, false);
            web::graphics::BeginMotion(smooth);
            glClearColor(0,0,0,1);
            glClear(GL_COLOR_BUFFER_BIT);
            bullets.Draw();
            web::graphics::Flush();
            web::graphics::EndMotion();
            std::vector<unsigned char> pixels(32*32*4);
            glReadPixels(stage->m_playAreaUpperLeftX + 192 - 16,
                         480 - stage->m_playAreaUpperLeftY - 120 - 16,
                         32,32,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            // Separate first draws, with no motion samples from other phases.
            web::graphics::BeginMotion(false);
            web::graphics::EndMotion();
            return pixels;
        };
        const auto stationary = birthPixels(false, 256);
        bool visible = false;
        for (size_t i = 0; i < stationary.size(); i += 4)
            visible |= stationary[i] || stationary[i+1] || stationary[i+2];
        assert(visible);
        for (int phase : {0, 64, 128, 192, 256})
            assert(birthPixels(true, phase) == stationary);

        // Reuse the same slot within the 64 px tracking radius. The last
        // occupant must not seed either a new sprite or a cloud.
        const auto drawSprite = [&] {
            web::graphics::BeginMotion(true);
            bullets.Draw();
            const auto delta = web::graphics::Follow(sprite);
            web::graphics::EndMotion();
            return delta;
        };
        for (int born : {0, 2, 3}) {
            sprite->flag = 0;
            info.shootOrigX += 12 * 16.f;
            info.bulletBornType = born;
            bullets.Shoot(&info, false, false);
            assert(sprite->flag == 1 && sprite->curX == info.shootOrigX);
            const auto atBirth = drawSprite();
            assert(atBirth.x0 == atBirth.x1 && atBirth.y0 == atBirth.y1);

            // Also test a shot that moves before it is ever drawn, including
            // the backwards cloud's 8x displacement.
            sprite->flag = 0;
            bullets.Shoot(&info, false, false);
            assert(sprite->flag == 1);
            bullets.Step();
            const auto moved = drawSprite();
            assert(moved.x0 == moved.x1);
            assert(moved.y0 - moved.y1 == (born == 3 ? 48.f : -6.f));
        }
        bullets.Initialize();
        info.bulletBornType = 0;
        info.shootOrigX = 192 * 16.f;

        info.bulletImg = 0; // pellet pool
        stage->m_pEnemyBullet->Shoot(&info, false, false);
        stage->m_pEnemyBullet->Step();
        assert(stage->m_pEnemyBullet->m_pelletRenderCount == 1);
        const int pelletIdx = stage->m_pEnemyBullet->m_pelletRenderSlots[0];
        web::graphics::BeginMotion(true);
        stage->m_pEnemyBullet->Draw();
        const auto pelletDelta = web::graphics::Follow(&stage->m_pEnemyBullet->m_bullets[pelletIdx]);
        assert(pelletDelta.y0 < -4.0f && std::abs(pelletDelta.y1) < 1.0f);
        web::graphics::EndMotion();

        auto& items = *stage->m_pItem;
        items.AddItem(160*16.f, 128*16.f, ITEM_POINT, 16, -32, false, false);
        items.Step();
        web::graphics::BeginMotion(true);
        items.Draw();
        const auto itemDelta = web::graphics::Follow(&items.m_item[0]);
        assert(itemDelta.x0 - itemDelta.x1 == -1 && itemDelta.y0 - itemDelta.y1 == 2);
        web::graphics::EndMotion();

        // A non-stage frame clears history even if a later scene reuses the address.
        web::graphics::BeginMotion(false);
        web::graphics::EndMotion();
        web::graphics::BeginMotion(true);
        const auto reset = web::graphics::Track(&items.m_item[0], 170*16.f, 128*16.f);
        assert(reset.x0 == reset.x1 && reset.y0 == reset.y1);
        web::graphics::EndMotion();
        web::graphics::BeginMotion(false);
        web::graphics::EndMotion();
        puts("smooth motion: birth pixels, real steps, clouds, slot reuse and scene reset verified");
    }

 }
};
}
int RunRound2Tests(){th5w::PracticeTests::test();return 0;}
