// Synthetic regression: provenance of placement is determined by the translation invariant, not proximity alone.
#include "placement_audit.hpp"
#include <iostream>
#include <stdexcept>
using namespace slycoop::avatar05469;
#define CHECK(x) do { if(!(x)) throw std::runtime_error(#x); }while(false)
int main(){
    try {
        SCENEGLOBSET s;s.pglobset=std::make_shared<GLOBSET>();s.pglobset->aglob.resize(2);s.fTransform=true;
        const Root reference{{-2501.7f,-3539.8f,537.f},.72f};
        const auto m=*detail::basis(reference);
        auto local=m;local[3]+=glm::vec4(0,0,45,0);
        s.amatGlob={m,local};s.aamatBone={{m,local},{local}};s.afVisible={1,1};
        const RigKey key{7,Hero::sly,2};
        const auto sampled=SkinFrame::capture(key,reference,s);CHECK(sampled);
        const Root peer{{-2171.7f,-3369.8f,537.f},.72f};
        auto actual=sampled->place(key,peer);auto base=sampled->place(key,reference);
        CHECK(actual&&base);
        PlacementAudit good;good.compare(*actual,*base,peer.origin-reference.origin);
        CHECK(good.bones==3&&good.rigid==2&&good.mismatches==0&&good.max_error<.04f);
        // Model inadvertently placed at the receiving local actor's world position: must reject.
        auto broken=*actual;broken.aamatBone[0][0]=base->aamatBone[0][0];
        PlacementAudit bad;bad.compare(broken,*base,peer.origin-reference.origin);
        CHECK(bad.mismatches==1&&bad.max_error>300.f);
        // Genuine close/overlapping peers are allowed: the audit does not displace/hide anybody.
        auto overlap=sampled->place(key,reference);CHECK(overlap);
        PlacementAudit coincident;coincident.compare(*overlap,*base,{0,0,0});
        CHECK(coincident.mismatches==0);
        std::cout<<"PASS: remote-root translation, rigid and skinned matrices; local-root corruption caught; genuine overlap not modified.\n";
    } catch (const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
