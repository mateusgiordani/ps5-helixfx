// SPDX-License-Identifier: GPL-3.0-only
// Clean zero-data stub used when building ViceFX with G6_HELIXSR_BYOF_ONLY=1 (no embedded FSR4 or DLSS models).
#pragma once
#define F4_WEIGHTS "BYOF (/data/helixsr/*.hxbin)"
#define F4_TEACHER "none (BYOF build)"
#define F4_TEACHER_NATIVE_N 0
#define F4_TEACHER_ULTRA_4U 0
#define F4_STU_NATIVE 0
#define F4_NW 1
#define F4_MAXK 24
#define F4_FSR4_NVAR 0
static const f4_blob f4_w_tab[1] = {{"none", nullptr, 0}};
static const uint32_t f4_spv_exp[1] = {0};
static const uint32_t f4_spv_rcas[1] = {0};
static const uint32_t f4_spv_hist[1] = {0};
