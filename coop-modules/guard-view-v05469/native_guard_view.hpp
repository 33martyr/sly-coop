// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "game/sly3.h"
#include "guard_view.hpp"
#include "../shared-world-v05469/native_api.hpp"
#include "visual_stage.hpp"
#include "activate.h"
#include "guard.h"
#include "po.h"
#include "savedata.h"
#include "sw.h"
#include "transition.h"
#include <map>
#include <set>

namespace opensly::sharedworld::guard_view {
inline bool native_scope(SW* sw,const Context& c,U32 serial){
    return c.valid()&&sw&&sw==g_psw&&sw->serial==serial&&g_fSavesReadOnly&&!g_transition.fPending&&
        sw->filter>=0&&sw->filter==g_transition.iwrecCur&&U32(sw->filter)+1==c.world;
}
using GuardIndex=std::map<U32,LO*>;
inline GuardIndex authored_guards(SW* sw){
    GuardIndex index;std::set<U32> duplicates;
    if(!sw)return index;
    // A native OID is only stable in the authored world namespace. No clone/pool guesses.
    for(const auto& item:sw->aploAll){
        auto* obj=item.get();
        if(!obj||obj->oid<0||!FLoInWorldNs(obj))continue;
        U32 id=U32(obj->oid);if(index.count(id))duplicates.insert(id);
        else index.emplace(id,obj);
    }
    for(U32 id:duplicates)index.erase(id);
    for(auto at=index.begin();at!=index.end();){
        auto* obj=at->second;
        if(obj->ploCloneOf||obj->oidInstance>=0||obj->Cid()<S3CID(0x38)||obj->Cid()>S3CID(0x43)||!PguardFromLo(obj))
            at=index.erase(at);
        else ++at;
    }
    return index;
}
inline bool part_of(const ALO* part,const LO* root){
    if(!part||!root)return false;
    const LO* p=part;
    for(unsigned depth=0;p&&depth<32;++depth){
        if(p==root)return true;
        // Never stage a different character/guard, dropped object or independent clone as this guard's part.
        if(FCidDerivedFrom(p->Cid(),S3CID(0x34))||FCidDerivedFrom(p->Cid(),S3CID(0x38))||p->ploCloneOf||p->oidInstance>=0)return false;
        p=p->paloParent;
    }
    return false;
}
inline bool host_visible(const SCENE& scene,std::span<ALO* const> alos,const LO* root){
    if(scene.aglobset.size()!=alos.size())return false;
    for(std::size_t i=0;i<alos.size();++i)if(part_of(alos[i],root)&&
        !alos[i]->fRemoved&&alos[i]->fInWorld&&
        std::any_of(scene.aglobset[i].afVisible.begin(),scene.aglobset[i].afVisible.end(),[](auto n){return n!=0;}))return true;
    return false;
}
inline std::optional<Frame> capture(SW* sw,U32 serial,const sb::SessionContext& live,const Snapshot& snap,
                                    U64 host_tick,U64 sequence,const SCENE& scene,std::span<ALO* const> alos){
    if(!snap.valid()||!native_scope(sw,snap.context,serial)||scene.aglobset.size()!=alos.size()||!host_tick||!sequence)return {};
    Frame f{snap.context,snap.host_generation,snap.revision,sequence,host_tick,{}};
    if(!live_host(live,f))return {};
    const auto index=authored_guards(sw);
    for(const auto& rec:snap.records){
        if(rec.key.kind!=Kind::guard)continue;
        Row row{rec,{},{}};
        Key pocketKey{rec.key.oid,1,Kind::pocket};auto pocket=lineage_place(snap.records,pocketKey);
        if(pocket!=snap.records.end()&&pocket->key.lineage()==pocketKey.lineage())row.pocket=*pocket;
        auto at=index.find(rec.key.oid);
        if(at==index.end()){
            if(rec.life==Life::present)return {}; // registry must first capture authoritative absence/ambiguity
            f.rows.push_back(row);continue;
        }
        LO* guard=at->second;auto* pg=PguardFromLo(guard);
        const auto lifecycle=guard->fRemoved||!guard->fInWorld?Life::despawned:Life::present;
        if(!pg||lifecycle!=rec.life||pg->nMode!=rec.mode||pg->grfState!=rec.state_mask)return {};
        U16 left=0;const bool pocketKnown=read_native_pocket(guard,left);
        if(lifecycle==Life::present){
            if(pocketKnown){
                if(!row.pocket||row.pocket->stock!=left||
                    row.pocket->life!=(left?Life::present:Life::consumed))return {};
            }else if(row.pocket&&row.pocket->life==Life::present)return {};
        }
        if(lifecycle==Life::present&&FLoActive(guard)){
            const auto v=PosLoWorld(guard);float yaw=RadGuardHeading(pg);
            if(!std::isfinite(yaw))return {};
            yaw=std::remainder(yaw,6.28318530718f);
            row.pose={U8(observed|active|(host_visible(scene,alos,guard)?visible:0)),v.x,v.y,v.z,yaw};
        }
        if(!row.valid(snap.host_generation))return {};
        f.rows.push_back(std::move(row));
    }
    return f.valid()&&matches(f,snap)?std::optional<Frame>{std::move(f)}:std::nullopt;
}
enum class LocalView {host_unavailable,local_guard_missing,local_part_missing,staged};
struct LogicalRow {Row authority;LocalView state{};std::size_t parts{};};
struct VisualPart {Key guard;std::size_t scene_index{};SCENEGLOBSET independent_scene_entry;};
struct Projection {
    Context context;U64 source_sequence{},registry_revision{};
    std::vector<LogicalRow> rows;
    std::vector<VisualPart> staged;
};
// Data-only output. Caller may inspect it or later use a separate debug render pass. Never replace or suppress
// the guest's real guard while its AI/contact authority is not validated. Local animation is only a visual template.
namespace detail {
inline std::optional<Projection> stage_frame(SW* sw,U32 serial,const Frame& f,const Replica& replica,
                                       const SCENE& scene,std::span<ALO* const> alos){
    if(!native_scope(sw,f.context,serial)||!replica.ready()||!replica.snapshot()||
       !matches(f,*replica.snapshot())||scene.aglobset.size()!=alos.size()||alos.size()>65535)return {};
    Projection out{f.context,f.sequence,f.registry_revision,{},{}};
    const auto index=authored_guards(sw);auto* localPlayer=PloPoCurrent(sw);
    for(const auto& row:f.rows){
        LogicalRow logical{row,LocalView::host_unavailable,0};
        if(!(row.pose.flags&observed)){out.rows.push_back(logical);continue;}
        auto at=index.find(row.guard.key.oid);
        if(at==index.end()||at->second==localPlayer||at->second->fRemoved||!at->second->fInWorld||!FLoActive(at->second)){
            logical.state=LocalView::local_guard_missing;out.rows.push_back(logical);continue;
        }
        LO* local=at->second;auto* pg=PguardFromLo(local);
        if(!pg){logical.state=LocalView::local_guard_missing;out.rows.push_back(logical);continue;}
        av::Root root{PosLoWorld(local),RadGuardHeading(pg)};
        std::vector<VisualPart> parts;bool failed=false;
        for(std::size_t i=0;i<alos.size();++i){
            if(!part_of(alos[i],local)||alos[i]->fRemoved||!alos[i]->fInWorld)continue;
            const auto& src=scene.aglobset[i];if(!src.pglobset||src.amatGlob.empty())continue;
            if(parts.size()>=24||out.staged.size()+parts.size()>=512){failed=true;break;}
            auto copy=relocate(src,root,row.pose,serial,U16(i));
            if(!copy){failed=true;break;}
            parts.push_back({row.guard.key,i,std::move(*copy)});
        }
        if(failed||parts.empty()){logical.state=LocalView::local_part_missing;out.rows.push_back(logical);continue;}
        logical.state=LocalView::staged;logical.parts=parts.size();out.rows.push_back(logical);
        for(auto& part:parts)out.staged.push_back(std::move(part));
    }
    return out;
}
} // namespace detail
inline std::optional<Projection> stage(SW* sw,U32 serial,const sb::SessionContext& live,ViewReplica& view,
    const Replica& registry,U64 now,const SCENE& scene,std::span<ALO* const> alos){
    if(!view.bind(live))return {};
    const auto* frame=view.view(registry,now);if(!frame)return {};
    return detail::stage_frame(sw,serial,*frame,registry,scene,alos);
}
}
