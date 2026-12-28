// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Source-native desktop overlay seam for pinned SafeHouse 0.5.469. This
// header only declares game-facing hooks; no global window callbacks, socket,
// game-loop pause, or actor modifications. The integrating game loop owns it.
#include "option_channel.hpp"
#include <array>
struct GLFWwindow;
namespace slycoop::roomui05469 {
class NativeRoomUi{
    Panel panel_;
    InputFence fence_;
    // Bounded locally polled keyboard states. No character callback is
    // registered, replaced or captured globally.
    std::array<bool,512> previous_{};
    U16 prev_pad_{};
    bool was_focused_{};
public:
    explicit NativeRoomUi(EndpointPolicy policy={}):panel_(policy){}
    Panel& panel()noexcept{return panel_;}
    const Panel& panel()const noexcept{return panel_;}
    // Called after ReadPcInput obtains the OWN local window's values, before
    // those are mixed into scripts/remote/authoritative simulation inputs.
    // The embedding runtime decides ordinary_local_play (not native debug
    // menu, frozen/cutscene/scripted, VR/stereo or unavailable UI context).
    void filter_pc_input(GLFWwindow* local_window,bool ordinary_local_play,bool scripted,
                         U16& pc_buttons,float& xl,float& yl,float& xr,float& yr);
    // Separate native-UI pass, only after existing HUD/overlay flush, while
    // the native scene target is active. No output when hidden or unavailable.
    void draw(int width,int height,bool ordinary_desktop)const;
};
}
