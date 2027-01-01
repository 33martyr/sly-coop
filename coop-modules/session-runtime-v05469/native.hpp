// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "game/sly3.h"
// Original source-level v0.5.469 adapter. All engine-facing calls run on the game thread after native physics.
#include "sweep.hpp"
#include "activate.h"
#include "po.h"
#include "so.h"
#include "step.h"
#include "sw.h"
#include "transition.h"
#include "worldaccess.h"
#include "coop-shared/bodies.hpp"

namespace slycoop::motor05469 {
inline V v3(const glm::vec3& g){return {g.x,g.y,g.z};}
struct EntryTree {
    const SOE& entry;
    std::size_t size() const {return entry.bsp.abspn.size();}
    std::optional<Node> read(int i) const {
        const auto& n=entry.bsp.abspn[static_cast<std::size_t>(i)];
        Node out;out.back=n.ibspNeg;out.front=n.ibspPos;
        if(n.isurf==-1||n.isurf==-2){out.side=n.isurf==-1?-1:1;return out;}
        if(n.isurf<0||static_cast<std::size_t>(n.isurf)>=entry.geomWorld.asurf.size())return {};
        const auto& s=entry.geomWorld.asurf[n.isurf];out.plane={v3(s.normal),s.gDot};return out;
    }
};
inline Hit sweep_entry(const SOE& entry,V feet,V delta,Shape s,unsigned& nodeFuel){
    if(!entry.bsp.abspn.empty())return sweep_tree(EntryTree{entry},feet,delta,s,nodeFuel);
    if(!entry.f49)return {}; // no sphere and no BSP = not a supported solid
    const V centre=entry.pxf?v3(glm::vec3(entry.pxf->matWorld[3])):V{};
    return sweep_sphere(feet,delta,s,centre,entry.sRadius);
}
inline bool live_world(SW* sw,std::uint32_t serial){
    return sw&&sw==g_psw&&sw->serial==serial&&!g_transition.fPending&&g_transition.iwrecCur>=0;
}
inline LO* local_sly(SW* sw,std::uint32_t serial){
    if(!live_world(sw,serial))return nullptr;
    auto* p=PloPoCurrent(sw);return p&&p->Cid()==S3CID(0x35)&&p->fInWorld&&!p->fRemoved?p:nullptr;
}
// Any of the three: Sly 0x35, Murray 0x36, Bentley 0x37.
inline LO* local_player(SW* sw,std::uint32_t serial){
    if(!live_world(sw,serial))return nullptr;
    auto* p=PloPoCurrent(sw);return p&&p->Cid()>=S3CID(0x35)&&p->Cid()<=sly3::CID_PENELOPE&&p->fInWorld&&!p->fRemoved?p:nullptr;
}
inline st::Controls pad_controls(const PADCTL& p){
    st::Controls c{};
    if(p.nControl!=1||!std::isfinite(p.uJoy)||!std::isfinite(p.radJoy))return c;
    const double mag=std::clamp(static_cast<double>(p.uJoy),0.,1.);
    c.x=static_cast<std::int8_t>(std::lround(127.*mag*std::cos(p.radJoy)));
    c.z=static_cast<std::int8_t>(std::lround(-127.*mag*std::sin(p.radJoy))); // native Y -> wire -Z
    c.buttons=static_cast<std::uint8_t>(((p.grfbtn&0x40u)?jump:0u)|((p.grfbtn&0x08u)?sprint:0u));
    return c;
}
inline st::Controls sample_local_input(SW* sw,std::uint32_t serial){
    auto* po=local_sly(sw,serial);
    // NPoEnabled confirms the side-table entry already exists; PpodataFromLo need not create it.
    if(!po||NPoEnabled(po)!=1)return {};
    const auto* d=PpodataFromLo(po);
    if(!d||!d->ppadctl||d->ppadctl->plo!=po)return {};
    return pad_controls(*d->ppadctl);
}
inline std::optional<Anchor> local_spawn(SW* sw,std::uint32_t serial){
    auto* po=local_sly(sw,serial);if(!po)return {};
    auto* step=PstepFromLo(po);if(!step||!step->palo||!step->pxpFloor)return {};
    const auto* xf=PxfPos(step->palo);
    const auto m=xf?xf->matWorld:MatWorldOfAlo(step->palo);
    const V foot=v3(glm::vec3(m*glm::vec4(glm::vec3(step->vecBase),1.f)));
    const V origin=v3(PosLoWorld(po));const double yaw=RadStepHeading(step);
    const double lift=origin.z-foot.z;
    // Tilted or horizontally offset reference frames aren't covered by this upright-Sly proxy.
    if(!bounded(foot)||!bounded(origin)||!std::isfinite(yaw)||std::hypot(origin.x-foot.x,origin.y-foot.y)>3.||lift<0||lift>180.)return {};
    return Anchor{foot,lift,yaw};
}

class NativeTerrain {
    SW* world_; std::uint32_t serial_;
public:
    NativeTerrain(SW* w,std::uint32_t serial):world_(w),serial_(serial){}
    Hit cast(V foot,V delta,Shape body) const {
        Hit result; auto* po=local_player(world_,serial_);
        if(!po||!bounded(foot)||!bounded(foot+delta)||!valid_shape(body)||
           g_physw.apoxaActive.empty()||g_physw.apoxaActive.size()>8192){
            result.valid=false;result.reason=1;return result;
        }
        const V host=v3(PosLoWorld(po));
        // Active/streamed static geometry only; never simulate in another level or far from host coverage.
        if(!bounded(host)||norm(foot-host)>2500.||norm(foot+delta-host)>2500.){result.valid=false;result.reason=2;return result;}
        const auto* own=Poxa(static_cast<ALO*>(po));unsigned fuel=40000, entries=0, inspected=0;
        for(const auto* box:g_physw.apoxaActive) {
            if(!box||box==own||slycoop::body::is(box->pso))continue;
            const V mn=v3(box->posMin),mx=v3(box->posMax);
            if(!finite(mn)||!finite(mx)){result.valid=false;result.reason=3;return result;}
            if(!touches_box(foot,foot+delta,body,mn,mx))continue;
            for(const auto* e:box->apsoe) {
                if(++inspected>8192){result.valid=false;result.reason=4;return result;}
                if(!e||!e->palo||e->f48||!e->palo->fInWorld||e->palo->fRemoved||!FAloStill(e->palo))continue;
                if(++entries>512){result.valid=false;result.reason=5;return result;} // never quietly truncate candidate geometry
                Hit eh=sweep_entry(*e,foot,delta,body,fuel);eh.owner=e->palo->oid;eh.tag=e->tag;
                if(!eh.valid){eh.reason=fuel?6:7;return eh;}
                earliest(result,eh);
            }
        }
        return result;
    }
};
}