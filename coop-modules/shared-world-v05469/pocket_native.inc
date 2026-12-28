// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// Local original adapter appended to pocket.cpp (private native table remains private).
#include "native_api.hpp"
namespace opensly::sharedworld {
bool read_native_pocket(const LO* guard,U16& remaining)noexcept{
    if(!guard)return false;
    auto it=s_mppocket.find(const_cast<LO*>(guard));
    if(it==s_mppocket.end())return false;
    const auto& p=it->second;
    if(p.c<0||p.c>8||p.i<0||p.i>p.c)return false;
    remaining=static_cast<U16>(p.c-p.i);return true;
}
}
