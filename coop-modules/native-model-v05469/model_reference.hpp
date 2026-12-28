#pragma once
#include "game/sly3.h"
// Native read-only source model identity. Only exact locally loaded stock hero/kept models.
#include "selection.hpp"
#include "../customization-v05469/appearance.hpp"
#include "disc.h"
#include "pccharacter.h"
#include "pcloader.h"
#include "sw.h"
#include "transition.h"
#include "po.h"
#include "alo.h"
#include <algorithm>
#include <string_view>

namespace slycoop::model05469 {
namespace ca=slycoop::custom05469;
namespace select=slycoop::select05469;
struct Reference {
    ca::Character character=ca::Character::sly;
    SW* world{}; ALO* root{};
    int kept_record=-1,template_oid=-1,template_cid=-1;
    bool operator==(const Reference&)const=default;
    bool kept()const{return kept_record>=0;}
    bool valid(SW* active)const {
        if(!active||!world||!root||!FBasicLive(root)||root->oid!=template_oid||root->Cid()!=template_cid)return false;
        if(kept())return PckwsKeptWorld(kept_record)==PCKWS_Ready&&PswKeptWorld(kept_record)==world&&
            PloKeptFind(kept_record,template_oid,S3CID(0x30))==root;
        // Stock playable bodies may legitimately live in a grouped native namespace. FLoInWorldNs
        // tests script lookup namespace, NOT world ownership. Require native OID resolver consensus,
        // exact local world allocation and the uniquely selected canonical class/OID instead.
        return active==world&&PloFindSwObjectByOid(active,template_oid)==root&&
            std::any_of(active->aploAll.begin(),active->aploAll.end(),[&](const auto& p){return p.get()==root;});
    }
};
inline bool stock() {
    return g_disc.FIsOpen()&&std::string_view(g_disc.SzDisc())=="Europe v1.00 (SCES-53409)"&&
        g_disc.AidPackages().empty()&&!g_disc.FCustomTasks();
}
inline const PCCHARDEF* model_def(ca::Character c) {
    const auto pick=select::choice(static_cast<select::Id>(c));
    if(!pick||pick->kind==select::Kind::hero||CPcCharDefs()!=select::extra_native_count||
       pick->native_index<0||pick->native_index>=CPcCharDefs())return nullptr;
    const auto& d=PcCharDef(pick->native_index);
    // Initial narrow catalog: Carmelita variants and Sly tango; no guard or boss until independent rig QA.
    const auto native=pick->kind==select::Kind::puppet?PCCHARK_Puppet:pick->kind==select::Kind::outfit?PCCHARK_SlyOutfit:PCCHARK_Guard;
    if(pick->kind==select::Kind::guard||pick->kind==select::Kind::boss||d.kind!=native||!d.pchzName||d.oid<=0||d.iwrec<0||d.iwrec>=sly3::CWORLD)return nullptr;
    return &d;
}
inline bool installed(const PCCHARDEF& d) {
    const auto& worlds=AwrecWorlds();return d.iwrec>=0&&std::size_t(d.iwrec)<worlds.size()&&
       worlds[d.iwrec].fk.isector&&!g_disc.PathInstalled(worlds[d.iwrec].fk.isector).empty()&&!g_disc.FModded(worlds[d.iwrec].fk.isector);
}
inline std::optional<Reference> resolve(SW* active,ca::Character character) {
    if(!active||!active->serial||!stock())return {};
    const auto pick=select::choice(static_cast<select::Id>(character));if(!pick)return {};
    if(pick->kind==select::Kind::hero) {
        ALO* model=nullptr;
        const auto i=std::size_t(pick->hero_class);if(i>=active->mpcidaplo.size())return {};
        for(auto* row:active->mpcidaplo[i])if(row&&FBasicLive(row)&&row->oid==pick->hero_oid&&row->Cid()==pick->hero_class){
            auto* a=dynamic_cast<ALO*>(row);if(!a||(model&&model!=a))return {};model=a;
        }
        Reference r{character,active,model,-1,pick->hero_oid,pick->hero_class};return r.valid(active)?std::optional<Reference>{r}:std::nullopt;
    }
    const auto* d=model_def(character);if(!d||!installed(*d)||PckwsKeptWorld(d->iwrec)!=PCKWS_Ready)return {};
    auto* a=dynamic_cast<ALO*>(PloKeptFind(d->iwrec,d->oid,S3CID(0x30)));
    Reference r{character,PswKeptWorld(d->iwrec),a,d->iwrec,d->oid,a?a->Cid():-1};
    return r.valid(active)?std::optional<Reference>{r}:std::nullopt;
}
// A friend looks like somebody this map does not have: read that model in, once, while the game goes on.
inline void want(ca::Character c){
    const auto* d=model_def(c);if(d&&installed(*d)&&PckwsKeptWorld(d->iwrec)==PCKWS_None)RequestPcKeptWorld(d->iwrec);
}
// Confirm only what actual native local controller and model report. Requested appearance is NOT this report.
inline std::optional<ca::Character> local_confirmed(SW* sw) {
    if(!sw||FPcCharPending()||!stock())return {};
    auto* local=PloPoCurrent(sw);if(!local||!FBasicLive(local)||!local->fInWorld||local->fRemoved||NPoEnabled(local)!=1)return {};
    auto base=local->Cid()==S3CID(0x35)?ca::Character::sly:local->Cid()==S3CID(0x37)?ca::Character::bentley:local->Cid()==S3CID(0x36)?ca::Character::murray:static_cast<ca::Character>(0);
    const auto model=resolve(sw,base);if(!model||model->root!=local)return {};
    // The global PC guest controller is a LOCAL selection, never invoked from a peer record.
    if(IdefPcCharPuppet()>=0) {
        if(base!=ca::Character::sly||IdefPcCharPuppet()>2||IdefPcCharSlyOutfit()>=0)return {};
        const auto c=static_cast<ca::Character>(4+IdefPcCharPuppet());return resolve(sw,c)?std::optional<ca::Character>{c}:std::nullopt;
    }
    if(IdefPcCharSlyOutfit()>=0){if(base!=ca::Character::sly||IdefPcCharSlyOutfit()!=3)return {};return resolve(sw,ca::Character::sly_tango)?std::optional<ca::Character>{ca::Character::sly_tango}:std::nullopt;}
    return base;
}
}
