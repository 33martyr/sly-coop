// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Thin hook indirection between joy.cpp and the game-loop-owned NativeRoomUi.
#include "native.hpp"

namespace slycoop::roomui05469::hooks {
inline NativeRoomUi* active_ui = nullptr;

inline void bind(NativeRoomUi* ui) noexcept { active_ui = ui; }
inline void unbind(NativeRoomUi* ui) noexcept {
    if (active_ui == ui) active_ui = nullptr;
}

struct ScopedBind {
    NativeRoomUi* ui{};
    explicit ScopedBind(NativeRoomUi* p) noexcept : ui(p) { bind(ui); }
    ScopedBind(const ScopedBind&) = delete;
    ScopedBind& operator=(const ScopedBind&) = delete;
    ~ScopedBind() { unbind(ui); }
};

inline void filter_pc_input(GLFWwindow* w, bool ordinary_local_play, bool scripted,
                            U16& buttons, float& xl, float& yl, float& xr, float& yr) {
    if (active_ui) {
        active_ui->filter_pc_input(w, ordinary_local_play, scripted, buttons, xl, yl, xr, yr);
    }
}
} // namespace slycoop::roomui05469::hooks
