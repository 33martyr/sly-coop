// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#include "game/sly3.h"
// Original source-level presence adapter for the pinned native Sly 2 port.
// Cosmetic teammate locations only: no game memory, actors, saves, tasks or inputs are written.
#include "game_bridge.hpp"
#include "avatar-v05469/visual_adapter.hpp"
#include "native-puppet-v05469/puppet_stage.hpp"
#include "hero-observation-v05469/mixed_renderer.hpp"
#include "hud.h"
#include "screenrt.h"
#include "shd.h"
#include "glob.h"
#include "coop-shared/chat.hpp"
#include "coop-shared/looks.hpp"
void CoopPaintClear();
void CoopPaintBind(int oid, int slot);
void CoopPaintStyle(int slot, slycoop::paint::Who who, const slycoop::paint::Look& look);
void OpenAvatarClearCustom();
void OpenAvatarHideOid(int oid);
void OpenAvatarSetSlotTints(int slot, const uint32_t tints[8]);
void OpenAvatarBindOidSlot(int oid, int slot, int sourceOid);
// Exact original read-only stock texture classifier wrapper.
int OpenAvatarClassifyLocalSurface(const std::vector<uint8_t>& rgba, int dx, int dy);
#include <charconv>
#include <cstdlib>
#include "coop-shared/smooth_stage.hpp"
#include <string_view>
#include "coop-shared/adorn.hpp"
#include "coop-shared/clothes.hpp"
#include "coop-shared/dual_canes.hpp"

namespace open_sly_presence {
class Session {
    slycoop::avatar05469::VisualStage avatars_;
    slycoop::puppet05469::Stage puppet_;
    slycoop::heroobs05469::MixedRenderer heroes_;
    std::vector<SCENEGLOBSET> dualCaneEntries_;
    std::vector<SCENEGLOBSET> combinedEntries_;
    slycoop::motor05469::Runtime* motor_{};
    std::size_t renderMarkers(SW* world, std::array<slycoop::bridge::Marker,slycoop::state::max_players>& markers) const {
        std::optional<slycoop::state::PlayerId> self;
        std::size_t n=0;
        if(!motor_ || !(self=motor_->render_self())) return 0;
        n=motor_->peers(world,markers);
        if(n>markers.size()) return 0;
        std::array<bool,slycoop::state::max_players> seen{};
        std::size_t count=0;
        for(std::size_t i=0;i<n;++i) {
            const auto& m=markers[i];const unsigned id=unsigned(m.peer);
            if(id>=seen.size() || seen[id] || (self && m.peer==*self) ||
                !std::isfinite(m.pose.x) || !std::isfinite(m.pose.y) || !std::isfinite(m.pose.z) ||
                !std::isfinite(m.pose.yaw_radians)) continue;
            seen[id]=true;auto shown=m;const auto& off=slycoop::smooth::lag[id];shown.pose.x+=off[0];shown.pose.y+=off[1];shown.pose.z+=off[2];markers[count++]=shown;
        }
        return count;
    }
    int sampled_world_=-1;
    using Part=slycoop::custom05469::Part;
    using Appearance=slycoop::custom05469::Appearance;
    using Record=slycoop::custom05469::Record;
    struct SurfaceCache { const BMP* bmp{};const CLUT* clut{};int kind{}; };
    static constexpr std::size_t surface_cache_limit=64;
    std::vector<SurfaceCache> surface_cache_;
    SW* surface_world_{};
    const SCENE* surface_scene_{};
    const ALO* surface_root_{};
    static constexpr std::uint16_t bit(Part p){return slycoop::custom05469::bit(p);}
    static std::uint16_t kind_mask(int kind) noexcept {
        // Exactly the existing R13b texture layout, not new clothing assets.
        switch(kind){
        case 1:return bit(Part::jacket); // cane
        case 2:return bit(Part::pants);  // tail
        case 3:return bit(Part::skin)|bit(Part::headwear);
        case 4:return bit(Part::shirt)|bit(Part::boots)|bit(Part::gloves)|bit(Part::headwear)|bit(Part::skin)|bit(Part::belt);
        default:return 0;
        }
    }
    void clear_surface_proof(){
        surface_cache_.clear();surface_world_=nullptr;surface_scene_=nullptr;surface_root_=nullptr;
        if(motor_){motor_->set_local_surface_proof(0);motor_->set_local_dual_canes_proof(false);}
    }
    int texture_kind(const TEXSEL& tex){
        if(!tex.pbmp)return 0;
        const auto dx=tex.pbmp->dx,dy=tex.pbmp->dy;
        if(!((dx==128&&dy==64)||(dx==128&&dy==128)||(dx==256&&dy==128)))return 0;
        const auto cached=std::find_if(surface_cache_.begin(),surface_cache_.end(),[&](const auto& c){
            return c.bmp==tex.pbmp&&c.clut==tex.pclut;
        });
        if(cached!=surface_cache_.end())return cached->kind;
        if(surface_cache_.size()>=surface_cache_limit)return 0;
        // Only decode the user's locally loaded, bounded shader selection in memory,
        // never export assets or give received IDs to the renderer.
        std::vector<uint8_t> rgba;std::string error;int kind=0;
        if(FDecodeTexture(tex.pbmp,tex.pclut,rgba,error)&&rgba.size()==std::size_t(dx)*std::size_t(dy)*4u)
            kind=OpenAvatarClassifyLocalSurface(rgba,dx,dy);
        surface_cache_.push_back({tex.pbmp,tex.pclut,kind});return kind;
    }
    std::uint16_t local_surface_proof(SW* world,const SCENE& scene,const std::vector<ALO*>& alos,ALO* local){
        using slycoop::puppet05469::source_part_under;
        if(!world||g_transition.fPending||!local||!FBasicLive(local)||!local->fInWorld||local->fRemoved||local->Cid()!=S3CID(0x35)){
            surface_cache_.clear();surface_world_=nullptr;surface_scene_=nullptr;surface_root_=nullptr;return 0;
        }
        if(surface_world_!=world||surface_scene_!=&scene||surface_root_!=local){
            surface_cache_.clear();surface_world_=world;surface_scene_=&scene;surface_root_=local;
        }
        std::uint16_t mask=0;
        for(std::size_t si=0;si<scene.aglobset.size()&&si<alos.size();++si){
            const auto& e=scene.aglobset[si];const auto* a=alos[si];
            if(!a||e.oid!=a->oid||!e.pglobset||!source_part_under(alos[si],local))continue;
            for(std::size_t gi=0;gi<e.pglobset->aglob.size()&&gi<e.afVisible.size();++gi){
                const auto& g=e.pglobset->aglob[gi];
                if(!e.afVisible[gi]||g.fHidden||g.meshk!=MESHK_Strips||(!g.pgl&&(gi>=e.apglInst.size()||!e.apglInst[gi])))continue;
                for(const auto& sub:g.asubglob){
                    if(!sub.pshd||!sub.indexCount)continue;
                    for(const auto& pass:sub.pshd->apass)if(pass.fTextured){
                        const auto tex=TexselFromShd(sub.pshd,sub.psaa?sub.psaa->iframe:0,pass.itexPass);
                        mask|=kind_mask(texture_kind(tex));
                    }
                }
            }
        }
        if(mask)mask|=bit(Part::name_label); // accepted remote marker preference, not a local garment
        return mask;
    }
    static bool stock_sly(const Appearance& a) noexcept {
        return a.canonical()&&a.character==slycoop::custom05469::Character::sly&&a.outfit<=1u&&!a.emblem&&!a.mask;
    }
    static void pack_tints(const Appearance& a,std::uint16_t mask,uint32_t out[8]){
        for(unsigned i=0;i<8;++i){
            const auto& t=a.tint[i];
            out[i]=(stock_sly(a)&&(mask&(1u<<i))&&t.strength)?
                uint32_t(t.r)|(uint32_t(t.g)<<8)|(uint32_t(t.b)<<16)|(uint32_t(t.strength)<<24):0u;
        }
    }
    std::optional<Record> peer_record(slycoop::state::PlayerId peer)const{
        if(!motor_)return {};
        const auto* c=motor_->context();
        if(!c||!c->self||!c->world||peer>=c->peers.size()||peer==c->self.slot||!c->peers[peer])return {};
        const auto id=c->peers[peer].identity;
        if(id.slot!=peer||id.session!=c->self.session||id.world_epoch!=c->self.world_epoch)return {};
        auto record=motor_->peer_appearance_record(peer);
        if(!record||record->peer_generation!=id.generation||!record->revision||!stock_sly(record->appearance))return {};
        return record;
    }
    void apply_local_surface(const SCENE& scene,const std::vector<ALO*>& alos,ALO* local,int localSlot,std::uint16_t mask){
        if(!motor_||!local||!mask||!stock_sly(motor_->local_appearance()))return;
        uint32_t lt[8]{};pack_tints(motor_->local_appearance(),mask,lt);
        OpenAvatarSetSlotTints(localSlot,lt);
        for(std::size_t si=0;si<scene.aglobset.size()&&si<alos.size();++si){
            if(alos[si]&&scene.aglobset[si].oid==alos[si]->oid&&
               slycoop::puppet05469::source_part_under(alos[si],local))
                OpenAvatarBindOidSlot(scene.aglobset[si].oid,localSlot,alos[si]->oid);
        }
    }
    void wear_self(SW* world,const ALO* local,int slot){   // the shop's hat and glasses
        const auto w=slycoop::clothes::shown();if(w==slycoop::clothes::Worn{}||slycoop::looks::wanted)return;const glm::mat4* p=nullptr;
        for(const auto& x:local->axf)if(x&&x->tag==slycoop::clothes::head_point)p=&x->matWorld;
        if(p)slycoop::clothes::emit(world,dualCaneEntries_,slot,slycoop::looks::playing,w,*p);
    }
    void adorn_self(const ALO* local,const std::shared_ptr<GLOBSET>& cane,int slot){
        const auto me=slycoop::looks::own();if(!me.emblem&&!me.mask)return;const glm::mat4 *b=nullptr,*h=nullptr;
        for(const auto& x:local->axf)if(x&&(x->kind==6||x->kind==13)){if(x->tag==slycoop::adorn::hips)b=&x->matWorld;else if(x->tag==slycoop::adorn::head)h=&x->matWorld;}
        slycoop::adorn::emit(dualCaneEntries_,cane,slot,me,b,h);
    }
    static void paintSelf(const SCENE& scene,const std::vector<ALO*>& alos,SW* world,int slot){
        const auto me=slycoop::looks::own();CoopPaintStyle(slot,me.who,me.look);
        auto* local=world?dynamic_cast<ALO*>(PloPoCurrent(world)):nullptr;if(!local)return;
        if(const int g=IdefPcCharPuppet();g>=0){const auto& d=PcCharDef(g);if(auto* a=dynamic_cast<ALO*>(PloKeptFind(d.iwrec,d.oid)))local=a;}   // Carmelita over Sly
        for(std::size_t si=0;si<scene.aglobset.size()&&si<alos.size();++si)
            if(alos[si]&&scene.aglobset[si].oid==alos[si]->oid&&slycoop::puppet05469::source_part_under(alos[si],local))CoopPaintBind(scene.aglobset[si].oid,slot);
    }
public:
    explicit Session(slycoop::motor05469::Runtime* motor=nullptr):motor_(motor){}
    void step(SW* world){
        sampled_world_=-1;
        if(motor_&&world&&!g_transition.fPending&&g_transition.iwrecCur>=0)
            sampled_world_=g_transition.iwrecCur;
        else clear_surface_proof();
    }
    void puppetPrune(SW* world){puppet_.prune(world,motor_?motor_->context():nullptr);}
    void puppetRetireWorld(SW* old){heroes_.reset();clear_surface_proof();dualCaneEntries_.clear();combinedEntries_.clear();if(puppet_.enabled())puppet_.retire_world(old);}
    const slycoop::puppet05469::Roster& puppetRoster()const{return puppet_.roster();}
    void dumpSlyHandsOnce(SW* world,const SCENE& scene,const std::vector<ALO*>& alos){
        static bool s_dumped=false;
        if(s_dumped||!std::getenv("S2COOP_DUMP_SLY_HANDS")||!world)return;
        auto* local=dynamic_cast<ALO*>(PloPoCurrent(world));
        if(!local||local->axf.empty()||!local->axf[0])return;
        s_dumped=true;
        const glm::mat4 rootMat=local->axf[0]->matWorld;
        const glm::mat4 invRoot=glm::inverse(rootMat);
        std::fprintf(stderr,"[SLY-HAND] root oid=%d pos=(%.2f,%.2f,%.2f) axf=%zu\n",local->oid,
                     rootMat[3].x,rootMat[3].y,rootMat[3].z,local->axf.size());
        glm::vec3 canePos{0.0f};bool hasCane=false;
        for(std::size_t si=0;si<scene.aglobset.size()&&si<alos.size();++si){
            auto* a=alos[si];const auto& se=scene.aglobset[si];
            if(!a||!slycoop::puppet05469::source_part_under(a,local))continue;
            const int par=a->paloParent?a->paloParent->oid:-1;
            const std::size_t ng=se.pglobset?se.pglobset->aglob.size():0;
            const glm::mat4 amat=(!a->axf.empty()&&a->axf[0])?a->axf[0]->matWorld:glm::mat4(1.0f);
            const glm::mat4 rel=invRoot*amat;
            std::fprintf(stderr,"[SLY-PART-ALO] oid=%d parent=%d aglob=%zu axf=%zu relpos=(%.2f,%.2f,%.2f)\n",
                         a->oid,par,ng,a->axf.size(),rel[3].x,rel[3].y,rel[3].z);
            if(a->oid==317||a->oid==316){
                if(a->oid==317&&!a->axf.empty()&&a->axf[0]){canePos=glm::vec3(a->axf[0]->matWorld[3]);hasCane=true;}
                if(se.pglobset){
                    for(std::size_t gi=0;gi<se.pglobset->aglob.size();++gi){
                        const auto& g=se.pglobset->aglob[gi];
                        std::fprintf(stderr,"[SLY-CANE] oid=%d iglob=%zu owner=%d c=(%.2f,%.2f,%.2f) r=%.2f abone=%zu\n",
                                     a->oid,gi,g.oidOwner,g.posCenter.x,g.posCenter.y,g.posCenter.z,g.sRadius,g.abone.size());
                    }
                }
                for(std::size_t xi=0;xi<a->axf.size();++xi){
                    const auto* x=a->axf[xi].get();if(!x)continue;
                    const glm::mat4 xr=invRoot*x->matWorld;
                    std::fprintf(stderr,"[SLY-CANE-XF] oid=%d xi=%zu tag=%u kind=%u rel=(%.2f,%.2f,%.2f) rx=(%.2f,%.2f,%.2f) ry=(%.2f,%.2f,%.2f) rz=(%.2f,%.2f,%.2f)\n",
                                 a->oid,xi,unsigned(x->tag),unsigned(x->kind),xr[3].x,xr[3].y,xr[3].z,
                                 xr[0].x,xr[0].y,xr[0].z,xr[1].x,xr[1].y,xr[1].z,xr[2].x,xr[2].y,xr[2].z);
                }
            }
            if(a->oid==local->oid&&se.pglobset){
                for(int gi:{19,21,47,51,53,55}){
                    if(gi<int(se.pglobset->aglob.size())){
                        const auto& g=se.pglobset->aglob[gi];
                        std::fprintf(stderr,"[SLY-HAND-GLOB] iglob=%d owner=%d c=(%.2f,%.2f,%.2f) r=%.2f abone=%zu:",
                                     gi,g.oidOwner,g.posCenter.x,g.posCenter.y,g.posCenter.z,g.sRadius,g.abone.size());
                        for(std::size_t bi=0;bi<g.abone.size()&&bi<8;++bi)std::fprintf(stderr," (%d,%d)",g.abone[bi].oid,int(g.abone[bi].ibone));
                        std::fprintf(stderr,"\n");
                    }
                }
            }
        }
        for(std::size_t xi=0;xi<local->axf.size();++xi){
            const auto* x=local->axf[xi].get();if(!x)continue;
            const glm::mat4 xr=invRoot*x->matWorld;
            const float dc=hasCane?glm::length(glm::vec3(x->matWorld[3])-canePos):-1.0f;
            if(std::abs(xr[3].y)>10.0f||(dc>=0.0f&&dc<45.0f)||xi<16){
                std::fprintf(stderr,"[SLY-XF] xi=%zu tag=%u kind=%u rel=(%.2f,%.2f,%.2f) dCane=%.2f rx=(%.2f,%.2f,%.2f) ry=(%.2f,%.2f,%.2f) rz=(%.2f,%.2f,%.2f)\n",
                             xi,unsigned(x->tag),unsigned(x->kind),xr[3].x,xr[3].y,xr[3].z,dc,
                             xr[0].x,xr[0].y,xr[0].z,xr[1].x,xr[1].y,xr[1].z,xr[2].x,xr[2].y,xr[2].z);
            }
        }
        std::fflush(stderr);
    }
    void captureAvatars(SW* world,const SCENE& scene,const std::vector<ALO*>& alos) {
        dumpSlyHandsOnce(world,scene,alos);
        std::array<slycoop::bridge::Marker,slycoop::state::max_players> markers{};
        const auto count=renderMarkers(world,markers);
        const auto self=motor_?motor_->render_self():std::nullopt;
        auto* currentLocal=world?dynamic_cast<ALO*>(PloPoCurrent(world)):nullptr;
        const auto surface_mask=local_surface_proof(world,scene,alos,currentLocal);
        if(motor_){motor_->set_local_surface_proof(surface_mask);motor_->set_local_dual_canes_proof(false);}
        if(puppet_.enabled()) {
            using namespace slycoop::puppet05469;
            const auto* ctx=motor_?motor_->context():nullptr;
            if(ctx&&self&&motor_&&ctx->self&&ctx->self.slot==*self&&motor_->admitted()) {
                if(auto* local=dynamic_cast<ALO*>(PloPoCurrent(world))) {
                    if(const auto obs=slycoop::avatar05469::observe_local(local)) {
                        if(const auto act=slycoop::avatar05469::read_action(obs->animation);act&&act->hero==slycoop::avatar05469::Hero::sly) {
                            const slycoop::avatar05469::Root localRoot{PosLoWorld(local),obs->yaw};
                            std::vector<SourcePart> src;
                            for(std::size_t si=0;si<scene.aglobset.size()&&si<alos.size();++si) {
                                const auto& se=scene.aglobset[si];auto* sa=alos[si];
                                if(!source_part_under(sa,local)||!se.pglobset)continue;
                                if(std::none_of(src.begin(),src.end(),[&](const auto& q){return q.local==sa;}))src.push_back({sa,&se});
                            }
                            if(auto skel=capture_local_skeleton(local,localRoot,src)) {
                                (void)motor_->publish_local_skeleton(world,std::move(*skel));
                            }
                        }
                    }
                }
            }
            std::vector<VisualSample> samples;
            if(ctx&&self&&motor_&&ctx->self&&ctx->self.slot==*self) {
                const auto tick=motor_->visual_tick();
                for(std::size_t k=0;k<count&&tick;++k) {
                    const auto id=markers[k].peer;
                    if(id>=ctx->peers.size()||id==*self||OpenSharePeerHero(id)!=S3CID(0x35)||IdefPcCharPuppet()>=0)continue;
                    const auto raw=motor_->puppet_root(id);
                    if(!raw||raw->generation!=ctx->peers[id].identity.generation)continue;
                    const auto pose=slycoop::bridge::from_wire(raw->pose);
                    const auto action=pose?slycoop::avatar05469::read_action(pose->animation):std::nullopt;
                    if(!pose||!action||action->hero!=Hero::sly)continue;
                    VisualSample v;v.source=ctx->peers[id].identity;v.sample=raw->sample;v.host_tick=tick;
                    v.root={{float(pose->x),float(pose->y),float(pose->z)},float(pose->yaw_radians)};v.motion=action->motion;
                    v.skeleton=motor_->peer_skeleton(id);
                    const auto body=motor_->canonical_body(id);
                    const auto hostTick=motor_->host_tick();
                    if(*self==0&&body&&hostTick&&hostTick==tick) {
                        v.canonical=RootSample{hostTick,hostTick,body->foot.x,body->foot.y,body->foot.z+body->originHeight,
                                               body->yaw,body->originHeight,body->grounded,true};
                    }
                    // Exclusion is deliberately OFF until the independent native terrain query excludes its
                    // own candidate ALO. No native collision is armed via this source stage yet.
                    v.self_sweep_excluded=false;
                    samples.push_back(v);
                }
            }
            if(motor_)for(auto& v:heroes_.capture(world,scene,alos,*motor_)){
                std::erase_if(samples,[&](const auto& q){return q.source.slot==v.source.slot;});samples.push_back(std::move(v));
            }
            if(FCutsceneActive())samples.clear();   // a scene is played for its own actors: friends step out of the picture
            slycoop::smooth::show(samples);
            puppet_.update(world,scene,alos,ctx,samples);
            OpenAvatarClearCustom();
            dualCaneEntries_.clear();
            combinedEntries_.clear();
            auto emit_mini_cane=[&](const std::shared_ptr<GLOBSET>& gs,const glm::mat4& handMat,bool flipLeft,float localX,int synOid,int slot){
                if(!gs||gs->aglob.empty())return;
                SCENEGLOBSET e;
                e.oid=synOid;
                e.pglobset=gs;
                e.fTransform=true;
                const std::size_t ng=gs->aglob.size();
                e.amatGlob.resize(ng,glm::mat4(1.0f));
                e.aamatBone.resize(ng);
                e.afVisible.assign(ng,1);
                e.fBounds=true;
                glm::mat4 local(1.0f);
                const float sc=slycoop::dual::cane_size;
                const float sgn=flipLeft?-1.0f:1.0f;
                local[0]=glm::vec4(sgn*sc,0.0f,0.0f,0.0f);
                local[1]=glm::vec4(0.0f,sc,0.0f,0.0f);
                local[2]=glm::vec4(0.0f,0.0f,sgn*sc,0.0f);
                local[3]=glm::vec4(sgn*localX*sc,-12.87f,flipLeft?4.95f:-4.95f,1.0f);
                const glm::mat4 caneMat=handMat*local;
                e.posBounds=glm::vec3(caneMat[3]);
                e.sBoundsRadius=std::max(100.0f,gs->sRadius);
                e.sMRD=100000.0f;
                for(std::size_t k=0;k<ng;++k){
                    const auto& g=gs->aglob[k];
                    e.amatGlob[k]=caneMat*(g.fMatrix?g.dmat:glm::mat4(1.0f));
                }
                dualCaneEntries_.push_back(std::move(e));
                OpenAvatarBindOidSlot(synOid,slot,350);
            };
            std::shared_ptr<GLOBSET> cane316Gs,cane317Gs;
            const int localSlot=(self&&*self<8)?int(*self):8;
            bool localDual=false;
            if(motor_){
                const auto la=motor_->local_appearance();
                uint32_t lt[8]{};
                pack_tints(la,surface_mask,lt);
                OpenAvatarSetSlotTints(localSlot,lt);
                localDual=(stock_sly(la)&&la.outfit==1u);
            }
            if(auto* local=dynamic_cast<ALO*>(PloPoCurrent(world))){
                const auto obs=slycoop::avatar05469::observe_local(local);
                const auto act=obs?slycoop::avatar05469::read_action(obs->animation):std::nullopt;
                const bool isSly=act&&act->hero==slycoop::avatar05469::Hero::sly;
                for(std::size_t si=0;si<scene.aglobset.size()&&si<alos.size();++si){
                    if(!alos[si]||scene.aglobset[si].oid!=alos[si]->oid||!source_part_under(alos[si],local))continue;
                    if(alos[si]->oid==349&&scene.aglobset[si].pglobset)cane316Gs=scene.aglobset[si].pglobset;
                    if(alos[si]->oid==350&&scene.aglobset[si].pglobset)cane317Gs=scene.aglobset[si].pglobset;
                    OpenAvatarBindOidSlot(scene.aglobset[si].oid,localSlot,alos[si]->oid);
                }
                if(isSly)adorn_self(local,cane317Gs,localSlot);
                wear_self(world,local,localSlot);
                if(localDual&&isSly&&(cane316Gs||cane317Gs)){
                    glm::mat4 handR(1.0f),handL(1.0f);bool hasR=false,hasL=false;
                    for(std::size_t xi=0;xi<local->axf.size();++xi){
                        const auto* x=local->axf[xi].get();if(!x)continue;
                        if(!hasR&&((x->tag==36&&x->kind==12)||xi==34)){handR=x->matWorld;hasR=true;}
                        else if(!hasL&&((x->tag==37&&x->kind==12)||xi==29)){handL=x->matWorld;hasL=true;}
                    }
                    if(hasR&&hasL){
                        OpenAvatarHideOid(349);
                        OpenAvatarHideOid(350);
                        const int baseOid=0x7F000000+localSlot*4;
                        if(slycoop::dual::canes(dualCaneEntries_,handR,handL,baseOid))OpenAvatarBindOidSlot(baseOid,localSlot,350);
                        else{
                        if(cane316Gs){emit_mini_cane(cane316Gs,handR,false,-22.03f,baseOid+0,localSlot);emit_mini_cane(cane316Gs,handL,true,-22.03f,baseOid+1,localSlot);}
                        if(cane317Gs){emit_mini_cane(cane317Gs,handR,false,52.56f,baseOid+2,localSlot);emit_mini_cane(cane317Gs,handL,true,52.56f,baseOid+3,localSlot);}}
                        if(motor_)motor_->set_local_dual_canes_proof(true);
                    }
                }
            }
            if(ctx&&self&&ctx->self&&motor_&&ctx->self.slot==*self){
                for(std::size_t pi=0;pi<ctx->peers.size()&&pi<8;++pi){
                    if(pi==*self||!ctx->peers[pi])continue;
                    if(const auto rec=peer_record(static_cast<slycoop::state::PlayerId>(pi))){
                        const auto& pa=rec->appearance;
                        uint32_t pt[8]{};
                        pack_tints(pa,slycoop::custom05469::all_parts,pt);
                        OpenAvatarSetSlotTints(int(pi),pt);
                        const auto id=slycoop::puppet05469::Identity::from_bus(ctx->peers[pi].identity);
                        if(const auto* np=puppet_.roster().find(world,id);np&&np->handle(world,id)){
                            std::vector<std::pair<OID,OID>> oids;
                            np->collect_part_oids(oids);
                            for(const auto& [ownOid,srcOid]:oids)if(srcOid>=0&&std::any_of(puppet_.entries().begin(),puppet_.entries().end(),
                                [&](const auto& e){return e.oid==ownOid;}))OpenAvatarBindOidSlot(ownOid,int(pi),srcOid);
                            if(const auto& f=slycoop::looks::friends[pi];f.who==slycoop::paint::Who::sly&&(f.emblem||f.mask)){glm::mat4 b,h;const bool hb=np->joint(slycoop::adorn::hips,b),hh=np->joint(slycoop::adorn::head,h);slycoop::adorn::emit(dualCaneEntries_,cane317Gs,int(pi),f,hb?&b:nullptr,hh?&h:nullptr);}
                            if(pa.outfit==1u&&(cane316Gs||cane317Gs)){
                                glm::mat4 pHandR(1.0f),pHandL(1.0f);
                                if(np->hand_transforms(pHandR,pHandL)){
                                    for(const auto& [ownOid,srcOid]:oids)if(srcOid==349||srcOid==350)OpenAvatarHideOid(ownOid);
                                    const int baseOid=0x7F000000+int(pi)*4;
                                    if(slycoop::dual::canes(dualCaneEntries_,pHandR,pHandL,baseOid))OpenAvatarBindOidSlot(baseOid,int(pi),350);
                                    else{
                                    if(cane316Gs){emit_mini_cane(cane316Gs,pHandR,false,-22.03f,baseOid+0,int(pi));emit_mini_cane(cane316Gs,pHandL,true,-22.03f,baseOid+1,int(pi));}
                                    if(cane317Gs){emit_mini_cane(cane317Gs,pHandR,false,52.56f,baseOid+2,int(pi));emit_mini_cane(cane317Gs,pHandL,true,52.56f,baseOid+3,int(pi));}}
                                }
                            }
                        }
                    }
                }
            }
            // Every friend in the colours they chose, whoever they play.
            if(ctx&&self)for(std::size_t pi=0;pi<ctx->peers.size()&&pi<8;++pi){
                if(pi==*self||!ctx->peers[pi])continue;const auto& f=slycoop::looks::friends[pi];CoopPaintStyle(int(pi),f.who,f.look);
                const auto id=slycoop::puppet05469::Identity::from_bus(ctx->peers[pi].identity);
                if(const auto* np=puppet_.roster().find(world,id)){std::vector<std::pair<OID,OID>> oids;np->collect_part_oids(oids);for(const auto& [ownOid,srcOid]:oids)CoopPaintBind(ownOid,int(pi));
                    if(const auto& w=slycoop::clothes::friends[pi];w!=slycoop::clothes::Worn{}&&np->handle(world,id)){glm::mat4 h;if(np->joint(slycoop::clothes::head_point,h,true))slycoop::clothes::emit(world,dualCaneEntries_,int(pi),f.who,w,h);}}
            }
            paintSelf(scene,alos,world,localSlot);
            for(const auto& e:puppet_.entries())combinedEntries_.push_back(e);
            for(const auto& e:dualCaneEntries_)combinedEntries_.push_back(e);slycoop::things::draw(world,slycoop::bus05469::steady_ms(),combinedEntries_);slycoop::build::draw(world,combinedEntries_);
            return;
        }
        OpenAvatarClearCustom();
        dualCaneEntries_.clear();
        combinedEntries_.clear();
        {
            const int localSlot=(self&&*self<8)?int(*self):8;
            bool localDual=false;
            if(motor_){
                uint32_t lt[8]{};
                const auto a=motor_->local_appearance();
                pack_tints(a,surface_mask,lt);
                OpenAvatarSetSlotTints(localSlot,lt);
                localDual=(stock_sly(a)&&a.outfit==1u);
            }
            std::shared_ptr<GLOBSET> cane316Gs,cane317Gs;
            if(auto* local=dynamic_cast<ALO*>(PloPoCurrent(world))){
                const auto obs=slycoop::avatar05469::observe_local(local);
                const auto act=obs?slycoop::avatar05469::read_action(obs->animation):std::nullopt;
                const bool isSly=act&&act->hero==slycoop::avatar05469::Hero::sly;
                for(std::size_t si=0;si<scene.aglobset.size()&&si<alos.size();++si){
                    if(!alos[si]||scene.aglobset[si].oid!=alos[si]->oid||!slycoop::puppet05469::source_part_under(alos[si],local))continue;
                    if(alos[si]->oid==349&&scene.aglobset[si].pglobset)cane316Gs=scene.aglobset[si].pglobset;
                    if(alos[si]->oid==350&&scene.aglobset[si].pglobset)cane317Gs=scene.aglobset[si].pglobset;
                    OpenAvatarBindOidSlot(scene.aglobset[si].oid,localSlot,alos[si]->oid);
                }
                if(isSly)adorn_self(local,cane317Gs,localSlot);
                wear_self(world,local,localSlot);
                if(localDual&&isSly&&(cane316Gs||cane317Gs)){
                    glm::mat4 handR(1.0f),handL(1.0f);bool hasR=false,hasL=false;
                    for(std::size_t xi=0;xi<local->axf.size();++xi){
                        const auto* x=local->axf[xi].get();if(!x)continue;
                        if(!hasR&&((x->tag==36&&x->kind==12)||xi==34)){handR=x->matWorld;hasR=true;}
                        else if(!hasL&&((x->tag==37&&x->kind==12)||xi==29)){handL=x->matWorld;hasL=true;}
                    }
                    if(hasR&&hasL){
                        OpenAvatarHideOid(349);
                        OpenAvatarHideOid(350);
                        auto emit_off=[&](const std::shared_ptr<GLOBSET>& gs,const glm::mat4& handMat,bool flipLeft,float localX,int synOid){
                            if(!gs||gs->aglob.empty())return;
                            SCENEGLOBSET e;e.oid=synOid;e.pglobset=gs;e.fTransform=true;
                            const std::size_t ng=gs->aglob.size();
                            e.amatGlob.resize(ng,glm::mat4(1.0f));e.aamatBone.resize(ng);e.afVisible.assign(ng,1);e.fBounds=true;
                            glm::mat4 lc(1.0f);const float sc=slycoop::dual::cane_size,sgn=flipLeft?-1.0f:1.0f;
                            lc[0]=glm::vec4(sgn*sc,0.0f,0.0f,0.0f);lc[1]=glm::vec4(0.0f,sc,0.0f,0.0f);lc[2]=glm::vec4(0.0f,0.0f,sgn*sc,0.0f);
                            lc[3]=glm::vec4(sgn*localX*sc,-12.87f,flipLeft?4.95f:-4.95f,1.0f);
                            const glm::mat4 cm=handMat*lc;e.posBounds=glm::vec3(cm[3]);e.sBoundsRadius=std::max(100.0f,gs->sRadius);e.sMRD=100000.0f;
                            for(std::size_t k=0;k<ng;++k){const auto& g=gs->aglob[k];e.amatGlob[k]=cm*(g.fMatrix?g.dmat:glm::mat4(1.0f));}
                            dualCaneEntries_.push_back(std::move(e));OpenAvatarBindOidSlot(synOid,localSlot,350);
                        };
                        const int baseOid=0x7F000000+localSlot*4;
                        if(slycoop::dual::canes(dualCaneEntries_,handR,handL,baseOid))OpenAvatarBindOidSlot(baseOid,localSlot,350);
                        else{
                        if(cane316Gs){emit_off(cane316Gs,handR,false,-22.03f,baseOid+0);emit_off(cane316Gs,handL,true,-22.03f,baseOid+1);}
                        if(cane317Gs){emit_off(cane317Gs,handR,false,52.56f,baseOid+2);emit_off(cane317Gs,handL,true,52.56f,baseOid+3);}}
                        if(motor_)motor_->set_local_dual_canes_proof(true);
                    }
                }
            }
            paintSelf(scene,alos,world,localSlot);
            for(const auto& e:dualCaneEntries_)combinedEntries_.push_back(e);slycoop::things::draw(world,slycoop::bus05469::steady_ms(),combinedEntries_);slycoop::build::draw(world,combinedEntries_);
        }
        avatars_.update(world,scene,alos,markers,count,self?unsigned(*self):255u);
    }
    void renderAvatars(const SCENE& scene, const CAMERA& cam, const RENDEROPTS& opts, bool allow) {
        if(allow&&(puppet_.enabled()||!combinedEntries_.empty())) {
            const auto& entries=combinedEntries_;
            struct Draw {explicit Draw(const std::vector<SCENEGLOBSET>& s){OpenAvatarSetEntries(s.empty()?nullptr:&s);}~Draw(){OpenAvatarSetEntries(nullptr);}} draw(entries);
            RenderScene(scene,cam,opts);return;
        }
        if (allow) {
            slycoop::avatar05469::VisualStage::ScopedDraw draw(avatars_);
            RenderScene(scene,cam,opts);
        } else RenderScene(scene,cam,opts);
    }
    void draw(const CAMERA& view,int width,int height) {
        if(!motor_ || sampled_world_<0 || g_transition.fPending || sampled_world_!=g_transition.iwrecCur ||
           width<1 || height<1 || g_display.uiScale.x<=0 || g_display.uiScale.y<=0) return;
        const auto cnr=motor_->cnr_snapshot();
        const bool showCnr=cnr.phase!=slycoop::cnr05469::Phase::lobby;
        std::array<slycoop::bridge::Marker,slycoop::state::max_players> markers{};
        const auto count=FCutsceneActive()?std::size_t(0):renderMarkers(g_psw,markers);
        if(!count && !showCnr) return;
        const auto shape=ProjectionForDisplay(glm::radians(view.fovY));
        CAMERA picture=view;
        picture.fovY=glm::degrees(shape.radFovY);
        const auto project=picture.MatWorldToClip(shape.rAspect);
        static const glm::vec4 colours[]={{72,220,255,128},{255,177,71,128},{143,244,105,128},{214,133,255,128},
                                          {255,111,137,128},{105,175,255,128},{238,235,111,128},{111,235,204,128}};
        static constexpr unsigned digits[]={0x2c97,0x73e7,0x73cf,0x5bc9,0x79cf,0x79ef,0x7249,0x7bef};
        bool started=false;
        for(std::size_t k=0;k<count;++k) {
            const auto& m=markers[k];
            const bool lockedOn=slycoop::fight::locked==int(m.peer);
            if(!slycoop::body::name_tags&&!lockedOn)continue;
            // In a fight nobody can be spotted through a wall by their marker.
            if(slycoop::fight::pvp&&slycoop::share::Runtime::clear_way(view.pos,glm::vec3(float(m.pose.x),float(m.pose.y),float(m.pose.z)+60.f))<1.f)continue;
            const auto clip=project*glm::vec4(float(m.pose.x),float(m.pose.y),float(m.pose.z+110.0),1.0f);
            if(!(clip.w>0 && clip.z>=0 && clip.z<=clip.w && std::abs(clip.x)<=clip.w && std::abs(clip.y)<=clip.w)) continue;
            const float x=320.0f*(1.0f+(clip.x/clip.w-g_display.uiOffset.x)/g_display.uiScale.x);
            const float y=224.0f*(1.0f-(clip.y/clip.w-g_display.uiOffset.y)/g_display.uiScale.y);
            glm::vec4 col=colours[m.peer];
            if(showCnr&&m.peer<slycoop::cnr05469::max_players){
                const auto& cm=cnr.members[m.peer];
                if(cm.jailed)col={155,155,165,128};
                else if(cm.team==slycoop::cnr05469::Team::cops)col={70,175,255,128};
                else if(cm.team==slycoop::cnr05469::Team::robbers)col={255,135,40,128};
            }else if(const auto rec=peer_record(m.peer)){
                const auto& nt=rec->appearance.tint[static_cast<unsigned>(slycoop::custom05469::Part::name_label)];
                if(nt.strength)col={float(nt.r),float(nt.g),float(nt.b),128.0f};
            }
            if(m.peer<8)if(const auto& nt=slycoop::looks::friends[m.peer].name;nt.strength&&!showCnr)col={float(nt.r),float(nt.g),float(nt.b),128.0f};
            if(!started){g_hud.Begin();started=true;}
            const auto* nameFont=PfontHud();const bool named=nameFont&&m.peer<8&&!slycoop::chat::room.names[m.peer].empty();
            if(named){   // the friend's name, smaller the further away they are
                const float far=std::clamp(900.0f/std::max(float(clip.w),1.0f),0.55f,1.25f);glm::vec4 ink=col;ink.w=0.0f;
                g_hud.DrawTextBox(*nameFont,nullptr,slycoop::chat::room.names[m.peer],x-520.0f,(y-8.0f-13.0f*far-224.0f)*1.1f,13.0f*far,1.0f,1.0f,400.0f,0.0f,1,0,ink,{1,1,1,1},{0,0,0,0},16765200.0f,false);
            }else g_hud.FillScreenRect(x-5.0f,y-9.0f,x+5.0f,y+2.0f,{8,12,20,115});
            const glm::vec2 tip[]={{x-4.0f,y+1.0f},{x+4.0f,y+1.0f},{x,y+5.0f}};
            g_hud.FillScreenTris(tip,3,col);
            if(lockedOn){const glm::vec4 red{255,46,40,128};for(float s:{-1.f,1.f}){const glm::vec2 t[]={{x+s*18.f,y-10.f},{x+s*18.f,y+4.f},{x+s*9.f,y-3.f}};g_hud.FillScreenTris(t,3,red);}}
            const unsigned bits=named?0u:digits[m.peer];
            for(int r=0;r<5;++r) for(int c=0;c<3;++c) if((bits>>(14-3*r-c))&1U) {
                const float px=x-2.7f+1.8f*c, py=y-8.0f+1.8f*r;
                g_hud.FillScreenRect(px,py,px+1.8f,py+1.8f,col);
            }
        }
        if(showCnr){
            if(const auto* font=PfontHud()){
                if(!started){g_hud.Begin();started=true;}
                g_hud.FillScreenRect(185.0f,8.0f,455.0f,48.0f,{6,10,18,118},16765000.f/16777216.f-.0001f);
                g_hud.FillScreenRect(185.0f,8.0f,455.0f,10.5f,{48,140,220,128},16765000.f/16777216.f-.00005f);
                const unsigned secs=(cnr.phase==slycoop::cnr05469::Phase::countdown?cnr.countdown_left:cnr.round_left)/slycoop::cnr05469::ticks_per_second;
                const char* pname=cnr.phase==slycoop::cnr05469::Phase::countdown?"COUNTDOWN":
                    cnr.phase==slycoop::cnr05469::Phase::active?"COPS AND ROBBERS":
                    cnr.phase==slycoop::cnr05469::Phase::intermission?"ROUND OVER":
                    cnr.phase==slycoop::cnr05469::Phase::finished?"MATCH OVER":"ABORTED";
                char line1[64]{};
                std::snprintf(line1,sizeof(line1),"%s  %u:%02u",pname,secs/60u,secs%60u);
                g_hud.DrawTextBox(*font,nullptr,line1,196.0f-320.0f,(14.0f-224.0f)*1.1f,14.0f,1.0f,1.0f,
                    0.0f,0.0f,0,0,{110,126,128,0},{1,1,1,1},{0,0,0,0},16765200.0f,false);
                std::string role="SPECTATOR";
                if(const auto self=motor_->render_self();self&&*self<slycoop::cnr05469::max_players){
                    const auto& me=cnr.members[*self];
                    if(me.team==slycoop::cnr05469::Team::cops)role="(police)";
                    else if(me.team==slycoop::cnr05469::Team::robbers)role=me.jailed?"(in jail)":"";
                }
                char line2[80]{};
                std::snprintf(line2,sizeof(line2),"POLICE %u - %u ROBBERS   %s",unsigned(cnr.cops_score),unsigned(cnr.robbers_score),role.c_str());
                g_hud.DrawTextBox(*font,nullptr,line2,196.0f-320.0f,(30.0f-224.0f)*1.1f,13.0f,1.0f,1.0f,
                    0.0f,0.0f,0,0,{128,112,72,0},{1,1,1,1},{0,0,0,0},16765200.0f,false);
            }
        }
        if(started) g_hud.Flush(width,height);
    }
};
} // namespace open_sly_presence
