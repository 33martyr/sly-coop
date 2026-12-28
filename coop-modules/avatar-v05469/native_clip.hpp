// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "game/sly3.h"
// Original read-only native animation evaluator for the 0.5.469 Sly visual prototype.
// Network motion selects an allowlisted action, NEVER a script, pointer, offset or native clip id.
// All pointer views are confined to this game-thread frame; no ASEGA or controller is applied.
#include "skin.hpp"
#include "actor.h"
#include "asega.h"
#include "bone.h"
#include "sm.h"
#include "xf.h"
#include "worldaccess.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <unordered_set>

namespace slycoop::avatar05469 {
class NativeClipFrame {
    struct Memo { unsigned state=0; glm::mat4 value{1.0f}; };
    ALO* local_=nullptr;
    const XF* anchor_=nullptr;
    glm::mat4 from_world_{1}, to_world_{1};
    ASEG* clip_=nullptr;
    ASEGD* data_=nullptr;
    float t_=0;
    Motion motion_=Motion::idle;
    std::unordered_map<const XF*,glm::mat4> tracks_;
    std::unordered_map<const XF*,Memo> evaluated_;
    bool valid_=false;
    const char* status_="not started";
    unsigned candidates_=0, absent_=0, removed_=0, wrong_class_=0, bad_data_=0,
             disabled_=0, no_target_=0, owner_outside_=0, record_outside_=0, anchor_skips_=0, bad_value_=0;
    bool compare_native_=false, compared_=false;
    float native_error_=-1.0f;
    std::size_t changed_groups_=0, changed_mats_=0, rigid_groups_=0;
    std::uint64_t signature_=14695981039346656037ull;
    static constexpr unsigned max_depth=128, max_nodes=4096, max_channels=2048;
    static bool in_tree(const LO* x,const LO* root) {
        for (unsigned n=0;x && n<max_depth;++n,x=x->paloParent)
            if (x==root) return true;
        return false;
    }
    bool usable(ASEG* clip) {
        ++candidates_;
        if (!clip) {++absent_;return false;}
        if (clip->fRemoved) ++removed_;
        // These are the current local actor's own typed, loader-resolved clip references.
        // Animation data has no need to be an active game object. Read only the loaded
        // concrete ASEG data, never start it, and reject generated ASEGBL controllers.
        if (clip->Cid()!=S3CID(0x6D)) {++wrong_class_;return false;}
        const auto* d=PasegdOf(clip);
        if (!d || !std::isfinite(d->tMax) || d->tMax<=0.02f || d->tMax>=60.0f ||
               d->achn.empty() || d->achn.size()>max_channels) {++bad_data_;return false;}
        return true;
    }
    ASEG* choose(SLY* hero,Motion m) {
        if (!hero) return nullptr;
        switch (m) {
        case Motion::walk:
        case Motion::run: {
            const GAIT& gait=m==Motion::walk ? hero->gaitWalk:hero->gaitRun;
            for (auto* clip : gait.apaseg) if (usable(clip)) return clip;
            break;
        }
        case Motion::rise:
        case Motion::fall: {
            const auto& clips=m==Motion::rise?hero->jump.apasegJump:hero->jump.apasegFall;
            for(auto* clip:clips) if(usable(clip)) return clip;
            break;
        }
        case Motion::idle:
            if (hero->psmIdle) for (const auto& entry : hero->psmIdle->asmt)
                if (usable(entry.paseg)) return entry.paseg;
            break;
        }
        return nullptr;
    }
    std::optional<glm::mat4> rel(const XF* xf,unsigned depth=0) {
        if (!xf || depth>=max_depth || !xf->palo || !in_tree(xf->palo,local_)) return {};
        if (xf==anchor_) return glm::mat4(1.0f);
        if (auto i=evaluated_.find(xf); i!=evaluated_.end()) {
            if (i->second.state==2) return i->second.value;
            return {}; // visiting or failed; no cycles or guesses
        }
        if (evaluated_.size()>=max_nodes) return {};
        evaluated_.emplace(xf,Memo{1,glm::mat4(1)});
        std::optional<glm::mat4> result;
        // A rig's own position/rotation anchors may be separate references from PxfObj.
        // Preserve their RELATIVE placement, not local world translation or independent root motion.
        if (xf==PxfPos(local_) || xf==PxfRot(local_) || (!local_->axf.empty() && xf==local_->axf[0].get())) {
            result=from_world_*xf->matWorld;
        } else if (auto parent=rel(xf->pxfRef,depth+1)) {
            const auto t=tracks_.find(xf);
            // Non-channel records retain their loaded/current supporting transform. No controller is sampled.
            result=*parent*(t==tracks_.end()?xf->mat:t->second);
        }
        auto& store=evaluated_.at(xf); // recursive insertion may have rehashed the map
        if (!result || !detail::finite4x4(*result)) {store.state=3;return {};}
        store.state=2;store.value=*result;
        return result;
    }
    void crosscheck(const XF* xf,const glm::mat4& evaluated) {
        if (!compare_native_ || compared_) return;
        const XF* p=xf;
        for (unsigned n=0;p && p!=anchor_ && n<max_depth;++n,p=p->pxfRef) {}
        if (p!=anchor_) return;
        // Read-only official native chain evaluator, on one diagnostic bone only.
        glm::mat4 ref(1.0f);
        CalculateAsegMatrices(clip_,local_,const_cast<XF*>(xf),const_cast<XF*>(anchor_),t_,1.0f,&ref,nullptr);
        if (!detail::finite4x4(ref)) return;
        native_error_=0.0f;
        for (unsigned c=0;c<4;++c) for (unsigned r=0;r<4;++r)
            native_error_=std::max(native_error_,std::abs(ref[c][r]-evaluated[c][r]));
        compared_=true;
    }
    void add_signature(const glm::mat4& m) {
        for (unsigned c=0;c<4;++c) for (unsigned r=0;r<4;++r) {
            signature_^=std::bit_cast<std::uint32_t>(m[c][r]);
            signature_*=1099511628211ull;
        }
    }
public:
    NativeClipFrame(LO* live,Root local,Root remote,Motion motion,double seconds,bool compare_native=false):motion_(motion),compare_native_(compare_native) {
        status_="live actor validation";
        if (!live || live->Cid()!=S3CID(0x35) || !live->fInWorld || live->fRemoved || !std::isfinite(seconds)) return;
        auto* hero=PslyFromLo(live);
        status_="typed Sly lookup";
        if (!hero || !hero->palo) return;
        local_=hero->palo; anchor_=PxfObj(local_);
        if (!anchor_ && !local_->axf.empty()) anchor_=local_->axf[0].get();
        status_="root anchor/basis";
        const auto lm=detail::basis(local), rm=detail::basis(remote);
        if (!anchor_ || !lm || !rm) return;
        from_world_=glm::inverse(*lm); to_world_=*rm;
        if (!detail::finite4x4(from_world_)) return;
        status_="clip selection";
        clip_=choose(hero,motion);
        if (!clip_) return;
        data_=PasegdOf(clip_);
        status_="channel resolution";
        const bool repeat=motion==Motion::idle || motion==Motion::walk || motion==Motion::run;
        const double phase=std::max(0.0,seconds);
        t_=static_cast<float>(repeat ? std::fmod(phase,data_->tMax) : std::min<double>(phase,data_->tMax));
        tracks_.reserve(data_->achn.size());
        for (const auto& channel:data_->achn) {
            // The identical native track math used by CalculateAsegMatrices: positional tracks only,
            // no scalar bindings, side effects, clip event list or controller setup.
            if (channel.fDisabled || channel.fScalar || !channel.ptrkp ||
                channel.ptrkp->kind<0 || channel.ptrkp->kind>4) {++disabled_;continue;}
            ALO* owner=nullptr; XF* record=nullptr;
            GetAsegChannelTarget(clip_,local_,channel,&owner,&record);
            if (!owner || !record) {++no_target_;continue;}
            if (!in_tree(owner,local_)) {++owner_outside_;continue;}
            if (record==anchor_ || tracks_.count(record)) {++anchor_skips_;continue;}
            if (!record->palo || !in_tree(record->palo,local_)) {++record_outside_;continue;}
            glm::vec4 value(0), derivative(0);
            channel.ptrkp->Eval(&value,&derivative,t_,1.0f);
            bool finite=true;
            for (unsigned i=0;i<4;++i) finite=finite && std::isfinite(value[i]);
            if (!finite) {++bad_value_;continue;}
            const auto mat=MatXfWithValue(record,value);
            if (detail::finite4x4(mat)) tracks_.emplace(record,mat);
            else ++bad_value_;
        }
        valid_=!tracks_.empty();
        if (valid_) status_="ready";
    }
    bool valid() const {return valid_;}
    // Opt-in detached puppet's frame-local read-only clip sample: no native state is applied.
    bool relative_matrix(const XF& xf,glm::mat4& out) {
        if(!valid_)return false;
        if(auto v=rel(&xf)){out=*v;return true;}
        return false;
    }
    // Geometry and bone binding identity are resolved locally against the current scene's same part.
    // Replace a skinned group atomically only if every bone can be resolved in this rig.
    void apply(ALO* part,const SCENEGLOBSET& native,SCENEGLOBSET& output) {
        if (!valid_ || !part || !in_tree(part,local_) || native.pglobset!=output.pglobset ||
            !output.pglobset || output.amatGlob.size()!=output.pglobset->aglob.size()) return;
        const auto* binding=PaabindOfAlo(part);
        if (!binding) return;
        const auto& groups=output.pglobset->aglob;
        for (std::size_t i=0;i<groups.size() && i<output.aamatBone.size();++i) {
            if (i>=output.afVisible.size() || !output.afVisible[i]) continue;
            // Group matrix: only transform geometry we can resolve in the same rig.
            std::optional<glm::mat4> group_matrix;
            if (i<native.apxfOwner.size()) {
                const XF* owner=native.apxfOwner[i];
                if (!owner && !part->axf.empty()) owner=part->axf[0].get();
                if (auto m=rel(owner)) {
                    const auto group=to_world_*(*m)*(groups[i].fMatrix?groups[i].dmat:glm::mat4(1));
                    if (detail::finite4x4(group)) group_matrix=group;
                }
            }
            if (output.aamatBone[i].empty()) {
                if (group_matrix) {output.amatGlob[i]=*group_matrix;++rigid_groups_;}
                continue;
            }
            if (i>=binding->size()) continue;
            const auto& binds=(*binding)[i];
            if (binds.size()!=output.aamatBone[i].size() || binds.empty() || binds.size()>256) continue;
            std::vector<glm::mat4> pal;
            std::vector<glm::mat4> local_mats;
            pal.reserve(binds.size());local_mats.reserve(binds.size());
            bool complete=true;
            for (const auto& b:binds) {
                const auto bone=rel(b.pxfBone);
                if (!bone) {complete=false;break;}
                crosscheck(b.pxfBone,*bone);
                const auto local_bone=(*bone)*b.matBind;
                const auto world_bone=to_world_*local_bone;
                if (!detail::finite4x4(local_bone) || !detail::finite4x4(world_bone)) {complete=false;break;}
                local_mats.push_back(local_bone);pal.push_back(world_bone);
            }
            if (complete) {
                for (const auto& m : local_mats) add_signature(m);
                changed_mats_+=pal.size();++changed_groups_;
                output.aamatBone[i]=std::move(pal);
                if (group_matrix) {output.amatGlob[i]=*group_matrix;++rigid_groups_;}
            }
        }
    }
    std::size_t groups() const {return changed_groups_;}
    std::size_t matrices() const {return changed_mats_;}
    void log(const char* label="Avatar clip") const {
        if (!valid_) {
            std::fprintf(stderr,"[%s] motion=%u fallback reason=%s candidates=%u absent=%u removed=%u wrongClass=%u badData=%u clip=%d count=%zu skipKind=%u noTarget=%u ownerOutside=%u recordOutside=%u anchorOrDuplicate=%u badValue=%u\n",
               label,unsigned(motion_),status_,candidates_,absent_,removed_,wrong_class_,bad_data_,clip_?clip_->oid:-1,
               data_?data_->achn.size():0,disabled_,no_target_,owner_outside_,record_outside_,anchor_skips_,bad_value_);
            return;
        }
        std::fprintf(stderr,"[%s] motion=%u clip=%d phase=%.3f duration=%.3f tracks=%zu skinned=%zu matrices=%zu rigid=%zu signature=%016llx native_error=%.6f\n",
            label,unsigned(motion_),clip_->oid,t_,data_->tMax,tracks_.size(),changed_groups_,changed_mats_,
            rigid_groups_,static_cast<unsigned long long>(signature_),native_error_);
    }
};
} // namespace slycoop::avatar05469
