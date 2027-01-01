// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
#include "game/sly3.h"
// Explicit neutral native ALO/skin/pose experiment for the pinned SafeHouse 0.5.469 source.
// This is NOT a native PO/SLY controller and does not apply gameplay scripts, actor slots or remote damage.
#include "peer_lifecycle.hpp"
#include "coop-shared/bodies.hpp"
#include "../native-model-v05469/model_reference.hpp"
#include "../avatar-v05469/skin.hpp"
#include "native_pose_math.hpp"
#include "brx.h"
#include "activate.h"
#include "alo.h"
#include "bone.h"
#include "po.h"
#include "so.h"
#include "sw.h"
#include "transition.h"
#include "physworld.h"
#include "joy.h"
#include <array>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <memory>
#include <vector>
#include <algorithm>
#include <stdexcept>
#include <cstdio>
#include <string_view>

namespace slycoop::puppet05469 {
using avatar05469::Root;
using avatar05469::RigKey;
using avatar05469::Hero;
using avatar05469::SkinFrame;
namespace detail {
using avatar05469::detail::basis;
using avatar05469::detail::finite4x4;
using avatar05469::detail::finite3;
inline bool under(const LO* part,const LO* root) {
    for(unsigned n=0;part&&n<128;++n,part=part->paloParent) if(part==root)return true;
    return false;
}
inline Root root_of(ALO* a,double yaw) {return {PosLoWorld(a),float(yaw)};}
}
struct SourcePart {
    ALO* local{};
    const SCENEGLOBSET* scene{}; // call-duration only; caller owns scene
    const std::vector<std::vector<GLOBBONEBIND>>* bindings{}; // local read-only kept or active native bind table
};
struct RelativePose {
    // Read-only locally evaluated rig transform, relative to the source root.
    // Called on the game thread only, no script/controller application and no network pointers.
    void* ctx{};
    bool (*sample)(void*,const XF&,glm::mat4& out){};
    bool strict{}; // different-rig pilot cannot borrow local source/fallback joints
};
struct PeerHandle {
    Identity id{};
    std::uint32_t world{},native_serial{};
    OID root_oid=-1;
    const ALO* local_native_root{}; // native process only, NEVER serialize or transmit
    const PADCTL* detached_controller{};
    std::uint64_t pose_sequence{},host_tick{};
    bool visual_ready{},native_contact_candidate{},solid_contact_verified{};
};
class NativePuppet {
    static constexpr std::size_t max_parts=48,max_joints=2048,max_groups=512,max_bones=8192;
    struct Joint {
        const XF* source{};
        const ALO* source_owner{};
        std::size_t source_index{};
        XF* own{};
    };
    struct Part {
        ALO* source{};
        ALO* own{};
        std::shared_ptr<GLOBSET> geometry;
        std::vector<const XF*> group_owner;
        std::vector<std::vector<GLOBBONEBIND>> binds;
        std::vector<bool> complete_skin;
        std::vector<const XF*> source_records;
        mutable std::vector<std::uint8_t> last_visible;
    };
    SW* world_{};
    std::uint32_t serial_{};
    ALO* source_root_{};
    std::optional<slycoop::model05469::Reference> model_;
    ALO* root_{};
    XF* anchor_{};
    std::vector<Part> parts_;
    std::vector<Joint> joints_;
    std::unordered_map<const XF*,XF*> map_;
    std::array<XF*,3> contact_xf_{};
    std::unique_ptr<PADCTL> pad_;
    ControlState input_;
    std::optional<Scope> scope_;
    Identity id_{};
    RootSample root_pose_{};
    bool built_{},active_{},ready_{},contact_candidate_{},failed_{};
    unsigned missing_groups_{};
    bool solid_{};float solid_r_=30.f;std::uint64_t inside_{};
    bool valid_world(SW* sw) const {
        return sw && sw==world_ && serial_==sw->serial && serial_!=0;
    }
    XF* lookup(const XF* src) const {
        if(auto it=map_.find(src);it!=map_.end()) return it->second;
        return nullptr;
    }
    static bool source_valid(const XF* record,const ALO* root) {
        return record && record->palo && detail::under(record->palo,root);
    }
    ALO* create_neutral(ALO* parent,LocalIds& ids) {
        if(!world_) return nullptr;
        const auto id=ids.allocate([&](OID oid){
            for(const auto& p:world_->aploAll)
                if(p && (p->oid==oid||p->oidInstance==oid))return true;
            return false;
        });
        if(!id)return nullptr;
        // A neutral transform/geometry object, not PO/STEP/ACTOR/SLY. No splice frame.
        // PloCloneLo/PloPcCloneIntoWorld would copy gameplay/script data and are intentionally not used.
        LO* object=PloNew(S3CID(0x30),world_,parent,*id,-1);
        auto* a=dynamic_cast<ALO*>(object);
        if(!a || a->Cid()!=S3CID(0x30))return nullptr;
        SetLoSt(world_,a,2);
        RemoveLo(world_,a);
        return a;
    }
    XF* add_record(ALO* own,const XF* src=nullptr) {
        auto n=std::make_unique<XF>();
        n->palo=own;
        if(src) {n->kind=src->kind;n->tag=src->tag;n->lo=src->lo;n->hi=src->hi;}
        // No pctrlFirst, pg, pdgScale, pvA8, jobs, impulse, inherited script or actuator.
        n->mode=0;n->state=0;
        XF* p=n.get();own->axf.push_back(std::move(n));
        return p;
    }
    bool add_joint_only(const XF* src,ALO* own) {
        if(!source_valid(src,source_root_)||!own)return false;
        if(map_.count(src))return true;
        if(joints_.size()>=max_joints)return false;
        const auto* owner=src->palo;
        const auto at=std::find_if(owner->axf.begin(),owner->axf.end(),[&](const auto& x){return x.get()==src;});
        if(at==owner->axf.end())return false;
        XF* x=add_record(own,src);
        map_.emplace(src,x);joints_.push_back({src,owner,std::size_t(at-owner->axf.begin()),x});
        return true;
    }
    bool gather_joint(const XF* src,ALO* own,std::size_t depth=0) {
        if(!source_valid(src,source_root_)||!own||depth>=128)return false;
        if(map_.count(src))return true;
        if(!add_joint_only(src,own))return false;
        if(source_valid(src->pxfRef,source_root_)&&!map_.count(src->pxfRef))
            if(!gather_joint(src->pxfRef,root_,depth+1))return false;
        if(source_valid(src->pxfOrigin,source_root_)&&!map_.count(src->pxfOrigin))
            if(!gather_joint(src->pxfOrigin,root_,depth+1))return false;
        return true;
    }
    bool acyclic_parent(const XF* src) const {
        std::unordered_set<const XF*> visited;
        for(auto* p=src;p&&map_.count(p);p=p->pxfRef)
            if(!visited.insert(p).second||visited.size()>=128)return false;
        return true;
    }
    void reset_control() {
        input_.reset(id_);
        if(pad_) {
            pad_->nControl=-1;pad_->plo=root_;
            pad_->grfbtn=pad_->grfbtnPrev=0;
            pad_->x=pad_->y=pad_->x2=pad_->y2=pad_->uJoy=pad_->uJoy2=pad_->radJoy=pad_->radJoy2=0;
            pad_->uJoyDecay=pad_->uJoyDecay2=0;
            for(float& t:pad_->atPressed)t=-std::numeric_limits<float>::max();
            for(float& t:pad_->atStick)t=-std::numeric_limits<float>::max();
        }
    }
    void update_detached_pad() {
        if(!pad_)return;
        const auto c=input_.current();
        pad_->x=float(c.x)/127.0f;pad_->y=float(c.y)/127.0f;
        pad_->uJoy=std::min(1.0f,std::hypot(pad_->x,pad_->y));
        pad_->radJoy=(pad_->uJoy>0.0f)?std::atan2(pad_->y,pad_->x):pad_->radJoy;
        pad_->grfbtnPrev=pad_->grfbtn;pad_->grfbtn=0;
        if(c.held&jump)pad_->grfbtn|=GrfbtnPs2FromLibpad(BTN_Cross);
        if(c.held&sprint)pad_->grfbtn|=GrfbtnPs2FromLibpad(BTN_R1);
        if(c.held&attack)pad_->grfbtn|=GrfbtnPs2FromLibpad(BTN_Square);
        // No UpdatePadctl, no EnablePo, no global player or global JOY read. Consume input through own queue.
    }
    bool source_still_valid(SW* sw,std::span<const SourcePart> source,const char** err=nullptr) const {
        auto fail=[&](const char* r){if(err)*err=r;return false;};
        if(!valid_world(sw)||!built_||failed_||!source_root_||!FBasicLive(source_root_))return fail("source_root_invalid");
        if(model_?(!model_->valid(sw)||model_->root!=source_root_):
             (source_root_!=PloPoCurrent(sw)||!source_root_->fInWorld||source_root_->fRemoved))return fail("source_root_scope");
        // Do NOT require source.size() == parts_.size(), and do NOT reject a built
        // child part when RemoveLo stows/reparents it during climbing (e.g., oid=316):
        // RemoveLo keeps the ALO and its axf alive inside SW::aploAll (FBasicLive stays true).
        for(const auto& part:parts_) {
            if(!FBasicLive(part.source)||part.source->axf.size()!=part.source_records.size())return fail("source_part_dead");
            if(!part.source->pglobset||part.source->pglobset->aglob.size()!=part.geometry->aglob.size())return fail("source_geom_changed");
            for(std::size_t n=0;n<part.source_records.size();++n)
                if(part.source->axf[n].get()!=part.source_records[n])return fail("source_xf_changed");
            const auto row=std::find_if(source.begin(),source.end(),[&](const auto& a){return a.local==part.source;});
            if(row!=source.end()&&(!row->scene||row->scene->pglobset!=part.geometry))return fail("source_geom_changed");
        }
        // Also verify supplemental native binding/ancestor record identity before dereferencing it.
        for(const auto& j:joints_) {
            if(!FBasicLive(j.source_owner)||
               j.source_index>=j.source_owner->axf.size()||j.source_owner->axf[j.source_index].get()!=j.source)return fail("source_joint_dead");
        }
        return true;
    }
    void update_contact_records(const RootSample& pose,const glm::mat4& transform) {
        const double centers[3]={solid_r_,75.,150.-solid_r_};
        for(std::size_t i=0;i<contact_xf_.size();++i) if(contact_xf_[i]) {
            XF* x=contact_xf_[i];
            x->mat=glm::mat4(1);x->mat[3]=glm::vec4(0,0,float(centers[i]-pose.origin_height),1);
            x->matWorld=transform*x->mat;
        }
        if(contact_candidate_||solid_) {
            CopyAloSoeMatrices(root_);
            for(auto& e:root_->asoe)if(!e.f50) UpdateSoeWorld(&e);
            MarkAloDirty(root_); // re-evaluate native broadphase before the next game step
        }
    }
    // Called on same owned SW, never after world destruction.
    void disarm(SW* sw) {
        if(!valid_world(sw)||!root_)return;
        if(!root_->fRemoved) RemoveLo(sw,root_);
        SetLoSt(sw,root_,2);
        contact_candidate_=false;
        // RemoveLo invokes native RemoveAloSoes/DetachAloContacts; verify before retaining for reuse.
        if(Poxa(root_)||std::any_of(root_->asoe.begin(),root_->asoe.end(),[](const auto& e){return e.fInOxa;}))
            failed_=true;
        else root_->asoe.clear();
    }
public:
    NativePuppet()=default;
    NativePuppet(const NativePuppet&)=delete;
    NativePuppet& operator=(const NativePuppet&)=delete;
    ~NativePuppet()=default; // never dereference world pointers on destruction; SW owns all native LO
    bool build(SW* sw,LocalIds& ids,ALO* source_root,std::span<const SourcePart> source,
               std::optional<slycoop::model05469::Reference> model={}) {
        if(built_||failed_||!sw||!sw->serial||!source_root||source.empty()||source.size()>max_parts||!FBasicLive(source_root))return false;
        if(model?(!model->valid(sw)||model->root!=source_root):
            (source_root!=PloPoCurrent(sw)||!source_root->fInWorld||source_root->fRemoved||source_root->Cid()!=S3CID(0x35)))return false;
        world_=sw;serial_=sw->serial;source_root_=source_root;model_=model;
        const auto load0=sw->aploLoad.size();
        bool success=false;
        try {
            std::size_t bones=0;
            std::unordered_set<ALO*> seen;
            for(const auto& p:source) {
                if(!p.local||!p.scene||!p.scene->pglobset||!FBasicLive(p.local)||(!model_&&p.local->fRemoved)||
                   !detail::under(p.local,source_root_)||!seen.insert(p.local).second||
                   p.scene->pglobset->aglob.empty()||p.scene->pglobset->aglob.size()>max_groups)
                    throw std::runtime_error("invalid local source part");
                if(const auto* bind=p.bindings?p.bindings:PaabindOfAlo(p.local))
                    for(const auto& group:*bind) {
                        if(group.size()>256||bones+group.size()>max_bones)throw std::runtime_error("rig bounds");
                        bones+=group.size();
                    }
            }
            root_=create_neutral(nullptr,ids);if(!root_)throw std::runtime_error("neutral root");
            anchor_=add_record(root_);root_->apxfRef[0]=root_->apxfRef[1]=root_->apxfRef[2]=anchor_;
            for(const auto& src:source) {
                auto* a=create_neutral(root_,ids);if(!a)throw std::runtime_error("neutral part");
                Part part;part.source=src.local;part.own=a;part.geometry=src.scene->pglobset;
                // Keep native part geometry registration PRIVATE to the explicit staging list.
                // Native world scene scans cannot accidentally render detached parts as the local actor.
                for(const auto& xf:src.local->axf) {
                    if(!xf||!add_joint_only(xf.get(),a))throw std::runtime_error("native transform graph");
                    part.source_records.push_back(xf.get());
                }
                parts_.push_back(std::move(part));
            }
            for(std::size_t i=0;i<parts_.size();++i) {
                auto& part=parts_[i];
                const auto& groups=part.geometry->aglob;
                const auto* native_binds=source[i].bindings?source[i].bindings:PaabindOfAlo(part.source);
                part.binds.resize(groups.size());part.complete_skin.assign(groups.size(),true);
                part.group_owner.resize(groups.size(),nullptr);
                for(std::size_t k=0;k<groups.size();++k) {
                    const auto& g=groups[k];
                    const auto& scene=*source[i].scene;
                    const XF* x=k<scene.apxfOwner.size()?scene.apxfOwner[k]:nullptr;
                    if(!x&&g.oidOwner>=0)x=PxfFindAlo(part.source,g.oidOwner);
                    if(!x&&!part.source->axf.empty())x=part.source->axf[0].get();
                    if(x && source_valid(x,source_root_)) {
                        if(!gather_joint(x,part.own))throw std::runtime_error("group owner");
                        part.group_owner[k]=lookup(x);
                    }
                    if(!native_binds||k>=native_binds->size())continue;
                    for(const auto& b:(*native_binds)[k]) {
                        if(!source_valid(b.pxfBone,source_root_)) {part.complete_skin[k]=false;break;}
                        if(!gather_joint(b.pxfBone,root_))throw std::runtime_error("bone graph");
                        if(!detail::finite4x4(b.matBind)) {part.complete_skin[k]=false;break;}
                        part.binds[k].push_back({lookup(b.pxfBone),b.matBind});
                    }
                    if(!part.complete_skin[k]) {part.binds[k].clear();++missing_groups_;}
                }
            }
            // Direct part records were allocated on their own clone before supplemental dependencies.
            // Gather ancestors not present in the visible local part list under the neutral puppet root.
            for(std::size_t j=0;j<joints_.size();++j) {
                const XF* source_xf=joints_[j].source;
                if(source_valid(source_xf->pxfRef,source_root_)&&!map_.count(source_xf->pxfRef))
                    if(!gather_joint(source_xf->pxfRef,root_))throw std::runtime_error("ancestor graph");
                if(source_valid(source_xf->pxfOrigin,source_root_)&&!map_.count(source_xf->pxfOrigin))
                    if(!gather_joint(source_xf->pxfOrigin,root_))throw std::runtime_error("origin graph");
            }
            // Bind each copied record to copied ancestors only; flatten unsupported/cyclic native paths.
            for(auto& j:joints_) {
                auto* p=lookup(j.source->pxfRef);
                j.own->pxfRef=p&&acyclic_parent(j.source)?p:anchor_;
                j.own->pxfOrigin=lookup(j.source->pxfOrigin);
            }
            for(auto& part:parts_) {
                for(unsigned r=0;r<3;++r) {
                    part.own->apxfRef[r]=lookup(part.source->apxfRef[r]);
                    if(!part.own->apxfRef[r])part.own->apxfRef[r]=anchor_;
                }
                for(const auto& [tag,xf]:part.source->apartxf)
                    if(auto* x=lookup(xf))part.own->apartxf.emplace_back(tag,x);
                for(const auto& [tag,lo]:part.source->apart)
                    for(const auto& p:parts_)if(p.source==lo)part.own->apart.emplace_back(tag,p.own);
                SetAloBoneBindings(part.own,part.binds);
            }
            // Independent native-controller object, deliberately not enrolled in player's PADCTL table.
            pad_=std::make_unique<PADCTL>();reset_control();
            success=true;
        } catch(const std::exception& e) {failed_=true;static unsigned said=0;if(said++<20)std::fprintf(stderr,"[Native puppet] cannot build: %s (%zu parts)\n",e.what(),source.size());} catch(...) {failed_=true;}
        // PloNew queues load-time objects. We have explicitly constructed neutral, detached objects:
        // never allow an unrelated StartLoadedLo callback to consume them as a loaded player/script.
        if(load0<=sw->aploLoad.size()) {
            auto begin=sw->aploLoad.begin()+std::ptrdiff_t(load0);
            const auto owned=[&](LO* lo) {
                if(lo==root_)return true;
                return root_&&detail::under(lo,root_);
            };
            const auto end=std::remove_if(begin,sw->aploLoad.end(),owned);
            sw->aploLoad.erase(end,sw->aploLoad.end());
        }
        built_=success;
        if(!success) {active_=ready_=false;disarm(sw);}
        return success;
    }
    bool activate(SW* sw,Scope scope,Identity peer,std::span<const SourcePart> source) {
        if(g_transition.fPending||g_transition.iwrecCur<0||std::uint32_t(g_transition.iwrecCur)+1u!=scope.world||
           !scope.admits(peer,scope.world,sw?sw->serial:0)||scope.native_serial!=serial_||
           !valid_world(sw))return false;
        if(active_&&id_!=peer)retire(sw);
        if(!source_still_valid(sw,source)) {
            if(active_)retire(sw);
            return false;
        }
        if(active_&&id_==peer)return true;
        scope_=scope;id_=peer;root_pose_={};active_=true;ready_=false;
        reset_control();return true;
    }
    bool observe(Identity peer,std::uint32_t world,ControlFrame c) {
        if(!active_||peer!=id_||!scope_||world!=scope_->world||!input_.observe(peer,c))return false;
        update_detached_pad();return true;
    }
    std::optional<Edges> take_edges(Identity peer) {
        if(!active_||peer!=id_)return {};
        return input_.take();
    }
    bool apply(SW* sw,Identity peer,std::span<const SourcePart> source,RootSample target,
               Root local_root,RelativePose samples={},const char** err=nullptr) {
        auto fail=[&](const char* r){if(err)*err=r;return false;};
        if(!active_||peer!=id_)return fail("inactive_or_peer");
        if(!target.valid())return fail("target_invalid");
        if(target.sequence<root_pose_.sequence)return fail("seq_regressed");
        if(target.host_tick<root_pose_.host_tick)return fail("tick_regressed");
        if(!source_still_valid(sw,source,err))return false;
        // Re-evaluate the independent local visual clip between network observations;
        // a repeated sequence cannot replace the accepted root or its provenance.
        if(target.sequence==root_pose_.sequence &&
            (target.x!=root_pose_.x||target.y!=root_pose_.y||target.z!=root_pose_.z||
             target.yaw!=root_pose_.yaw||target.origin_height!=root_pose_.origin_height||
             target.grounded!=root_pose_.grounded||target.host_validated!=root_pose_.host_validated))return fail("seq_pose_mismatch");
        if(contact_candidate_) {
            const double move=std::hypot(std::hypot(target.x-root_pose_.x,target.y-root_pose_.y),target.z-root_pose_.z);
            if(!target.host_validated||!target.grounded||target.host_tick-root_pose_.host_tick>4||move>80.0)
                disarm(sw);
        }
        const auto l=detail::basis(local_root);
        const auto r=detail::basis(Root{{float(target.x),float(target.y),float(target.z)},float(target.yaw)});
        if(!l||!r)return fail("basis_invalid");
        const glm::mat4 inv=glm::inverse(*l);
        std::vector<glm::mat4> values;values.reserve(joints_.size());
        for(const auto& j:joints_) {
            glm::mat4 relative(1);
            if(!samples.sample||!samples.sample(samples.ctx,*j.source,relative)){
                if(samples.strict)return fail("strict_model_joint_missing");
                relative=inv*j.source->matWorld; // legacy stock-only fallback
            }
            const auto m=pose_math::from_relative(*r,relative);
            if(!m)return fail("joint_mat_invalid");
            values.push_back(*m);
        }
        // Frame transaction: validate the entire sample before touching any owned transform.
        anchor_->mat=anchor_->matWorld=*r;
        for(std::size_t i=0;i<joints_.size();++i)joints_[i].own->matWorld=values[i];
        for(auto& j:joints_) {
            if(auto m=pose_math::to_parent(j.own->pxfRef->matWorld,j.own->matWorld))j.own->mat=*m;
            else {
                // Visual output reads owned world poses; on an invalid local inverse keep transform detached.
                j.own->pxfRef=anchor_;j.own->mat=glm::inverse(*r)*j.own->matWorld;
            }
        }
        root_pose_=target;ready_=true;
        update_contact_records(target,*r);
        return true;
    }
    // Construct native geometry records from the actual OWN copied XF records/bindings.
    // Existing stable local skin-frame helper is used only for source visibility/bounds and local mesh identity.
    bool stage(SW* sw,std::span<const SourcePart> source,Root local_root,std::vector<SCENEGLOBSET>& out,const char** err=nullptr) const {
        auto fail=[&](const char* r){if(err)*err=r;return false;};
        if(!active_||!ready_)return fail("stage_inactive");
        if(!source_still_valid(sw,source,err))return false;
        std::vector<SCENEGLOBSET> staged;
        const Root target{{float(root_pose_.x),float(root_pose_.y),float(root_pose_.z)},float(root_pose_.yaw)};
        for(std::size_t i=0;i<parts_.size();++i) {
            const auto& part=parts_[i];
            const std::size_t ng=part.geometry->aglob.size();
            const auto row=std::find_if(source.begin(),source.end(),[&](const auto& a){return a.local==part.source;});
            // A full model says exactly which parts its player shows. Its hidden parts are dormant effects and props.
            if(model_&&(row==source.end()||!row->scene||std::none_of(row->scene->afVisible.begin(),row->scene->afVisible.end(),[](auto n){return n!=0;})))continue;
            std::optional<SCENEGLOBSET> e;
            if(row!=source.end()&&row->scene) {
                const RigKey key{serial_,Hero::sly,static_cast<std::uint16_t>(i)};
                if(auto sample=SkinFrame::capture(key,local_root,*row->scene))e=sample->place(key,target);
            }
            if(!e) {
                // Keep staging the remote puppet from its own geometry & bones even when the local
                // Sly's scene entry is transiently absent/foreground/culled (e.g., while climbing).
                SCENEGLOBSET fallback;
                fallback.pglobset=part.geometry;
                fallback.fTransform=true;
                fallback.amatGlob.resize(ng,glm::mat4(1.0f));
                fallback.aamatBone.resize(ng);
                fallback.afVisible=part.last_visible.size()==ng?part.last_visible:std::vector<std::uint8_t>(ng,1);
                if(model_&&row->scene->afVisible.size()==ng)fallback.afVisible=row->scene->afVisible;
                fallback.fBounds=true;
                fallback.posBounds=target.origin+part.geometry->posCenter;
                fallback.sBoundsRadius=std::max(100.0f,part.geometry->sRadius);
                fallback.sMRD=std::max(part.own->sRadius,100000.0f);
                e=std::move(fallback);
            }
            e->oid=part.own->oid;
            // Cache the local part's visible mask when non-empty; if local camera/climb culled all
            // groups on this frame, reuse the last non-empty mask so the remote Sly does not vanish.
            const bool any_src_vis=std::any_of(e->afVisible.begin(),e->afVisible.end(),[](auto n){return n!=0;});
            if(any_src_vis) {
                part.last_visible=e->afVisible;
            } else if(part.last_visible.size()==ng&&std::any_of(part.last_visible.begin(),part.last_visible.end(),[](auto n){return n!=0;})) {
                e->afVisible=part.last_visible;
            }
            for(std::size_t k=0;k<ng;++k) {
                const auto& g=part.geometry->aglob[k];
                const auto& geom=(g.iglobTemplate>=0&&g.abone.empty()&&static_cast<std::size_t>(g.iglobTemplate)<ng)
                    ?part.geometry->aglob[static_cast<std::size_t>(g.iglobTemplate)]:g;
                const std::size_t bind_idx=static_cast<std::size_t>(&geom-part.geometry->aglob.data());
                if(const auto* owner=part.group_owner[k]) {
                    e->amatGlob[k]=owner->matWorld*(g.fMatrix?g.dmat:glm::mat4(1));
                }
                if(!part.group_owner[k]||!part.complete_skin[bind_idx]||(!e->aamatBone[k].empty()&&part.binds[bind_idx].empty())) {
                    e->afVisible[k]=0;e->aamatBone[k].clear();continue;
                }
                if(!geom.abone.empty()&&!part.binds[bind_idx].empty()) {
                    if(!FGlobBoneMatricesOf(&part.binds,int(bind_idx),&e->aamatBone[k])) {
                        e->afVisible[k]=0;e->aamatBone[k].clear();
                    }
                } else {
                    e->aamatBone[k].clear();
                }
            }
            if(std::any_of(e->afVisible.begin(),e->afVisible.end(),[](auto n){return n!=0;}))staged.push_back(std::move(*e));
        }
        if(staged.empty())return fail("stage_empty");
        for(auto& e:staged)out.push_back(std::move(e));
        return true;
    }
    // Experimental static native SOE body only. Do not call in normal launchers.
    // Native host authority must exclude this exact root from its own sweep.
    // A coordinator-controlled isolated opposing-contact test is required before capability can become true.
    bool arm_contact_candidate(SW* sw,bool isolated_test_permit) {
        if(!isolated_test_permit||!valid_world(sw)||!active_||!ready_||failed_||!scope_||
           scope_->self.slot!=0||!root_pose_.host_validated||!root_pose_.grounded||!root_||
           !root_->fRemoved||Poxa(root_)||!root_->asoe.empty())return false;
        root_->asoe.reserve(3);
        for(std::size_t i=0;i<3;++i) {
            if(!contact_xf_[i]) {contact_xf_[i]=add_record(root_);contact_xf_[i]->pxfRef=anchor_;}
            SOE e{};e.pxf=contact_xf_[i];e.palo=root_;e.f49=true;e.f48=e.f50=e.f51=false;e.sRadius=30.f;
            root_->asoe.push_back(std::move(e));
        }
        const auto r=detail::basis(Root{{float(root_pose_.x),float(root_pose_.y),float(root_pose_.z)},float(root_pose_.yaw)});
        if(!r)return false;
        update_contact_records(root_pose_,*r);
        InitAloPhys(root_); // neutral static ALO (no mass state, no actor class, no scripts)
        SetLoSt(sw,root_,1);
        AddLo(sw,root_);
        contact_candidate_=true;
        MarkAloDirty(root_);
        // The native attachment is a candidate, not proof of two-way collision.
        const auto* oxa=Poxa(root_);
        if(!oxa||oxa->pso!=root_||!FAloStill(root_)||
           std::find(g_physw.apoxaActive.begin(),g_physw.apoxaActive.end(),oxa)==g_physw.apoxaActive.end()||
           std::any_of(root_->asoe.begin(),root_->asoe.end(),[](const auto& e){return !e.fInOxa;})) {
            disarm(sw);return false;
        }
        return true;
    }
    // A friend's body that this game's own physics and attacks can touch. It never moves by itself.
    // It appears only once the local player is clear of it, and gives way if they end up inside each other.
    const ALO* solid(SW* sw,bool want,float radius,const glm::vec3& me,std::uint64_t now) {
        const auto off=[&]()->const ALO*{if(solid_){disarm(sw);solid_=false;}inside_=0;return nullptr;};
        if(!valid_world(sw)||failed_||!root_)return nullptr;
        if(!want||!active_||!ready_)return off();
        const double flat=std::hypot(me.x-root_pose_.x,me.y-root_pose_.y),high=std::abs(me.z-root_pose_.z);
        const auto r=detail::basis(Root{{float(root_pose_.x),float(root_pose_.y),float(root_pose_.z)},float(root_pose_.yaw)});if(!r)return off();
        if(!solid_) {
            if((flat<radius+45.&&high<150.)||!root_->fRemoved||Poxa(root_)||!root_->asoe.empty())return nullptr;
            solid_r_=radius;root_->asoe.reserve(3);
            for(std::size_t i=0;i<3;++i) {
                if(!contact_xf_[i]){contact_xf_[i]=add_record(root_);contact_xf_[i]->pxfRef=anchor_;}
                SOE e{};e.pxf=contact_xf_[i];e.palo=root_;e.f49=true;e.f48=e.f50=e.f51=false;e.sRadius=radius;root_->asoe.push_back(std::move(e));
            }
            solid_=true;update_contact_records(root_pose_,*r);
            InitAloPhys(root_);SetAloXpBytes(root_,0x03FFFFFFu,2);SetLoSt(sw,root_,1);AddLo(sw,root_);MarkAloDirty(root_);
        }
        if(flat<20.&&high<60.){if(!inside_)inside_=now;if(now-inside_>400)return off();}else inside_=0;
        return root_;
    }
    void retire(SW* sw) {
        if(valid_world(sw))disarm(sw);
        active_=ready_=contact_candidate_=solid_=false;
        scope_.reset();id_={};root_pose_={};input_.reset();
        if(pad_) {pad_->plo=nullptr;pad_->grfbtn=pad_->grfbtnPrev=0;pad_->nControl=-1;}
        // Keep a bounded detached pool per slot/world for reconnect. World owns the LO; it frees them later.
    }
    // Required pre-destroy hook on the game thread while the old SW still exists.
    void final_release(SW* sw) {
        if(!valid_world(sw))return;
        retire(sw);
        for(auto& p:parts_) {
            SetAloBoneBindings(p.own,{});
            p.own->apart.clear();p.own->apartxf.clear();
            p.own->pglobset.reset();
        }
        // SW still owns our native LO and XF records, and will destroy them with the world.
        parts_.clear();joints_.clear();map_.clear();pad_.reset();source_root_=nullptr;built_=false;
    }
    bool own_graph_isolated() const {
        if(!built_||!root_||!anchor_||root_==source_root_||anchor_->palo!=root_)return false;
        std::unordered_set<const XF*> own{anchor_};
        std::unordered_set<OID> oids{root_->oid};
        for(const auto& p:parts_)if(!p.own||p.own==p.source||!oids.insert(p.own->oid).second)return false;
        for(const auto& j:joints_) {
            if(!j.own||j.own==j.source||!own.insert(j.own).second||j.own->pctrlFirst||
               j.own->pg||j.own->pdgScale||j.own->pvA8)return false;
        }
        for(const auto& j:joints_)if(!own.count(j.own->pxfRef)||
             (j.own->pxfOrigin&&!own.count(j.own->pxfOrigin)))return false;
        for(const auto& p:parts_) {
            for(const auto* x:p.own->apxfRef)if(!x||!own.count(x))return false;
            for(const auto& [tag,x]:p.own->apartxf)if(!x||!own.count(x))return false;
            for(const auto& [tag,x]:p.own->apart)
                if(!x||std::none_of(parts_.begin(),parts_.end(),[&](const auto& q){return q.own==x;}))return false;
            const auto* engine=PaabindOfAlo(p.own);
            if(!engine||engine->size()!=p.binds.size())return false;
            for(std::size_t k=0;k<p.binds.size();++k) {
                const auto& group=p.binds[k];if((*engine)[k].size()!=group.size())return false;
                for(std::size_t j=0;j<group.size();++j)if(!group[j].pxfBone||!own.count(group[j].pxfBone)||
                     (*engine)[k][j].pxfBone!=group[j].pxfBone)return false;
            }
        }
        return true;
    }
    std::optional<PeerHandle> handle(SW* sw,Identity peer) const {
        if(!active_||peer!=id_||!ready_||!valid_world(sw)||!own_graph_isolated()||
           (model_?!model_->valid(sw):source_root_!=PloPoCurrent(sw))||root_==PloPoCurrent(sw))return {};
        return PeerHandle{id_,scope_->world,serial_,root_->oid,root_,pad_.get(),
                         root_pose_.sequence,root_pose_.host_tick,true,contact_candidate_,false};
    }
    std::optional<ContactStamp> candidate_status(SW* sw,Identity peer,std::uint64_t host_tick) const {
        if(!handle(sw,peer)||!scope_||scope_->self.slot!=0||!root_pose_.host_validated||
           !root_pose_.grounded||host_tick!=root_pose_.host_tick)return {};
        const auto native=PosLoWorld(root_);
        if(glm::length(native-glm::vec3(float(root_pose_.x),float(root_pose_.y),float(root_pose_.z)))>0.04f)return {};
        return ContactStamp{id_,scope_->world,serial_,host_tick,root_pose_.sequence,root_pose_,contact_candidate_,false};
    }
    // Until actual native opposing-contact verification is implemented, a visual/candidate object
    // is NEVER authorized as a gameplay contact witness. Diagnostic status above is not proof.
    std::optional<ContactStamp> contact_stamp(SW*,Identity,std::uint64_t) const {return {};}
    std::optional<OID> source_part_oid(OID own) const {
        for(const auto& part:parts_)if(part.own&&part.own->oid==own&&FBasicLive(part.source))return part.source->oid;
        return {};
    }
    bool owns(SW* sw,Identity peer) const {return active_&&peer==id_&&valid_world(sw);}
    void collect_part_oids(std::vector<std::pair<OID,OID>>& out) const {
        for(const auto& p:parts_)if(p.own)out.emplace_back(p.own->oid,p.source?p.source->oid:-1);
    }
    bool joint(int tag,glm::mat4& m,bool any=false) const {   // the innermost of that number
        if(!active_||!ready_||!source_root_)return false;bool has=false;for(const auto& j:joints_)if(j.source_owner==source_root_&&j.own&&j.own->tag==tag&&(any||j.own->kind==6||j.own->kind==13)){m=j.own->matWorld;has=true;}return has;
    }
    bool hand_transforms(glm::mat4& right,glm::mat4& left) const {
        if(!active_||!ready_||!source_root_)return false;
        bool hasR=false,hasL=false;
        for(const auto& j:joints_){
            if(j.source_owner!=source_root_||!j.own)continue;
            if(!hasR&&((j.own->tag==36&&j.own->kind==12)||j.source_index==34)){right=j.own->matWorld;hasR=true;}
            else if(!hasL&&((j.own->tag==37&&j.own->kind==12)||j.source_index==29)){left=j.own->matWorld;hasL=true;}
        }
        return hasR&&hasL;
    }
    bool source_matches(SW* sw,std::span<const SourcePart> source)const{return source_still_valid(sw,source);}
    bool source_error(SW* sw,std::span<const SourcePart> source,const char** why)const{return source_still_valid(sw,source,why);}
    // The game made its picture of the world anew (somebody became another character): the copy holds the old meshes.
    bool geometry_replaced(SW* sw,std::span<const SourcePart> source)const{
        const char* why="";return !source_still_valid(sw,source,&why)&&std::string_view(why)!="source_root_scope"&&std::string_view(why)!="source_root_invalid";
    }
    bool built() const noexcept {return built_&&!failed_;}
    unsigned missing_groups() const noexcept {return missing_groups_;}
};

class Roster {
    SW* world_{};
    std::uint32_t serial_{};
    LocalIds ids_;
    std::array<std::unique_ptr<NativePuppet>,8> slots_;
    std::array<bool,8> attempted_{};
    std::array<unsigned,8> waits_{},tries_{};
    AdmissionLedger ledger_;
    std::array<std::optional<slycoop::model05469::Reference>,8> model_keys_{};
    std::array<std::uint8_t,8> rebuilds_{};
    std::array<std::uint64_t,8> layouts_{};
public:
    // Called before old native SW is destroyed or replaced, on the game thread.
    void retire_world(SW* sw) {
        if(sw && sw==world_ && sw->serial==serial_)for(auto& x:slots_)if(x)x->final_release(sw);
        slots_={};attempted_={};waits_={};tries_={};model_keys_={};rebuilds_={};layouts_={};ledger_.reset();ids_={};world_=nullptr;serial_=0;
    }
    NativePuppet* ensure(SW* sw,Scope scope,Identity admitted_peer,Identity peer,ALO* local,
                         std::span<const SourcePart> source,std::optional<slycoop::model05469::Reference> model={},std::uint64_t layout=0) {
        // Caller obtains admitted_peer from the host-owned SessionBus roster, not from an input/pose packet.
        if(!sw||admitted_peer!=peer||!scope.admits(peer,scope.world,sw->serial)||scope.native_serial!=sw->serial)
            return nullptr;
        if(sw!=world_||sw->serial!=serial_) {
            // Previous SW may already be destroyed. Forget the handles without dereferencing stale pointers.
            slots_={};attempted_={};waits_={};tries_={};model_keys_={};rebuilds_={};layouts_={};ledger_.reset();ids_={};world_=sw;serial_=sw->serial;
        }
        if(!ledger_.matches(scope)) {
            for(auto& slot:slots_)if(slot)slot->retire(sw);
            ledger_.reset(scope);
        }
        if(!ledger_.accept(scope,admitted_peer,peer))return nullptr;
        auto& slot=slots_[peer.slot];
        if(model_keys_[peer.slot]!=model||layouts_[peer.slot]!=layout||(slot&&slot->built()&&!slot->source_matches(sw,source)&&(model||(local==PloPoCurrent(sw)&&!source.empty()&&slot->geometry_replaced(sw,source))))) {
            if(rebuilds_[peer.slot]>=400)return nullptr; // native SW owns neutral objects until unload; bound model changes
            if(slot){slot->final_release(sw);slot.reset();}
            ++rebuilds_[peer.slot];attempted_[peer.slot]=false;model_keys_[peer.slot]=model;layouts_[peer.slot]=layout;
        }
        if(!slot) {
            // Right after the local player was somebody else, their own body is not in the picture yet: wait for it,
            // and try again now and then instead of leaving the friend unseen for good.
            if(source.empty()||(attempted_[peer.slot]&&(++waits_[peer.slot]%15||tries_[peer.slot]>=40)))return nullptr;
            attempted_[peer.slot]=true;++tries_[peer.slot];
            slot=std::make_unique<NativePuppet>();
            if(!slot->build(sw,ids_,local,source,model)){slot.reset();return nullptr;}
            tries_[peer.slot]=0;
        }
        if(slot->activate(sw,scope,peer,source))return slot.get();
        const char* why="scope";(void)slot->source_error(sw,source,&why);static unsigned said=0;if(said++<20)std::fprintf(stderr,"[Native puppet] cannot use slot %u: %s\n",unsigned(peer.slot),why);
        return nullptr;
    }
    // Missing/stale visual samples are not a departure. Detach and hide but keep the
    // exact admission eligible for later fresh data. Real leave uses retire().
    void suspend(SW* sw,Identity peer) {
        if(!sw||sw!=world_||sw->serial!=serial_||peer.slot>=slots_.size()||!ledger_.contains(peer))return;
        if(auto& p=slots_[peer.slot];p&&p->owns(sw,peer))p->retire(sw);
    }
    const NativePuppet* find(SW* sw,Identity peer) const noexcept {
        if(!sw||sw!=world_||sw->serial!=serial_||peer.slot>=slots_.size()||!ledger_.contains(peer))return nullptr;
        const auto& p=slots_[peer.slot];
        return p&&p->owns(sw,peer)?p.get():nullptr;
    }
    void retire(SW* sw,Identity peer) {
        if(!sw||sw!=world_||sw->serial!=serial_||peer.slot>=slots_.size())return;
        if(ledger_.retire(peer))if(auto& p=slots_[peer.slot];p&&p->owns(sw,peer))p->retire(sw);
    }
};
}
