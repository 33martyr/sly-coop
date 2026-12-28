// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// The two games' engines are siblings with shifted class numbers. Shared co-op code names a class by its Sly 2 number.
#if __has_include("game/sly3.h")
#include "game/sly3.h"
#define COOP_SLY3 1
#define COOPCID(n) S3CID(n)
#else
#define COOP_SLY3 0
#define COOPCID(n) (n)
#endif
