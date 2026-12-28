// Compiled inside pinned laser.cpp; uses native track tables privately, no exported pointers.
#include "api.hpp"
#include "object_channel.hpp"
#include "guard.h"
#include "savedata.h"
#include "transition.h"
#include <map>
#include <set>

namespace open_sly_world_objects {
using namespace opensly::objects;
std::optional<World> world_of(SW* sw){
    if(!sw||sw!=g_psw||!g_fSavesReadOnly||g_transition.fPending||sw->filter<0||sw->filter!=g_transition.iwrecCur||sw->filter>65535)return {};
    const auto& all=AwrecWorlds();auto i=static_cast<std::size_t>(sw->filter);
    if(i>=all.size()||all[i].an.empty()||all[i].an.size()>max_path)return {};
    return World{U16(i),all[i].an};
}
U8 flags(const LO* p){
    if(p->fRemoved)return removed;
    if(!p->fInWorld)return 0;
    return U8(in_world|(FLoActive(p)?active:0));
}
// Only uniquely identifiable, authored objects in the world's namespace.
// Pooled clones, child namespace objects and aliases are not assumed persistent.
bool stable(const LO* p){return p&&p->oid>=0&&p->oidInstance<0&&!p->ploCloneOf&&FLoInWorldNs(p);}
using Index=std::map<U32,LO*>;
Index authored(SW* sw){
    Index out;std::set<U32> duplicates;
    for(const auto& item:sw->aploAll){
        auto* p=item.get();if(!p||p->oid<0||!FLoInWorldNs(p))continue;
        U32 id=U32(p->oid);if(out.count(id))duplicates.insert(id);
        else out.emplace(id,p);
    }
    for(U32 id:duplicates)out.erase(id);
    return out;
}
struct TrackSig{
    U64 n=14695981039346656037ull;
    void add(U32 a){for(unsigned i=0;i<4;i++){n^=U8(a>>(8*i));n*=1099511628211ull;}}
    void fl(float a){add(std::bit_cast<U32>(a));}
};
std::optional<Track> local_track(const LO* obj,const LASERPAIR& pair,U8 pairIndex,U8 endIndex){
    const LASEREND& e=pair.ends[endIndex];
    if(e.kind!=1||!e.ppath||e.cseg<1||e.cseg>6||e.iseg<0||e.iseg>=e.cseg||e.oid<0)return {};
    TrackSig hash;
    hash.add(U32(e.oid));hash.add(U32(e.mode));hash.add(U32(e.kind));hash.add(U32(e.cseg));
    hash.add(U32(pair.ends[1-endIndex].oid));hash.add(U32(pair.ends[1-endIndex].kind));
    for(unsigned i=0;i<3;i++){hash.fl(e.params[i]);hash.fl(pair.ends[1-endIndex].params[i]);}
    for(int i=0;i<e.cseg;++i){const auto& k=e.aseg[i];
        if(!evaluated(k.s,k.v,k.a,k.duration,0.f))return {};
        hash.fl(k.s);hash.fl(k.v);hash.fl(k.a);hash.fl(k.duration);
    }
    const auto& seg=e.aseg[e.iseg];
    if(!evaluated(seg.s,seg.v,seg.a,seg.duration,seg.t))return {};
    Track out{U32(obj->oid),pairIndex,endIndex,U8(e.iseg),flags(obj),hash.n,seg.t};
    return out.valid()?std::optional<Track>{out}:std::nullopt;
}
std::optional<Snapshot> capture(SW* sw,const World& w,U32 epoch,U32 sequence){
    Snapshot s{epoch,sequence,w};
    const auto idx=authored(sw);
    for(const auto& [id,p]:idx){
        if(!stable(p))continue;
        const auto cid=p->Cid();
        if(cid==0x55){
            const auto found=s_lasers.find(static_cast<ALO*>(p));
            if(found==s_lasers.end()||!found->second.bound)continue;
            const auto& model=found->second;if(model.pairs.size()>64)return {};
            for(std::size_t i=0;i<model.pairs.size();i++)for(unsigned j=0;j<2;j++){
                if(auto sample=local_track(p,model.pairs[i],U8(i),U8(j)))s.tracks.push_back(*sample);
                if(s.tracks.size()>max_tracks)return {};
            }
        }else if(cid>=0x38&&cid<=0x43){
            const auto* g=PguardFromLo(p);
            if(!g||g->nMode<-127||g->nMode>127)continue;
            auto at=PosLoWorld(p);Guard v{id,U16(cid),flags(p),std::int8_t(g->nMode),g->grfState,{}};
            bool finite=true;for(unsigned i=0;i<3;i++)if(!std::isfinite(at[i])||std::fabs(at[i])>100000000.f)finite=false;
            if(!finite)continue;
            for(unsigned i=0;i<3;i++)v.xyz[i]=std::int32_t(std::lround(at[i]));
            s.guards.push_back(v);if(s.guards.size()>max_guards)return {};
        }
    }
    return s.valid()?std::optional<Snapshot>{std::move(s)}:std::nullopt;
}
struct Counts {unsigned applied{},missing{},changed{},guardMatched{},guardDiff{};};
Counts project(SW* sw,const World& w,const Snapshot& snap){
    Counts count;if(w!=snap.world)return count;
    const auto idx=authored(sw);
    // Each laser pair is checked atomically. No partial endpoint mutation if its counterpart is invalid.
    std::map<std::pair<U32,U8>,std::array<const Track*,2>> pairs;
    for(const auto& t:snap.tracks)pairs[{t.oid,t.pair}][t.end]=&t;
    for(const auto& [id,ends]:pairs){
        auto it=idx.find(id.first);if(it==idx.end()||!stable(it->second)||it->second->Cid()!=0x55){++count.missing;continue;}
        auto* p=static_cast<ALO*>(it->second);
        auto laser=s_lasers.find(p);if(laser==s_lasers.end()||!laser->second.bound||id.second>=laser->second.pairs.size()){++count.missing;continue;}
        auto& pair=laser->second.pairs[id.second];
        // Never overwrite active native contact ownership, length clipping or physics constraints.
        if(pair.pxp){++count.changed;continue;}
        std::array<float,2> nativeS{};bool ok=true,moving=false;
        for(unsigned j=0;j<2;j++){
            auto& e=pair.ends[j];const auto* remote=ends[j];
            if(e.kind!=1){if(remote)ok=false;continue;}
            moving=true;auto here=local_track(p,pair,id.second,U8(j));
            if(!remote||!here||!eligible(w,snap,*here,*remote)||remote->phase>=e.cseg){ok=false;break;}
            const auto& seg=e.aseg[remote->phase];
            const auto v=evaluated(seg.s,seg.v,seg.a,seg.duration,remote->elapsed);
            const auto* path=PcrvFromLo(e.ppath);
            if(!v||!path||!std::isfinite(SLengthCrv(path))||*v < -0.5f||*v>SLengthCrv(path)+0.5f){ok=false;break;}
            nativeS[j]=std::clamp(*v,0.f,SLengthCrv(path));
        }
        if(!ok||!moving){++count.changed;continue;}
        // Endpoint calculation is based on the guest's own authored paths and track coefficients.
        for(unsigned j=0;j<2;j++)if(ends[j]){
            auto& e=pair.ends[j];const auto& remote=*ends[j];
            e.iseg=remote.phase;e.aseg[e.iseg].t=std::min(remote.elapsed,e.aseg[e.iseg].duration);e.s=nativeS[j];++count.applied;
        }
        auto endpoints=Endpoints(p,pair);auto dist=glm::length(endpoints[0]-endpoints[1]);
        if(std::isfinite(dist))pair.length=pair.hitLength=dist;
        if(OXA* attachment=Poxa(p);attachment&&!(attachment->grf&2)){
            attachment->grf|=2;g_physw.apoxaDirty2.push_back(attachment);
        }
    }
    // Guard state is observation-only in this revision: don't run dual AI commands, teleport guards,
    // modify their task scripts, collision, active/removed flags, or transfer ownership based on a snapshot.
    for(const auto& remote:snap.guards){
        auto it=idx.find(remote.oid);if(it==idx.end()||!stable(it->second)||it->second->Cid()!=remote.cid){++count.guardDiff;continue;}
        auto* p=it->second;auto* g=PguardFromLo(p);
        if(!g||flags(p)!=remote.flags||g->grfState!=remote.state||g->nMode!=remote.mode){++count.guardDiff;continue;}
        auto v=PosLoWorld(p);glm::vec3 reported(float(remote.xyz[0]),float(remote.xyz[1]),float(remote.xyz[2]));
        auto d=glm::length(v-reported);if(std::isfinite(d)&&d<40.f)++count.guardMatched;else ++count.guardDiff;
    }
    return count;
}
class Runtime {
    Config cfg_=Config::local();Channel ch_;bool started_{},warned_{},lastActive_{};
    U32 serial_{},epoch_{},sequence_{};Clock::time_point sampled_{},lastTrace_{};
    std::optional<Snapshot> snap_;
public:
    void tick(SW* sw){
        if(!cfg_.enabled)return;
        if(!g_fSavesReadOnly){if(!warned_){std::fprintf(stderr,"[Coop objects] disabled outside read-only test profile\n");warned_=true;}return;}
        if(!started_){started_=true;if(!ch_.open(cfg_))std::fprintf(stderr,"[Coop objects] refused config/port\n");
            else std::fprintf(stderr,"[Coop objects] %s on %s:%u (tracks + guard observations)\n",cfg_.role.c_str(),cfg_.address.c_str(),cfg_.port);}
        if(!ch_.ready())return;
        auto w=world_of(sw);auto now=Clock::now();
        if(ch_.host()){
            bool change=bool(w)!=lastActive_||(sw&&sw->serial!=serial_);lastActive_=bool(w);
            if(change){++epoch_;sequence_=0;serial_=sw?sw->serial:0;snap_.reset();}
            if(!w)snap_.reset();
            bool due=change||now-sampled_>=std::chrono::milliseconds(100);
            if(w&&due){
                if(sequence_==0xffffffffu){++epoch_;sequence_=0;}
                if(!epoch_)epoch_=1;
                snap_=capture(sw,*w,epoch_,++sequence_);sampled_=now;
                if(cfg_.trace&&snap_&&now-lastTrace_>=std::chrono::seconds(1)){
                    std::fprintf(stderr,"[Coop objects] host world=%u tracks=%zu guardObs=%zu epoch=%u seq=%u\n",unsigned(w->index),snap_->tracks.size(),snap_->guards.size(),epoch_,sequence_);lastTrace_=now;}
            }
            ch_.poll(snap_,due,bool(w),now);
        }else{
            ch_.poll({},false,bool(w),now);
            if(w)if(auto next=ch_.take(true);next&&next->world==*w){
                auto c=project(sw,*w,*next);
                if(cfg_.trace&&now-lastTrace_>=std::chrono::seconds(1)){
                    std::fprintf(stderr,"[Coop objects] guest world=%u endpoints=%u identityMissing=%u phaseSkipped=%u guardSame=%u guardDiff=%u epoch=%u seq=%u\n",
                        unsigned(w->index),c.applied,c.missing,c.changed,c.guardMatched,c.guardDiff,next->epoch,next->sequence);lastTrace_=now;}
            }
        }
    }
};
std::unique_ptr<Runtime>& slot(){static std::unique_ptr<Runtime> p;return p;}
}
void OpenSlyObjectSyncTick(SW* sw){auto& p=open_sly_world_objects::slot();if(!p)p=std::make_unique<open_sly_world_objects::Runtime>();p->tick(sw);}
void OpenSlyObjectSyncReset(){open_sly_world_objects::slot().reset();}
