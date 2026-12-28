// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Original read-only translation-equivalence audit. Diagnostic only; never offsets/hides a real teammate.
#include "skin.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
namespace slycoop::avatar05469 {
struct PlacementAudit {
    std::size_t rigid=0,bones=0,mismatches=0;
    float max_error=0;
    void compare(const glm::mat4& actual,const glm::mat4& reference,const glm::vec3& delta,bool bone) {
        if(bone) ++bones; else ++rigid;
        glm::mat4 translation(1.0f);
        translation[3]=glm::vec4(delta,1.0f);
        const auto expected=translation*reference;
        if(!detail::finite4x4(actual)||!detail::finite4x4(expected)) {++mismatches;return;}
        float err=0.0f;
        for(unsigned c=0;c<4;++c) for(unsigned r=0;r<4;++r)
            err=std::max(err,std::abs(actual[c][r]-expected[c][r]));
        max_error=std::max(max_error,err);
        if(err>0.04f) ++mismatches;
    }
    void compare(const SCENEGLOBSET& actual,const SCENEGLOBSET& reference,const glm::vec3& delta) {
        if(actual.pglobset!=reference.pglobset || actual.amatGlob.size()!=reference.amatGlob.size() ||
           actual.aamatBone.size()!=reference.aamatBone.size()) {++mismatches;return;}
        for(std::size_t i=0;i<actual.amatGlob.size();++i)
            compare(actual.amatGlob[i],reference.amatGlob[i],delta,false);
        for(std::size_t i=0;i<actual.aamatBone.size();++i) {
            if(actual.aamatBone[i].size()!=reference.aamatBone[i].size()) {++mismatches;continue;}
            for(std::size_t b=0;b<actual.aamatBone[i].size();++b)
                compare(actual.aamatBone[i][b],reference.aamatBone[i][b],delta,true);
        }
    }
};
}
