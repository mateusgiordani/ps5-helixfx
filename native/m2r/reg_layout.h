/* reg_layout.h - payload/module layout check for reg_shared.h (kept out of reg_shared.h so the launch hook blob,
 * whose source hash covers reg_shared.h, does not change). Costs no game memory: the tag lives in the payload and
 * module images, and the legacy address is only ever read. */
#pragma once
#include "reg_shared.h"

/* v1.4.5 and earlier kept reg_shared at eboot+0xE7C6000 (on top of VI-Patch Custom radio). Nothing writes there now.
 * The payload and module only READ its first 8 bytes to tell "an older hook is resident" from "no hook". */
#define HX_REG_VA_LEGACY 0xe7c6000u
/* The module keeps this string in its .rodata (lsfg_test.cpp hx_reg_layout_tag); the payload looks for it in the
 * embedded module before writing anything (native/one/checks.inc), so a stale vk.bin built against another
 * reg_shared layout is refused loudly. Bump the "/2" when the record's placement or size changes.
 * "extras=" is G6_EXTRAS (0 Slim, 1 Full) at the place the tag is used, so a Slim / Full mix is refused the same way. */
#define HX_LAYOUT_STR_(x) #x
#define HX_LAYOUT_STR(x) HX_LAYOUT_STR_(x)
#define HX_REG_LAYOUT_TAG                                                                                              \
    "HXREG-LAYOUT/2 reg=" HX_LAYOUT_STR(HX_REG_VA) " len=" HX_LAYOUT_STR(REG_H2_END) " h2=" HX_LAYOUT_STR(               \
        REG_H2_MAX) " stage=" HX_LAYOUT_STR(HX_STAGE_VA) " alloc=" HX_LAYOUT_STR(HX_ALLOC_VA)          \
        " extras=" HX_LAYOUT_STR(G6_EXTRAS)
