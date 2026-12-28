"""Stage OPTIONAL render-only experiment on a built v0.5.469 presence source.
Does not modify the source/build arguments. Only writes into a new private stage directory.
No game data, profiles, installed executables or assets are accessed.
"""
from pathlib import Path
import argparse, shutil, hashlib

def replace_once(text, old, new):
    if text.count(old)!=1:
        raise RuntimeError(f"Expected exactly one pinned-source anchor, got {text.count(old)}: {old[:80]}")
    return text.replace(old,new,1)

def read(root, rel, digest):
    f=root/rel
    raw=f.read_bytes()
    # Different checkouts may use CRLF. Check canonical LF source or identical bytes.
    if hashlib.sha256(raw.replace(b"\r\n", b"\n")).hexdigest()!=digest and hashlib.sha256(raw).hexdigest()!=digest:
        raise RuntimeError(f"Unexpected source fingerprint: {f}")
    return raw.decode("utf-8").replace("\r\n","\n")

def stage(base:Path, dst:Path):
    local=Path(__file__).parent
    game=read(base,"game.cpp","417213f30d32d19280367bbae5c6170e71d74c0de0ac62d2cdfc6431d01ae377")
    render=read(base,"render.cpp","f2aa4662656c397aacF9ef30a9bb69e331139af80615d8e2d1f8756f635fdfe3".lower())
    adapter=read(base,"open-sly-presence/adapter.inc","bf0f36d9b026b340431430cbfa8c123d1f7c07d624f78ba84797abe6f4360ad8")

    adapter=replace_once(adapter,'#include "game_bridge.hpp"',
                         '#include "game_bridge.hpp"\n#include "avatar-v05469/visual_adapter.hpp"')
    adapter=replace_once(adapter,'    bool was_connected_{};', '''    slycoop::avatar05469::VisualStage avatars_;
    bool was_connected_{};''')
    adapter=replace_once(adapter,'                    sample=slycoop::bridge::LocalSample{static_cast<std::uint32_t>(sampled_world_),\n                                                       {p.x,p.y,p.z,0.0,0}};',
      '''                    const auto observation=slycoop::avatar05469::observe_local(actor);
                    sample=slycoop::bridge::LocalSample{static_cast<std::uint32_t>(sampled_world_),
                        {p.x,p.y,p.z,observation?observation->yaw:0.0,observation?observation->animation:std::uint16_t(0)}};''')
    adapter=replace_once(adapter,'    void draw(const CAMERA& view,int width,int height) {',
      '''    void captureAvatars(SW* world,const SCENE& scene,const std::vector<ALO*>& alos) {
        avatars_.update(world,scene,alos,room_.get());
    }
    void renderAvatars(const SCENE& scene, const CAMERA& cam, const RENDEROPTS& opts, bool allow) {
        if (allow) {
            slycoop::avatar05469::VisualStage::ScopedDraw draw(avatars_);
            RenderScene(scene,cam,opts);
        } else RenderScene(scene,cam,opts);
    }
    void draw(const CAMERA& view,int width,int height) {''')
    adapter=adapter.replace("(cosmetic markers only)","(experimental visual presence; no gameplay co-op)")
    game=replace_once(game,'            static const bool s_fDrawAll = std::getenv("SLY2N_DRAWALL") != nullptr;  // debug: every glob set',
      '''            openPresence.captureAvatars(psw.get(),scene,apalo);
            static const bool s_fDrawAll = std::getenv("SLY2N_DRAWALL") != nullptr;  // debug: every glob set''')
    game=replace_once(game,'                else RenderScene(scene, cam, opts);',
      '                else openPresence.renderAvatars(scene,cam,opts,!fVr);')

    render=replace_once(render,'constinit PFNEXTRADRAWS g_pfnExtraDraws = nullptr;', '''constinit PFNEXTRADRAWS g_pfnExtraDraws = nullptr;
namespace {
const std::vector<SCENEGLOBSET>* openAvatarEntries=nullptr;
bool IsOpenAvatarEntry(const SCENEGLOBSET* p) {
    return openAvatarEntries && std::any_of(openAvatarEntries->begin(),openAvatarEntries->end(),
                [&](const auto& entry){return &entry==p;});
}
}
void OpenAvatarSetEntries(const std::vector<SCENEGLOBSET>* p) {openAvatarEntries=p;}''')
    render=replace_once(render,'        CollectHackSwarmDraws(scene, s_aextra);',
      '''        CollectHackSwarmDraws(scene, s_aextra);
        if (openAvatarEntries) for (const auto& entry : *openAvatarEntries) {
            if (!entry.pglobset || !entry.fTransform) continue;
            const auto& groups=entry.pglobset->aglob;
            for (std::size_t i=0;i<groups.size() && i<entry.amatGlob.size() && i<entry.afVisible.size();++i) {
                if (!entry.afVisible[i] || !groups[i].fDraw) continue;
                // Only complete rigid or skinned groups; a missing palette must never render a deformed mesh.
                const bool skinned=!groups[i].abone.empty() ||
                    (groups[i].iglobTemplate>=0 && std::size_t(groups[i].iglobTemplate)<groups.size() &&
                     !groups[std::size_t(groups[i].iglobTemplate)].abone.empty());
                if (skinned && (i>=entry.aamatBone.size() || entry.aamatBone[i].empty())) continue;
                EXTRADRAW e;
                e.psgs=&entry; e.iglob=i; e.mat=entry.amatGlob[i]; e.alpha=1.0f;
                e.fBounds=entry.fBounds; e.posBounds=entry.posBounds; e.sBoundsRadius=entry.sBoundsRadius; e.sMRD=entry.sMRD;
                s_aextra.push_back(e);
            }
        }''')
    render=replace_once(render,'    for (const EXTRADRAW& x : s_aextra)\n    {\n        const GLOBSET& gs = *x.psgs->pglobset;',
      '''    unsigned openDraws=0,openSkins=0;
    for (const EXTRADRAW& x : s_aextra)
    {
        const bool openAvatar=IsOpenAvatarEntry(x.psgs);
        const GLOBSET& gs = *x.psgs->pglobset;''')
    render=replace_once(render,'        rec.pmat = pmatBillboard(x.mat, glob.rtck);',
      '''        rec.pmat = pmatBillboard(x.mat, glob.rtck);
        if (openAvatar) {
            if (x.iglob < x.psgs->aamatBone.size() && !x.psgs->aamatBone[x.iglob].empty()) {
                rec.pamatBone=&x.psgs->aamatBone[x.iglob];
                ++openSkins;
            }
            ++openDraws;
        }''')
    render=replace_once(render,'    if (pv.irtgt < 0 && [] { static const bool f = std::getenv("SLY2_PICK") != nullptr; return f; }())',
      '''    if (openDraws) {
        static unsigned samples=0;
        if (++samples==1 || samples%120==0) std::fprintf(stderr,
            "[Avatar renderer] accepted groups=%u skinned=%u\\n",openDraws,openSkins);
    }
    if (pv.irtgt < 0 && [] { static const bool f = std::getenv("SLY2_PICK") != nullptr; return f; }())''')
    dst.mkdir(parents=True,exist_ok=False)
    (dst/"open-sly-presence").mkdir()
    (dst/"avatar-v05469").mkdir()
    for name in ("motion.hpp","skin.hpp","visual_adapter.hpp"):
        shutil.copyfile(local/name,dst/"avatar-v05469"/name)
    for name,text in (("game.cpp",game),("render.cpp",render),("open-sly-presence/adapter.inc",adapter)):
        (dst/name).write_text(text,encoding="utf-8",newline="\n")
    print(f"Created separate patched translation units in {dst}")

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--source",type=Path,required=True,help="Existing pinned presence-edited SafeHouse Sly2-Release source")
    p.add_argument("--stage",type=Path,required=True,help="New private directory, must not already exist")
    a=p.parse_args()
    stage(a.source.resolve(strict=True),a.stage.resolve())
