#include "QuickState.h"
#include "Practice.h"
#include "../Game.h"
#include "../Stage/Stage.h"
#include "../Stage/Chara/Chara.h"
#include "../../portable/GameText.hpp"
#include "../../gameLib/CommonFunction/CommonFunctionGraphic.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <type_traits>

namespace th5w {
namespace {
constexpr unsigned Slots = 10;
constexpr unsigned ToolBits = (1u << practice::ToolCount) - 1;
constexpr unsigned NoContinue = 1u << practice::ToolCount; // Per-input history.
constexpr unsigned HadAssist = 1u << (practice::ToolCount + 1); // Sticky across stages and slot saves.
constexpr unsigned MaxInputs = 300000; // More than 88 minutes in one stage.
unsigned slot = 0;
enum Action { None, SaveSlot, LoadSlot, NextSlot, PrevSlot };
Action pending = None;
bool restoring = false;
int messageTicks = 0;
std::string message;

std::string Path() {
    return TH05_SAVE("th04_slot") + std::to_string(slot) + ".state";
}

// Fixed-width values only. The engine and its textures, script pointers and audio
// devices never enter the file. Bump this version for incompatible simulation changes.
struct Header {
    char magic[8] = "TH04QS1";
    uint32_t checksum = 0;
    int32_t gameVersion;
    unsigned char mod[16];
    int32_t stage, difficulty, character, shot, practiceMode, turbo;
    int32_t initLives, initBombs, seed, lives, bombs, power, overflow, dream;
    int32_t score, high, totalPoints, performance, rankProgress, continues;
    practice::Config setup;
    CReplay::StageCarryState carry;
    uint32_t inputs, touches, changes, credits, hits, tools;
    // Cumulative stats include previous stages and pauses excluded from replay input.
    uint32_t frames, slowFrames;
    int32_t counts[16], stageScores[6];
    int32_t frame, finalScore, displayed, finalLife, finalBomb, finalPower, finalDream;
    int32_t playerX, playerY, graze, points, rank;
    uint32_t rngSeed, ring, ringCrc;
};
static_assert(sizeof(CReplay::StageCarryState)==40 && sizeof(CReplay::TouchSample)==12);
static_assert(std::is_trivially_copyable_v<Header> && sizeof(unsigned short)==2);

void StoreStats(Header& h) {
    const auto& s=original::Stats();
    h.frames=s.frames;
    h.slowFrames=s.slowFrames;
    const int32_t counts[]={s.stdFrames,s.itemsSpawned,s.itemsCollected,s.points,s.maxPoints,
        s.enemiesGone,s.enemiesKilled,s.graze,s.misses,s.bombs,s.legacyUnknown,s.highestScore,
        s.initialLives,s.initialBombs,s.stage,s.finalScore};
    std::copy_n(counts,16,h.counts);
    std::copy_n(s.stageScores,6,h.stageScores);
}
void RestoreStats(const Header& h) {
    auto& s=original::Stats();
    s.frames=h.frames;
    s.slowFrames=h.slowFrames;
    const auto* c=h.counts;
    s.stdFrames=c[0]; s.itemsSpawned=c[1]; s.itemsCollected=c[2]; s.points=c[3]; s.maxPoints=c[4];
    s.enemiesGone=c[5]; s.enemiesKilled=c[6]; s.graze=c[7]; s.misses=c[8]; s.bombs=c[9];
    s.legacyUnknown=c[10]; s.highestScore=c[11]; s.initialLives=c[12]; s.initialBombs=c[13];
    s.stage=c[14]; s.finalScore=c[15]; s.pendingFrame=false;
    std::copy_n(h.stageScores,6,s.stageScores);
}

using Bytes = std::vector<unsigned char>;
uint32_t Checksum(const Bytes& bytes) {
    uint32_t hash=2166136261u;
    for(size_t i=offsetof(Header,gameVersion);i<bytes.size();++i)
        hash=(hash^bytes[i])*16777619u;
    return hash;
}
template<class T> void Append(Bytes& bytes,const std::vector<T>& v) {
    if(v.empty()) return;
    const auto* first=reinterpret_cast<const unsigned char*>(v.data());
    bytes.insert(bytes.end(),first,first+sizeof(T)*v.size());
}

bool Valid(const Header& h) {
    const auto& g=CGame::GVar();
    const auto& c=h.carry;
    const auto pos=[](float x){return std::isfinite(x) && std::abs(x)<1000000;};
    const bool knownFormat = !memcmp(h.magic,"TH04QS1",8) ||
        (!memcmp(h.magic,"TH04QS2",8) && h.setup.mode && h.stage==5 && h.setup.warp==1);
    return knownFormat && h.gameVersion==g.m_gameVersion && !memcmp(h.mod,g.m_modMD5,16)
        && h.stage>=0 && h.stage<=6 && h.difficulty>=0 && h.difficulty<=4
        && (h.stage==6)==(h.difficulty==4) && unsigned(h.character)<=1 && unsigned(h.shot)<=1
        && unsigned(h.practiceMode)<=1 && unsigned(h.turbo)<=1
        && (!h.setup.mode || (h.practiceMode && h.setup.stage==h.stage && h.setup.Valid(h.difficulty)))
        && h.initLives>0 && h.initLives<=10 && h.initBombs>=0 && h.initBombs<=8
        && h.lives>0 && h.lives<=255 && unsigned(h.bombs)<=255 && unsigned(h.dream)<=7
        && unsigned(h.power)<=128 && unsigned(h.performance)<=64 && unsigned(h.rankProgress)<32
        && unsigned(h.score)<=214748364 && unsigned(h.high)<=214748364
        && unsigned(h.totalPoints)<=1000000 && unsigned(h.continues)<=3 && h.credits<=3-unsigned(h.continues)
        && unsigned(h.overflow)<=42 && unsigned(c.sparkRingOffset)<96 && !(c.sparkRingOffset&15)
        && c.ValidScore(2,h.score) && c.ValidCounters() && unsigned(c.extendsGained)<=255
        && unsigned(c.itemMissRankProgress)<256 && c.valid<=1 && pos(c.homingX) && pos(c.homingY) && pos(c.optionX) && pos(c.optionY)
        && h.inputs>0 && h.inputs<=MaxInputs && h.touches<=h.inputs && h.changes<=h.inputs
        && !(h.tools & ~(HadAssist|ToolBits)) && unsigned(h.displayed)<=214748364 && unsigned(h.frame+1u)<=MaxInputs+60000;
}

size_t SlotSize(const Header& h) {
    return sizeof(h) + sizeof(unsigned short)*h.inputs + sizeof(CReplay::TouchSample)*h.touches
        + sizeof(StateHistory::Change)*h.changes + sizeof(StateHistory::Continue)*h.credits;
}

bool ReadSlot(Header& h,Bytes& bytes) {
    std::ifstream file(Path(),std::ios::binary|std::ios::ate);
    const auto size=file.tellg();
    if(size<std::streamoff(sizeof(h)) || size>8*1024*1024) return false;
    file.seekg(0);
    bytes.resize(static_cast<size_t>(size));
    if(!file.read(reinterpret_cast<char*>(bytes.data()),size)) return false;
    memcpy(&h,bytes.data(),sizeof(h));
    return Checksum(bytes)==h.checksum && Valid(h) && SlotSize(h)==bytes.size();
}

void RestoreReplayHeader(const Header& h,CReplay& r) {
    const int i=h.stage;
    r.m_playChara=h.character; r.m_playShotType=h.shot; r.m_playDifficulty=h.difficulty;
    r.m_bPracticeMode=h.practiceMode; r.m_turboMode=h.turbo; r.m_practiceConfig=h.setup;
    // Snapshots replay their input prefix. QS1 used the old stage 6 gear start.
    if(h.setup.mode && i==5 && h.setup.warp==1 && !memcmp(h.magic,"TH04QS1",8))
        r.m_practiceVersion=CReplay::MidpointWaveVersion;
    r.m_nInitLife=h.initLives; r.m_nInitBomb=h.initBombs;
    r.m_stageFlag[i]=1; r.m_randSeed[i]=h.seed; r.m_stageCarry[i]=h.carry;
    r.m_nCurLife[i]=h.lives; r.m_nCurBomb[i]=h.bombs; r.m_curPower[i]=h.power;
    r.m_powerOverflowLevel[i]=h.overflow; r.m_curDream[i]=h.dream; r.m_curScore[i]=h.score;
    r.m_totalNPointItem[i]=h.totalPoints; r.m_playerPerformance[i]=h.performance;
    r.m_itemRankProgress[i]=h.rankProgress;
}

bool ReadReplay(Header& h,CReplay& r,StateHistory& history) {
    Bytes bytes;
    if(!ReadSlot(h,bytes)) return false;
    RestoreReplayHeader(h,r);
    const int i=h.stage;
    const auto* cursor=bytes.data()+sizeof(h);
    auto take=[&](auto& v,unsigned count) {
        if(!count) return;
        v.resize(count);
        memcpy(v.data(),cursor,count*sizeof(v[0]));
        cursor+=count*sizeof(v[0]);
    };
    take(r.m_keyState[i],h.inputs);
    take(r.m_touchMotion[i],h.touches);
    take(history.changes,h.changes);
    take(history.continues,h.credits);
    unsigned first=0;
    for(const auto& t:r.m_touchMotion[i]) {
        if(!t.Valid(first,h.inputs)) return false;
        first=t.frame+1;
    }
    first=0;
    for(const auto& e:history.changes) {
        if(e.input<first || e.input>=h.inputs || e.tools>=2*NoContinue) return false;
        first=e.input+1;
    }
    return true;
}

bool WriteSlot(Header& h,const CReplay& r,const StateHistory& history) {
    const int i=h.stage;
    Bytes bytes;
    bytes.reserve(SlotSize(h));
    bytes.resize(sizeof(h));
    memcpy(bytes.data(),&h,sizeof(h));
    Append(bytes,r.m_keyState[i]); Append(bytes,r.m_touchMotion[i]);
    Append(bytes,history.changes); Append(bytes,history.continues);
    h.checksum=Checksum(bytes);
    memcpy(bytes.data(),&h,sizeof(h));
    return AtomicWriteBytes(Path().c_str(),bytes.data(),bytes.size());
}

void Notice(const char* label,const Header* h=nullptr) {
    message="#"+std::to_string(slot)+"  "+locale::Text(label);
    if(h) {
        char detail[80];
        snprintf(detail,sizeof(detail),"   %s %c  %s  F%d  %d",
            h->character?"Marisa":"Reimu",'A'+h->shot,
            (h->stage==6?"EX":("ST"+std::to_string(h->stage+1))).c_str(),
            h->frame,h->displayed*10+h->continues+int(h->credits));
        message+=detail;
    }
    messageTicks=110;
}
}

bool QuickState::Restoring() { return restoring; }

void StateHistory::Record(uint32_t input) {
    const unsigned mask=practice::ToolMask() | (practice::Options().noContinue ? NoContinue : 0);
    if(mask!=(changes.empty()?0u:changes.back().tools)) changes.push_back({input,mask});
}

bool QuickState::Save(CStage& s) {
    const auto& g=CGame::GVar();
    const auto& r=g.m_replay;
    const int i=g.m_playStage;
    if(g.m_bReplayMode || g.m_bDebugWarped || s.m_bLogo || s.m_bQuit || s.m_bContinueScr ||
       s.m_fastRetryCountdown || i<0 || i>6 || r.ReadStage()!=i || r.ReadFrame()<=0) return false;
    Header h{};
    h.gameVersion=g.m_gameVersion;
    memcpy(h.mod,g.m_modMD5,16);
    h.stage=i; h.difficulty=r.m_playDifficulty; h.character=r.m_playChara; h.shot=r.m_playShotType;
    h.practiceMode=r.m_bPracticeMode; h.turbo=r.m_turboMode; h.setup=r.m_practiceConfig;
    if(h.setup.mode && i==5 && h.setup.warp==1 && r.m_practiceVersion>=CReplay::RedFairyVersion)
        memcpy(h.magic,"TH04QS2",8);
    h.initLives=r.m_nInitLife; h.initBombs=r.m_nInitBomb;
    h.seed=r.m_randSeed[i]; h.carry=r.m_stageCarry[i]; h.lives=r.m_nCurLife[i]; h.bombs=r.m_nCurBomb[i];
    h.power=r.m_curPower[i]; h.overflow=r.m_powerOverflowLevel[i]; h.dream=r.m_curDream[i];
    h.score=r.m_curScore[i]; h.high=g.m_curHighScore; h.totalPoints=r.m_totalNPointItem[i];
    h.performance=r.m_playerPerformance[i]; h.rankProgress=r.m_itemRankProgress[i];
    h.continues=g.m_nContinueUsed;
    h.inputs=r.m_keyState[i].size(); h.touches=r.m_touchMotion[i].size();
    h.changes=s.m_stateHistory.changes.size(); h.credits=s.m_stateHistory.continues.size();
    h.hits=practice::HitCount();
    h.tools=practice::ToolMask() | (practice::Assisted()?HadAssist:0);
    StoreStats(h);
    h.frame=s.m_curFrame; h.finalScore=s.m_curScore; h.displayed=s.m_drawScore;
    h.finalLife=s.m_nCurLife; h.finalBomb=s.m_nCurBomb; h.finalDream=s.m_curDream;
    h.finalPower=s.m_pChara->GetPower(); h.playerX=int(s.m_pChara->GetCurX()); h.playerY=int(s.m_pChara->GetCurY());
    h.graze=s.m_curNGraze; h.points=s.m_curNPointItem; h.rank=s.m_playerPerformance;
    h.rngSeed=original::Demo().seed; h.ring=original::Demo().ringIndex; h.ringCrc=original::TraceRingCrc();
    if(!Valid(h) || h.inputs!=unsigned(r.ReadFrame())) return false;
    if(!WriteSlot(h,r,s.m_stateHistory)) return false;
    Notice(u8"已存档",&h);
    return true;
}

// A failed replay must leave the live stage, audio and practice settings
// usable. Keep the old scheme alive until all checkpoint fields match.
struct QuickState::RestoreSession {
    CGame& game;
    CGlobalVariableAndStatistics& g=game.m_globalVar;
    CGlobalVariableAndStatistics previous=g;
    CScheme* current=game.m_pCurScheme;
    const int scene=game.m_curSchemeID;
    const original::DemoState rng=original::Demo();
    const original::RunStats stats=original::Stats();
    const unsigned tools=practice::ToolMask(), hits=practice::HitCount();
    const bool assisted=practice::Assisted();
    const bool noContinue=practice::Options().noContinue;
    const float fps=game.m_fpsLimit;
    std::unique_ptr<CStage> next;
    bool committed=false;

    explicit RestoreSession(CGame& owner) : game(owner) { restoring=true; }
    RestoreSession(const RestoreSession&)=delete;

    void Start(CReplay&& replay,const Header& h) {
        practice::RestoreTools(0,0);
        g.BeginReplay(std::move(replay),h.stage);
        g.m_curHighScore=h.high;
        g.m_nContinueUsed=h.continues;
        g.m_nContinueLimit=(h.practiceMode || h.stage==6)?0:3;
        g.m_loadedState=true;
        next=std::make_unique<CStage>();
        game.m_pCurScheme=next.get();
        game.m_curSchemeID=4;
        auto& s=*next;
        s.Initialize();
        if(s.m_bLogo) {
            s.m_bLogo=false;
            s.m_pStageRes->StartStageMusic();
        }
    }

    bool Rebuild(const Header& h,const StateHistory& history) {
        auto& s=*next;
        unsigned change=0,credit=0;
        practice::Options().noContinue=false;
        for(unsigned input=0;input<=h.inputs;++input) {
            if(s.m_bContinueScr) {
                if(credit>=h.credits || history.continues[credit].input!=input) return false;
                s.CommitContinueAccept();
                // A ranked continue may have consumed two irand calls for GENSOU.SCR.
                original::Demo().seed=history.continues[credit++].seed;
                s.m_curScrFade=100;
                s.FinishContinue();
            }
            if(input==h.inputs) break;
            if(change<h.changes && history.changes[change].input==input) {
                const auto mask=history.changes[change++].tools;
                practice::RestoreTools(mask,practice::HitCount());
                practice::Options().noContinue=(mask&NoContinue)!=0;
            }
            if(s.StepFrame(0) || s.m_bQuit || g.m_replay.ReadFrame()!=int(input+1)) return false;
            s.PostPresent();
        }
        return credit==h.credits;
    }

    bool Matches(const Header& h) const {
        const auto& s=*next;
        return s.m_curFrame==h.frame && s.m_curScore==h.finalScore &&
                s.m_drawScore==h.displayed && s.m_nCurLife==h.finalLife && s.m_nCurBomb==h.finalBomb &&
                s.m_curDream==h.finalDream && s.m_pChara->GetPower()==h.finalPower &&
                int(s.m_pChara->GetCurX())==h.playerX && int(s.m_pChara->GetCurY())==h.playerY &&
                s.m_curNGraze==h.graze && s.m_curNPointItem==h.points && s.m_playerPerformance==h.rank &&
                original::Demo().seed==h.rngSeed && original::Demo().ringIndex==h.ring &&
                original::TraceRingCrc()==h.ringCrc;
    }

    void Commit(const Header& h,StateHistory&& history) {
        restoring=false;
        web::FinishStateAudio(true);
        practice::Options().noContinue=noContinue;
        auto& s=*next;
        // Take control at the end of the prefix, preserving it for subsequent saves.
        g.m_bReplayMode=false;
        g.m_replay.m_bOpRead=false;
        g.m_replay.m_stageFlag[h.stage]=0;
        g.DisableReplaySave();
        s.m_stateHistory=std::move(history);
        practice::RestoreTools(h.tools & ToolBits,h.hits);
        // Loading alone allows score entry. A tool used before saving still counts
        // even if the player turned it off before reaching this checkpoint.
        if(h.tools || std::any_of(s.m_stateHistory.changes.begin(),s.m_stateHistory.changes.end(),
            [](const StateHistory::Change& e){return (e.tools & ToolBits)!=0;}))
            practice::MarkAssisted();
        RestoreStats(h);
        next.release();
        delete current;
        committed=true;
    }

    ~RestoreSession() {
        if(committed) return;
        restoring=false;
        web::FinishStateAudio(false);
        practice::Options().noContinue=noContinue;
        game.m_pCurScheme=current;
        game.m_curSchemeID=scene;
        game.m_fpsLimit=fps;
        g=std::move(previous);
        original::Demo()=rng;
        original::Stats()=stats;
        practice::RestoreTools(tools,hits);
        if(assisted) practice::MarkAssisted();
    }
};

bool QuickState::Load(CGame& game) {
    Header h{};
    CReplay replay;
    StateHistory history;
    if(!ReadReplay(h,replay,history)) return false;
    if(!practice::Available() && (h.tools || !history.changes.empty())) return false;

    RestoreSession session(game);
    session.Start(std::move(replay),h);
    if(!session.Rebuild(h,history) || !session.Matches(h)) return false;
    session.Commit(h,std::move(history));
    Notice(u8"已读档",&h);
    return true;
}

void QuickState::Key(int key) {
    if(practice::AdvancedOpen() || original::DemoActive() || original::TraceReplayActive()) return;
    switch(key) {
    case VK_F2: pending=SaveSlot; break;
    case VK_F4: pending=LoadSlot; break;
    case VK_F6: pending=PrevSlot; break;
    case VK_F7: pending=NextSlot; break;
    }
}

bool QuickState::BeforeStep(CGame& game) {
    if(pending==None) return false;
    const Action action=pending;
    pending=None;
    if(!game.m_globalVar.m_options.quickStates || original::DemoActive() || original::TraceReplayActive() ||
       (game.m_curSchemeID!=2 && game.m_curSchemeID!=4)) return false;
    if(action==NextSlot || action==PrevSlot) {
        slot=(slot+(action==NextSlot?1:Slots-1))%Slots;
        Header header{};
        Bytes bytes;
        if(ReadSlot(header,bytes)) Notice(u8"快照",&header);
        else Notice(std::ifstream(Path())?u8"快照无效":u8"空槽位");
    } else if(action==SaveSlot) {
        if(game.m_curSchemeID!=4 || !Save(*static_cast<CStage*>(game.m_pCurScheme)))
            Notice(u8"当前无法存档");
    } else {
        if(Load(game)) return true;
        Notice(std::ifstream(Path())?u8"快照无效":u8"空槽位");
    }
    return false;
}

void QuickState::Draw() {
    const auto& game=*CGame::s_pCurGame;
    const auto* stage=game.m_curSchemeID==4 ? static_cast<const CStage*>(game.m_pCurScheme) : nullptr;
    if(stage && game.m_globalVar.m_loadedState)
        locale::Print("STATE",548,424,1,.85f,.4f);
    std::string line;
    if(!game.m_globalVar.m_options.quickStates) return;
    if(messageTicks>0) {
        --messageTicks;
        line=message;
    } else if(stage && stage->m_bPaused && !game.m_globalVar.m_bReplayMode && !original::DemoActive()) {
        line="#"+std::to_string(slot)+"   "+locale::Text(u8"F2 存档   F4 读档   F6/F7 切换槽位");
    }
    if(!line.empty()) {
        // The top 16 pixels are outside the playfield, even during a boss attack.
        const int x=632-locale::Pixels(line);
        CCommonFunctionGraphic::DrawRectangle(x-8,40,639,55,.06f,.04f,.12f);
        locale::Print(line,x,40,1,1,.8f);
    }
}
}
