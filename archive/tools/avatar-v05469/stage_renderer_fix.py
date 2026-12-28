"""Original diagnostic fix for the exact v0.5.469 visual renderer patch.
Writes a separate translation unit; does not touch the previous build.
"""
import argparse, hashlib
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
p.add_argument("--renderer",type=Path,required=True)
p.add_argument("--output",type=Path,required=True)
a=p.parse_args()
raw=a.renderer.read_bytes()
t=raw.decode("utf-8").replace("\r\n","\n")
expected="475ed5af94c7a08284f71f4f169e39d749dd11e17cb5437df7471ce58a179875"
if expected not in (hashlib.sha256(raw).hexdigest(),hashlib.sha256(t.encode()).hexdigest()):
    raise SystemExit("Previous merged renderer fingerprint does not match expected v0.5.469 visual source")
def patch(old,new):
    global t
    if t.count(old)!=1:
        raise RuntimeError(f"Expected one renderer anchor: {old[:80]} ({t.count(old)})")
    t=t.replace(old,new,1)
patch("void OpenAvatarSetEntries(const std::vector<SCENEGLOBSET>* p) {openAvatarEntries=p;}",'''void OpenAvatarSetEntries(const std::vector<SCENEGLOBSET>* p) {
    openAvatarEntries=p;
    static bool reported=false;
    if (p && !p->empty() && !reported) {
        reported=true;
        std::fprintf(stderr,"[Avatar renderer] bound %zu staged entries\\n",p->size());
    }
}''')
patch("    s_aextra.clear();\n    if (pv.irtgt < 0 && !pv.fForeground)",'''    s_aextra.clear();
    unsigned avatarParts=0,avatarGroups=0,avatarVisible=0,avatarNoDrawFlag=0,avatarNoPalette=0,
             avatarQueued=0,avatarNoGpu=0,avatarWholeMrd=0,avatarWholeFrustum=0,
             avatarGroupMrd=0,avatarGroupFrustum=0,avatarUnsupported=0;
    const bool avatarMain=openAvatarEntries && pv.irtgt<0 && !pv.fForeground;
    if (pv.irtgt < 0 && !pv.fForeground)''')
patch('''            if (!entry.pglobset || !entry.fTransform) continue;
            const auto& groups=entry.pglobset->aglob;
            for (std::size_t i=0;i<groups.size() && i<entry.amatGlob.size() && i<entry.afVisible.size();++i) {
                if (!entry.afVisible[i] || !groups[i].fDraw) continue;
''','''            ++avatarParts;
            if (!entry.pglobset || !entry.fTransform) continue;
            const auto& groups=entry.pglobset->aglob;
            for (std::size_t i=0;i<groups.size() && i<entry.amatGlob.size() && i<entry.afVisible.size();++i) {
                ++avatarGroups;
                if (!entry.afVisible[i]) continue;
                ++avatarVisible;
                // The native normal pass submits visible groups even without the optional sphere
                // draw record. fDraw is a culling-data flag, not permission to render the geometry.
                if (!groups[i].fDraw) ++avatarNoDrawFlag;
                const auto kind=groups[i].rp & 0x1F;
                const auto& geom=(!groups[i].pgl && groups[i].iglobTemplate>=0 &&
                    std::size_t(groups[i].iglobTemplate)<groups.size()) ?
                    groups[std::size_t(groups[i].iglobTemplate)] : groups[i];
                if (kind>=22 || geom.meshk==MESHK_Effect) {++avatarUnsupported;continue;}
''')
patch("                if (skinned && (i>=entry.aamatBone.size() || entry.aamatBone[i].empty())) continue;",
      "                if (skinned && (i>=entry.aamatBone.size() || entry.aamatBone[i].empty())) {++avatarNoPalette;continue;}")
patch("                s_aextra.push_back(e);", "                s_aextra.push_back(e);\n                ++avatarQueued;")
# Make replacements within the existing extra draw loop only; normal and particle rendering untouched.
start=t.index("    unsigned openDraws=0,openSkins=0;")
stop=t.index('    if (pv.irtgt < 0 && [] { static const bool f = std::getenv("SLY2_PICK")',start)
section=t[start:stop]
def inner(old,new):
    global section
    if section.count(old)!=1: raise RuntimeError(f"Wrong extra-draw anchor: {old}")
    section=section.replace(old,new,1)
inner("        if (!pgeom->pgl) continue;", "        if (!pgeom->pgl) {if(openAvatar) ++avatarNoGpu;continue;}")
inner("if (wholeFade == 0.0f) { ++g_renderstats.cmrd; continue; }",
      "if (wholeFade == 0.0f) {if(openAvatar) ++avatarWholeMrd; ++g_renderstats.cmrd; continue; }")
inner("if (!s_fNoFrustum && outside(x.posBounds, x.sBoundsRadius)) { ++g_renderstats.cculled; continue; }",
      "if (!s_fNoFrustum && outside(x.posBounds, x.sBoundsRadius)) {if(openAvatar) ++avatarWholeFrustum; ++g_renderstats.cculled; continue; }")
inner("if (!FInsideCmMrd(pcmG, posWorld - cam.pos, glob.sMRD, &groupFade)) { ++g_renderstats.cmrd; continue; }",
      "if (!FInsideCmMrd(pcmG, posWorld - cam.pos, glob.sMRD, &groupFade)) {if(openAvatar) ++avatarGroupMrd; ++g_renderstats.cmrd; continue; }")
inner("if (groupFade == 0.0f) { ++g_renderstats.cmrd; continue; }",
      "if (groupFade == 0.0f) {if(openAvatar) ++avatarGroupMrd; ++g_renderstats.cmrd; continue; }")
inner("if (!s_fNoFrustum && outside(posWorld, glob.sRadius * maxScale(x.mat))) { ++g_renderstats.cculled; continue; }",
      "if (!s_fNoFrustum && outside(posWorld, glob.sRadius * maxScale(x.mat))) {if(openAvatar) ++avatarGroupFrustum; ++g_renderstats.cculled; continue; }")
inner('''    if (openDraws) {
        static unsigned samples=0;
        if (++samples==1 || samples%120==0) std::fprintf(stderr,
            "[Avatar renderer] accepted groups=%u skinned=%u\\n",openDraws,openSkins);
    }
''','''    if (avatarMain) {
        static unsigned samples=0;
        if (++samples==1 || samples%120==0) {
            std::fprintf(stderr,"[Avatar renderer] stage parts=%u groups=%u visible=%u noSphereRecord=%u unsupported=%u noPalette=%u queued=%u noGpu=%u wholeMrd=%u wholeFrustum=%u groupMrd=%u groupFrustum=%u camera=(%.1f,%.1f,%.1f)\\n",
                avatarParts,avatarGroups,avatarVisible,avatarNoDrawFlag,avatarUnsupported,avatarNoPalette,
                avatarQueued,avatarNoGpu,avatarWholeMrd,avatarWholeFrustum,avatarGroupMrd,avatarGroupFrustum,
                cam.pos.x,cam.pos.y,cam.pos.z);
        }
    }
    if (openDraws) {
        static unsigned samples=0;
        if (++samples==1 || samples%120==0) std::fprintf(stderr,
            "[Avatar renderer] accepted groups=%u skinned=%u\\n",openDraws,openSkins);
    }
''')
t=t[:start]+section+t[stop:]
a.output.parent.mkdir(parents=True,exist_ok=True)
with a.output.open("x",encoding="utf-8",newline="\n") as f: f.write(t)
print(f"Staged separately: {a.output} SHA256={hashlib.sha256(t.encode()).hexdigest()}")
