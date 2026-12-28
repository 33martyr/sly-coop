// Standalone math/ABI fixtures. Builds against the tagged headers, not the game or its data.
#include "skin.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace slycoop::avatar05469;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(false)
namespace {
glm::mat4 translate(float x,float y,float z) {
    glm::mat4 m(1); m[3]=glm::vec4(x,y,z,1); return m;
}
bool at(const glm::vec3& a, const glm::vec3& b) { return glm::length(a-b)<0.002f; }
glm::vec3 pos(const glm::mat4& m) { return glm::vec3(m[3]); }
void allowlist() {
    for (unsigned i=0;i<65536;i++) {
        const auto d=read_action(static_cast<std::uint16_t>(i));
        const bool valid=(i>=0xA011 && i<=0xA015) || (i>=0xA021 && i<=0xA025) || (i>=0xA031 && i<=0xA035);
        CHECK(bool(d)==valid);
        if (d) CHECK(wire_action(*d)==i);
    }
    CHECK(hero_from_class(0x35)==Hero::sly && hero_from_class(0x36)==Hero::murray &&
          hero_from_class(0x37)==Hero::bentley && !hero_from_class(0x34) && !hero_from_class(-1));
    CHECK(wire_action({static_cast<Hero>(255),Motion::idle})==0);
    CHECK(choose_motion(true,0,0,200)==Motion::idle);
    CHECK(choose_motion(true,30,40,0)==Motion::walk && choose_motion(true,0,300,0)==Motion::run);
    CHECK(choose_motion(false,0,0,1)==Motion::rise && choose_motion(false,0,0,-1)==Motion::fall);
    CHECK(!choose_motion(false,0,std::numeric_limits<float>::quiet_NaN(),0));
}
void placement() {
    // All transforms and blank mesh group objects below are synthetic. No disc/engine is opened.
    const Root source{{100,200,40},float(std::acos(-1.0)*0.5)};
    const auto srcRoot=*detail::basis(source);
    SCENEGLOBSET s;
    s.pglobset=std::make_shared<GLOBSET>(); s.pglobset->aglob.resize(2); s.fTransform=true;
    s.amatGlob={srcRoot*translate(0,0,4),srcRoot*translate(3,0,7)};
    s.aamatBone={{srcRoot*translate(0,0,2),srcRoot*translate(2,0,5)},{}};
    s.afVisible={1,0}; s.fBounds=true; s.posBounds=pos(srcRoot*translate(1,0,3)); s.sBoundsRadius=7; s.sMRD=999;
    s.fPosLight=true; s.posLight=pos(srcRoot*translate(2,0,1));
    // These must not leak into a peer's newly allocated entry.
    s.versionLit=99; s.akeyBake={31,32}; s.gFlash=1.0f;
    const RigKey key{11,Hero::sly,3};
    auto idle=SkinFrame::capture(key,source,s);
    CHECK(idle.has_value());
    // A different local clip phase for the same mesh; two peers get different legs/arms.
    s.aamatBone[0][1]=srcRoot*translate(2,4,8);
    auto jump=SkinFrame::capture(key,source,s); CHECK(jump);
    const Root first{{1,2,3},float(std::acos(-1.0))}, second{{-8,20,6},0};
    auto a=idle->place(key,first), b=jump->place(key,second); CHECK(a && b);
    CHECK(a->pglobset==b->pglobset && a->pglobset==s.pglobset);
    CHECK(at(pos(a->amatGlob[1]),{-2,2,10}) && at(pos(a->aamatBone[0][1]),{-1,2,8}));
    CHECK(at(pos(b->aamatBone[0][1]),{-6,24,14}) && b->aamatBone[1].empty());
    CHECK(a->afVisible==s.afVisible && a->gFlash==0 && a->versionLit==0 && a->akeyBake.empty() &&
          a->apxfOwner.empty() && a->apglInst.empty() && !a->fForeground && a->irtgt==-1);
    CHECK(a->fPosLight && at(a->posLight,{-1,2,4}) && a->fBounds && at(a->posBounds,{0,2,6}) && a->sBoundsRadius==7);
    a->aamatBone[0][1][3].x=77;
    CHECK(at(pos(b->aamatBone[0][1]),{-6,24,14}) && at(pos(s.aamatBone[0][1]),{96,202,48}));
    CHECK(!idle->place({12,Hero::sly,3},first) && !idle->place({11,Hero::murray,3},first) &&
          !idle->place({11,Hero::sly,4},first));
    CHECK(!idle->place(key,{{0,0,0},std::numeric_limits<float>::infinity()}));
    s.fForeground=true; CHECK(!SkinFrame::capture(key,source,s)); s.fForeground=false;
    s.amatGlob[0][0][1]=std::numeric_limits<float>::infinity(); CHECK(!SkinFrame::capture(key,source,s));
    s.amatGlob[0]=glm::mat4(1); s.aamatBone[0].resize(257); CHECK(!SkinFrame::capture(key,source,s));
    s.aamatBone.clear(); s.afVisible.clear(); CHECK(!SkinFrame::capture(key,source,s));
    // Captured frames do not keep discarded world geometry alive.
    a.reset(); b.reset(); s.pglobset.reset(); CHECK(!idle->place(key,first));
}
}
int main() {
    try { allowlist(); placement(); std::cout<<"PASS: 65536 wire values, locomotion, tagged skinned/rigid pose placement, peer isolation, epoch and input guards.\n"; }
    catch (const std::exception& e) { std::cerr<<"FAIL: "<<e.what()<<'\n'; return 1; }
}
