// Multi-stage audit. Only the first stage may override the initial selection.
static const bool th04_flow=std::getenv("TH04_FLOW")!=nullptr;
static const bool th04_cold=std::getenv("TH04_COLD")!=nullptr;
static unsigned th04_last;
static unsigned flow_base,flow_data,flow_program,flow_polls,flow_main_count;
static FILE *flow_log, *flow_stack;
static void flow_stack_boundary(unsigned ds) {
    if (!flow_stack) flow_stack=std::fopen("stack.bin","wb");
    const unsigned row[]={plan.stage+1,th04_count,unsigned(SegBase(ss)),reg_sp,ds};
    th04_write(flow_stack,row,sizeof(row));
}
static void flow_event(unsigned ip,unsigned key=0) {
    if (!flow_log) flow_log=std::fopen("events.bin","wb");
    auto *d=MemBase+flow_data;
    unsigned p=flow_program==1?0x1a64:flow_program==2?0xba86:0xe9e;
    unsigned res=host_readw(d+p)+16u*host_readw(d+p+2);
    if (res>0x9ff00 || std::memcmp(MemBase+res,"HUMAConfig",11)) return;
    const unsigned head[]={flow_program,ip,flow_polls,key,flow_data,res,th04_count};
    th04_write(flow_log,head,sizeof(head));
    th04_write(flow_log,MemBase+res,76);
    std::fflush(flow_log);
}
static void th04_flow_hook(unsigned pc,unsigned ds) {
    if (pc==unsigned(SegBase(cs)) && pc>=0x2000 && pc<0x90000 &&
        MemBase[pc]==0xba && host_readd(MemBase+pc+3)==0x6d16892e) {
        const unsigned data=16u*host_readw(MemBase+pc+1);
        if (data<=pc || data>0x90000) return;
        unsigned kind=(data-pc==0xf340)?1:(data-pc==0x21340)?2:0;
        if (data-pc==0xe530 && !std::memcmp(MemBase+pc+0xd48a,"\x33\xc0\xa3\x42\x1b",5)) kind=3;
        if (!kind) return;
        flow_program=kind; flow_base=pc; flow_data=data; flow_polls=0;
        std::fprintf(stderr,"FLOW load %u data=%x\n",kind,data-pc); std::fflush(stderr);
        if (kind==2 && ++flow_main_count!=1) std::abort();
        return;
    }
    if (ds!=flow_data || !flow_program) return;
    const unsigned ip=pc-flow_base;
    if (flow_program==1) {
        if (ip==0xb3bc || ip==0xb40d || ip==0xa917 || ip==0xa91e || ip==0xb44e) {
            flow_event(ip);
            if (flow_main_count && ip==0xb40d) {
                std::fflush(nullptr); std::_Exit(0);
            }
        }
        if (ip==0xe2e4 && th04_cold && !flow_main_count) {
            const unsigned key=((++flow_polls/4)%4==1)?32u:0u;
            host_writew(MemBase+ds+0x2710,key);
            MemBase[ds+0x2712]=0;
            flow_event(ip,key);
        }
    } else if (flow_program==2) {
        if (ip==0xab25 || ip==0xaf4a || ip==0xe7fd || ip==0xb29e ||
            ip==0xe7ca || ip==0xe7d8 || ip==0xe85a || (ip==0xab9e && !th04_count))
            flow_event(ip);
    } else if (flow_program==3) {
        if (ip==0xd592) {
            unsigned key=(++flow_polls%20<5)?32u:0u;
            host_writew(MemBase+ds+0x1b42,key);
            flow_event(ip,key);
        }
        if (ip==0xa117 || ip==0xa16c || ip==0xa16f || ip==0xa172 ||
            ip==0xa187 || ip==0xa1f8 || ip==0xa281 || ip==0xc814 || ip==0xc0f8)
            flow_event(ip);
    }
}
static bool th04_flow_begin(const unsigned char *r) {
    th04_last=std::atoi(std::getenv("TH04_FLOW"))-1;
    if (plan.video || plan.stage>th04_last || th04_last>5) std::abort();
    if (th04_cold && (plan.stage || r[62] || r[17] || r[15]!=plan.rank ||
        r[18]!=48+plan.player || r[25]!=plan.shot || r[58]!=plan.lives ||
        r[59]!=plan.bombs || r[73]!=plan.turbo || host_readd(r+20)!=plan.seed || plan.power!=1))
        std::abort();
    return th04_cold;
}
static FILE *th04_flow_file(const char *prefix, const char *mode) {
    char path[64];
    std::snprintf(path,sizeof(path),"%s%u.bin",prefix,plan.stage+1);
    FILE *f=std::fopen(path,mode);
    if (!f) std::abort();
    return f;
}
static void th04_flow_enter(const unsigned char *d,const unsigned char *r) {
    if (d[0x5394]!=plan.stage || r[17]!=plan.stage || r[62] || th04_count ||
        host_readw(d+0x538a) || flow_program!=2 || flow_data!=th04_ds) std::abort();
    th04_state=th04_flow_file("oracle","wb");
    std::fprintf(stderr,"FLOW Enter %u rank=%u player=%u shot=%u lives=%u bombs=%u power=%u seed=%u\n",
        plan.stage+1,r[15],r[18],r[25],r[12],r[14],d[0x4664],host_readd(r+20));
    std::fflush(stderr);
}
static void th04_flow_finish() {
    if (!th04_state) std::abort();
    std::fclose(th04_state);
    th04_state=nullptr;
    unsigned used=th04_count+(th04_quit>=256);
    if (!used || used>plan.count) std::abort();
    FILE *f=th04_flow_file("keys","wb");
    th04_write(f,plan.keys,used*2u);
    std::fclose(f);
}
static void th04_flow_next() {
    th04_flow_finish();
    ++plan.stage;
    th04_count=th04_key=th04_shift=th04_quit=th04_polls=0;
    FILE *f=th04_flow_file("input","rb");
    if (!(plan.count=unsigned(std::fread(plan.keys,2,65535,f))) || std::fgetc(f)!=EOF) std::abort();
    std::fclose(f);
}
