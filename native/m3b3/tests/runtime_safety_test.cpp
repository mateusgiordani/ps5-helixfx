// SPDX-License-Identifier: GPL-3.0-only
// Run production handoffs with a paused presenter, writer and pad.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <sys/types.h>
#define G6_FSR4_F4 1
#define G6_HELIXSR_K_BYOF 1
#define TSC_NS(a,b) ((b)-(a))
static uint64_t tsc() { return 1; }
static bool g_off_direct=true, g_hold2, g_menu_open;
static int g_gens;
static bool overlays, g_shot_clean;
static bool menu_stats_on() { return overlays; }
static bool menu_note_on() { return overlays; }
static bool f4v_wants_copy();
static char g_cap_f4k_dir[80], data[64];
static struct { int grab,nimg,nfail,first_img,again_img,sweep_base_img,step,again_step,sharp_step; char file[16],line[16]; void *stage; } g_f4k;
static int g_buf_bytes=64, error, writes;
enum { O_WRONLY, O_CREAT, O_TRUNC };
static int open(const char*,int,int) { writes=0; return error==1 ? -1 : 1; }
static ssize_t write(int,const void*,size_t n) { return error==2 ? (writes++ ? -1 : 16) : (ssize_t)n; }
static int close(int) { return error==3 ? -1 : 0; }
static void f4k_fg_image_written(...) {}
static void f4k_mf(...) {}
static void flog(...) {}

enum { F4V_IDLE, F4V_ARMED, F4V_CLAIMED, F4V_TAKEN, F4V_DONE, F4_NVAR=1, UL_OUT4K=16 };
static uint64_t g_ul_frame_size;
static unsigned g_ul_applied;
static int g_f4_live_var, g_vo_flips, g_guard_waits, g_guard_timeouts, g_late_blocks, g_inline_misses, g_f4v_skips;
static int g_f4v_pin, sharp, color;
static bool g_f4v_write_req;
static struct { int family,oh; } f4_var_tab[]={{4,2160}};
static struct frame { int kind; } g_f4v_ctx;
static struct {
    int st,want,variant,family,sharp,color,grade;
    uint32_t applied,b,flip,layers,gw0,gt0,late0,miss0,skips0;
    uint64_t sizes,t_pin;
    bool clean;
    frame ctx;
} g_f4v;
static int f4_sharp_now() { return sharp; }
static int f4_color_now() { return color; }
static int f4_grade_word() { return color*10; }
static bool f4v_kind_ok(int a,int b) { return a==b; }
static void f4v_on_show(uint32_t,uint32_t);
static void f4v_write_now()
{
    assert(!g_f4v_write_req && g_f4v.st==F4V_TAKEN);
    assert(g_f4v.sizes==2160 && g_f4v.variant==0 && g_f4v.family==5);
    assert(g_f4v.sharp==2 && g_f4v.color==3 && g_f4v.grade==30);
    g_f4v.st=F4V_DONE;
    // The worker and present both run before the old writer resumes.
    g_f4v.st=F4V_ARMED;
    g_f4v.want=g_f4v_ctx.kind=1;
    f4v_on_show(1,2);
}

enum { IT_MODE,IT_GEN,IT_F4FG,IT_FGMULT,IT_UPSCALER,IT_COUNT, MX_MAX=2, MD_VP_MAX=2, VP_SLOT_MAX=8,
       MODE_UNLOCKED,MODE_OFF,MODE_60_120,MODE_30_60,MODE_40_120,GEN_FSR3,OUT_1440=0,OUT_4K=1,
       UPS_HELIXSR_K=4,UPS_HELIXSR_K_HYBRID=5,UPS_HELIXSR_FAST=6,UPS_HELIXSR=3 };
static uint32_t g_menu_values=1,g_menu_values_applied;
static bool locked,g_menu_admitting,g_ab_pick=true,g_f4q_step_fail,g_mk_mixed,g_hz_offered;
static int g_ival[IT_COUNT],g_mx_on[MX_MAX],g_mx_n,g_render_size=2,g_out_pick=OUT_4K,g_vp;
static int g_f4fg_prev,g_menu_change,g_ups_press_t,menu_k_shown;
static struct { int preset; bool on; } g_gg;
static bool menu_ups_waits() { return false; }
static bool menu_out_live() { return true; }
static int menu_render_launch_top() { return 0; }
static bool md_is_motion_family(int) { return false; }
static int md_f4fg_layout(int v,bool,int,bool) { return v; }
static void md_vp_switches(int,void(*)(const char*,bool,void*),void*) { assert(locked); }
static void mpad_lock() { assert(!locked); locked=true; }
static void mpad_unlock() { assert(locked); locked=false; }
static std::map<std::string,bool> flags;
static void flag_set(const char *name,bool value)
{
    assert(!locked && g_menu_admitting && g_menu_values_applied==0);
    flags[name]=value;
    if (flags.size()==1) {
        mpad_lock();
        g_ival[IT_UPSCALER]=UPS_HELIXSR;
        g_render_size=1; g_out_pick=OUT_1440; g_ab_pick=true; ++g_menu_values;
        mpad_unlock();
    }
}
static bool g_f4s_write_req, g_mv_writer_ok, g_f4q_diet=true;
static int g_f4s_eng;
static struct { bool on,asked,writer_warned; int step; uint64_t seq,t0,t1,t_ask; } g_f4s_fz;
static struct { int state; bool lsfg; } g_f4s_ms;
enum { F4S_RUN=1, F4S_FREEZE, F4S_TS_RING=2 };
struct f4s_blk { uint64_t seq; bool noted,called; };
static f4s_blk g_f4s_blk[F4S_TS_RING];
static uint32_t marker,*g_chain_marker=&marker;
static int warnings;
static bool torn;
static void f4s_freeze_end(uint64_t,const char* why) {
    torn=why && strstr(why,"files may be torn");
    g_f4s_fz.on=false;
}
static void ps5vk_flush_cpu_cache(const void*,int) {}
static void f4s_write_now() {}
static bool f4v_busy() { return false; }
static void f4s_log(const char *msg,...) {
    if (strstr(msg,"after 20 s")) ++warnings;
}
#include "runtime.inc"

int main()
{
    f4_key key = {};
    uint64_t call, stamp;
    key.lw=1280;
    publish(key,1);
    assert(f4_pub_read(&key,&call,&stamp) && key.lw==1920 && call==2);
    g_f4s_write_req=true;
    assert(f4s_fz_ask()!=nullptr);
    g_f4s_fz.on=true; g_f4s_fz.step=1;
    f4s_freeze_step(9,19999999999ull);
    assert(!warnings);
    f4s_freeze_step(10,20000000000ull);
    f4s_freeze_step(10,119999999999ull);
    assert(warnings==1 && g_f4s_fz.on);
    f4s_freeze_step(10,120000000000ull);
    assert(torn && !g_f4s_fz.on && g_f4s_write_req && f4s_fz_ask()!=nullptr);
    g_f4s_fz.on=true; g_f4s_fz.writer_warned=false;
    f4s_freeze_step(10,30000000000ull);
    assert(g_f4s_fz.on);
    g_f4s_write_req=false;
    f4s_freeze_step(11,31000000000ull);
    assert(!g_f4s_fz.on);
    assert(cap_reserve(CAP_KIT));
    assert(!cap_reserve(CAP_MANUAL)); // before the delay ends
    g_capture_left=1;
    int owner=cap_pin();
    assert(owner==CAP_KIT);
    g_cap_cancel=true; g_capture_left=0;
    assert(!cap_take_try() && !g_capture_left && !cap_retire(CAP_KIT));
    g_cap_write_req=true;
    g_cap_owner=owner;
    assert(!cap_retire(CAP_KIT) && !cap_reserve(CAP_MANUAL));
    g_cap_write_req=false;
    assert(cap_retire(CAP_KIT));
    g_cap_owner=CAP_IDLE;
    assert(cap_reserve(CAP_MANUAL) && !cap_retire(CAP_KIT) && cap_retire(CAP_MANUAL));
    g_cap_owner=CAP_IDLE;
    assert(off_direct_ok());
    g_f4k.grab=1;
    assert(!off_direct_ok());
    g_f4k.stage=data;
    for (error=1;error<=3;++error) {
        capture_image(data,1,"real",1,0);
        f4k_write_now();
        assert(g_cap_failed && !g_capture_index && !g_f4k.nimg && g_f4k.nfail==error);
    }
    error=0;
    capture_image(data,1,"real",1,0);
    f4k_write_now();
    assert(g_capture_index==1 && g_f4k.nimg==1);

    g_f4_live_var=-1;
    g_ul_frame_size=2160;
    assert(f5_out_4k());
    g_ul_frame_size=1440;
    assert(!f5_out_4k());
    g_ul_applied=UL_OUT4K;
    assert(f5_out_4k());
    g_ul_frame_size=2160; g_f4_live_var=0; sharp=2; color=3;
    overlays=g_shot_clean=true;
    assert(copy_layers()==6);
    f4v_on_show(7,2);
    assert(!g_f4v_skips && !g_f4v.b); // no claim
    g_f4v.st=F4V_ARMED;
    assert(copy_layers()==0);
    f4v_on_show(7,2);
    assert(g_f4v.st==F4V_ARMED && g_f4v_skips==1 && !g_f4v.b && !g_f4v_write_req);
    f4v_on_show(0,copy_layers());
    assert(g_f4v.clean && !g_f4v.layers && copy_layers()==6);
    g_shot_clean=false;
    g_ul_frame_size=1440; g_f4_live_var=-1; sharp=color=0;
    dispatch();
    assert(!g_f4v.clean && g_f4v.layers==2);
    assert(g_f4v_write_req && g_f4v.st==F4V_TAKEN && g_f4v.ctx.kind==1 && g_f4v.sizes==1440);

    g_ival[IT_UPSCALER]=UPS_HELIXSR_K_HYBRID;
    assert(menu_snapshot(false) && g_menu_snapshot.compare);
    serialize(g_menu_snapshot);
    assert(flags["upscaler-helixsr-k-hybrid"] && !flags["upscaler-helixsr"] && !flags["upscaler-helixsr-fast"] && flags["render-720"] && flags["output-4k"]);
    assert(g_ab_pick && g_menu_values>g_menu_snapshot.generation);
    g_out_pick=OUT_4K;
    int changes=g_menu_change;
    menu_output_failed();
    assert(g_menu_change==changes+1);
    g_out_pick=OUT_4K; // fixed Hybrid row refreshed during an unrelated edit
    assert(menu_snapshot(false) && g_menu_snapshot.output==OUT_1440);
    auto old=g_menu_snapshot.generation;
    g_menu_values_applied=++g_menu_values;
    assert(!menu_snapshot(false) && g_menu_snapshot.generation==old);
    puts("runtime safety PASS: owner, cancel, writers, direct flips, layout, metadata, rearm, menu snapshot and failure latch");
}
