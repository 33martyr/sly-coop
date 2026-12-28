// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include "game/sly3.h"
// Compiled at the end of the pinned pickup.cpp to keep native pickup/proxy tables private.
// Shared world registry remains transport-neutral; actual host native validation happens on the game thread.
#include "native_api.hpp"
#include "guard.h"
#include <map>
#include <set>

namespace opensly::sharedworld {
namespace {
bool world_matches(SW* sw,const Context& ctx,U32 serial){
    return ctx.valid()&&sw&&sw==g_psw&&sw->serial==serial&&g_fSavesReadOnly&&!g_transition.fPending&&
        sw->filter>=0&&sw->filter==g_transition.iwrecCur&&U32(sw->filter)+1==ctx.world;
}
struct Clue {LO* proxy{};unsigned index{};bool taken{};};
std::vector<std::int16_t> progress_key(unsigned index){
    const auto& all=AwrecWorlds();auto i=g_transition.iwrecCur;
    if(i<0||i>=static_cast<int>(all.size())||index>=32)return {};
    int sym=NSymProgress("afClue");if(sym<0||sym>32767||all[i].an.empty())return {};
    std::vector<std::int16_t> key(all[i].an.begin(),all[i].an.end());key.push_back(static_cast<std::int16_t>(sym));
    key.push_back(static_cast<std::int16_t>(index));return key;
}
std::optional<bool> clue_bit(unsigned index){
    auto key=progress_key(index);if(key.empty())return {};
    auto v=RefGetProgressKey(key);if(v.m_tagk==TAGK_Bool)return v.m_bool!=0;
    if(v.m_tagk==TAGK_S32&&(v.m_n==0||v.m_n==1))return v.m_n!=0;
    return {};
}
std::optional<std::vector<Clue>> clues(SW* sw){
    if(sw->cClue<0||sw->cClue>32||s_mpclue.size()!=static_cast<std::size_t>(sw->cClue))return {};
    std::vector<Clue> found(static_cast<std::size_t>(sw->cClue));std::set<OID> seen;
    for(const auto& [p,n]:s_mpclue){
        if(!p||n<0||n>=sw->cClue||found[n].proxy||p->oid<0||!seen.insert(p->oid).second||
           !FCidDerivedFrom(p->Cid(),7))return {};
        auto bit=clue_bit(unsigned(n));if(!bit)return {};
        found[n]={const_cast<LO*>(p),unsigned(n),*bit};
    }
    for(const auto& p:found)if(!p.proxy)return {};
    return found;
}
std::optional<Clue> find_clue(SW* sw,Key id){
    if(id.kind!=Kind::pickup||id.spawn!=1)return {};
    auto all=clues(sw);if(!all)return {};
    for(const auto& c:*all)if(U32(c.proxy->oid)==id.oid)return c;
    return {};
}
LO* current_instance(LO* proxy){
    // Pool identity is deliberately not the wire identity; re-resolve the live owner every time.
    LO* result=nullptr;
    for(const auto& q:s_mppickup){
        const auto* raw=q.first;const auto& p=q.second;
        if(!raw||!raw->fInWorld||raw->fRemoved||p.state<0||p.state==2||!FCidDerivedFrom(raw->Cid(),S3CID(0x5F)))continue;
        auto* obj=const_cast<LO*>(raw);
        if(PproxyOfInstance(obj)!=proxy)continue;
        if(result)return nullptr;result=obj;
    }
    return result;
}
bool actual_clue_contact(SW* sw,const ContactWitness& w,const Clue& c){
    if(c.taken||c.proxy->fRemoved||!c.proxy->fInWorld||!FLoActive(c.proxy)||g_clock.dt<=0)return false;
    LO* obj=current_instance(c.proxy);if(!obj||!FLoActive(obj))return false;
    const auto* runtime=Ppickup(obj);
    if(!runtime||!runtime->fCollectTimed||!(runtime->state==0||runtime->state==4||runtime->state==5)||
       !(runtime->sCollect>0.f&&runtime->sCollect<=300.f))return false;
    if(w.source==ContactSource::native_owned_actor){
        auto* actor=w.native_owned_actor;
        if(!w.solid_contact_verified||!actor)return false;
        // Never dereference a stale or unowned pointer. Simulation must register the identity separately.
        bool owned=false;for(const auto& p:sw->aploAll)if(p.get()==actor){owned=true;break;}
        if(!owned||!FCidDerivedFrom(actor->Cid(),S3CID(0x30))||!actor->fInWorld||actor->fRemoved||!FLoActive(actor))return false;
        LO* local=PloPoCurrent(sw);
        if(w.peer.slot==0 ? actor!=local : actor==local)return false;
        // The native pickup sphere / actor collision query, rather than a reported pose.
        return FPickupTouched(obj,*Ppickup(obj),actor);
    }
    if(w.source!=ContactSource::canonical_capsule||w.peer.slot==0||w.native_owned_actor||
       !w.geometry_current||!w.grounded||!w.reach_clear||!std::isfinite(w.root_agreement)||w.root_agreement<0||w.root_agreement>35.f||
       !std::isfinite(w.center_x)||!std::isfinite(w.center_y)||!std::isfinite(w.center_z)||
       !(w.radius>0.f&&w.radius<=45.f))return false;
    // Limited existing host-authority capsule seam. The host contact producer must independently validate reach.
    const auto center=PosAloCenter(static_cast<ALO*>(obj));
    auto d=center-glm::vec3(w.center_x,w.center_y,w.center_z);float ds=glm::dot(d,d);
    const float r=runtime->sCollect+w.radius;return ds<300.f*300.f&&ds<r*r;
}
bool witness_ok(const ContactWitness& w,const Request& req,Peer p,U32 serial,U64 tick){
    return w.context==req.context&&w.peer==p&&w.native_serial==serial&&w.host_tick==tick&&w.action_stamp!=0;
}
struct Obs {
    U32 oid{};Kind kind{};Life life{};U16 stock{};std::int16_t mode{};U64 mask{};
    auto lineage()const{return std::tuple{oid,kind};}
};
std::optional<std::vector<Obs>> observe_native(SW* sw){
    auto list=clues(sw);if(!list)return {};
    std::vector<Obs> out;
    for(const auto& c:*list)out.push_back({U32(c.proxy->oid),Kind::pickup,c.taken?Life::consumed:Life::present,U16(c.taken?0:1)});
    std::map<U32,LO*> byId;std::set<U32> duplicates;
    for(const auto& item:sw->aploAll){
        auto* obj=item.get();if(!obj||obj->oid<0||!FLoInWorldNs(obj))continue;
        U32 id=U32(obj->oid);if(byId.count(id))duplicates.insert(id);else byId.emplace(id,obj);
    }
    for(const auto& [id,obj]:byId){
        // No guessed identity for guard clones, shared-group rows or pooled spawned enemies.
        if(duplicates.count(id)||obj->oidInstance>=0||obj->ploCloneOf||obj->Cid()<S3CID(0x38)||obj->Cid()>S3CID(0x43))continue;
        auto* guard=PguardFromLo(obj);
        if(!guard||guard->nMode<-32768||guard->nMode>32767)continue;
        const auto life=obj->fRemoved||!obj->fInWorld?Life::despawned:Life::present;
        out.push_back({id,Kind::guard,life,0,static_cast<std::int16_t>(guard->nMode),guard->grfState});
        // Read actual pocket table without PocketOf() insertion. Prize count only; no native steal call here.
        U16 left=0;
        if(read_native_pocket(obj,left)){
            Life pl=life==Life::despawned?Life::despawned:left?Life::present:Life::consumed;
            out.push_back({id,Kind::pocket,pl,U16(pl==Life::present?left:0)});
        }
    }
    if(out.size()>max_records)return {};
    std::sort(out.begin(),out.end(),[](const auto& a,const auto& b){return a.lineage()<b.lineage();});
    for(std::size_t i=1;i<out.size();++i)if(out[i-1].lineage()==out[i].lineage())return {};
    return out;
}
bool apply_observation(HostRegistry& r,const Obs& item){
    const auto* found=r.lineage(item.oid,item.kind);
    if(!found)return bool(r.spawn(item.oid,item.kind,item.life,item.stock,0,0,item.mode,item.mask));
    auto old=*found;
    if(old.key.kind==Kind::pickup&&old.life!=Life::present&&item.life==Life::present)
        return false; // no intra-epoch resurrection of authored clue; real world reload must be approved
    // Actual native guard re-add or new pocket batch receives a distinct spawn generation.
    if((old.life!=Life::present&&item.life==Life::present)||
       (item.kind==Kind::pocket&&item.stock>old.stock)){
        if(old.life==Life::present){
            auto gone=old;gone.life=Life::despawned;gone.stock=0;
            if(r.observe(gone)!=Result::applied)return false;
        }
        // Never a guest request. The engine is the sole source of this newly observed native generation.
        return bool(r.spawn(item.oid,item.kind,item.life,item.stock,0,0,item.mode,item.mask));
    }
    auto next=old;next.life=item.life;next.stock=item.stock;next.mode=item.mode;next.state_mask=item.mask;
    if(old.life==Life::despawned&&next.life==Life::consumed&&item.kind==Kind::pocket)next.life=Life::despawned;
    // Guard health isn't exposed reliably in this narrow native adapter. Don't invent health or damage.
    auto res=r.observe(next);return res==Result::applied||res==Result::unchanged;
}
struct Guest {Context context{};U32 serial{};bool enabled{};};
Guest guest_{};
}
std::optional<ClueGeometry> read_native_clue(SW* sw,const Context& ctx,U32 serial,Key key)noexcept{
    try{
        if(guest_.enabled||!world_matches(sw,ctx,serial)||g_clock.dt<=0)return {};
        auto c=find_clue(sw,key);if(!c||c->taken||c->proxy->fRemoved||!c->proxy->fInWorld||!FLoActive(c->proxy))return {};
        auto* model=current_instance(c->proxy);if(!model||!FLoActive(model))return {};
        auto* p=Ppickup(model);
        if(!p||!p->fCollectTimed||!(p->state==0||p->state==4||p->state==5)||!(p->sCollect>0.f&&p->sCollect<=300.f))return {};
        const auto center=PosAloCenter(static_cast<ALO*>(model));
        if(!std::isfinite(center.x)||!std::isfinite(center.y)||!std::isfinite(center.z))return {};
        return ClueGeometry{ctx,key,serial,model,center.x,center.y,center.z,p->sCollect};
    }catch(...){return {};}
}
bool NativeHost::bind(SW* sw,Context c,U32 serial,U64 tick,void* user,ResolveWitness resolver)noexcept{
    if(guest_.enabled||!world_matches(sw,c,serial)||!tick){world_=nullptr;context_={};serial_=0;tick_=0;resolver_=nullptr;return false;}
    world_=sw;context_=c;serial_=serial;tick_=tick;user_=user;resolver_=resolver;return true;
}
std::optional<NativeProof> NativeHost::validate(const Request& req,Peer p,const Record& rec)noexcept{
    try{
        if(req.context!=context_||!world_matches(world_,context_,serial_)||!resolver_||req.action!=Intent::collect||
           !action_allowed(req.action,rec)||rec.key!=req.target||!p.valid())return {};
        // Pocket/guard/mechanism effect commits are intentionally unsupported until native action/AI authority exists.
        auto target=find_clue(world_,req.target);if(!target)return {};
        ContactWitness w;if(!resolver_(user_,req,p,w)||!witness_ok(w,req,p,serial_,tick_)||!actual_clue_contact(world_,w,*target))return {};
        return NativeProof{context_,p,req.target,req.action,w.action_stamp};
    }catch(...){return {};}
}
NativeCommit NativeHost::commit(const NativeProof& proof,const Record& rec)noexcept{
    bool mutated=false;
    try{
        Request req{proof.context,proof.target,proof.action};auto verified=validate(req,proof.actor,rec);
        if(!verified||*verified!=proof)return {};
        auto target=find_clue(world_,proof.target);if(!target||target->taken)return {};
        auto* instance=current_instance(target->proxy);if(!instance)return {};
        // Rechecks engine identity/contact; game-native award path. No stock/health shortcut.
        mutated=true;SetPickupState(instance,1);
        auto bit=clue_bit(target->index);
        if(!bit||!*bit)return {CommitStatus::uncertain,{}};
        auto actual=rec;actual.stock=0;actual.life=Life::consumed;return {CommitStatus::applied,actual};
    }catch(...){return {mutated?CommitStatus::uncertain:CommitStatus::no_effect,{}};}
}
bool NativeHost::capture(HostRegistry& r)noexcept{
    try{
        if(!world_matches(world_,context_,serial_)||r.snapshot().context!=context_)return false;
        auto obs=observe_native(world_);if(!obs)return false;
        // Reconcile an uncertain mutation FIRST, without replaying the native award.
        if(auto uncertain=r.needs_native_refresh()){
            auto i=std::find_if(obs->begin(),obs->end(),[&](const auto& a){return a.oid==uncertain->oid&&a.kind==uncertain->kind;});
            if(i==obs->end()||!apply_observation(r,*i)||r.needs_native_refresh())return false;
        }
        // Preflight observable lineage capacity, no eviction of consumed IDs.
        std::size_t count=r.snapshot().records.size();for(const auto& a:*obs)if(!r.lineage(a.oid,a.kind))++count;
        if(count>max_records)return false;
        // A registered authored clue may never silently disappear from the layout. For a known guard/pocket
        // that is no longer uniquely identifiable, fail closed by publishing its inactive tombstone.
        for(const auto& old:r.snapshot().records){
            auto it=std::find_if(obs->begin(),obs->end(),[&](const auto& a){return a.oid==old.key.oid&&a.kind==old.key.kind;});
            if(it==obs->end()&&old.key.kind==Kind::pickup)return false;
        }
        auto existing=r.snapshot().records;
        for(const auto& old:existing){
            if(old.life!=Life::present||(old.key.kind!=Kind::guard&&old.key.kind!=Kind::pocket))continue;
            auto it=std::find_if(obs->begin(),obs->end(),[&](const auto& a){return a.oid==old.key.oid&&a.kind==old.key.kind;});
            if(it==obs->end()){auto gone=old;gone.life=Life::despawned;gone.stock=0;if(r.observe(gone)!=Result::applied)return false;}
        }
        for(const auto& a:*obs)if(!apply_observation(r,a))return false;
        return true;
    }catch(...){return false;}
}
bool configure_guest_clues(SW* sw,Context c,U32 serial)noexcept{
    if(!world_matches(sw,c,serial))return false;
    guest_={c,serial,true};return true;
}
void reset_guest_clues()noexcept{guest_={};}
// A valid guest does not self-award across transient world/pause boundaries. The coordinator explicitly resets this gate on leave/off.
bool block_local_clue(LO*)noexcept{return guest_.enabled&&g_fSavesReadOnly;}
bool project_guest_clues(SW* sw,U32 serial,const Replica& replica)noexcept{
    try{
        if(!guest_.enabled||guest_.serial!=serial||!world_matches(sw,guest_.context,serial)||!replica.ready()||
           replica.context()!=guest_.context||!replica.snapshot())return false;
        auto list=clues(sw);if(!list)return false;const auto& records=replica.snapshot()->records;
        std::size_t n=0;
        for(const auto& r:records)if(r.key.kind==Kind::pickup){
            ++n;if(r.key.spawn!=1||r.life==Life::despawned)return false;
        }
        if(n!=list->size())return false;
        // Require complete matching authored OID layout; never clear a locally consumed bit to fit a wrong profile.
        for(const auto& clue:*list){
            auto k=Key{U32(clue.proxy->oid),1,Kind::pickup};auto at=lineage_place(records,k);
            if(at==records.end()||at->key!=k||(clue.taken&&at->life!=Life::consumed))return false;
        }
        bool changed=false;
        for(const auto& clue:*list){
            auto at=lineage_place(records,Key{U32(clue.proxy->oid),1,Kind::pickup});
            if(at->life!=Life::consumed)continue;
            if(!clue.taken){
                auto key=progress_key(clue.index);CRef yes;yes.SetBool(true);
                if(key.empty()||!FSetProgressKey(key,yes)||clue_bit(clue.index)!=std::optional<bool>{true})return false;
                changed=true;
            }
            if(clue.proxy->fInWorld&&!clue.proxy->fRemoved){
                LO* model=current_instance(clue.proxy);RemoveLo(sw,clue.proxy);
                if(model&&model->fInWorld&&!model->fRemoved)SetPickupState(model,2);
            }
        }
        if(changed)ShowClueCounter();
        return true;
    }catch(...){return false;}
}
} // namespace opensly::sharedworld
bool OpenSlySharedWorldClueBlock(LO* p)noexcept{return opensly::sharedworld::block_local_clue(p);}
