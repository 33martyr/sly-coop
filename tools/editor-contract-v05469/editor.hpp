#pragma once
// Original bounded editor/layout state contract. Props are separate from
// authored native OIDs; actual engine geometry, placement, asset loading,
// persistent storage, UI, serialization and transport are adapter work.
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

namespace slycoop::editor05469 {
using U8=std::uint8_t;using U16=std::uint16_t;using U32=std::uint32_t;using U64=std::uint64_t;
inline constexpr unsigned peers=8,max_props=256,max_portal_slots=64;
inline constexpr U16 min_scale=200,max_scale=5000,min_bounce=250,max_bounce=4000;
struct Scope {
    U64 session{};U32 world{},epoch{};
    constexpr bool valid()const noexcept{return session&&world&&epoch;}
    constexpr bool operator==(const Scope&)const noexcept=default;
};
struct PeerRef {
    U8 slot{255};U32 generation{};
    constexpr bool operator==(const PeerRef&)const noexcept=default;
};
struct Vec3 {
    std::int32_t x{},y{},z{};
    constexpr bool operator==(const Vec3&)const noexcept=default;
};
struct Bounds {
    Vec3 min{},max{};
    constexpr bool valid()const noexcept{return min.x<max.x&&min.y<max.y&&min.z<max.z;}
    constexpr bool contains(Vec3 p)const noexcept{
        return valid()&&p.x>=min.x&&p.x<=max.x&&p.y>=min.y&&p.y<=max.y&&p.z>=min.z&&p.z<=max.z;
    }
};
enum class Kind:U8 {prop=1,platform,light,portal};
struct Asset {
    U16 id{};Kind kind{};U32 local_key{};bool scaling{},bounce{},tint{};
};
struct Light {
    U8 r{},g{},b{},strength{};
    constexpr bool valid()const noexcept{return strength||!(r||g||b);}
    constexpr bool operator==(const Light&)const noexcept=default;
};
struct PropSpec {
    U16 asset{};Vec3 position{};U16 yaw{};
    U16 scale{1000},bounce{1000};Light light{};
    U8 portal_slot{}; // 1..64, pairs 1↔2,3↔4,... ; zero for non-portals
    constexpr bool operator==(const PropSpec&)const noexcept=default;
};
constexpr bool valid_kind(Kind k)noexcept{
    return k==Kind::prop||k==Kind::platform||k==Kind::light||k==Kind::portal;
}
class Catalog {
    std::span<const Asset> assets_;
public:
    // Only installed/authorized local asset table; identical logical asset
    // IDs and property semantics negotiated between session peers later.
    explicit Catalog(std::span<const Asset> a):assets_(a){}
    const Asset* find(U16 id)const noexcept{
        if(!id)return nullptr;
        const Asset* match=nullptr;
        for(auto& a:assets_)if(a.id==id){if(match)return nullptr;match=&a;}
        if(!match||!match->local_key||!valid_kind(match->kind)||
           (match->bounce&&match->kind!=Kind::platform)||(match->tint&&match->kind!=Kind::light))return nullptr;
        return match;
    }
    bool valid(const PropSpec& p,const Bounds& b)const noexcept{
        const auto* a=find(p.asset);
        if(!a||!b.contains(p.position)||p.scale<min_scale||p.scale>max_scale||
           p.bounce<min_bounce||p.bounce>max_bounce||!p.light.valid())return false;
        if(!a->scaling&&p.scale!=1000)return false;
        if(!a->bounce&&p.bounce!=1000)return false;
        if(!a->tint&&p.light.strength)return false;
        return a->kind==Kind::portal? p.portal_slot>0&&p.portal_slot<=max_portal_slots : p.portal_slot==0;
    }
};
struct Prop {
    U32 id{},version{};PropSpec spec{};
    constexpr bool operator==(const Prop&)const noexcept=default;
};
struct Snapshot {
    Scope scope{};U64 revision{};
    unsigned count{};
    // Only the first count elements are active; dense and ascending by
    // independent host-generated ID. Never interpreted as native OIDs.
    std::array<Prop,max_props> objects{};
};
inline bool valid_snapshot(const Snapshot& s,const Catalog& catalog,const Bounds& bounds)noexcept{
    if(!s.scope.valid()||!s.revision||s.count>max_props||!bounds.valid())return false;
    std::array<bool,max_portal_slots+1> used{};
    U32 prior=0;
    for(unsigned i=0;i<s.count;i++){
        const auto& p=s.objects[i];
        if(!p.id||p.id<=prior||!p.version||!catalog.valid(p.spec,bounds))return false;
        prior=p.id;
        if(p.spec.portal_slot){if(used[p.spec.portal_slot]) return false;used[p.spec.portal_slot]=true;}
    }
    for(unsigned i=s.count;i<max_props;i++)if(s.objects[i]!=Prop{})return false;
    return true;
}
enum class Action:U8 {create=1,modify,erase};
struct Request {
    Scope scope{};U64 sequence{};Action action{};
    // create: id=expected_version=0; modify/delete: current prop id and version.
    U32 id{},expected_version{};PropSpec spec{};
};
enum class Result:U8 {applied,stale_scope,not_admitted,forbidden,duplicate,malformed,
    unavailable,full,conflict,portal_conflict,exhausted};
struct Reply {Result result{};U32 id{},version{};};
struct Destination {
    U32 source{},target{},source_version{},target_version{};Vec3 position{};U16 yaw{};
    constexpr bool operator==(const Destination&)const noexcept=default;
};
class Host {
    struct Member {U32 generation{};U64 last_sequence{};bool present{},editor{};};
    std::array<Member,peers> members_{};
    Snapshot s_{};
    U32 next_id_{1};
    bool active_{},closed_{};
    Bounds bounds_{};
    bool bump()noexcept{if(s_.revision==std::numeric_limits<U64>::max())return false;++s_.revision;return true;}
    Member* admitted(PeerRef p)noexcept{
        if(p.slot>=peers||!p.generation)return nullptr;
        auto& m=members_[p.slot];return m.present&&m.generation==p.generation?&m:nullptr;
    }
    const Member* admitted(PeerRef p)const noexcept{
        if(p.slot>=peers||!p.generation)return nullptr;
        const auto& m=members_[p.slot];return m.present&&m.generation==p.generation?&m:nullptr;
    }
    static int index(const Snapshot& s,U32 id)noexcept{
        for(unsigned i=0;i<s.count;i++)if(s.objects[i].id==id)return static_cast<int>(i);
        return -1;
    }
    bool portal_free(U8 slot,U32 except=0)const noexcept{
        if(!slot)return true;
        for(unsigned i=0;i<s_.count;i++)
            if(s_.objects[i].id!=except&&s_.objects[i].spec.portal_slot==slot)return false;
        return true;
    }
public:
    // A freshly constructed Host represents one admitted room. Context
    // transitions in the same room must monotonically advance the epoch.
    bool begin(Scope scope,U32 host_generation,Bounds bounds)noexcept{
        if(closed_||!scope.valid()||!host_generation||!bounds.valid())return false;
        if(active_){
            if(scope.session!=s_.scope.session||scope.epoch<=s_.scope.epoch||
               host_generation!=members_[0].generation||!members_[0].present)return false;
        }
        // New context; clear props/permissions and serials, but never silently
        // admit the same old generation after a disconnected peer.
        if(!active_)members_={};
        else for(auto& m:members_){m.last_sequence=0;m.editor=false;}
        active_=true;members_[0]={host_generation,0,true,true};
        s_={};s_.scope=scope;s_.revision=1;bounds_=bounds;next_id_=1;return true;
    }
    bool join(PeerRef p)noexcept{
        if(!active_||p.slot==0||p.slot>=peers||!p.generation)return false;
        auto& m=members_[p.slot];
        if(m.present||p.generation<=m.generation)return false;
        m={p.generation,0,true,false};return true;
    }
    bool leave(PeerRef p)noexcept{
        auto* m=admitted(p);if(!active_||!m)return false;
        m->present=false;m->editor=false;
        if(p.slot==0){active_=false;closed_=true;s_={};}
        return true;
    }
    // A host-local permission decision, additionally gated by actual
    // SessionBus editor/world capabilities and correct native scene adapter.
    bool permit(PeerRef p,bool allowed)noexcept{
        auto* m=admitted(p);if(!active_||!m||p.slot==0)return false;
        m->editor=allowed;return true;
    }
    const Snapshot* snapshot()const noexcept{return active_?&s_:nullptr;}
    Reply apply(PeerRef source,const Request& r,const Catalog& cat)noexcept{
        if(!active_||r.scope!=s_.scope)return {Result::stale_scope};
        auto* m=admitted(source);if(!m)return {Result::not_admitted};
        if(!r.sequence||r.sequence<=m->last_sequence)return {Result::duplicate};
        m->last_sequence=r.sequence; // don't resurrect earlier rejected edit after a state/capability change
        if(!m->editor)return {Result::forbidden};
        if(r.action==Action::create){
            if(r.id||r.expected_version)return {Result::malformed};
            if(!cat.valid(r.spec,bounds_))return {Result::unavailable};
            if(!portal_free(r.spec.portal_slot))return {Result::portal_conflict};
            if(s_.count==max_props)return {Result::full};
            if(next_id_==0||!bump())return {Result::exhausted};
            const U32 id=next_id_++;s_.objects[s_.count++]={id,1,r.spec};return {Result::applied,id,1};
        }
        if((r.action!=Action::modify&&r.action!=Action::erase)||!r.id||!r.expected_version)return {Result::malformed};
        int i=index(s_,r.id);if(i<0)return {Result::unavailable};
        auto& p=s_.objects[static_cast<unsigned>(i)];
        if(p.version!=r.expected_version)return {Result::conflict,p.id,p.version};
        if(r.action==Action::modify){
            if(!cat.valid(r.spec,bounds_))return {Result::unavailable};
            if(!portal_free(r.spec.portal_slot,p.id))return {Result::portal_conflict};
            if(p.version==std::numeric_limits<U32>::max()||!bump())return {Result::exhausted};
            p.spec=r.spec;++p.version;return {Result::applied,p.id,p.version};
        }
        if(r.spec!=PropSpec{})return {Result::malformed};
        if(!bump())return {Result::exhausted};
        const U32 id=p.id,old_version=p.version;
        for(unsigned j=static_cast<unsigned>(i)+1;j<s_.count;j++)s_.objects[j-1]=s_.objects[j];
        s_.objects[--s_.count]={};return {Result::applied,id,old_version};
    }
    // Host-only validated layout import. No paths/files or raw native
    // IDs here. A fresh set receives new IDs; replace atomically, never
    // reuse an ID from this context, and never accept duplicate portal slots.
    bool replace_layout(std::span<const PropSpec> layout,const Catalog& cat)noexcept{
        if(!active_||!members_[0].present||layout.size()>max_props||
           (!layout.empty()&&(!next_id_||U64(next_id_)+layout.size()-1>std::numeric_limits<U32>::max())))return false;
        Snapshot next{};next.scope=s_.scope;next.revision=s_.revision;next.count=static_cast<unsigned>(layout.size());
        for(unsigned i=0;i<next.count;i++)next.objects[i]={next_id_+i,1,layout[i]};
        if(!valid_snapshot(next,cat,bounds_)||!bump())return false;
        next.revision=s_.revision;s_=next;next_id_+=next.count;return true;
    }
    std::array<PropSpec,max_props> export_layout()const noexcept{
        std::array<PropSpec,max_props> out{};
        if(active_)for(unsigned i=0;i<s_.count;i++)out[i]=s_.objects[i].spec;
        return out; // caller uses snapshot()->count; no disk writes in this layer
    }
    // Trusted host-side pairing lookup only, not a teleport or a movement
    // packet. The engine adapter checks actual source contact and target
    // readiness/clearance against this exact pair, and calls authorize.
    std::optional<Destination> pair_hint(Scope scope,U32 source_prop,const Catalog& catalog)const noexcept{
        if(!active_||scope!=s_.scope)return {};
        int i=index(s_,source_prop);if(i<0)return {};
        const auto& a=s_.objects[static_cast<unsigned>(i)];
        if(!catalog.valid(a.spec,bounds_)||!a.spec.portal_slot)return {};
        const U8 paired=static_cast<U8>(((a.spec.portal_slot-1)^1)+1);
        for(unsigned j=0;j<s_.count;j++){
            const auto& b=s_.objects[j];
            if(b.spec.portal_slot==paired&&catalog.valid(b.spec,bounds_))
                return Destination{a.id,b.id,a.version,b.version,b.spec.position,b.spec.yaw};
        }
        return {};
    }
    // Return a destination only if the host verified geometry and readiness
    // using a trusted pair hint, same scope, and unchanged prop versions. The
    // engine still performs the actual move; no target coordinates from peer.
    std::optional<Destination> authorize(PeerRef source,Scope scope,const Destination& checked,
          const Catalog& catalog,bool source_contact,bool target_ready,bool target_clear)const noexcept{
        if(!admitted(source)||!source_contact||!target_ready||!target_clear)return {};
        auto current=pair_hint(scope,checked.source,catalog);
        if(!current||*current!=checked)return {};
        return current;
    }
};
class Replica {
    Scope scope_{};U32 host_generation_{};std::optional<Snapshot> latest_{};
public:
    // Trusted current admitted SessionBus authority and world scope only.
    bool bind(Scope scope,U32 host_generation)noexcept{
        if(!scope.valid()||!host_generation)return false;
        if(scope_==scope&&host_generation_==host_generation)return true;
        if(scope_.valid()&&scope_.session==scope.session&&
           (scope.epoch<=scope_.epoch||host_generation_!=host_generation))return false;
        scope_=scope;host_generation_=host_generation;latest_.reset();return true;
    }
    bool accept(PeerRef authority,const Snapshot& snap,const Catalog& catalog,const Bounds& bounds)noexcept{
        if(!scope_.valid()||authority.slot!=0||authority.generation!=host_generation_||
            snap.scope!=scope_||!valid_snapshot(snap,catalog,bounds)||
            (latest_&&snap.revision<=latest_->revision))return false;
        latest_=snap;return true;
    }
    const Snapshot* latest()const noexcept{return latest_?&*latest_:nullptr;}
    void disconnect()noexcept{scope_={};host_generation_=0;latest_.reset();}
};
}
