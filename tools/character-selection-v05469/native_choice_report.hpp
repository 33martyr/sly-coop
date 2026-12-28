#pragma once
#include "native_selection.hpp"
#include "sync_adapter.hpp"

namespace slycoop::select05469 {
// Read-only sampler for a future co-op integration. A selection request is NOT
// considered a confirmed appearance. No remotely chosen model is ever applied here.
// Scope must be the current native game and a write-protected stock EU201 test profile.
inline std::optional<ca::Appearance> read_confirmed_local(SW* sw,const ca::Catalog& actual_caps){
    if(!sw||sw!=g_psw||!g_fSavesReadOnly||!stock()||g_transition.iwrecCur<0
       ||sw->filter!=g_transition.iwrecCur||g_transition.fPending||g_transition.fWipeReq
       ||g_transition.wipes!=WIPES_Idle||FPcCharPending())return {};
    LO* p=PloPoCurrent(sw);if(!valid_current(sw,p))return {};
    Id logical=p->Cid()==0x35?sly:p->Cid()==0x37?bentley:murray;
    const int puppet=IdefPcCharPuppet(),outfit=IdefPcCharSlyOutfit();
    if(puppet>=0){
        if(logical!=sly||outfit>=0||puppet>=extra_native_count||puppet==3||!FPcCharLoaded(puppet)||!PaloPcPuppetRoot()||PloPcPuppetPlayer()!=p)return {};
        logical=puppet<3?static_cast<Id>(carmelita+puppet):static_cast<Id>(first_extra+puppet-4);
        const auto c=choice(logical);if(!c||!row(*c))return {};
    }else if(outfit>=0){
        if(logical!=sly||outfit!=3||!FPcCharLoaded(outfit))return {};
        // Engine exposes selected outfit, not per-material mesh binding success.
        // May be used only when the caller can verify outfit rendering support.
        logical=sly_tango;
    }
    ca::Appearance a{};a.character=static_cast<ca::Character>(logical);
    if(!actual_caps.resolve(a))return {};
    return a;
}
}

