"""Stage R9 Sly double-rise / ordinary cane-swing visual action extension.
No script/controller event application and no damage. R8 remains untouched.
"""
import argparse,hashlib
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
p.add_argument("--source",type=Path,required=True)
p.add_argument("--stage",type=Path,required=True)
a=p.parse_args()
def read(name,expected):
    b=(a.source/name).read_bytes()
    t=b.decode("utf-8").replace("\r\n","\n")
    if expected not in (hashlib.sha256(b).hexdigest(),hashlib.sha256(t.encode()).hexdigest()):
        raise RuntimeError(f"Unexpected R8 fingerprint {name}")
    return t
def patch(t,old,new):
    if t.count(old)!=1: raise RuntimeError(f"Expected single source anchor: {old[:80]}")
    return t.replace(old,new,1)
m=read("motion.hpp","4d243b4335dbb38ae8693e162359138c6ec2a7449409c5584c318f081cff48e1")
n=read("native_clip.hpp","11f385eba83585f68238600b5b88875f1f3d4e721b4d81d2b4cb7191129c1032")
v=read("visual_adapter.hpp","bed6b99d905417eb819e08831c69cb429f74a93c421e2e44d5c5d77d2615821c")
m=patch(m,'#include "step.h"','#include "step.h"\n#include "actor.h"')
m=patch(m,"rise = 4, fall = 5 };","rise = 4, fall = 5, double_rise = 6, attack = 7 };")
m=patch(m,"if (h < 1 || h > 3 || m < 1 || m > 5) return 0;","if (h < 1 || h > 3 || m < 1 || m > 7 || (m>5 && h!=1)) return 0;")
m=patch(m,"if (h == 0 || m < 1 || m > 5) return {};","if (h == 0 || m < 1 || (m>5 && h!=1)) return {};")
m=patch(m,'''    const auto m = choose_motion(step->pxpFloor != nullptr, v.x, v.y, v.z);
    if (!m || !std::isfinite(yaw)) return {};
    return Observation{yaw, wire_action({*hero, *m})};''','''    auto m = choose_motion(step->pxpFloor != nullptr, v.x, v.y, v.z);
    if (!m || !std::isfinite(yaw)) return {};
    // Native local classification only. Motor authority remains separate.
    if (*hero==Hero::sly) if(auto* sly=PslyFromLo(live)) {
        if(step->pxpFloor && sly->mode>=12 && sly->mode<=21) m=Motion::attack;
        else if(!step->pxpFloor && v.z>0.0f && (sly->jump.state==2 || sly->jump.state==3)) m=Motion::double_rise;
    }
    return Observation{yaw, wire_action({*hero, *m})};''')
n=patch(n,'''        case Motion::rise:
        case Motion::fall: {
            const auto& clips=m==Motion::rise?hero->jump.apasegJump:hero->jump.apasegFall;''',
'''        case Motion::rise:
        case Motion::fall:
        case Motion::double_rise: {
            // Native double jump SetJumpKind(...,6) enters animation state 2/3 (fall segment family).
            // Restart the locally authored segment on our distinct double-rise action; no new clip is fabricated.
            const auto& clips=m==Motion::rise?hero->jump.apasegJump:hero->jump.apasegFall;''')
n=patch(n,'''        case Motion::idle:
            if (hero->psmIdle)''','''        case Motion::attack:
            // Canonical standing Square swing mode12: named, pinned local part map entry.
            // No remote part index, direction-specific combo, projectile or hit event is accepted.
            for(const auto& [key,object]:hero->palo->apart) if(key==0x1CE0u) {
                if(auto* swing=dynamic_cast<ASEG*>(object);usable(swing)) return swing;
            }
            break;
        case Motion::idle:
            if (hero->psmIdle)''')
v=patch(v,"std::array<std::deque<Frame>, 5> library_{};","std::array<std::deque<Frame>, 7> library_{};")
v=patch(v,"for (Motion m : {Motion::rise,Motion::fall}) for (double t : {0.0,0.2,0.4})","for (Motion m : {Motion::rise,Motion::fall,Motion::double_rise,Motion::attack}) for (double t : {0.0,0.2,0.4})")
a.stage.mkdir(parents=True,exist_ok=False)
for name,body in (("motion.hpp",m),("native_clip.hpp",n),("visual_adapter.hpp",v)):
    b=body.encode("utf-8")
    (a.stage/name).write_bytes(b)
    print(f"{name}: {hashlib.sha256(b).hexdigest()}")
