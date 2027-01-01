// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original overlay/navigation model, independent of engine rendering or sockets.
#include "coop-shared/media_menu.hpp"
#include "../lobby-menu-v05469/bus_adapter.hpp"
#include "../cops-robbers-v05469/rules.hpp"
#include "coop-shared/looks.hpp"
#include "coop-shared/adorn_shapes.hpp"
#include "coop-shared/chat.hpp"
#include "coop-shared/places.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace slycoop::roomui05469 {
namespace lb=slycoop::lobby05469;
namespace sb=slycoop::bus05469;
using U8=std::uint8_t;using U16=std::uint16_t;using U32=std::uint32_t;using U64=std::uint64_t;
enum class Page:U8 {main,roster,options,customize,cnr,songs,films,people,lands,shop};
enum class RowId:U8 {
    shop,shelf,ware,bare,
    code,address,port,lan,host,join,roster,options,cancel,leave,close,back,name_tags,pvp,editor,role_mode,
    customize,cnr,cust_region,cust_color,cust_strength,cust_reset,cust_dual_canes,cnr_cop,cnr_robber,cnr_spectate,cnr_start,cnr_stop,kick,ban,play_as,outfit,emblem,emblem_color,mask,mask_color,wardrobe,wardrobe_take,wardrobe_keep,media_item,media_stop,media_folder,aura,aura_color,people,lands,person,land
};
enum class EditField:U8 {none,code,address,port};
enum class Tone:U8 {normal,dim,highlight,warning};
struct Input {
    bool toggle{},back{},up{},down{},left{},right{},choose{},erase{},clear{};
    // Commit is Keyboard Enter or pad Start when editing. Pad Cross appends palette char.
    bool commit_edit{},add_palette{};
    char typed{}; // candidate ASCII character from OWN focused window's rising edge
};
struct Row {RowId id{};std::string label;bool selectable{};U8 slot{};};
struct View {
    std::string title{};
    std::vector<std::string> facts{};
    std::vector<Row> rows{};
    unsigned selected{},top{};
    bool narrow{};   // leaves the right half free, to see the player
    std::string hint{},error{};
};
struct CnrAction {
    enum class Kind:U8 {set_team,start,stop} kind{};
    cnr05469::Team team{cnr05469::Team::none};
};
struct Command {
    enum class Kind:U8 {transport,option,appearance,cnr_action,remove} kind{};
    std::optional<lb::Intent> transport;
    std::optional<lb::OptionRequest> option;
    std::optional<custom05469::Appearance> appearance;
    std::optional<CnrAction> cnr_action;
    U8 slot{};bool ban{};   // remove
};
inline std::string gate_text(lb::Gate g){
    switch(g){case lb::Gate::allowed:return "";case lb::Gate::not_in_room:return "Not connected";
    case lb::Gate::world_not_ready:return "World not ready";case lb::Gate::need_two_players:return "Need 2 players";
    case lb::Gate::missing_capability:return "Unavailable in this room";
    case lb::Gate::no_common_selection:return "No compatible selection";case lb::Gate::host_only:return "Host only";}
    return "Unavailable";
}
inline bool active_room(lb::State s)noexcept{return s==lb::State::hosting||s==lb::State::joined;}
inline bool pending(lb::State s)noexcept{return s==lb::State::creating||s==lb::State::joining||s==lb::State::reconnecting;}
inline std::optional<unsigned> port_of(std::string_view text)noexcept{
    if(text.empty()||text.size()>5)return {};
    unsigned p=0;auto [end,ec]=std::from_chars(text.data(),text.data()+text.size(),p);
    if(ec!=std::errc{}||end!=text.data()+text.size()||p>65535)return {};
    return p;
}
inline bool code_char(char c)noexcept{
    return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-';
}
inline bool allowed_char(EditField f,char c)noexcept{
    if(f==EditField::code)return code_char(c);
    if(f==EditField::address)return (c>='0'&&c<='9')||c=='.';
    if(f==EditField::port)return c>='0'&&c<='9';
    return false;
}
inline std::string_view palette(EditField f)noexcept{
    switch(f){
    case EditField::code:return "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-";
    case EditField::address:return "0123456789.";
    case EditField::port:return "0123456789";
    default:return "";
    }
}
inline unsigned max_text(EditField f)noexcept{
    switch(f){case EditField::code:return 28;case EditField::address:return 15;case EditField::port:return 5;default:return 0;}
}
inline std::optional<lb::Option> as_option(RowId id)noexcept{
    switch(id){case RowId::name_tags:return lb::Option::name_tags;case RowId::pvp:return lb::Option::pvp;
        case RowId::editor:return lb::Option::editor;case RowId::role_mode:return lb::Option::role_mode;
        default:return {};}
}
inline std::string_view option_name(lb::Option o)noexcept{
    switch(o){case lb::Option::name_tags:return "Name tags";case lb::Option::pvp:return "PvP";
    case lb::Option::editor:return "Object editor";case lb::Option::role_mode:return "Full native Cops & Robbers";}
    return "Unknown option";
}
struct EndpointPolicy{
    // Current shipped HostBus/ClientBus are LOOPBACK ONLY. Do not enable
    // this until coordinator supplies an actually allowed trusted-LAN transport.
    bool explicit_private_lan_supported{};
    unsigned room_code_limit{28}; // transport room-code limit includes "-BUS" suffix
};
class Panel {
    lb::Menu menu_;
    EndpointPolicy policy_{};
    std::string code_{},address_{"127.0.0.1"},port_{"7777"};
    std::string active_code_{},bound_address_{};
    unsigned actual_port_{};
    bool lan_opt_in_{};
    Page page_{Page::main};unsigned selected_{},top_{};
    EditField edit_{EditField::none};std::string old_text_{};
    unsigned palette_index_{};
    std::string error_{};
    std::optional<Command> out_;
    std::optional<lb::Context> last_context_{};
    U64 observed_revision_{};
    U8 ask_slot_{};bool ask_ban_{},back_{};
    unsigned cust_region_{};
    bool dual_canes_{};
    std::array<unsigned,custom05469::part_count> region_preset_{};
    std::array<unsigned,custom05469::part_count> region_strength_{3,3,3,3,3,3,3,3,3};
    custom05469::Appearance local_app_{};
    U16 surface_mask_{}; // actual local renderer proof, not a received capability
    lb::Gate proximity_gate()const noexcept {
        const auto* room=menu_.room();if(!room)return lb::Gate::not_in_room;
        if(!room->world)return lb::Gate::world_not_ready;
        if(menu_.count()<2)return lb::Gate::need_two_players;
        constexpr U64 req=lb::cap::native_roots|lb::cap::controls|lb::cap::minigame;
        return (menu_.common_capabilities()&req)==req?lb::Gate::allowed:lb::Gate::missing_capability;
    }
    mutable unsigned paint_part_{};
    // Everyone but Sly 2's Sly is painted by original colour (coop-shared/paint.hpp); he keeps his finer regions.
    static bool painted()noexcept{return looks::playing!=paint::Who::none;}
    static void read_tint(const paint::Tint& t,unsigned& pre,unsigned& str)noexcept{
        for(unsigned i=1;i<kPresets.size();++i)if(kPresets[i].r==t.r&&kPresets[i].g==t.g&&kPresets[i].b==t.b)pre=i;
        for(unsigned i=0;i<kStrengths.size();++i)if(kStrengths[i]==t.strength)str=i;
    }
    void set_tint(unsigned pre,unsigned str){looks::set(paint_part_,pre?paint::Tint{kPresets[pre].r,kPresets[pre].g,kPresets[pre].b,kStrengths[str]}:paint::Tint{});}
    bool region_loaded()const noexcept{
        return (surface_mask_&custom05469::bit(kRegions[cust_region_].part))!=0;
    }
    bool room_appearance_protocol()const noexcept{
        const auto* room=menu_.room();if(!room||!room->world)return false;
        constexpr U64 req=lb::cap::native_roots|lb::cap::controls|lb::cap::appearance;
        return (menu_.common_capabilities()&req)==req;
    }
    cnr05469::Snapshot cnr_{};
    static constexpr unsigned max_visible_rows=8;
    struct ColorPreset { const char* name; U8 r, g, b; };
    static constexpr std::array<ColorPreset,20> kPresets{{
        {"Default", 0, 0, 0},
        {"Black", 10, 10, 14},
        {"Purple", 145, 35, 255},
        {"Neon Green", 30, 245, 55},
        {"Cyan", 60, 220, 255},
        {"Crimson", 255, 55, 55},
        {"Blue", 45, 115, 255},
        {"Gold", 255, 200, 45},
        {"Orange", 255, 130, 35},
        {"White", 245, 245, 255},
        {"Pink", 255, 130, 190},
        {"Teal", 20, 150, 145},
        {"Forest Green", 35, 110, 55},
        {"Lime", 190, 240, 50},
        {"Brown", 125, 75, 35},
        {"Cream", 245, 225, 180},
        {"Navy", 25, 40, 105},
        {"Silver", 175, 185, 200},
        {"Grey", 95, 98, 105},
        {"Lavender", 185, 160, 250}
    }};
    struct RegionEntry { custom05469::Part part; const char* name; };
    static constexpr std::array<RegionEntry,custom05469::part_count> kRegions{{
        {custom05469::Part::skin, "Skin / Fur"},
        {custom05469::Part::pants, "Tail"},
        {custom05469::Part::headwear, "Hat / Ears"},
        {custom05469::Part::shirt, "Shirt"},
        {custom05469::Part::gloves, "Gloves"},
        {custom05469::Part::boots, "Boots"},
        {custom05469::Part::belt, "Belt / Pouch"},
        {custom05469::Part::jacket, "Cane"},
        {custom05469::Part::name_label, "Name Tag"}
    }};
    static constexpr std::array<U8,4> kStrengths{{0, 128, 192, 255}};
    void emit_appearance() {
        local_app_.character = custom05469::Character::sly;
        local_app_.outfit = dual_canes_ ? U16(1) : U16(0);
        for (unsigned i = 0; i < unsigned(kRegions.size()); ++i) {
            const auto& p = kPresets[region_preset_[i]];
            const U8 s = (region_preset_[i] == 0) ? U8(0) : kStrengths[region_strength_[i]];
            local_app_.tint[static_cast<unsigned>(kRegions[i].part)] =
                {s ? p.r : U8(0), s ? p.g : U8(0), s ? p.b : U8(0), s};
        }
        out_ = Command{Command::Kind::appearance, {}, {}, local_app_, {}};
    }
    static std::string cnr_phase_name(cnr05469::Phase p) {
        switch (p) {
        case cnr05469::Phase::lobby: return "Lobby";
        case cnr05469::Phase::countdown: return "Countdown";
        case cnr05469::Phase::active: return "Active";
        case cnr05469::Phase::intermission: return "Intermission";
        case cnr05469::Phase::finished: return "Finished";
        case cnr05469::Phase::aborted: return "Aborted";
        }
        return "Unknown";
    }
    static std::string cnr_team_name(cnr05469::Team t) {
        switch (t) {
        case cnr05469::Team::cops: return "Cop";
        case cnr05469::Team::robbers: return "Robber";
        default: return "Spectator";
        }
    }
    std::string& field(EditField f){
        switch(f){case EditField::code:return code_;case EditField::address:return address_;default:return port_;}
    }
    const std::string& field(EditField f)const{
        switch(f){case EditField::code:return code_;case EditField::address:return address_;default:return port_;}
    }
    void end_edit(bool apply){
        if(edit_==EditField::none)return;
        if(!apply)field(edit_)=old_text_;
        old_text_.clear();edit_=EditField::none;palette_index_=0;
    }
    int shelf_=0;
    void return_main()noexcept{page_=Page::main;selected_=top_=0;}
    void clear_active(){
        active_code_.clear();bound_address_.clear();actual_port_=0;last_context_.reset();observed_revision_=0;cnr_={};
    }
    void enter_edit(EditField f){edit_=f;old_text_=field(f);palette_index_=0;error_.clear();}
    void append(char c){
        if(edit_==EditField::none||!allowed_char(edit_,c))return;
        auto& s=field(edit_);const auto limit=edit_==EditField::code?std::min(max_text(edit_),policy_.room_code_limit):max_text(edit_);
        if(s.size()<limit)s.push_back(c);
    }
    void queue_transport(lb::Intent i){
        if(!out_)out_=Command{Command::Kind::transport,std::move(i),{},{},{}};
    }
    void start(lb::Role role){
        if(out_)return;
        if(code_.size()>policy_.room_code_limit){error_="Room code exceeds this build's limit";return;}
        auto p=port_of(port_);
        if(!p){error_="Enter a port from 0 to 65535";return;}
        if(address_!="127.0.0.1"&&!policy_.explicit_private_lan_supported){
            error_="This transport build supports loopback only";return;
        }
        auto request=menu_.request_start(role,code_,address_,*p,lan_opt_in_&&policy_.explicit_private_lan_supported);
        if(!request){error_=std::string(menu_.failure_label());if(error_.empty())error_="Room request not available";return;}
        active_code_=request->code;bound_address_=request->address;actual_port_=request->port;
        observed_revision_=0;last_context_.reset();return_main();
        queue_transport(std::move(*request));error_.clear();
    }
    void stop(){
        if(out_)return;
        auto request=menu_.request_stop();if(!request)return;
        clear_active();return_main();queue_transport(std::move(*request));error_.clear();
    }
    std::vector<Row> rows()const{
        std::vector<Row> r;
        const auto st=menu_.state();
        if(page_==Page::roster&&active_room(st)){
            if(const auto* room=menu_.room();room&&room->self.slot==0)for(auto& row:menu_.roster())if(row.present&&!row.host){
                const auto who=chat::room.name(row.slot);const auto sure=[&](bool b){return ask_slot_==row.slot&&ask_ban_==b;};
                r.push_back({RowId::kick,sure(false)?"Press again: remove "+who:"Remove "+who,!out_,row.slot});
                r.push_back({RowId::ban,sure(true)?"Press again: ban "+who:"Ban "+who+" from this room",!out_,row.slot});
            }
            r.push_back({RowId::back,"Back",true});return r;
        }
        if(page_==Page::options&&active_room(st)){
            constexpr std::array opts{RowId::name_tags,RowId::pvp,RowId::editor,RowId::role_mode};
            for(auto id:opts){
                const auto o=*as_option(id);const auto g=menu_.option_gate(o);
                const auto label=std::string(option_name(o))+": "+(menu_.enabled(o)?"On":"Off");
                r.push_back({id,label+(g==lb::Gate::allowed?"":" ("+gate_text(g)+")"),g==lb::Gate::allowed&&!out_});
            }
            r.push_back({RowId::back,"Back",true});return r;
        }
        if(page_==Page::songs||page_==Page::films){
            const bool f=page_==Page::films;const auto now=media::menu_now(f);r.push_back({RowId::media_stop,now.empty()?(f?"No film is on":"No song is on"):"Stop: "+now,!now.empty()});
            const auto list=media::menu_list(f);for(std::size_t i=0;i<list.size()&&i<240;++i)r.push_back({RowId::media_item,list[i],true,U8(i)});
            if(!f)r.push_back({RowId::media_folder,"Open the folder for my own songs",true});return r;
        }
        if(page_==Page::people){
            for(std::size_t i=0;i<places::people.size()&&i<60;++i){const auto& p=places::people[i];r.push_back({RowId::person,p.name+(p.now?"  (you)":""),p.can&&!p.now,U8(i)});}
            r.push_back({RowId::back,"Back",true});return r;
        }
        if(page_==Page::shop){
            namespace cl=slycoop::clothes;r.push_back({RowId::shelf,std::string("Shelf: ")+(shelf_==cl::hats?"Hats":"Glasses"),true});
            for(int n=1;n<=cl::counts[shelf_];++n){const auto& i=cl::item(shelf_,n);r.push_back({RowId::ware,std::string(i.name)+(cl::mine.at(shelf_)==n?"  (on)":cl::has(shelf_,n)?"  (yours)":"  "+std::to_string(i.price)+" coins"),true,U8(n)});}
            r.push_back({RowId::bare,"Take everything off",cl::mine!=cl::Worn{}});r.push_back({RowId::back,"Back",true});return r;
        }
        if(page_==Page::lands){
            const bool can=places::lands_note.rfind("Only",0)!=0&&places::lands_note.rfind("Not",0)!=0;
            for(std::size_t i=0;i<places::lands.size()&&i<120;++i){const auto& l=places::lands[i];r.push_back({RowId::land,std::string(l.name)+(l.world==places::here?"  (here)":""),can&&l.world!=places::here,U8(i)});}
            r.push_back({RowId::back,"Back",true});return r;
        }
        if(page_==Page::customize&&painted()){
            const auto p=paint::parts(looks::playing);if(paint_part_>p.size())paint_part_=0;
            const auto now=looks::get(paint_part_);unsigned pre=0,str=0;read_tint(now,pre,str);
            if(looks::guests&&(looks::playing==paint::Who::sly||looks::playing>=paint::Who::carmelita))r.push_back({RowId::play_as,std::string("Play as: ")+looks::guest_name(),true});
            {const int o=looks::outfit();r.push_back({RowId::outfit,std::string("Outfit: ")+(o<0?"My own mix":o==0?"Original":paint::outfits[o-1].name),true});}
            r.push_back({RowId::cust_region,std::string("Part: ")+(paint_part_<p.size()?p[paint_part_].label:"Name marker"),true});
            r.push_back({RowId::cust_color,std::string("Color: ")+(!now.strength?"Original":pre?kPresets[pre].name:"As the outfit"),true});
            r.push_back({RowId::cust_strength,"Color strength: "+std::to_string(now.strength?unsigned(kStrengths[str])*100u/255u:0u)+"%",now.strength!=0});
            r.push_back({RowId::cust_reset,"Original colors again",true});
            if(looks::playing==paint::Who::sly){   // the belt and the face
                const auto tint=[&](const paint::Tint& t){unsigned c=0,q=0;read_tint(t,c,q);return std::string(t.strength?kPresets[c].name:"Gold");};
                r.push_back({RowId::emblem,std::string("Belt emblem: ")+adorn::emblems[looks::emblem<adorn::emblem_count?looks::emblem:0],true});
                if(looks::emblem)r.push_back({RowId::emblem_color,"Emblem color: "+tint(looks::emblem_tint),true});
                r.push_back({RowId::mask,std::string("Mask: ")+adorn::masks[looks::mask<adorn::mask_count?looks::mask:0],true});
                if(looks::mask)r.push_back({RowId::mask_color,"Mask color: "+tint(looks::mask_tint),true});
            }
            {const auto& t=looks::aura_tint;unsigned c=0,q=0;if(t.strength)read_tint(t,c,q);r.push_back({RowId::aura,std::string("Effect: ")+looks::auras[looks::aura],true});if(looks::aura)r.push_back({RowId::aura_color,std::string("Effect color: ")+(c?kPresets[c].name:"Gold"),true});}
            r.push_back({RowId::wardrobe,"Wardrobe place: "+std::to_string(looks::place+1)+" of 3"+(looks::kept()?"":" (empty)"),true});
            r.push_back({RowId::wardrobe_take,"Wear what is kept there",looks::kept()});
            r.push_back({RowId::wardrobe_keep,"Keep these clothes there",true});
            r.push_back({RowId::back,"Back",true});return r;
        }else if(page_==Page::customize){
            const unsigned rp=region_preset_[cust_region_];
            const unsigned pct=(rp==0)?0u:unsigned(kStrengths[region_strength_[cust_region_]])*100u/255u;
            r.push_back({RowId::cust_region,std::string("Region: ")+kRegions[cust_region_].name+
                (region_loaded()?"":" (waiting for Sly surface)"),!out_});
            r.push_back({RowId::cust_color,std::string("Color: ")+kPresets[rp].name,!out_});
            r.push_back({RowId::cust_strength,"Color Strength: "+std::to_string(pct)+"%",!out_});
            r.push_back({RowId::cust_reset,"Reset All Colors",!out_});
            r.push_back({RowId::cust_dual_canes,std::string("Dual Canes (Visual): ")+(dual_canes_?"On":"Off"),!out_});
            r.push_back({RowId::back,"Back",true});return r;
        }
        if(page_==Page::cnr&&active_room(st)){
            const bool isHost=menu_.room()&&menu_.room()->self.slot==0;
            const bool modeReady=limited_proximity_allowed();
            const bool inLobby=cnr_.phase==cnr05469::Phase::lobby&&modeReady;
            r.push_back({RowId::cnr_cop,"Join the police",!out_&&inLobby});
            r.push_back({RowId::cnr_robber,"Join the robbers",!out_&&inLobby});
            r.push_back({RowId::cnr_spectate,"Only watch",!out_&&inLobby});
            r.push_back({RowId::cnr_start,isHost?"Start":"Start (the host does)",!out_&&isHost&&modeReady});
            r.push_back({RowId::cnr_stop,isHost?"Stop":"Stop (the host does)",!out_&&isHost});
            r.push_back({RowId::back,"Back",true});return r;
        }
        if(active_room(st)){
            r.push_back({RowId::roster,"Players ("+std::to_string(menu_.count())+"/8)",true});
            r.push_back({RowId::options,"Room options",true});
            r.push_back({RowId::leave,"Leave room",!out_});
            const auto cg=proximity_gate();
            r.push_back({RowId::cnr,std::string("Cops and Robbers")+(cg==lb::Gate::allowed?"":" ("+gate_text(cg)+")"),cg==lb::Gate::allowed});
        }else if(pending(st)){r.push_back({RowId::cancel,"Cancel connection",!out_});}
        else if(st!=lb::State::leaving){
            r.push_back({RowId::code,"Code: "+(code_.empty()?std::string("(enter code)"):code_),true});
            r.push_back({RowId::address,"Address: "+address_,true});
            r.push_back({RowId::port,"Port: "+port_,true});
            r.push_back({RowId::lan,policy_.explicit_private_lan_supported?
                std::string("Other PCs: ")+(lan_opt_in_?"On":"Off"):"LAN unavailable (loopback only)",
                policy_.explicit_private_lan_supported});
            r.push_back({RowId::host,"Host private room",!out_});
            r.push_back({RowId::join,"Join private room",!out_});
        }
        r.push_back({RowId::customize,painted()?std::string("Customize ")+looks::names[unsigned(looks::playing)]:std::string("Customize"),painted()});r.push_back({RowId::shop,"Clothing shop",painted()});if(!places::people.empty())r.push_back({RowId::people,"Choose a character",true});if(!places::lands.empty())r.push_back({RowId::lands,"Travel to another map",true});r.push_back({RowId::close,"Close room menu",true});
        if(!active_room(st)&&!pending(st)&&st!=lb::State::leaving){
        }
        return r;
    }
    void clamp(){
        const auto r=rows();
        if(r.empty()){selected_=top_=0;return;}
        if(selected_>=r.size())selected_=static_cast<unsigned>(r.size()-1);
        // Keep unavailable rows visible/navigable for their explanatory labels.
        if(selected_<top_)top_=selected_;
        if(selected_>=top_+max_visible_rows)top_=selected_-max_visible_rows+1;
    }
    // The first press asks, the second does it.
    void remove(U8 slot,bool ban){
        if(out_)return;
        if(ask_slot_!=slot||ask_ban_!=ban){ask_slot_=slot;ask_ban_=ban;return;}
        ask_slot_=0;out_=Command{Command::Kind::remove,{},{},{},{},slot,ban};
    }
    void select(RowId id,U8 slot=0){
        if(id!=RowId::kick&&id!=RowId::ban)ask_slot_=0;
        switch(id){
        case RowId::people:page_=Page::people;selected_=top_=0;break;
        case RowId::lands:page_=Page::lands;selected_=top_=0;break;
        case RowId::shop:page_=Page::shop;selected_=top_=0;clothes::said.clear();break;
        case RowId::shelf:shelf_=(shelf_+1)%clothes::shelves;clothes::said.clear();break;
        case RowId::ware:clothes::want_shelf=shelf_;clothes::want_item=int(slot);break;
        case RowId::bare:clothes::mine={};clothes::said="Everything is off";looks::save();break;
        case RowId::person:places::pick=int(slot);return_main();show(false);break;
        case RowId::land:places::go=int(slot);return_main();show(false);break;
        case RowId::play_as:looks::next_guest(back_?-1:1);looks::save();break;
        case RowId::outfit:looks::wear_outfit(std::max(0,looks::outfit())+(back_?-1:1));break;
        case RowId::wardrobe:looks::place=(looks::place+(back_?2u:1u))%3u;break;
        case RowId::wardrobe_take:looks::take();break;
        case RowId::wardrobe_keep:looks::keep();break;
        case RowId::kick:remove(slot,false);break;
        case RowId::ban:remove(slot,true);break;
        case RowId::code:enter_edit(EditField::code);break;
        case RowId::address:enter_edit(EditField::address);break;
        case RowId::port:enter_edit(EditField::port);break;
        case RowId::lan:if(policy_.explicit_private_lan_supported)lan_opt_in_=!lan_opt_in_;break;
        case RowId::host:start(lb::Role::host);break;
        case RowId::join:start(lb::Role::guest);break;
        case RowId::cancel:case RowId::leave:stop();break;
        case RowId::roster:page_=Page::roster;selected_=top_=0;break;
        case RowId::options:page_=Page::options;selected_=top_=0;break;
        case RowId::customize:page_=Page::customize;selected_=top_=0;break;
        case RowId::cnr:if(limited_proximity_allowed()){page_=Page::cnr;selected_=top_=0;}break;
        case RowId::cust_region:if(painted()){const unsigned n=unsigned(paint::parts(looks::playing).size())+1u;paint_part_=(paint_part_+(back_?n-1u:1u))%n;break;}cust_region_=(cust_region_+1u)%unsigned(kRegions.size());break;
        case RowId::cust_color:if(painted()){const auto t=looks::get(paint_part_);unsigned pre=0,str=3;if(t.strength)read_tint(t,pre,str);if(!str)str=3;pre=(pre+(back_?unsigned(kPresets.size())-1u:1u))%unsigned(kPresets.size());set_tint(pre,str);break;}if(!out_){region_preset_[cust_region_]=(region_preset_[cust_region_]+1u)%unsigned(kPresets.size());emit_appearance();}break;
        case RowId::cust_strength:if(painted()){const auto t=looks::get(paint_part_);unsigned pre=0,str=0;if(t.strength){read_tint(t,pre,str);set_tint(pre,(str+1u)%unsigned(kStrengths.size()));}break;}if(!out_){region_strength_[cust_region_]=(region_strength_[cust_region_]+1u)%unsigned(kStrengths.size());emit_appearance();}break;
        case RowId::emblem:looks::emblem=std::uint8_t((looks::emblem+(back_?adorn::emblem_count-1:1))%adorn::emblem_count);++looks::revision;looks::save();break;
        case RowId::mask:looks::mask=std::uint8_t((looks::mask+(back_?adorn::mask_count-1:1))%adorn::mask_count);++looks::revision;looks::save();break;
        case RowId::aura:looks::aura=std::uint8_t((looks::aura+(back_?looks::aura_count-1:1))%looks::aura_count);++looks::revision;looks::save();break;
        case RowId::emblem_color:case RowId::mask_color:case RowId::aura_color:{auto& t=id==RowId::aura_color?looks::aura_tint:id==RowId::mask_color?looks::mask_tint:looks::emblem_tint;unsigned c=0,q=0;if(t.strength)read_tint(t,c,q);c=(c+(back_?unsigned(kPresets.size())-1u:1u))%unsigned(kPresets.size());t=c?paint::Tint{kPresets[c].r,kPresets[c].g,kPresets[c].b,255}:paint::Tint{};++looks::revision;looks::save();break;}
        case RowId::cust_reset:if(painted()){looks::clear();break;}if(!out_){region_preset_.fill(0);region_strength_.fill(3);emit_appearance();}break;
        case RowId::cust_dual_canes:if(!out_){dual_canes_=!dual_canes_;emit_appearance();}break;
        case RowId::cnr_cop:if(!out_)out_=Command{Command::Kind::cnr_action,{},{},{},CnrAction{CnrAction::Kind::set_team,cnr05469::Team::cops}};break;
        case RowId::cnr_robber:if(!out_)out_=Command{Command::Kind::cnr_action,{},{},{},CnrAction{CnrAction::Kind::set_team,cnr05469::Team::robbers}};break;
        case RowId::cnr_spectate:if(!out_)out_=Command{Command::Kind::cnr_action,{},{},{},CnrAction{CnrAction::Kind::set_team,cnr05469::Team::none}};break;
        case RowId::cnr_start:if(!out_)out_=Command{Command::Kind::cnr_action,{},{},{},CnrAction{CnrAction::Kind::start,cnr05469::Team::none}};break;
        case RowId::cnr_stop:if(!out_)out_=Command{Command::Kind::cnr_action,{},{},{},CnrAction{CnrAction::Kind::stop,cnr05469::Team::none}};break;
        case RowId::media_item:media::menu_pick(page_==Page::films,int(slot));show(false);break;
        case RowId::media_stop:media::menu_pick(page_==Page::films,-1);show(false);break;
        case RowId::media_folder:media::menu_folder();break;
        case RowId::back:return_main();break;
        case RowId::close:show(false);break;
        default:
            if(auto o=as_option(id);o&&!out_){
                if(auto q=menu_.propose(*o,!menu_.enabled(*o)))
                    out_=Command{Command::Kind::option,{},*q,{},{}};
            }
            break;
        }
        clamp();
    }
public:
    explicit Panel(EndpointPolicy policy={}):policy_(policy){policy_.room_code_limit=std::clamp(policy_.room_code_limit,4u,28u);}
    // An explicitly configured CLI/env start adopts the same pending UI state
    // and returns one intent to the existing owner. It does NOT enqueue a
    // duplicate start or open a separate connection.
    std::optional<lb::Intent> configured_start(lb::Role role,std::string_view code,std::string_view address,unsigned port,bool lan=false){
        if(out_||code.size()>policy_.room_code_limit||(lan&&!policy_.explicit_private_lan_supported))return {};
        const bool trusted=lan&&policy_.explicit_private_lan_supported;
        if(!lb::endpoint_valid(address,trusted))return {};
        auto r=menu_.request_start(role,code,address,port,trusted);if(!r)return {};
        lan_opt_in_=trusted;
        code_=active_code_=r->code;address_=bound_address_=r->address;port_=std::to_string(r->port);actual_port_=r->port;
        observed_revision_=0;last_context_.reset();return_main();error_.clear();return r;
    }
    const lb::Menu& model()const noexcept{return menu_;}
    void native_surface_mask(U16 mask)noexcept{surface_mask_=mask&custom05469::all_parts;}
    bool limited_proximity_allowed()const noexcept{return proximity_gate()==lb::Gate::allowed;}
    bool visible()const noexcept{return menu_.visible();}
    bool editing()const noexcept{return edit_!=EditField::none;}
    void open_at(int kind){return_main();page_=kind==4?Page::songs:kind==5?Page::films:Page::customize;selected_=top_=0;show(true);if(kind!=6&&rows().size()>1)selected_=1;}   // walked up to a DJ table, a TV or the mirror
    bool dressing()const{   // the camera in front; in the shop the player tries on what is chosen in the list
        const bool shop=visible()&&page_==Page::shop;clothes::look_shelf=-1;
        if(shop&&selected_>=1&&selected_<=unsigned(clothes::counts[shelf_]))clothes::look_shelf=shelf_,clothes::look_item=int(selected_);
        return shop||(visible()&&page_==Page::customize);}
    void test_shop(int shelf,int n){show(true);page_=Page::shop;shelf_=shelf;selected_=unsigned(n);clamp();}   // tests
    void test_customize(unsigned row){show(true);page_=Page::customize;selected_=row;top_=row>7?row-7:0;}   // tests
    void test_press(const char* what,int times){   // tests: the same as pressing Enter on that row
        for(int n=0;n<times;++n){show(true);page_=Page::customize;const auto r=rows();bool hit=false;for(unsigned i=0;i<r.size();++i)if(r[i].label.rfind(what,0)==0&&r[i].selectable){selected_=i;select(r[i].id,r[i].slot);hit=true;break;}
            std::fprintf(stderr,"[Menu] %s: %s\n",what,hit?"chosen":"not in the menu");}
        for(const auto& r:rows())std::fprintf(stderr,"[Menu] row %s%s\n",r.label.c_str(),r.selectable?"":" (grey)");show(false);}
    void show(bool open){
        if(!open)end_edit(false);
        menu_.show(open);if(open)clamp();
    }
    void input(Input in){
        if(in.toggle){show(!visible());return;}
        if(!visible())return;
        if(editing()){
            if(in.back){end_edit(false);return;}
            if(in.commit_edit){end_edit(true);return;}
            auto& text=field(edit_);
            if(in.clear)text.clear();
            if(in.erase&&!text.empty())text.pop_back();
            const auto chars=palette(edit_);
            if(!chars.empty()){
                if(in.left&&!in.right)palette_index_=(palette_index_+static_cast<unsigned>(chars.size())-1)%static_cast<unsigned>(chars.size());
                if(in.right&&!in.left)palette_index_=(palette_index_+1)%static_cast<unsigned>(chars.size());
                if(in.add_palette)append(chars[palette_index_]);
            }
            if(in.typed)append(in.typed);
            return;
        }
        if(in.back){if(page_==Page::songs||page_==Page::films)show(false);else if(page_!=Page::main)return_main();else show(false);return;}
        const auto r=rows();if(r.empty())return;
        if(in.up&&!in.down)selected_=(selected_+static_cast<unsigned>(r.size())-1)%static_cast<unsigned>(r.size());
        if(in.down&&!in.up)selected_=(selected_+1)%static_cast<unsigned>(r.size());
        clamp();
        if(in.up||in.down)ask_slot_=0;
        // Left and right turn through colours, outfits and parts.
        if(page_==Page::shop&&(in.left!=in.right)&&r[selected_].id==RowId::shelf){select(RowId::shelf);return;}
        if(page_==Page::customize&&(in.left!=in.right)&&r[selected_].selectable)switch(r[selected_].id){case RowId::outfit:case RowId::emblem:case RowId::emblem_color:case RowId::mask:case RowId::mask_color:case RowId::aura:case RowId::aura_color:case RowId::wardrobe:case RowId::play_as:case RowId::cust_region:case RowId::cust_color:back_=in.left;select(r[selected_].id);back_=false;return;default:break;}
        if(in.choose&&r[selected_].selectable)select(r[selected_].id,r[selected_].slot);
    }
    std::optional<Command> take_command(){
        auto r=std::move(out_);out_.reset();return r;
    }
    // Called by existing single SessionBus owner on simulation thread, even
    // when panel hidden. No second bus, no implicit socket/listener, no poll().
    // ticket is the actual operation that owns this transport.
    bool observe_bus(U64 ticket,bool ready,const sb::SessionContext& context,U16 bound_port=0){
        if(ticket!=menu_.ticket())return false;
        const auto current=menu_.state();
        if(!ready){
            if(active_room(current)){
                if(const auto* r=menu_.room();r&&menu_.lost(r->self.session)){clear_active();return_main();return true;}
            }
            return false; // still pending; actual rejection/timeout callback decides
        }
        auto ct=lb::context_from(context);
        if(last_context_&&*last_context_==ct&&active_room(current)){if(bound_port)actual_port_=bound_port;return true;}
        if(observed_revision_==std::numeric_limits<U64>::max())return false;
        const auto next=observed_revision_+1;
        const bool ok=pending(current)? menu_.admitted(ticket,ct,next,true):
            active_room(current)?menu_.observe(ct,next):false;
        if(!ok)return false;
        observed_revision_=next;last_context_=ct;
        if(bound_port)actual_port_=bound_port;
        error_.clear();clamp();return true;
    }
    bool begin_reconnect(U64 ticket){
        const auto* old=menu_.room();if(!old||!menu_.reconnect(ticket,old->self.session))return false;
        last_context_.reset();observed_revision_=0;cnr_={};return_main();error_.clear();return true;
    }
    bool abandon_reconnect(U64 ticket){
        if(!menu_.abandon_reconnect(ticket))return false;
        clear_active();return_main();return true;
    }
    bool sent_away(U64 ticket,sb::RejectReason reason){
        const auto* r=menu_.room();if(ticket!=menu_.ticket()||!r||!menu_.lost(r->self.session,lb::admission_failure(reason)))return false;
        clear_active();return_main();return true;
    }
    bool admission_rejected(U64 ticket,sb::RejectReason reason){
        auto why=lb::admission_failure(reason);
        if(!menu_.rejected(ticket,why))return false;
        clear_active();return_main();return true;
    }
    bool closed(U64 ticket){
        if(!menu_.stopped(ticket))return false;
        clear_active();return_main();return true;
    }
    bool apply_authoritative_options(lb::Options o){return menu_.apply_options(o);}
    void observe_cnr(const cnr05469::Snapshot& s){cnr_=s;}
    bool confirm_catalog(lb::Identity authority,U64 for_roster,std::span<const custom05469::Character> ids,
                         const custom05469::Catalog& local){
        return menu_.confirm_catalog(authority,for_roster,ids,local);
    }
    View view()const{
        View v{};v.title="SLY 3 CO-OP / PRIVATE ROOM";
        // Show actual connection state. Code is a room selector displayed only
        // locally. Do not log or publish it in diagnostics.
        v.facts.push_back(std::string(menu_.status_label()));
        if(active_room(menu_.state())&&page_!=Page::customize){
            v.facts.push_back("Code: "+active_code_);
            v.facts.push_back(bound_address_+":"+ (actual_port_?std::to_string(actual_port_):std::string("(awaiting port)")));
            if(page_==Page::roster){
                for(auto& row:menu_.roster()){
                    std::string s="Seat "+std::to_string(unsigned(row.slot)+1)+": ";
                    if(!row.present)s+="Empty";
                    else{
                        s+=chat::room.name(row.slot)+(row.host?" (host)":"");
                        if(row.local)s+=" (you)";
                    }
                    v.facts.push_back(std::move(s));
                }
            }else if(page_==Page::options){
                v.facts.push_back(menu_.feature(lb::Feature::hero)==lb::Gate::allowed?
                    "Hero: compatible catalog required":"Hero: native capability unavailable");
                v.facts.push_back(menu_.feature(lb::Feature::appearance)==lb::Gate::allowed?
                    "Appearance: verified local models only":"Appearance: native capability unavailable");
            }else if(page_==Page::cnr){
                v.facts.push_back("Police catch robbers with two hits. The key frees everyone from jail.");
                v.facts.push_back("Mode: "+cnr_phase_name(cnr_.phase)+"  Score C:"+std::to_string(cnr_.cops_score)+" - R:"+std::to_string(cnr_.robbers_score));
                const unsigned secs=(cnr_.phase==cnr05469::Phase::countdown?cnr_.countdown_left:cnr_.round_left)/cnr05469::ticks_per_second;
                v.facts.push_back("Timer: "+std::to_string(secs/60)+":"+(secs%60<10?"0":"")+std::to_string(secs%60));
                if(const auto* r=menu_.room();r&&r->self.slot<cnr05469::max_players){
                    const auto& me=cnr_.members[r->self.slot];
                    v.facts.push_back("Your role: "+cnr_team_name(me.team)+(me.jailed?" (in jail)":""));
                }
            }
        }else if(pending(menu_.state()))v.facts.push_back("Waiting for SessionBus admission...");
        if(page_==Page::customize){
            if(painted()){v.facts.push_back(std::string("Colors for ")+looks::names[unsigned(looks::playing)]+". Friends see them.");}
            else{v.facts.push_back("Stock Sly color regions; no new outfits or character switch.");
            v.facts.push_back(region_loaded()?"Selected region loaded locally":"Preference saved; selected region awaits local Sly surface.");
            if(kRegions[cust_region_].part==custom05469::Part::name_label)v.facts.push_back("Name tag is a shared player marker, not a material.");
            v.facts.push_back(room_appearance_protocol()?"Verified regions proposed to host; awaiting acceptance.":"Local preferences available offline.");}
        }
        if(page_==Page::people)v.title="CHARACTERS",v.facts={places::people_note};if(page_==Page::lands)v.title="TRAVEL",v.facts={places::lands_note};
        v.narrow=page_==Page::customize||page_==Page::shop;if(v.narrow)v.title="YOUR LOOK";if(page_==Page::shop){v.title="CLOTHING SHOP";v.facts={"You have "+std::to_string(clothes::coins)+" coins",clothes::said.empty()?"Enter: buy, put on or take off":clothes::said};}if(page_==Page::songs)v.title="DJ TABLE";if(page_==Page::films)v.title="TV";if(page_==Page::songs)v.facts={"DJ table: everybody hears it, louder near the table."};if(page_==Page::films)v.facts={"TV: everybody sees the same film."};
        v.rows=rows();v.selected=selected_;v.top=top_;
        if(editing()){
            const auto chars=palette(edit_);std::string name=edit_==EditField::code?"Code":edit_==EditField::address?"Address":"Port";
            v.facts.push_back("Edit "+name+": "+field(edit_)+"_");
            if(!chars.empty())v.facts.push_back(std::string("Pad character: ")+chars[palette_index_]);
            v.hint="Type / Backspace / Delete. Enter or Start: OK. Pad Left/Right + Cross.";
        }else v.hint=v.narrow?"Arrows, Enter / Cross. Esc / Circle: back.":"F4: close / open. Arrows or D-pad + Enter / Cross. Esc / Circle: back.";
        v.error=error_.empty()?std::string(menu_.failure_label()):error_;
        return v;
    }
};
// Optional pure local input fence. Never pass remote or scripted inputs to it.
// Suppress menu's held button actions until release and neutralize captured sticks.
struct LocalInput{
    U16 buttons{};std::array<float,4> sticks{};
};
class InputFence{
    U16 held_until_release_{};
    std::array<bool,4> neutral_until_release_{};
public:
    LocalInput filter(LocalInput x,bool capture)noexcept{
        if(capture){
            held_until_release_|=x.buttons;x.buttons=0;
            for(unsigned i=0;i<4;i++){neutral_until_release_[i]=neutral_until_release_[i]||std::fabs(x.sticks[i])>0.2f;x.sticks[i]=0;}
            return x;
        }
        held_until_release_&=x.buttons;
        x.buttons=static_cast<U16>(x.buttons&~held_until_release_);
        for(unsigned i=0;i<4;i++)if(neutral_until_release_[i]){
            if(std::fabs(x.sticks[i])<=0.2f)neutral_until_release_[i]=false;
            x.sticks[i]=0;
        }
        return x;
    }
};
}
