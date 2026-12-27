// Compiled into the separate audit executable. Does not load trace state.
static unsigned flow_settings[11];
static std::ofstream flow_log;
static int flow_current=-1;
static bool flow_returned=false;
static const bool flow_boot=std::getenv("TH04_FLOW_BOOT")!=nullptr;
static void flow_menu(int id) {
    const bool press=(ticks%12)>=3 && (ticks%12)<6;
    const bool title=id==2 && th5w::CGame::GVar().m_titleRandSeed==10;
    th5w::web::SetKey(90,id==2 ? title : id!=4 && id!=6 && press);
    th5w::web::SetKey(27,id==6 && press);
}
static std::vector<unsigned short> flow_keys;
static void flow_scene(int id) {
    const auto& g=th5w::CGame::GVar();
    if (!flow_log.is_open()) flow_log.open("scenes.txt");
    const auto& stats=th5w::original::Stats();
    if (id==2 && flow_current!=-1) flow_returned=true;
    flow_log << id << ' ' << int(g.m_playStage)+1 << ' ' << int(g.m_playDifficulty)
             << ' ' << int(g.m_playChara) << ' ' << int(g.m_playShotType)
             << ' ' << int(g.m_nCurLife) << ' ' << int(g.m_nCurBomb)
             << ' ' << int(g.m_curPower) << ' ' << g.m_curScore << ' ' << int(g.m_nContinueUsed)
             << ' ' << stats.frames << ' ' << int(stats.misses) << ' ' << int(stats.bombs)
             << ' ' << stats.endSequence << ' ' << g.m_titleRandSeed << ' ' << ticks
             << ' ' << stats.stdFrames << ' ' << stats.itemsSpawned << ' ' << stats.itemsCollected
             << ' ' << stats.points << ' ' << stats.maxPoints << ' ' << stats.enemiesGone
             << ' ' << stats.enemiesKilled << ' ' << stats.graze << ' ' << stats.finalScore << std::endl;
}
static void flow_options(th5w::CGlobalVariableAndStatistics& g) {
    std::ifstream f("stage.bin",std::ios::binary);
    flow_log.open("scenes.txt");
    if (!std::getenv("TH04_FLOW_KEYS") || !flow_log || !f.read(reinterpret_cast<char*>(flow_settings),44)
        || flow_settings[0]!=unsigned(g.m_playStage) || flow_settings[1]>4
        || flow_settings[2]!=unsigned(g.m_playChara) || flow_settings[3]!=unsigned(g.m_playShotType)
        || flow_settings[4]>6 || flow_settings[5]>6 || flow_settings[6]>128 || flow_settings[7]>1)
        throw std::runtime_error("Wrong flow settings");
    g.m_playDifficulty=flow_settings[1];
    g.m_nInitLife=flow_settings[4];
    g.m_nInitBomb=flow_settings[5];
    g.m_turboMode=flow_settings[7]!=0;
}
static unsigned short flow_key(int stage,int frame) {
    if (stage!=flow_current) {
        if (flow_current!=-1 && stage==flow_current+1 && std::getenv("TH04_SEARCH")) return 0xffff;
        if (frame!=0 || (flow_current!=-1 && stage!=flow_current+1)) throw std::runtime_error("Bad stage transition");
        if (flow_current==-1 && !flow_boot) flow_scene(4);
        flow_current=stage;
        std::ifstream f("keys"+std::to_string(stage+1)+".bin",std::ios::binary|std::ios::ate);
        auto size=f.tellg();
        if (size<=0 || size>131070 || (size%2)) throw std::runtime_error("Missing flow keys");
        flow_keys.resize(size/2); f.seekg(0);
        if (!f.read(reinterpret_cast<char*>(flow_keys.data()),size)) throw std::runtime_error("Short flow keys");
    }
    if (frame<0) throw std::runtime_error("Negative frame");
    return size_t(frame)<flow_keys.size()?flow_keys[frame]&~128u:0xffff;
}
