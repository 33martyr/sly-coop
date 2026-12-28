"""Stage R8 defensive avatar identities and a strictly diagnostic world-position audit.
No fake position offsets or hiding close peers. Does not write R7 source or executables.
"""
import argparse,hashlib,shutil
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
p.add_argument("--source",type=Path,required=True,help="Exact delivered R7 overlay source directory")
p.add_argument("--stage",type=Path,required=True,help="New private output directory")
a=p.parse_args()
def read(name,expected):
    b=(a.source/name).read_bytes()
    t=b.decode("utf-8").replace("\r\n","\n")
    if expected not in (hashlib.sha256(b).hexdigest(),hashlib.sha256(t.encode()).hexdigest()):
        raise RuntimeError(f"Unexpected delivered R7 fingerprint: {name}")
    return t
def patch(t,old,new):
    if t.count(old)!=1: raise RuntimeError(f"Expected single source anchor: {old[:80]}")
    return t.replace(old,new,1)
v=read("avatar-v05469/visual_adapter.hpp","5177d5070af0ca0f8446c4c481c320b88f71db0d0233b58acd2fbe4cb9a082e9")
adapter=read("open-sly-presence/adapter.inc","e9138e3d102eba44880cee7be5bab2e64419ab370ff24404882131c93c35ebed")
v=patch(v,'#include "native_clip.hpp"','#include "native_clip.hpp"\n#include "placement_audit.hpp"')
v=patch(v,"    Clock::time_point last_clip_report_{};",'''    Clock::time_point last_clip_report_{},last_audit_report_{};
    bool audit_enabled_=[] {
        const auto* v=std::getenv("S2COOP_AVATAR_AUDIT");
        return v && std::string_view(v)=="1";
    }();''')
v=patch(v,"        last_report_={};last_clip_report_={};probe_done_=false;",
          "        last_report_={};last_clip_report_={};last_audit_report_={};probe_done_=false;")
v=patch(v,"                const std::array<slycoop::bridge::Marker,slycoop::state::max_players>& markers, std::size_t n) {",
          "                const std::array<slycoop::bridge::Marker,slycoop::state::max_players>& markers, std::size_t n,unsigned self=255u) {")
v=patch(v,'''        for (std::size_t i=0;i<n;++i) {
            const auto& m=markers[i];
            const auto motion=read_action(m.pose.animation);''','''        std::array<bool,slycoop::state::max_players> seen_slots{};
        for (std::size_t i=0;i<n;++i) {
            const auto& m=markers[i];
            const unsigned id=unsigned(m.peer);
            if(id>=seen_slots.size() || id==self || seen_slots[id]) continue;
            seen_slots[id]=true;
            const auto motion=read_action(m.pose.animation);''')
v=patch(v,'''            std::optional<NativeClipFrame> clip;
            if (native_clip_) clip.emplace(player,Root{PosLoWorld(player),sample->yaw},target,motion->motion,
                                           std::chrono::duration<double>(now-phase_).count(),new_motion || now-last_clip_report_>=std::chrono::milliseconds(250));
            for (const auto& part : chosen) if (auto item=part.second.place(part.first,target)) {
                const auto k=part.first.part;
                if (clip && k<alos.size() && k<scene.aglobset.size() &&
                    is_part_of(alos[k],player) && scene.aglobset[k].pglobset==item->pglobset)
                    clip->apply(alos[k],scene.aglobset[k],*item);
                entries_.push_back(std::move(*item));
            }''','''            const Root local{PosLoWorld(player),sample->yaw};
            const double age=std::chrono::duration<double>(now-phase_).count();
            const bool report_audit=audit_enabled_ && (new_motion || now-last_audit_report_>=std::chrono::milliseconds(500));
            // Same yaw and phase; change ONLY the origin. A correctly relocated palette must
            // differ from the reference by exactly target-local translation, for every matrix.
            const Root reference{local.origin,target.yaw};
            PlacementAudit audit;
            std::optional<NativeClipFrame> clip, audit_clip;
            if (native_clip_) {
                clip.emplace(player,local,target,motion->motion,age,new_motion || now-last_clip_report_>=std::chrono::milliseconds(250));
                if(report_audit) audit_clip.emplace(player,local,reference,motion->motion,age,false);
            }
            for (const auto& part : chosen) if (auto item=part.second.place(part.first,target)) {
                const auto k=part.first.part;
                // A cached scene index must still refer to the current local rig, not a recycled
                // scene slot or a removed model. Re-capture on the next sample if it does not.
                if (k>=alos.size() || k>=scene.aglobset.size() || !is_part_of(alos[k],player) ||
                    scene.aglobset[k].pglobset!=item->pglobset) continue;
                if (clip) clip->apply(alos[k],scene.aglobset[k],*item);
                if(report_audit) {
                    if(auto comparison=part.second.place(part.first,reference)) {
                        if(audit_clip) audit_clip->apply(alos[k],scene.aglobset[k],*comparison);
                        audit.compare(*item,*comparison,target.origin-local.origin);
                    } else ++audit.mismatches;
                }
                entries_.push_back(std::move(*item));
            }
            if(report_audit) {
                const auto d=target.origin-local.origin;
                const auto* role=std::getenv("S2COOP_ROLE");
                std::fprintf(stderr,"[Avatar position audit] role=%s self=%u peer=%u world=%u local=(%.2f,%.2f,%.2f) target=(%.2f,%.2f,%.2f) delta=(%.2f,%.2f,%.2f) planar=%.2f groups=%zu matrices=%zu bones=%zu maxError=%.6f mismatch=%zu action=%u\\n",
                  role?role:"?",self,id,serial_,local.origin.x,local.origin.y,local.origin.z,
                  target.origin.x,target.origin.y,target.origin.z,d.x,d.y,d.z,std::hypot(d.x,d.y),entries_.size(),
                  audit.rigid,audit.bones,audit.max_error,audit.mismatches,unsigned(motion->motion));
                last_audit_report_=now;
            }''')
adapter=patch(adapter,'''        if (motorRequested_) return motor_ ? motor_->peers(world,markers) : 0;
        return room_ ? room_->markers(markers) : 0;''','''        std::optional<slycoop::state::PlayerId> self;
        std::size_t n=0;
        if(motorRequested_) {
            if(!motor_ || !(self=motor_->render_self())) return 0;
            n=motor_->peers(world,markers);
        } else n=room_ ? room_->markers(markers):0;
        if(n>markers.size()) return 0;
        std::array<bool,slycoop::state::max_players> seen{};
        std::size_t count=0;
        for(std::size_t i=0;i<n;++i) {
            const auto& m=markers[i];const unsigned id=unsigned(m.peer);
            if(id>=seen.size() || seen[id] || (self && m.peer==*self) ||
                !std::isfinite(m.pose.x) || !std::isfinite(m.pose.y) || !std::isfinite(m.pose.z) ||
                !std::isfinite(m.pose.yaw_radians)) continue;
            seen[id]=true;markers[count++]=m;
        }
        return count;''')
adapter=patch(adapter,"        avatars_.update(world,scene,alos,markers,count);",'''        const auto self=motorRequested_&&motor_?motor_->render_self():std::nullopt;
        avatars_.update(world,scene,alos,markers,count,self?unsigned(*self):255u);''')
a.stage.mkdir(parents=True,exist_ok=False)
(a.stage/"avatar-v05469").mkdir()
(a.stage/"open-sly-presence").mkdir()
for name,body in (("avatar-v05469/visual_adapter.hpp",v),("open-sly-presence/adapter.inc",adapter)):
    (a.stage/name).write_text(body,encoding="utf-8",newline="\n")
shutil.copyfile(Path(__file__).with_name("placement_audit.hpp"),a.stage/"avatar-v05469/placement_audit.hpp")
for d in a.stage.rglob("*"):
    if d.is_file(): print(f"{d}: {hashlib.sha256(d.read_bytes()).hexdigest()}")
