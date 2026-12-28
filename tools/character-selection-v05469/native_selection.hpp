#pragma once
#include "selection.hpp"
#include "disc.h"
#include "lo.h"
#include "pccharacter.h"
#include "pcloader.h"
#include "pcinput.h"
#include "po.h"
#include "savedata.h"
#include "sw.h"
#include "transition.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace slycoop::select05469 {
inline const char* name(Kind k){switch(k){case Kind::hero:return "hero";case Kind::puppet:return "puppet";case Kind::outfit:return "outfit";case Kind::guard:return "guard";case Kind::boss:return "boss";}return "unknown";}
inline const char* hero_name(Id id){switch(id){case sly:return "Sly";case bentley:return "Bentley";case murray:return "Murray";default:return "?";}}
inline bool native_kind(Kind k,PCCHARK n){return (k==Kind::puppet&&n==PCCHARK_Puppet)||(k==Kind::outfit&&n==PCCHARK_SlyOutfit)||(k==Kind::guard&&n==PCCHARK_Guard)||(k==Kind::boss&&n==PCCHARK_Boss);}
inline bool stock(){
    return g_disc.FIsOpen()&&std::string_view(g_disc.SzDisc())=="Europe v2.01 (SCES-52529)"
        &&g_disc.AidPackages().empty()&&!g_disc.FCustomTasks();
}
inline const PCCHARDEF* row(const Choice& c){
    // No calls to PcCharDef with out-of-range data (native accessor clamps).
    // Only the pinned local catalog may supply a model identifier.
    if(CPcCharDefs()!=extra_native_count||c.native_index<0||c.native_index>=CPcCharDefs())return nullptr;
    auto& d=PcCharDef(c.native_index);
    if(!native_kind(c.kind,d.kind)||!d.pchzName||d.oid<=0||d.iwrec<0||d.iwrec>=44)return nullptr;
    if(c.kind==Kind::guard||c.kind==Kind::boss){auto* ctrl=PPcCharController(d.kind);if(!ctrl||!ctrl->pfnRequest)return nullptr;}
    return &d;
}
inline bool installed(const PCCHARDEF& d){
    const auto& w=AwrecWorlds();
    if(d.iwrec<0||static_cast<std::size_t>(d.iwrec)>=w.size())return false;
    return w[d.iwrec].fk.isector!=0&&g_disc.FInstalledFile(w[d.iwrec].fk.isector);
}
inline LO* hero(SW* sw,const Choice& c){
    // Do not choose an actor instance, doppelganger, player clone or AI lookalike.
    // The canonical hero is the unique direct world-namespace LO of a stock CID.
    LO* found=nullptr;
    for(LO* o:sw->mpcidaplo[static_cast<std::size_t>(c.hero_class)]){
        if(!o||o->oid!=c.hero_oid||o->Cid()!=c.hero_class||!FLoInWorldNs(o))continue;
        if(found&&found!=o)return nullptr;
        found=o;
    }
    return found;
}
inline bool valid_current(SW* sw,LO* p){
    const auto ch=p?(p->Cid()==0x35?sly:p->Cid()==0x37?bentley:p->Cid()==0x36?murray:Id{}):Id{};
    return p&&choice(ch)&&hero(sw,*choice(ch))==p&&p->fInWorld&&!p->fRemoved&&NPoEnabled(p)==1;
}
inline bool can_switch(SW* sw){
    return sw&&sw==g_psw&&sw->serial&&g_fSavesReadOnly&&g_pcinput.fDebugKeys&&stock()
        &&sw->filter==2&&g_transition.iwrecCur==2&&IepisodeCur()==1
        &&!g_transition.fPending&&!g_transition.fWipeReq&&g_transition.wipes==WIPES_Idle
        &&!sw->tasks.pjobCur&&!sw->tasks.ptaskCur&&!g_taskmgr.fBusy
        &&valid_current(sw,PloPoCurrent(sw));
}
class Startup {
    inline static std::string get(const char* k){const char* v=std::getenv(k);return v?v:"";}
    static void report(const char* s){std::fprintf(stderr,"[Local selection 05469] %s\n",s);}
    using Clock=std::chrono::steady_clock;
    const Clock::time_point start_{Clock::now()};
    Fence fence_;
    std::optional<Choice> selected_;
    bool list_{},requested_{},reported_{};
    bool usable_{};
public:
    Startup(){
        if(get("S2COOP_LOCAL_SELECTION")!="1")return;
        if(!offline(get("S2COOP_ROLE"))||get("S2COOP_MISSION")=="1"||get("S2COOP_WORLD_SYNC")=="1"){
            report("disabled: local isolated character preview is not a multiplayer selection");return;
        }
        auto s=get("S2COOP_LOCAL_CHARACTER");
        if(s=="list"){usable_=list_=true;return;}
        if(auto id=parse(s)){selected_=choice(*id);usable_=true;}else report("disabled: unknown logical character ID");
    }
    // Local selector only, used at an approved startup of a fresh read-only
    // profile, not a received packet/controller action. NativeSwitch is the
    // debug menu's own character action, supplied by the isolated integration TU.
    template<class NativeSwitch> void step(SW* sw,NativeSwitch&& native_switch){
        if(!usable_||fence_.done)return;
        if(!sw||!sw->serial)return;
        if(!stock()||!g_fSavesReadOnly||!g_pcinput.fDebugKeys||sw->filter!=2||g_transition.iwrecCur!=2||sw->tasks.pjobCur){fence_.stop();report("refused: not stock EU201 Paris free-roam with native read-only/debug mode");return;}
        if(!fence_.bind(sw->serial)){report("aborted on native world change");return;}
        if(Clock::now()-start_>std::chrono::seconds(30)){fence_.stop();report("selection timed out");return;}
        if(!list_&&!can_switch(sw)){
            if(!reported_){
                reported_=true;auto* cur=PloPoCurrent(sw);
                std::fprintf(stderr,"[S2SEL waiting] serial=%u world=%d episode=%d pending=%d wipe=%d task=%d current=%d cid=%d ns=%d enabled=%d inWorld=%d removed=%d\n",unsigned(sw->serial),sw->filter,IepisodeCur(),int(g_transition.fPending),int(g_transition.wipes),sw->tasks.ptaskCur?sw->tasks.ptaskCur->oid:-1,cur?cur->oid:-1,cur?int(cur->Cid()):-1,cur?int(FLoInWorldNs(cur)):0,cur?NPoEnabled(cur):-1,cur?int(cur->fInWorld):0,cur?int(cur->fRemoved):0);
            }
            return;
        }
        if(FPcCharPending()||IdefPcCharPuppet()>=0||IdefPcCharSlyOutfit()>=0){
            fence_.stop();report("refused: existing local character/outfit choice; use new profile/run");return;
        }
        if(list_){
            for(Id i=1;i<=3;++i){
                auto c=*choice(i);
                std::fprintf(stderr,"[S2SEL catalogue] %u hero %s current_world_model=%d\n",unsigned(i),hero_name(i),int(hero(sw,c)!=nullptr));
            }
            auto print=[](Id i){auto c=*choice(i);if(auto* d=row(c))std::fprintf(stderr,"[S2SEL catalogue] %u %s %s ep=%d record=%d installed=%d\n",unsigned(i),name(c.kind),d->pchzName,d->iep,d->iwrec,int(installed(*d)));};
            for(Id i=4;i<=7;++i)print(i);
            for(Id i=first_extra;i<=last_extra;++i)print(i);
            fence_.stop();return;
        }
        const Choice c=*selected_;
        LO* base=hero(sw,c);
        if(!base){fence_.stop();report("refused: unique canonical base hero not present in this map");return;}
        const PCCHARDEF* d=c.kind==Kind::hero?nullptr:row(c);
        if(c.kind!=Kind::hero){
            if(!d||!installed(*d)){fence_.stop();report("refused: incompatible catalog or local model world not installed");return;}
            if(!requested_){
                RequestPcKeptWorld(d->iwrec);requested_=true;
                std::fprintf(stderr,"[Local selection 05469] loading local model for %s\n",d->pchzName);
            }
            auto k=PckwsKeptWorld(d->iwrec);
            if(k==PCKWS_Failed){fence_.stop();report("refused: local model world failed");return;}
            if(k!=PCKWS_Ready)return;
            LO* model=PloKeptFind(d->iwrec,d->oid,0x30);
            if(!model||model->oid!=d->oid){fence_.stop();report("refused: local model actor not found");return;}
        }
        if(!can_switch(sw)){fence_.stop();report("refused: map became unsafe to change");return;}
        // Delegate to the engine's existing local debug character action when a
        // different base hero is needed. No invented writes or arbitrary callbacks.
        if(PloPoCurrent(sw)!=base)native_switch(sw,base);
        if(PloPoCurrent(sw)!=base||!valid_current(sw,base)){fence_.stop();report("native hero change was not confirmed");return;}
        if(c.kind==Kind::outfit)RequestPcCharSlyOutfit(sw,c.native_index);
        else if(c.kind==Kind::puppet){SetPcCarmMoveset(true);RequestPcCharPuppet(sw,c.native_index);}
        else if(c.kind==Kind::guard||c.kind==Kind::boss){SetPcCarmMoveset(true);PPcCharController(d->kind)->pfnRequest(sw,c.native_index);}
        const bool ok=c.kind==Kind::hero||(c.kind==Kind::outfit?IdefPcCharSlyOutfit()==c.native_index:
              IdefPcCharPuppet()==c.native_index&&PaloPcPuppetRoot()!=nullptr);
        fence_.stop();
        if(ok)std::fprintf(stderr,"[S2SEL applied] %u %s %s base_oid=%d\n",unsigned(c.id),name(c.kind),d?d->pchzName:hero_name(c.id),base->oid);
        else report("native request was not yet confirmed; do not treat as a playable selection");
    }
};
} // namespace slycoop::select05469
