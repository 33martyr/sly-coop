// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Independent read-only job graph catalogue + bounded Satellite Sabotage proof.
// Uses the ONE SessionBus roster. No arbitrary peer-native OIDs/commands are executed.
#include "../session-bus-v05469/session_bus.hpp"
#include "qa_flags.hpp"
#include "../lifecycle-v05469/bus_lifecycle.hpp"
#include "../mission-sync-v05469/mission.hpp"
#include <algorithm>
#include <optional>
#include <span>
#include <vector>

namespace slycoop::jobs12 {
namespace bus=slycoop::bus05469;namespace life=slycoop::life05469;namespace sat=slycoop::mission05469;
using U32=std::uint32_t;using U64=std::uint64_t;using Bytes=std::vector<std::uint8_t>;
inline constexpr unsigned max_tasks=512;
struct Row{
    U32 id{};std::uint8_t state{}; // native -1..3 encoded 0..4, descriptive only
    bool operator==(const Row&)const=default;
};
struct Graph{
    U32 job{},task{},checkpoint{},episode{};U64 fingerprint{},baseline{};
    std::uint8_t dishes=255;bool complete{};
    std::vector<Row> rows;
    bool operator==(const Graph&)const=default;
};
struct Frame{
    life::Scope scope{};U32 mission_epoch{};U64 revision{};
    life::Stage phase{life::Stage::lobby};std::uint8_t paused{};
    Graph graph; bool mutation{}; // Explicit host QA opt-in for this wire scope.
    bool operator==(const Frame&)const=default;
};
inline bool valid_graph(const Graph& g){
    if(g.rows.size()>max_tasks)return false;
    if(g.dishes!=255&&(g.dishes>3||g.job!=1760||!g.baseline||!g.fingerprint||g.rows.empty()||(g.complete&&g.dishes!=3)))return false;
    if(!g.job)return !g.task&&!g.checkpoint&&!g.fingerprint&&!g.baseline&&g.rows.empty()&&g.dishes==255&&!g.complete;
    U32 prev=0;bool gotTask=!g.task,gotChk=!g.checkpoint;
    for(const auto& r:g.rows){if(r.id<=prev||r.state>4)return false;prev=r.id;gotTask|=r.id==g.task;gotChk|=r.id==g.checkpoint;}
    if(!g.rows.empty()&&(!g.fingerprint||!gotTask||!gotChk))return false;
    return !g.rows.empty()||(!g.fingerprint&&!g.baseline&&!g.task&&!g.checkpoint&&g.dishes==255);
}
inline bool valid(const Frame& f){
    if(!life::valid(f.scope)||!f.mission_epoch||!f.revision||(f.paused&~std::uint8_t(life::transition|life::cutscene|life::hard_ui))||!valid_graph(f.graph))return false;
    if(f.mutation&&(f.scope.world!=3||f.graph.job!=1760||f.graph.dishes==255))return false;
    switch(f.phase){case life::Stage::free_roam:return !f.graph.job;case life::Stage::job:case life::Stage::completed:case life::Stage::abandoned:case life::Stage::restarting:return f.graph.job!=0;default:return false;}
}
inline bool family(std::span<const std::uint8_t> v){return v.size()>=4&&v[0]=='M'&&v[1]=='J'&&v[2]=='B'&&v[3]=='2';}
inline void put(Bytes& b,U64 n,unsigned k){while(k)b.push_back(static_cast<std::uint8_t>(n>>(8*(--k))));}
inline Bytes encode(const Frame& f){
    if(!valid(f))return {};
    Bytes b{'M','J','B','2',1};
    put(b,f.scope.session,8);put(b,f.scope.world,4);put(b,f.scope.world_epoch,4);put(b,f.mission_epoch,4);put(b,f.revision,8);put(b,static_cast<std::uint8_t>(f.phase),1);put(b,f.paused,1);put(b,f.mutation,1);
    put(b,f.graph.job,4);put(b,f.graph.task,4);put(b,f.graph.checkpoint,4);put(b,f.graph.episode,4);put(b,f.graph.fingerprint,8);put(b,f.graph.baseline,8);put(b,f.graph.dishes,1);put(b,f.graph.complete,1);put(b,f.graph.rows.size(),2);
    for(const auto& r:f.graph.rows){put(b,r.id,4);put(b,r.state,1);}return b;
}
inline constexpr unsigned frame_header=72;
inline std::optional<Frame> decode_frame(std::span<const std::uint8_t> b){
    if(!family(b)||b.size()<frame_header||b.size()>frame_header+5*max_tasks||b[4]!=1)return {};
    unsigned at=5;auto take=[&](unsigned k){U64 n=0;while(k--)n=(n<<8)|b[at++];return n;};
    auto u32=[&](){return static_cast<U32>(take(4));};auto u8=[&](){return static_cast<std::uint8_t>(take(1));};
    Frame f{};f.scope={take(8),u32(),u32()};f.mission_epoch=u32();f.revision=take(8);f.phase=static_cast<life::Stage>(u8());f.paused=u8();const auto mode=u8();if(mode>1)return {};f.mutation=mode!=0;
    f.graph.job=u32();f.graph.task=u32();f.graph.checkpoint=u32();f.graph.episode=u32();f.graph.fingerprint=take(8);f.graph.baseline=take(8);f.graph.dishes=u8();auto complete=u8();if(complete>1)return {};f.graph.complete=complete;auto n=take(2);
    if(n>max_tasks||b.size()!=at+5*n)return {};
    for(unsigned i=0;i<n;++i)f.graph.rows.push_back({u32(),u8()});
    return valid(f)?std::optional<Frame>(std::move(f)):std::nullopt;
}
struct Claim{U32 mission_epoch{};U64 revision{},fingerprint{},baseline{};std::uint8_t next{};};
inline bool valid(Claim c){return c.mission_epoch&&c.revision&&c.fingerprint&&c.baseline&&c.next>=1&&c.next<=3;}
inline Bytes encode(Claim c){if(!valid(c))return {};Bytes b{'M','J','B','2',2};put(b,c.mission_epoch,4);put(b,c.revision,8);put(b,c.fingerprint,8);put(b,c.baseline,8);put(b,c.next,1);return b;}
inline std::optional<Claim> decode_claim(std::span<const std::uint8_t> b){
    if(!family(b)||b.size()!=34||b[4]!=2)return {};
    unsigned at=5;auto t=[&](unsigned k){U64 n=0;while(k--)n=(n<<8)|b[at++];return n;};Claim c{static_cast<U32>(t(4)),t(8),t(8),t(8),static_cast<std::uint8_t>(t(1))};return valid(c)?std::optional<Claim>(c):std::nullopt;
}
inline bool trusted_source(const bus::SessionContext& c,const bus::Message& m){
    const auto i=m.from.slot;return c.self&&c.world&&c.world==m.world&&i<bus::slots&&c.peers[i]&&m.from==c.peers[i].identity&&
      (c.peers[i].capabilities&bus::mission)&&m.from.session==c.self.session&&m.from.world_epoch==c.self.world_epoch&&m.channel==bus::Channel::mission&&m.sequence;
}
class HostBook{
    U64 rev_{}; std::optional<Frame> latest_;bool issued_{};
public:
    bool update(const life::View& v,Graph g,bool mutation_qa=false){
        if(!life::valid(v.scope))return false;
        // Publication of generic job metadata never authorizes gameplay changes.
        const bool allow=mutation_qa&&v.scope.world==3&&g.job==1760&&g.dishes!=255;
        Frame n{v.scope,v.mission_epoch,rev_?rev_:1,v.stage,v.paused,std::move(g),allow};
        if(!valid(n)){latest_.reset();issued_=false;return false;}
        if(latest_&&*latest_==n)return false;
        if(rev_==UINT64_MAX){latest_.reset();return false;}
        n.revision=++rev_;latest_=std::move(n);issued_=false;return true;
    }
    const std::optional<Frame>& latest()const{return latest_;}
    void suspend(){latest_.reset();issued_=false;}
    // Host-native canonical motor AND fresh observational native actor root
    // must independently be near the locally resolved authored interaction point.
    // The guest message never supplies a transform, task OID or script.
    bool authorize(const bus::SessionContext& c,const bus::Message& m,const sat::Sample& local,const std::optional<sat::Point>& anchor,const std::optional<sat::Point>& canonical,const std::optional<sat::Point>& observed){
        auto q=decode_claim(m.data);
        if(issued_||!latest_||!q||!trusted_source(c,m)||m.from.slot==0||latest_->scope!=life::scope_of(c))return false;
        const auto& f=*latest_;
        if(!f.mutation||f.phase!=life::Stage::job||f.paused||f.graph.job!=1760||f.scope.world!=3||f.graph.dishes==255||
            q->mission_epoch!=f.mission_epoch||q->revision!=f.revision||q->fingerprint!=f.graph.fingerprint||q->baseline!=f.graph.baseline||
            local.baseline!=q->baseline||local.stage!=f.graph.dishes||local.done||q->next!=f.graph.dishes+1||
            !anchor||!canonical||!observed||!sat::near(*canonical,*anchor)||!sat::near(*observed,*anchor)||!sat::near(*canonical,*observed))return false;
        issued_=true;return true; // actual native success must be re-observed before broadcast, no immediate increment
    }
    void rejected_native(){issued_=false;} // failed checked call may retry with fresh proof
};
class GuestBook{
    life::Scope scope_{};U64 rev_{};U32 epoch_{};bool local_ready_{};std::optional<Frame> head_,last_;
public:
    bool align(life::Scope c,U32 observed_world,bool native_ready){
        if(!life::valid(c)||c.world!=observed_world||!native_ready){local_ready_=false;head_.reset();return false;}
        if(life::valid(scope_)&&scope_.session==c.session&&(c.world_epoch<scope_.world_epoch||(c.world_epoch==scope_.world_epoch&&scope_.world!=c.world)))return false;
        if(c!=scope_){scope_=c;head_.reset();last_.reset();rev_=epoch_=0;}local_ready_=true;return true;
    }
    void reset(){*this=GuestBook{};}
    bool receive(const bus::SessionContext& c,const bus::Message& m){
        auto f=decode_frame(m.data);
        if(!local_ready_||!f||!trusted_source(c,m)||m.from.slot!=0||f->scope!=scope_||scope_!=life::scope_of(c)||f->revision<rev_||f->mission_epoch<epoch_)return false;
        if(f->revision==rev_){if(!last_||*f!=*last_)return false;head_=*f;return true;}
        rev_=f->revision;epoch_=f->mission_epoch;last_=*f;head_=std::move(f);return true;
    }
    const std::optional<Frame>& latest()const{return head_;}
    bool exact_satellite(const Graph& native,const sat::Sample& local)const{
        return head_&&head_->mutation&&head_->phase==life::Stage::job&&!head_->paused&&scope_.world==3&&head_->graph.job==1760&&native.job==1760&&head_->graph.dishes!=255&&native.fingerprint==head_->graph.fingerprint&&local.baseline==head_->graph.baseline&&!local.done;
    }
    std::optional<std::uint8_t> catchup(const Graph& native,const sat::Sample& local)const{
        if(!exact_satellite(native,local)||local.stage>=head_->graph.dishes)return {};
        return static_cast<std::uint8_t>(local.stage+1);
    }
    Bytes claim(const Graph& native,const sat::Sample& local)const{
        if(!exact_satellite(native,local)||local.stage!=head_->graph.dishes+1||local.stage>3)return {};
        return encode(Claim{head_->mission_epoch,head_->revision,head_->graph.fingerprint,head_->graph.baseline,local.stage});
    }
};
}

