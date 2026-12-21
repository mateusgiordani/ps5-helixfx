# SPDX-License-Identifier: GPL-3.0-only
"""Put the per-frame cost probe into a throwaway ViceFX tree (docs/helixsr/loader-costs.md). Run it at the tree's root."""
from pathlib import Path
from shutil import copyfile

here = Path(__file__).resolve().parent
m3 = Path("native/m3b3")
if Path.cwd().resolve() == here.parents[1] or Path(".git").exists():
    raise SystemExit("this is the checkout: stage a copy")
for f in ("hx_cost.h", "hx_cost.inc", "hx_cost_log.inc"):
    copyfile(here / f, m3 / f)


class Patch:
    def __init__(self, path):
        self.p, self.s = path, path.read_bytes().decode().replace("\r\n", "\n")

    def sub(self, a, b):
        assert self.s.count(a) == 1, (self.p.name, self.s.count(a), a)
        self.s = self.s.replace(a, b)

    def after(self, a, b):
        self.sub(a, a + b)

    def before(self, a, b):
        self.sub(a, b + a)

    def save(self):
        self.p.write_bytes(self.s.encode())


p = Patch(m3 / "setup.sh")
p.after('cp "$M3/module.map" /tmp/g6-module.map\n', 'cp "$M3"/hx_cost.h "$M3"/hx_cost.inc "$M3"/hx_cost_log.inc /tmp/\n')
p.save()

p = Patch(m3 / "dcbprobe.inc")
p.sub("{\n    g_dcbp_submit_calls++;", "{\n    const uint64_t hxc_k = hxc_kick_begin();\n    g_dcbp_submit_calls++;")
p.before("    return ((fn6)g_orig_submitdcb)(a, b, c, d, e, f);", "    hxc_kick_end(hxc_k);\n")
p.save()

p = Patch(m3 / "mvview.inc")
p.after("    bool f4_inputs = false, f4_cut = false;\n", """    const bool hxc_up = b == MV_OBJ_FALLBACK;
    hxc_apply_begin(hxc_up);
    if (hxc_bypassing(hxc_up))
    {
        lb_apply_before(b);
        if (mv_plausible(c))
            (void)ul_apply_before(b);
        hxc_mark(1);
        const uint64_t hxc_r = ((mv_fn6_t)g_mv_orig)(a, b, c, d, e, f);
        hxc_mark(2);
        ul_apply_after(a, b);
        ul_haze_after_reset();
        hxc_apply_end();
        return hxc_r;
    }
""")
p.sub("    const uint64_t r = ((mv_fn6_t)g_mv_orig)(a, b, c, d, e, f);\n",
      "    hxc_mark(1);\n    const uint64_t r = ((mv_fn6_t)g_mv_orig)(a, b, c, d, e, f);\n    hxc_mark(2);\n")
p.after("    ul_haze_after_reset(); /* upscale_live.inc: the heat-haze input zeroed once after every reset */\n",
        "    hxc_apply_end();\n")
p.save()

p = Patch(m3 / "loop_label_inline.inc")
p.before('#include "dcbprobe.inc"', '#include "hx_cost.inc"\n')
p.after('#include "fsr4_rstat.inc" /* the OnionHEN overlay\'s DRAWS and GPU TIME, measured in the game (stat-unit design) */\n',
        '#include "hx_cost_log.inc"\n')
waits = "g_limit_wait_ns + g_bp_wait_ns + g_gate_wait_ns, g_off_waits_present"
p.before("        dcbp_at_flip(a, b, c); /* dcbprobe (armed only)", f"        hxc_flip_begin({waits});\n")
flip = "ret = ((fn6)g_orig_setflip)(a, b, c, d, e, f); /* the game's flip, as it asked, after the label */\n"
p.sub("                    " + flip,
      "                {\n                    const uint64_t hxc_g = hxc_flip_game0();\n                    " + flip +
      "                    hxc_flip_game1(hxc_g);\n                }\n")
p.sub("                g_hook_calls++;\n                return ret;",
      f"                g_hook_calls++;\n                hxc_flip_end({waits});\n                return ret;")
p.after("        f4_tick(); /* fsr4/fsr4_f4.inc: one build step at the most, then the next frames' blocks */\n",
        "        hxc_stamps_read();\n")
p.save()

p = Patch(m3 / "fsr4/fsr4_f4.inc")
# the render thread
p.before("    /* the next block, if it was built for exactly these images and sizes; one built for others is dropped */\n",
         "    hxc_mark(3);\n")
p.sub("        uint32_t *const p = sceAgcCbNop((void *)c, total);\n",
      "        hxc_mark(4);\n        const bool hxc_held = __atomic_load_n(&g_hxc_hold, __ATOMIC_ACQUIRE) != 0;\n"
      "        uint32_t *const p = hxc_held ? nullptr : sceAgcCbNop((void *)c, total);\n")
p.sub("        if (!p || (delta != (int64_t)total && delta != (int64_t)total + 1))\n",
      "        if (hxc_held) /* nothing in the stream, nothing of the game's changed: `done` stays false, its TAA shows */\n"
      "            g_hxc_held = g_hxc_held + 1u;\n"
      "        else if (!p || (delta != (int64_t)total && delta != (int64_t)total + 1))\n")
p.before("    if (!done)\n    {\n#if G6_HELIXSR_BYOF\n        const bool retry_initial", "    if (done)\n        hxc_mark(5);\n")
# the worker
p.sub("    __atomic_store_n(&s.state, F4S_NONE, __ATOMIC_RELEASE);\n    ps5vk_ps5_set_raw_view",
      "    __atomic_store_n(&s.state, F4S_NONE, __ATOMIC_RELEASE);\n    hxc_build_begin(seq);\n    ps5vk_ps5_set_raw_view")
p.before("    uint32_t *const body = s.buf + F4_HEAD;\n", "    hxc_build_mark(1);\n")
p.before("    /* every dispatch's barrier: to our fence, with our values", "    hxc_build_mark(2);\n")
p.before("    /* F4l: a timestamp between the chain's last kernel (its barrier", """    if (ts && !rcas && hxc_stamp_wanted(seq))
    {
        const uint32_t was = n;
        n = hxc_stamp_body(body, n, (uint32_t)ndisp, F4_MAX_WORDS - F4_HEAD - F4_TAIL, (uint64_t)(uintptr_t)hxc_line(seq),
                           f4_is_barrier);
        g_hxc_st.seq = n != was ? seq : 0u;
        g_hxc_st.ndisp = (uint32_t)ndisp;
        g_hxc_st.build = g_f4.build_id;
    }
""")
p.after("    s.rcas = rcas;\n    __atomic_store_n(&s.state, F4S_READY, __ATOMIC_RELEASE);\n", "    hxc_build_end();\n")
p.before("            __atomic_store_n(&g_f4_live_var, active ? g_f4.var : -1, __ATOMIC_SEQ_CST);\n",
         "            /* never before the chain is proven: the cache's loading mark stays up until then */\n"
         "            __atomic_store_n(&g_hxc_hold, active && proven && g_hxc_hold_want ? 1 : 0, __ATOMIC_RELEASE);\n")
start = p.s.index("static void f4_poll(void)\n{\n")
end = p.s.index("\n}\n", start)
p.s = p.s[:end] + "\n    hxc_poll(__atomic_load_n(&g_f4_flag, __ATOMIC_ACQUIRE));" + p.s[end:]
p.sub("        usleep(1000000);\n        const uint64_t now = tsc();\n        const uint64_t calls",
      "        usleep(1000000);\n        hxc_tick();\n        const uint64_t now = tsc();\n        const uint64_t calls")
p.save()

# the switch test runs a cut of f4_tick: it gets the two flags, and checks that a hold waits for the chain's proof
p = Patch(m3 / "fsr4/tests/model_switch_test.cpp")
p.before("static bool f4sc_marked,have=true;\n", "static int g_hxc_hold,g_hxc_hold_want;\n")
p.sub("g_f4.phase=F4P_READY;tick();assert(g_f4_live_var==2 && filled==1);",
      "g_hxc_hold_want=1;g_f4.phase=F4P_READY;tick();assert(g_f4_live_var==2 && filled==1 && !g_hxc_hold);")
p.sub("g_f4c.inserted=120;tick();assert(!f4sc_marked);",
      "assert(!g_hxc_hold);g_f4c.inserted=120;tick();assert(!f4sc_marked);tick();assert(g_hxc_hold==1);\n"
      "    g_hxc_hold_want=0;tick();assert(!g_hxc_hold);g_hxc_hold_want=1;tick();assert(g_hxc_hold==1);")
p.sub("g_f4_flag=0;tick();g_f4_flag=3;tick();\n    assert(!f4sc_marked",
      "g_f4_flag=0;tick();assert(!g_hxc_hold);g_hxc_hold_want=0;g_f4_flag=3;tick();\n    assert(!f4sc_marked")
p.save()
