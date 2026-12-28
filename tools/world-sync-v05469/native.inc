// Original source module compiled inside pickup.cpp so the version-pinned native placement tables remain private.
// Opt-in map-state/read-only profiles only. No engine data, save file or object pointer leaves this process.
#include "api.hpp"
#include "channel.hpp"

namespace open_sly_clue_native {
using namespace opensly::clues;
struct Context {Layout layout;std::array<LO*,max_bottles> proxies{}; U32 bits{};};
bool active(SW* sw){
    return sw && sw==g_psw && g_fSavesReadOnly && !g_transition.fPending &&
        sw->filter>=0 && sw->filter==g_transition.iwrecCur && sw->filter<=65535;
}
std::vector<std::int16_t> key(const Layout& l,int i){
    std::vector<std::int16_t> path(l.path.begin(),l.path.end());
    path.push_back(static_cast<std::int16_t>(NSymProgress("afClue")));path.push_back(static_cast<std::int16_t>(i));return path;
}
std::optional<bool> as_bit(const CRef& v){
    if(v.m_tagk==TAGK_Bool)return v.m_bool!=0;
    if(v.m_tagk==TAGK_S32&&(v.m_n==0||v.m_n==1))return v.m_n!=0;
    return {};
}
std::optional<Context> read_context(SW* sw){
    if(!active(sw)||sw->cClue<=0||sw->cClue>static_cast<int>(max_bottles))return {};
    const auto& records=AwrecWorlds();auto world=static_cast<std::size_t>(sw->filter);
    if(world>=records.size()||records[world].an.empty()||records[world].an.size()>max_keys)return {};
    Context c;c.layout.world=static_cast<std::uint16_t>(world);c.layout.path=records[world].an;
    c.layout.ids.resize(static_cast<std::size_t>(sw->cClue));
    if(s_mpclue.size()!=c.layout.ids.size())return {};
    for(const auto& [p,i]:s_mpclue){
        if(!p||i<0||i>=sw->cClue||c.proxies[i]||p->oid<0||!FIsLoDerivedFrom(const_cast<LO*>(p),7))return {};
        c.layout.ids[i]=static_cast<U32>(p->oid);c.proxies[i]=const_cast<LO*>(p);
    }
    for(int i=0;i<sw->cClue;++i){
        if(!c.proxies[i])return {};
        auto b=as_bit(RefGetProgressKey(key(c.layout,i)));if(!b)return {};
        if(*b)c.bits|=bit(i);
    }
    return c;
}
LO* instance(LO* proxy){
    // Row ownership is resolved now, not from stale pooled pointers.
    for(const auto& [obj,pick]:s_mppickup){
        if(!obj||pick.state<0||pick.state==2||!obj->fInWorld||obj->fRemoved)continue;
        auto* obj_=const_cast<LO*>(obj);
        if(FIsLoDerivedFrom(obj_,0x5F)&&PproxyOfInstance(obj_)==proxy)return obj_;
    }
    return nullptr;
}
class Native {
    bool requested_=get_env("S2COOP_WORLD_SYNC")=="1",ready_{},warned_{},started_{};
    Role role_{Role::off};
    Steady::time_point inspect_{};
    U32 serial_{}; int filter_{-1};
    Channel room_;
    Publisher pub_;
    bool trace_=get_env("S2COOP_WORLD_TRACE")=="1";
public:
    Native(){const auto r=get_env("S2COOP_ROLE");role_=r=="host"?Role::host:r=="guest"?Role::guest:Role::off;}
    bool ensure(){
        if(!requested_||role_==Role::off||!g_fSavesReadOnly)return false;
        if(!started_){
            started_=true;auto addr=get_env("S2COOP_ADDRESS");if(addr.empty())addr="127.0.0.1";
            auto main=get_env("S2COOP_PORT");auto port=side_port(main,get_env("S2COOP_WORLD_PORT"));
            const auto code=get_env("S2COOP_ROOM");
            bool valid=port&&code.size()>=4&&code.size()<=32&&std::all_of(code.begin(),code.end(),[](unsigned char v){
                return (v>='a'&&v<='z')||(v>='A'&&v<='Z')||(v>='0'&&v<='9')||v=='-';});
            for(const auto* other:{"S2COOP_MOTOR_PORT","S2COOP_MPORT"}) {
                auto x=get_env(other);if(x.empty())continue;
                auto p=side_port(main,x);if(!p||p==port)valid=false;
            }
            ready_=valid&&room_.setup(role_,code,addr,port);
            std::fprintf(stderr,"[Coop clues] %s %s:%u (apenas perfil de teste)\n",ready_?(host()?"host":"guest"):"configuracao recusada",addr.c_str(),unsigned(port));
        }
        return ready_;
    }
    bool host() const{return requested_&&ready_&&role_==Role::host;}
    bool blocks(LO* obj){
        if(!ensure())return false;
        // Guest never awards (even before first snapshot/during reconnect). Other pickup types never enter this hook.
        if(role_==Role::guest)return true;
        if(!active(g_psw)||!obj)return true;
        auto* proxy=PproxyOfInstance(obj);if(!proxy)return true;
        auto it=s_mpclue.find(proxy);if(it==s_mpclue.end())return true;
        auto c=read_context(g_psw);if(!c||it->second<0||it->second>=static_cast<int>(c->layout.ids.size()))return true;
        return (c->bits&bit(static_cast<unsigned>(it->second)))!=0;
    }
    void tick(SW* sw){
        if(!requested_||role_==Role::off)return;
        if(!g_fSavesReadOnly){
            if(!warned_){std::fprintf(stderr,"[Coop clues] Inativo: requer --map-state start com perfil de teste.\n");warned_=true;}
            return;
        }
        if(!ensure())return;
        const auto now=Steady::now();bool ok=active(sw);
        bool due=now>=inspect_||!ok||serial_!=(sw?sw->serial:0)||filter_!=(sw?sw->filter:-1);
        std::optional<Context> c;
        if(due){
            serial_=sw?sw->serial:0;filter_=sw?sw->filter:-1;inspect_=now+std::chrono::milliseconds(125);
            if(ok)c=read_context(sw);
            if(host()){
                if(c){
                    if(pub_.observe(serial_,c->layout,c->bits)&&trace_)
                        std::fprintf(stderr,"[Coop clues] host world=%u bottles=%zu mask=%08x epoch=%u rev=%u\n",unsigned(c->layout.world),c->layout.ids.size(),c->bits,pub_.snapshot()->epoch,pub_.snapshot()->revision);
                }else pub_.suspend();
            }
        }
        room_.tick(pub_.snapshot(),now);
        if(!c||host())return;
        auto delta=room_.replica().missing(c->layout,c->bits);
        if(!delta)return; // unequal authored world, different progress, stale/unavailable host: leave it alone
        const U32 expected=c->bits|*delta;
        for(std::size_t i=0;i<c->layout.ids.size();++i){
            U32 b=bit(static_cast<unsigned>(i));if(!(expected&b))continue;
            if(*delta&b){
                auto path=key(c->layout,static_cast<int>(i));CRef on;on.SetBool(true);
                if(!FSetProgressKey(path,on)||as_bit(RefGetProgressKey(path))!=std::optional<bool>(true))continue;
            }
            auto* p=c->proxies[i];if(!p->fRemoved&&p->fInWorld){
                LO* model=instance(p);RemoveLo(sw,p);
                if(model&&model->fInWorld&&!model->fRemoved)SetPickupState(model,2);
            }
        }
        if(*delta){
            ShowClueCounter();
            if(trace_){auto applied=read_context(sw);std::fprintf(stderr,"[Coop clues] guest world=%u delta=%08x actual=%08x\n",unsigned(c->layout.world),*delta,applied?applied->bits:0);}
        }
    }
    bool contact(SW* sw,unsigned gen,unsigned peer,float x,float y,float z,float r){
        if(!host()||!active(sw)||sw->serial!=gen||peer<1||peer>7||g_clock.dt<=0 ||
           !(r>0&&r<=45)||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z))return false;
        // Only active streamed objects and trusted host-simulated center. No game world is streamed just for a claim.
        for(auto& [raw,p]:s_mppickup){
            if(!raw||!raw->fInWorld||raw->fRemoved||!p.fCollectTimed||
               !(p.state==0||p.state==4||p.state==5)||!(p.sCollect>0&&p.sCollect<=300))continue;
            LO* obj=const_cast<LO*>(raw);
            if(!FIsLoDerivedFrom(obj,0x5F))continue;
            auto at=PosAloCenter(static_cast<ALO*>(obj));
            auto d=at-glm::vec3(x,y,z);
            float ds=glm::dot(d,d);
            if(!(ds<300.0f*300.0f&&ds<(p.sCollect+r)*(p.sCollect+r)))continue;
            if(blocks(obj))continue;
            auto* owner=PproxyOfInstance(obj);auto it=s_mpclue.find(owner);if(it==s_mpclue.end())continue;
            const int index=it->second;
            SetPickupState(obj,1);
            // After mutation do not continue iterating engine tables or assume the pooled model is still ours.
            auto c=read_context(sw);return c&&(c->bits&bit(static_cast<unsigned>(index)));
        }
        return false;
    }
};
std::unique_ptr<Native>& slot(){static std::unique_ptr<Native> n;return n;}
Native& get(){auto& s=slot();if(!s)s=std::make_unique<Native>();return *s;}
}
void OpenSlyWorldSyncReset(){open_sly_clue_native::slot().reset();}
void OpenSlyWorldSyncTick(SW* sw){open_sly_clue_native::get().tick(sw);}
bool OpenSlyWorldSyncBlockClue(LO* obj){return open_sly_clue_native::get().blocks(obj);}
bool OpenSlyWorldSyncHostContact(SW* sw,unsigned gen,unsigned peer,float x,float y,float z,float r){
    return open_sly_clue_native::get().contact(sw,gen,peer,x,y,z,r);
}
