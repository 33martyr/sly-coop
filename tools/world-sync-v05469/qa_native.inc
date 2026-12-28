// Native-only isolated QA fixture; NOT installed by patch.mjs and never included in the shipped gameplay adapter.
// Called only by a separate private build in an explicitly disposable read-only map state.
static void OpenSlyWorldSyncFixture(SW* sw){
    using namespace open_sly_clue_native;
    static unsigned frames=0;static bool done=false; ++frames;
    if(done||!active(sw)||!g_fSavesReadOnly)return;
    if(frames==180 && get_env("S2COOP_CLUE_QA")=="probe"){
        OpenSlyWorldSyncReset();
        std::fprintf(stderr,"[Clue fixture] closed endpoint; next frame starts fresh.\n"); return;
    }
    const auto role=get_env("S2COOP_ROLE");
    if((role=="host"&&frames<1550)||(role=="guest"&&frames<350))return;
    if(get_env("S2COOP_CLUE_QA")!="probe")return;
    auto c=read_context(sw);if(!c||!c->layout.valid())return;
    unsigned seen=0,live=0,mapped=0;
    for(auto& [raw,p]:s_mppickup){
        if(!raw)continue;
        auto* obj=const_cast<LO*>(raw);
        if(!FIsLoDerivedFrom(obj,0x5F))continue;++seen;
        if(!obj->fInWorld||obj->fRemoved||p.state<0||p.state==2)continue;++live;
        auto* proxy=PproxyOfInstance(obj);auto it=s_mpclue.find(proxy);if(it==s_mpclue.end())continue;++mapped;
        int n=it->second;if(c->bits&bit(n))continue;
        const auto v=PosAloCenter(static_cast<ALO*>(obj));
        if(role=="guest"){
            SetPickupState(obj,1);auto g=read_context(sw);if(!g)return;
            std::fprintf(stderr,"[Clue fixture] guest local attempt blocked=%d before=%08x after=%08x nativeIndex=%d\n",int(g->bits==c->bits),c->bits,g->bits,n);done=true;return;
        }
        bool stale=OpenSlyWorldSyncHostContact(sw,sw->serial+1,1,v.x,v.y,v.z,35);
        bool far=OpenSlyWorldSyncHostContact(sw,sw->serial,1,v.x+1000000.0f,v.y,v.z,35);
        bool invalid=OpenSlyWorldSyncHostContact(sw,sw->serial,8,v.x,v.y,v.z,35);
        bool got=OpenSlyWorldSyncHostContact(sw,sw->serial,1,v.x,v.y,v.z,35);
        if(!got){if(frames%400==0)std::fprintf(stderr,"[Clue fixture] candidate blocked=%d state=%d timed=%d radius=%.1f\n",int(get().blocks(obj)),p.state,p.fCollectTimed,p.sCollect);continue;}
        bool twice=OpenSlyWorldSyncHostContact(sw,sw->serial,1,v.x,v.y,v.z,35);
        auto h=read_context(sw);if(!h)return;
        std::fprintf(stderr,"[Clue fixture] host world=%d index=%d stale=%d far=%d invalid=%d got=%d twice=%d before=%08x after=%08x\n",sw->filter,n,int(stale),int(far),int(invalid),int(got),int(twice),c->bits,h->bits);
        done=true;return;
    }
    if(frames%400==0)std::fprintf(stderr,"[Clue fixture] seen=%u live=%u mapped=%u t=%.2f\n",seen,live,mapped,g_clock.t);
}
