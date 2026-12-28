// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Renderer-side adapter for a single existing SessionBus mixed-stock QA room.
// This object owns no socket, current-player switch, body, input, mission, CNR or contact authority.
#include "native_observation.hpp"
#include "visual_pilot_bus.hpp"
#include "rig_transport.hpp"
#include "model_skeleton.hpp"
#include "../native-model-v05469/model_visibility.hpp"
#include "../native-puppet-v05469/puppet_stage.hpp"
#include "light.h"
#include "render.h"
#include "scene.h"
#include <array>
#include <chrono>
int OpenSharePeerHero(unsigned slot);   // share runtime: 0x35 Sly, 0x36 Murray, 0x37 Bentley
namespace slycoop::heroobs05469 {
class MixedRenderer {
    bus::Identity actual_id_{};std::uint32_t native_serial_{},revision_{};int oid_=-1,cid_{};std::uint64_t layout_{};
    std::array<std::uint64_t,bus::slots> last_sample_{};
    std::array<std::uint64_t,bus::slots> last_reject_{};
    std::vector<PartVisibility> shown_;
    std::array<std::uint64_t,bus::slots> lit_{};
    // A borrowed model is not in this map's scene, so nobody lights it, and its colours come with the light.
    void light(models::ModelView& model,unsigned slot,const glm::vec3& at,std::uint64_t now){
        if(!model.ref.kept()||(lit_[slot]&&now-lit_[slot]<1000))return;lit_[slot]=now;
        const glm::vec3 by=at-model.basis.origin;const auto shift=[&](glm::mat4& m){m[3]+=glm::vec4(by,0.f);};SCENE scene;
        for(const auto& s:model.scenes){auto e=s;for(auto& m:e.amatGlob)shift(m);for(auto& v:e.aamatBone)for(auto& m:v)shift(m);scene.aglobset.push_back(std::move(e));}
        ApplyLighting(scene,WorldLights());
        for(auto& e:scene.aglobset){OpenShareUpload(*e.pglobset);for(const auto& g:e.pglobset->aglob)if(g.pgl&&!g.avtx.empty()&&g.meshk==MESHK_Strips)UpdateGlobColorsGpu(g);}
    }
public:
    void reset(){*this={};}
    template<class Runtime>
    std::vector<slycoop::puppet05469::VisualSample> capture(SW* sw,const SCENE& scene,const std::vector<ALO*>& alos,Runtime& runtime){
        std::vector<slycoop::puppet05469::VisualSample> entries;
        if(!sw||!sw->serial||!slycoop::motor05469::live_world(sw,sw->serial)||g_transition.fWipeReq||g_transition.wipes!=WIPES_Idle)return entries;
        const auto* c=runtime.context();if(!c||!c->self||!scoped(*c,c->self.slot)||c->world!=std::uint32_t(g_transition.iwrecCur)+1u)return entries;
        const auto now=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
        if(actual_id_!=c->self){reset();actual_id_=c->self;native_serial_=sw->serial;}
        else if(native_serial_!=sw->serial)return entries; // same network epoch cannot silently use a new local SW
        const auto why=[&](const char* step,int a=0,int b=0){static const bool on=std::getenv("S2COOP_HERO_TRACE")!=nullptr;static std::uint64_t last{};if(on&&now-last>=1000){last=now;std::fprintf(stderr,"[Hero trace] stops at %s %d %d\n",step,a,b);}};
        const auto native=observe(sw,sw->serial);
        if(!native){why("observe");return entries;}
        const auto confirmed=models::local_confirmed(sw);const bool plain=native->character==custom::Character::sly&&(!confirmed||*confirmed==custom::Character::sly);bool others=!plain;
        for(unsigned i=0;i<bus::slots;++i)if(i!=c->self.slot&&c->peers[i]&&OpenSharePeerHero(i)!=S3CID(0x35))others=true;
        if(!others)return entries;   // three Slys use Sly's own path: colours, dual canes and all
        if(!confirmed||!may_look(native->character,*confirmed)){why("confirmed",confirmed?int(*confirmed):-1,int(native->character));return entries;} // Sly Tango/Carmelita local presentation not a stock hero proof
        models::CatalogProof mine;auto local=models::capture(sw,*confirmed,&scene,&alos,&mine);if(!local)why(mine.reason,int(mine.parts),mine.oid);
        if(local&&(local->ref.root==native->native||local->ref.kept())){
            if(!revision_||layout_!=local->layout||oid_!=native->oid||cid_!=native->cid){if(revision_==UINT32_MAX)return entries;++revision_;shown_.clear();layout_=local->layout;oid_=native->oid;cid_=native->cid;}
            if(const auto pose=slycoop::bridge::from_wire(native->pose)){
                const models::Root basis{{float(pose->x),float(pose->y),float(pose->z)},float(pose->yaw_radians)};
                auto frame=heroobs05469::capture(*local,basis);
                auto visibility=models::capture_visibility(*local,scene,alos);
                if(visibility)shown_=*visibility;   // looking through the binocucom hides the body only on this screen
                {const auto n=model_joints(*local);why(!frame||shown_.empty()?"pose":"nothing",n?int(n->size()):-1,int(shown_.size()));}
                if(frame&&!shown_.empty()){sk::SkeletonFrame t=*frame;t.slot=c->self.slot;t.generation=t.world=1;t.sample=1;static int said=0;if(std::getenv("S2COOP_HERO_TRACE")&&said++<2)std::fprintf(stderr,"[Hero trace] model=%u joints=%zu bytes=%zu parts=%zu\n",unsigned(*confirmed),t.joints.size(),sk::encode(t).size(),shown_.size());
                    const bool sent=runtime.publish_hero(sw,*confirmed,layout_,revision_,native->pose,std::move(*frame),shown_);if(!sent)why("send",int(*confirmed));}
            }
        }
        for(unsigned i=0;i<bus::slots;++i){
            if(i==c->self.slot||!scoped(*c,i))continue;
            if(plain&&OpenSharePeerHero(i)==S3CID(0x35))continue;   // Sly seen by Sly
            const auto peer=runtime.peer_hero(static_cast<state::PlayerId>(i));if(!peer||!valid(peer->visual)){why("peer",int(bool(peer)));continue;}
            const auto* v=&peer->visual;const auto* frame=&peer->skeleton;const auto* visibility=&peer->visibility;
            models::want(v->model);
            models::CatalogProof proof;auto model=models::capture(sw,v->model,&scene,&alos,&proof);
            if(!model||model->layout!=v->layout){
                if(now-last_reject_[i]>=1000){std::fprintf(stderr,"[Hero] cannot draw peer=%u model=%u remoteLayout=%llu localLayout=%llu reason=%s\n",i,unsigned(v->model),(unsigned long long)v->layout,(unsigned long long)proof.layout,model?"layout mismatch":proof.reason);last_reject_[i]=now;}continue;
            }
            const auto id=c->peers[i].identity;
            if(frame->epoch!=c->self.world_epoch||frame->frame.world!=c->world||frame->frame.slot!=i||frame->frame.generation!=id.generation||frame->frame.sample!=v->sample||frame->rig.model!=v->model||frame->rig.layout!=v->layout||frame->rig.revision!=v->revision)continue;
            if(!visibility_matches(*v,*frame,*visibility)||!models::apply_visibility(*model,visibility->parts))continue;
            const auto keys=model_joints(*model);if(!keys)continue;
            const auto pose=slycoop::bridge::from_wire(v->pose);const auto action=pose?slycoop::avatar05469::read_action(pose->animation):std::nullopt;
            if(!pose||!action)continue;
            light(*model,i,glm::vec3(float(pose->x),float(pose->y),float(pose->z)),now);
            custom::Appearance app;app.character=v->model;custom::Record rec{id.generation,v->revision,app};
            if(!permit_visual(*c,{id,v->model,v->revision,model->layout},rec,v->pose))continue;
            slycoop::puppet05469::VisualSample sample;sample.source=id;sample.sample=v->sample;sample.host_tick=v->sample; // visual sequence only
            sample.root={{float(pose->x),float(pose->y),float(pose->z)},float(pose->yaw_radians)};sample.motion=action->motion;
            sample.appearance=rec;sample.skeleton=frame->frame;sample.skeleton_rig=models::RigStamp{id,c->world,v->revision,v->model,model->layout};
            sample.visibility=*visibility;sample.require_exact_skeleton=false;   // a joint the sender could not give keeps its last place
            sample.self_sweep_excluded=false; // canonical absent by construction
            if(last_sample_[i]!=v->sample&&(v->sample==1||v->sample%30==0)){
                std::fprintf(stderr,"[Hero] self=%u as=%u sees peer=%u as=%u epoch=%u layout=%llu revision=%u sample=%llu joints=%zu parts=%zu\n",unsigned(c->self.slot),unsigned(*confirmed),i,unsigned(v->model),c->self.world_epoch,(unsigned long long)v->layout,v->revision,(unsigned long long)v->sample,keys->size(),visibility->parts.size());last_sample_[i]=v->sample;
            }
            entries.push_back(std::move(sample));
        }
        return entries;
    }
};
}
