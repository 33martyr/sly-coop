#include "native_pose_math.hpp"
#include "bone.h"
#include <iostream>
#include <stdexcept>
using namespace slycoop::puppet05469::pose_math;
using namespace slycoop::avatar05469;
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
glm::vec3 pos(const glm::mat4& m){return glm::vec3(m[3]);}
bool near(glm::vec3 a,glm::vec3 b){return glm::length(a-b)<0.002f;}
int main() {
    try {
        // Actual native XF records, no native world, LO, asset or program is opened.
        XF sourceRoot,sourceBone,leftRoot,leftBone,rightRoot,rightBone;
        const Root local{{100,200,75},0};
        const auto relative=[](){glm::mat4 m(1);m[3]=glm::vec4(3,7,10,1);return m;}();
        sourceRoot.matWorld=*detail::basis(local);
        sourceBone.matWorld=sourceRoot.matWorld*relative;sourceBone.pxfRef=&sourceRoot;
        const Root left{{200,-100,75},float(std::acos(-1.0)*.5)},right{{-50,10,75},0};
        leftRoot.matWorld=*detail::basis(left);rightRoot.matWorld=*detail::basis(right);
        const auto src=*to_parent(sourceRoot.matWorld,sourceBone.matWorld);
        leftBone.matWorld=*from_relative(leftRoot.matWorld,src);leftBone.pxfRef=&leftRoot;
        rightBone.matWorld=*from_relative(rightRoot.matWorld,src);rightBone.pxfRef=&rightRoot;
        leftBone.mat=*to_parent(leftRoot.matWorld,leftBone.matWorld);
        rightBone.mat=*to_parent(rightRoot.matWorld,rightBone.matWorld);
        CHECK(near(pos(leftBone.matWorld),{193,-97,85})&&near(pos(rightBone.matWorld),{-47,17,85}));
        CHECK(near(pos(sourceBone.matWorld),{103,207,85})&&near(pos(leftBone.mat),{3,7,10}));
        CHECK(leftBone.pxfRef==&leftRoot&&rightBone.pxfRef==&rightRoot&&leftBone.pxfRef!=sourceBone.pxfRef);
        CHECK(!leftBone.pctrlFirst&&!leftBone.pg&&!leftBone.pvA8&& !rightBone.pctrlFirst);
        const auto bind=glm::mat4(1);
        GLOBBONEBIND sourceBind{&sourceBone,bind},leftBind{&leftBone,bind},rightBind{&rightBone,bind};
        CHECK(leftBind.pxfBone!=sourceBind.pxfBone&&leftBind.pxfBone!=rightBind.pxfBone);
        auto leftPalette=from_relative(leftBind.pxfBone->matWorld,leftBind.matBind);
        auto rightPalette=from_relative(rightBind.pxfBone->matWorld,rightBind.matBind);CHECK(leftPalette&&rightPalette);
        leftBone.matWorld[3].x=0;
        CHECK(near(pos(*rightPalette),{-47,17,85})&&near(pos(sourceBone.matWorld),{103,207,85}));
        glm::mat4 singular(0);
        CHECK(!to_parent(singular,sourceBone.matWorld));
        glm::mat4 bad(1);bad[0][0]=std::numeric_limits<float>::infinity();
        CHECK(!from_relative(rightRoot.matWorld,bad));
        std::cout<<"PASS: native XF fixture: independent own record parents/bindings, root-relative rotations and placement, local and other peer unaffected, invalid transform guards.\n";
    }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}
