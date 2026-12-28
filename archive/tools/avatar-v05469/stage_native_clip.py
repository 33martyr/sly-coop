"""Stage opt-in independent native clip header over the exact R3/R4 visual stage.
Only new private stage files are written; baseline source and working executables remain intact.
"""
import argparse, hashlib, shutil
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
p.add_argument("--visual",type=Path,required=True)
p.add_argument("--stage",type=Path,required=True)
p.add_argument("--native-revision",choices=("initial","validated"),default="initial",help="Validated includes concrete local clip-data readiness fixes from R6")
a=p.parse_args()
raw=a.visual.read_bytes()
t=raw.decode("utf-8").replace("\r\n","\n")
expected="6f0b262ef809843e2cd68d94eec13fc51f7a4b45c5585fe5aca2fc95905a1233"
if expected not in (hashlib.sha256(raw).hexdigest(),hashlib.sha256(t.encode()).hexdigest()):
    raise SystemExit("Previous combined visual-stage fingerprint mismatch")
def patch(old,new):
    global t
    if t.count(old)!=1: raise RuntimeError(f"Expected single source anchor: {old[:80]}")
    t=t.replace(old,new,1)
patch('#include "skin.hpp"', '#include "skin.hpp"\n#include "native_clip.hpp"')
patch("    bool was_visible_=false;",'''    bool was_visible_=false;
    Clock::time_point last_clip_report_{};
    bool native_clip_=[] {
        const auto* v=std::getenv("S2COOP_NATIVE_CLIP");
        return v && std::string_view(v)=="1";
    }();''')
patch("        last_report_={};", "        last_report_={};last_clip_report_={};")
patch("        if (!world || g_transition.fPending || n>markers.size()) { reset(0,nullptr,Hero::sly); return; }",
      '''        if (!world || g_transition.fPending || n>markers.size() ||
            (native_clip_ && (g_transition.fWipeReq || g_transition.wipes!=WIPES_Idle))) {
            reset(0,nullptr,Hero::sly); return;
        }''')
patch("            if (last_peer_!=m.peer || last_motion_!=motion->motion) {",
      "            const bool new_motion=last_peer_!=m.peer || last_motion_!=motion->motion;\n            if (new_motion) {")
patch('''            for (const auto& part : chosen) if (auto item=part.second.place(part.first,target))
                entries_.push_back(std::move(*item));''','''            std::optional<NativeClipFrame> clip;
            if (native_clip_) clip.emplace(player,Root{PosLoWorld(player),sample->yaw},target,motion->motion,
                                           std::chrono::duration<double>(now-phase_).count(),new_motion || now-last_clip_report_>=std::chrono::milliseconds(250));
            for (const auto& part : chosen) if (auto item=part.second.place(part.first,target)) {
                const auto k=part.first.part;
                if (clip && k<alos.size() && k<scene.aglobset.size() &&
                    is_part_of(alos[k],player) && scene.aglobset[k].pglobset==item->pglobset)
                    clip->apply(alos[k],scene.aglobset[k],*item);
                entries_.push_back(std::move(*item));
            }
            if (clip && (new_motion || now-last_clip_report_>=std::chrono::milliseconds(250))) {
                clip->log();last_clip_report_=now;
            }''')
a.stage.mkdir(parents=True,exist_ok=False)
(a.stage/"visual_adapter.hpp").write_text(t,encoding="utf-8",newline="\n")
local=Path(__file__).with_name("native_clip_diagnostics.hpp" if a.native_revision=="validated" else "native_clip.hpp")
shutil.copyfile(local,a.stage/"native_clip.hpp")
for file in a.stage.iterdir():
    print(f"{file}: {hashlib.sha256(file.read_bytes()).hexdigest()}")
