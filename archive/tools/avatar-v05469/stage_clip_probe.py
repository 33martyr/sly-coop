"""Optional test-only native clip probe. Stage over the exact R6 diagnostics and visual header.
Probe does not submit its geometry, modify actors or overwrite source. No normal launcher enables it.
"""
import argparse, hashlib
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
p.add_argument("--source",type=Path,required=True,help="R6 avatar-v05469 header directory")
p.add_argument("--stage",type=Path,required=True,help="new private staging directory")
a=p.parse_args()
def read(name,expected):
    b=(a.source/name).read_bytes()
    text=b.decode("utf-8").replace("\r\n","\n")
    if expected not in (hashlib.sha256(b).hexdigest(),hashlib.sha256(text.encode()).hexdigest()):
        raise RuntimeError(f"Unexpected R6 fingerprint: {name}")
    return text
v=read("visual_adapter.hpp","c607b352518ab6bdc6333914c0b837c7eb26bdfac6ef82ab9f0327f0bca904f4")
h=read("native_clip.hpp","c9696751d8caf062863ef6bccff960ac9b00d4f99667e923913ff1e7e8414160")
def patch(s,old,new):
    if s.count(old)!=1: raise RuntimeError(f"Unexpected probe anchor: {old[:80]}")
    return s.replace(old,new,1)
h=patch(h,"    void log() const {","    void log(const char* label=\"Avatar clip\") const {")
h=patch(h,'std::fprintf(stderr,"[Avatar clip] motion=%u fallback reason=', 'std::fprintf(stderr,"[%s] motion=%u fallback reason=')
h=patch(h,'               unsigned(motion_),status_,candidates_', '               label,unsigned(motion_),status_,candidates_')
h=patch(h,'std::fprintf(stderr,"[Avatar clip] motion=%u clip=', 'std::fprintf(stderr,"[%s] motion=%u clip=')
h=patch(h,'            unsigned(motion_),clip_->oid,t_,data_->tMax,','            label,unsigned(motion_),clip_->oid,t_,data_->tMax,')
v=patch(v,"    Clock::time_point last_clip_report_{};",'''    Clock::time_point last_clip_report_{};
    bool probe_done_=false;
    bool probe_enabled_=[] {
        const auto* v=std::getenv("S2COOP_CLIP_PROBE");
        return v && std::string_view(v)=="1";
    }();''')
v=patch(v,"        last_report_={};last_clip_report_={};","        last_report_={};last_clip_report_={};probe_done_=false;")
v=patch(v,"            if (skinned && !captured.empty()) {",'''            if (skinned && !captured.empty()) {
                // Optional LOCAL diagnostic only: evaluate falling/rising palettes and discard them.
                // This does not inject inputs, move a peer, change the normal visual or serve gameplay.
                if (probe_enabled_ && !probe_done_) {
                    probe_done_=true;
                    for (Motion m : {Motion::rise,Motion::fall}) for (double t : {0.0,0.2,0.4}) {
                        NativeClipFrame probe(player,origin,origin,m,t,true);
                        for (const auto& part:captured) if (auto item=part.second.place(part.first,origin)) {
                            const auto k=part.first.part;
                            if (k<alos.size() && k<scene.aglobset.size() &&
                                is_part_of(alos[k],player) && scene.aglobset[k].pglobset==item->pglobset)
                                probe.apply(alos[k],scene.aglobset[k],*item);
                        }
                        probe.log("Avatar clip probe");
                    }
                }''')
a.stage.mkdir(parents=True,exist_ok=False)
for name,value in (("native_clip.hpp",h),("visual_adapter.hpp",v)):
    b=value.encode("utf-8")
    (a.stage/name).write_bytes(b)
    print(f"{name}: {hashlib.sha256(b).hexdigest()}")
