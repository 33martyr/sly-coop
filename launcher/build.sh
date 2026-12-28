#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Sly2 Open Co-op contributors
# Builds "Sly Co-op Launcher.exe". Usage: sh launcher/build.sh LLVM_MINGW_BIN OUTPUT_EXE SLY2_GAME_EXE SLY3_GAME_EXE
set -e
here=$(cd "$(dirname "$0")" && pwd)
printf '#define GAME2_SHA256 "%s"\n#define GAME3_SHA256 "%s"\n' "$(sha256sum < "$3" | cut -c1-64)" "$(sha256sum < "$4" | cut -c1-64)" > "$here/game_hash.hpp"   # the two game files this launcher starts
cd "$here"
"$1/llvm-rc.exe" -fo launcher.res launcher.rc
"$1/x86_64-w64-mingw32-clang++.exe" -std=c++20 -O2 -Wall -Wextra -Werror -Wno-missing-field-initializers -static -municode -mwindows -D_WIN32_WINNT=0x0A00 launcher.cpp launcher.res -o "$2" -lws2_32 -lwinhttp -lcrypt32 -lgdiplus -lbcrypt -lversion -ladvapi32 -liphlpapi -lcomctl32 -lshell32 -lole32 -luuid -lgdi32 -luser32
rm -f launcher.res
