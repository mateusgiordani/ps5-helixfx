// SPDX-License-Identifier: GPL-3.0-only
#include "../f4_load.h"
#include <cassert>
#include <initializer_list>
#include <cstring>
#define F4L(...) ((void)0)
#define F4_NVAR 11
#define F4_RING 2u
#define F4_MARK_BLOCKS 120u
#define TSC_NS(a,b) ((b)-(a))
enum { F4P_NONE, F4P_BUILDING, F4P_READY, F4P_DRAINING, F4S_READY, F4S_NONE };
static struct Key {uint32_t lw,lh,ow,oh;} K{1280,720,3840,2160};
struct Kernel {const void *spv;};
struct Variant {uint32_t lw,lh,ow,oh; int family,scratch,nk; Kernel k[1];};
static Variant f4_var_tab[]={{1280,720,3840,2160,2,1,1,{}},{1280,720,3840,2160,1,1,1,{}},
                             {1920,1080,3840,2160,2,1,1,{}},{1280,720,3840,2160,4,236,35,{}},
                             {1920,1080,3840,2160,4,236,35,{}},
                             {1280,720,2560,1440,5,174,16,{}},{1920,1080,2560,1440,5,194,20,{}},{2560,1440,2560,1440,5,194,20,{}},
                             {1280,720,3840,2160,5,188,17,{}},{1920,1080,3840,2160,5,222,21,{}},{2560,1440,3840,2160,5,222,21,{}}};
static struct { int max_extent_2d,phase,mode_prev,var=-1,step,base=1,bytes;
    const char *failure[F4_NVAR]; bool failed[F4_NVAR],retried[F4_NVAR],left_out[F4_NVAR],dead,said_inflight; uint64_t last_want,drain_t0,drain_calls,drain_label_target; } g_f4;
static struct {int state;} g_f4_slots[2];
static struct {uint64_t inserted,calls,last_seq;} g_f4c;
static int g_f4_flag=3,g_ul_on=1,g_f4_live_var=-1,g_f4_inflight,steps,freed,filled;
static uint64_t g_f4_mark_at,g_f4_ns0,now,call;
static bool f4sc_marked,have=true;
static uint32_t marker;
static uint32_t label, *g_label=&label;
static uint32_t *f4_marker(){return &marker;}
static uint64_t tsc(){return now;}
static uint64_t f4_ns(){return now;}
static uint64_t (*f4sc_clock)();
static bool hold_4k;
static bool f4q_4k_hold(){return hold_4k;}
static bool f4v_staged(){return false;}
static void f4sc_start(char*,size_t){}
static void f4_cache_start_once(){}
static void f4sc_mark(bool b){f4sc_marked=b;}
static void f4_base_step(){}
static void f4_build_tick(){steps++;}
static void (*f4sc_missed)(void);
static void f4_cache_missed(void) {}
static void f4_variant_destroy(){freed++;g_f4.var=-1;g_f4.phase=F4P_NONE;}
static void ps5vk_flush_cpu_cache(const void*,int){}
static void f4_fill(uint64_t,Key){filled++;}
static uint64_t g_f4_last_skip, g_flip_seq;
static bool g_f4_reset_pending, g_fg_admitting;
static uint64_t g_f4_rdrain_t0;
static uint32_t g_ul_resets_seen, g_ul_resets_done, g_ul_applied, g_ul_mode, g_f4q_fg_hold;
static bool g_ul_ready = true;
static bool g_ul_req_open_mock = false;
static bool ul_reset_open(void) { return g_ul_req_open_mock; }
static bool f4_apply_reset_busy() { return ul_reset_open(); }
static int f4_picked_mode() { return g_f4_flag; }
using f4_variant = Variant;
static uint64_t f4_variant_pool_bytes(int v) { return v>=3 ? 236 : v==1 ? 256 : 320; }
#define F4Q_HOLD_RESET_PRE 32u
#define F4Q_RESET_BITS (1u | F4Q_HOLD_RESET_PRE)
static void f4fg_resume_es() {}
#include "policy.inc"
#include "retire.inc"
enum { ES_RING=2, ES_NONE, ES_READY, ES_TAKEN };
static struct EsSlot { int state; } g_es_slots[ES_RING], *g_es_pending;
using es_slot = EsSlot;
static uint64_t g_es_last_hit, g_es_misses;
static uint32_t es_marker, *g_es_marker=&es_marker;
#include "es.inc"
enum { F4_FSR4_NVAR=1, HX_BYOF_PAIRS=1, HXK_BYOF_PAIRS=1 };
static bool hxk_requested_rg16, hxk_rg16, hxk_requested_tiled, hxk_tiled;
static int hxk_requested_ls1, hxk_ls1;
#include "finish.inc"
static int hxk_finish;
#include "format.inc"
#define G6_HX_FAST 1
enum { F4_FAST_AT=5, HX_FAST_NVAR=6 };
static int hx_fast_requested_ls1, hx_fast_ls1, fast_probes;
#include "families.inc"
static void hx_fast_rows(){ ++fast_probes; hx_fast_ls1=hx_fast_requested_ls1;
    for(int i=3;i<6;++i) f4_var_tab[F4_FAST_AT+i].scratch=(i==3?188:222)+(hx_fast_ls1?42:0); }
#define G6_HELIXSR_K_BYOF 1 /* the K lines of f4_tick are part of what is tested */
static bool hxk_f4_dump_hold(void) { return false; }
static bool hxk_4k_held, g_f4n_fg_out[F4_NVAR];
static int hxk_hybrid_bytes[2]={236,236};
static struct { int vram_bytes; } g_hxk_pairs[1];
static void hxk_f4_probe(int) { g_hxk_pairs[0].vram_bytes = hxk_rg16 ? 2 : 1; hxk_hybrid_bytes[0] = hxk_hybrid_bytes[1] = hxk_ls1 ? 280 : 236; }
static void tick(){
#include "select.inc"
}
#include "note.inc"
static const char *failure;
static int submissions;
#define f4_variant_fail(why) (failure = (why))
#define f4_pipeline(...) (++submissions, false)
static void compile(const uint32_t *code){
#include "compile.inc"
}
int main(){
    g_es_slots[0].state=ES_READY;
    {
        es_guard guard;
        assert(!guard.blocked());
        es_live_stop();
        assert(guard.blocked() && !es_live_idle() && g_es_slots[0].state==ES_NONE);
        g_es_pending=&g_es_slots[1];
        __atomic_store_n(&g_es_last_hit, 17, __ATOMIC_RELEASE);
    }
    assert(!es_live_idle() && g_es_pending);
    (void)__atomic_exchange_n(&g_es_pending, nullptr, __ATOMIC_ACQ_REL);
    assert(es_live_idle() && !g_es_pending && !es_live_gpu_done());
    es_marker=17;assert(es_live_gpu_done());
    compile(nullptr);
    assert(!submissions && !strcmp(failure, "model file read error"));
    uint32_t word=1;
    compile(&word);
    assert(submissions==1 && !strcmp(failure, "a shader did not compile"));
    uint32_t size[]={1280,720,3840,2160};
    char line[96]; const char *second=nullptr;
    g_f4.failure[0]="model file read error";
    f4_load_begin(2,0);
    assert(f4_load_note(2,size,line,sizeof(line),&second) && strstr(line,"read error"));
    assert(!f4_load_note(1,size,line,sizeof(line),&second));
    tick(); tick(); assert(g_f4.phase==F4P_BUILDING && steps==1);
    assert(!g_f4.failure[0]);
    g_f4_flag=0;tick();assert(freed==1 && steps==1);
    g_f4_flag=3;tick();have=false;tick();assert(steps==2);
    g_f4_flag=2;tick();assert(freed==2 && steps==2);
    have=true;tick();assert(g_f4.var==1);
    g_ul_on=0;tick();assert(freed==3);
    g_ul_on=1;g_f4_flag=3;tick();K.lw=1920;K.lh=1080;tick();assert(freed==4);
    tick();assert(g_f4.var==2);
    g_f4.phase=F4P_READY;tick();assert(g_f4_live_var==2 && filled==1);
    g_f4_flag=0;tick();assert(g_f4_live_var==-1 && g_f4.phase==F4P_READY);
    assert(!f4sc_marked);
    g_f4_flag=3;tick();assert(f4sc_marked && g_f4_live_var==2);
    g_f4_flag=0;g_f4c.last_seq=6;g_f4_inflight=1;tick();assert(f4sc_marked);
    g_f4_inflight=0;tick();assert(f4sc_marked);
    marker=6;tick();assert(!f4sc_marked);
    g_f4_flag=3;tick();g_f4.failed[0]=true;tick();
    assert(!g_f4.failed[0] && g_f4.retried[0] && f4sc_marked);
    g_f4.failed[0]=true;
    for(int i=0;i<200;i++)tick();
    assert(g_f4.failed[0]); // no automatic loop after the second failure
    g_f4c.inserted=120;tick();assert(!f4sc_marked);
    g_f4_flag=0;tick();g_f4_flag=3;tick();
    assert(!f4sc_marked && !g_f4.failed[0] && !g_f4.retried[0]);
    have=false;g_f4_flag=2;tick();assert(g_f4_live_var==-1);
    have=true;K={1280,720,3840,2160};g_f4c.last_seq=8;tick();
    assert(g_f4.phase==F4P_DRAINING && g_f4_live_var==-1);
    now=300000000;tick();assert(freed==4);
    now=12000000000ull;g_f4c.calls+=100;tick();assert(freed==4 && g_f4.phase==F4P_DRAINING);
    marker=8;g_f4_inflight=1;tick();assert(freed==4);
    g_f4_inflight=0;tick();assert(freed==5);
    // Recorded but never submitted. A later queue label plus both grace periods retires it.
    g_f4.phase=F4P_DRAINING;g_f4.var=2;g_f4c.last_seq=9;g_f4.drain_label_target=0;
    g_f4.drain_t0=now;g_f4.drain_calls=g_f4c.calls;g_flip_seq=50;tick();
    assert(g_f4.drain_label_target==52);
    label=52;now+=2999999999ull;g_f4c.calls+=30;tick();assert(freed==5);
    ++now;--g_f4c.calls;tick();assert(freed==5);
    label=51;++g_f4c.calls;tick();assert(freed==5);
    label=52;tick();assert(freed==6 && marker==8);
    // No upscaler calls, marker never reached. Time and four extra flips are both required.
    g_f4.phase=F4P_DRAINING;g_f4.var=2;g_f4c.last_seq=9;g_f4.drain_label_target=0;
    g_f4.drain_t0=now;g_f4.drain_calls=g_f4c.calls;g_flip_seq=60;tick();
    assert(g_f4.drain_label_target==62);
    label=66;now+=9999999999ull;tick();assert(freed==6);
    ++now;label=65;tick();assert(freed==6);
    label=66;g_label=nullptr;tick();assert(freed==6);
    g_label=&label;tick();assert(freed==7 && marker==8);
    uint64_t fg_target=62;
    assert(!f4_later_label(fg_target,10000000000ull,0)); // FG retains its old gate
    g_f4.failed[1]=true;tick();assert(g_f4.phase==F4P_NONE);
    g_f4_flag=0;tick();g_f4_flag=2;tick();assert(g_f4.phase==F4P_BUILDING && !g_f4.failed[1]);
    assert(f4_selected_bytes(720,2160)==256); // E on disk does not inflate Full
    assert(!f4_selected_bytes(1080,2160));
    g_f4_flag=3;assert(f4_selected_bytes(1080,2160)==320);
    g_f4_live_var=2;g_f4_last_skip=100;g_f4c.calls=108;assert(f4_taa_warming());
    g_f4c.calls=109;assert(!f4_taa_warming());
    g_f4_last_skip=109;assert(f4_taa_warming());
    now+=999999999;assert(f4_taa_warming());++now;assert(!f4_taa_warming());
    assert(!f4_taa_warming()); // no restart with calls frozen
    /* v1.4.3e: ROCKSTAR NATIVE on its way. The chain drains at once, calls or no calls, but not under the TAA's warm-up */
    for(int k=0;k<2;k++){const bool calls=!k;
        g_f4=decltype(g_f4)();g_f4.phase=F4P_READY;g_f4.var=1;have=calls;K={1280,720,3840,2160};g_f4_flag=0;
        g_f4c.last_seq=20;marker=19;g_f4_inflight=0;freed=0;
        tick();assert(g_f4.phase==F4P_READY && g_f4_live_var==-1); // the handoff alone keeps it
        g_f4_reset_pending=true;g_f4_rdrain_t0=7;
        if(calls){ // before the handoff: the chain still shows, the TAA behind it warms up
            g_f4_live_var=1;g_f4_flag=2;g_f4_last_skip=++g_f4c.calls;
            tick();assert(g_f4.phase==F4P_READY && g_f4_live_var==1);
            g_f4c.calls+=9;
        }
        tick();assert(g_f4.phase==F4P_DRAINING && g_f4_live_var==-1 && g_f4_rdrain_t0==7);
        now+=300000000;tick();assert(!freed); // its last block still runs on the GPU
        marker=20;tick();assert(freed==1 && g_f4.phase==F4P_NONE);
        g_f4_flag=2;have=true;tick();tick();assert(g_f4.phase==F4P_NONE); // nothing is built on the way out
        g_f4_reset_pending=false;tick();assert(g_f4.phase==F4P_BUILDING && !g_f4_rdrain_t0);
        g_f4_reset_pending=true;tick();assert(g_f4.phase==F4P_NONE); // never submitted
        g_f4_reset_pending=false;
    }
    have=true;
    constexpr uint64_t M=1ull<<20;
    f4_retry r{now,50*M,95*M,true};
    assert(!r.due());now+=2000000000ull;assert(r.due());
    assert(!r.enough(51*M,96*M,60*M,60*M));
    assert(r.enough(50*M,111*M,60*M,60*M));
    assert(r.enough(50*M,95*M,15*M,15*M));
    g_ul_mode=1;g_f4q_fg_hold=8;f4q_reset_hold();assert(g_f4q_fg_hold==9);
    now+=15000000000ull;g_flip_seq=30;f4q_reset_hold();assert(g_f4q_fg_hold==8);
    g_ul_applied=1;++g_ul_resets_done;f4q_reset_hold();assert(g_f4q_fg_hold==9);
    g_flip_seq+=29;f4q_reset_hold();assert(g_f4q_fg_hold==9);
    ++g_ul_resets_done;f4q_reset_hold();g_flip_seq+=29;f4q_reset_hold();assert(g_f4q_fg_hold==9);
    ++g_flip_seq;f4q_reset_hold();assert(g_f4q_fg_hold==8);
    ++g_ul_resets_seen; f4q_reset_hold(); assert(g_f4q_fg_hold==9);
    g_flip_seq+=30; f4q_reset_hold(); assert(g_f4q_fg_hold==8);
    g_ul_req_open_mock=true; f4q_reset_hold(); assert(g_f4q_fg_hold==9);
    now+=16000000000ull; g_flip_seq+=200; f4q_reset_hold(); assert(g_f4q_fg_hold==9);
    g_ul_req_open_mock=false; f4q_reset_hold(); g_flip_seq+=29; f4q_reset_hold(); assert(g_f4q_fg_hold==9);
    ++g_flip_seq; f4q_reset_hold(); assert(g_f4q_fg_hold==8);
    // A failed RG16F allocation must not keep the R16F menu in a failed state.
    g_f4.phase=F4P_NONE;g_f4.var=-1;g_f4_flag=0;
    g_f4.failed[2]=f4_wait[2].memory=true;
    g_f4.failure[2]="NOT ENOUGH MEMORY";
    f4_load_begin(2,now);f4_load_failed("not enough memory");
    hxk_rg16=true;hxk_requested_rg16=false;tick();
    assert(!hxk_rg16 && f4_var_tab[2].scratch==1 && !g_f4.failed[2] && !f4_wait[2].memory);
    assert(!g_f4.failure[2] && g_f4_load.state==F4L_NONE);
    hxk_requested_rg16=true;tick();assert(hxk_rg16 && f4_var_tab[2].scratch==2);
    hold_4k=true;g_f4_flag=4;
    K={1280,720,2560,1440};f4_var_tab[2]={1280,720,2560,1440,3,2,1,{}};
    tick();assert(g_f4.phase==F4P_NONE);
    K.ow=f4_var_tab[2].ow=3840;K.oh=f4_var_tab[2].oh=2160;
    tick();assert(g_f4.phase==F4P_BUILDING && g_f4.var==2);
    // Native K and Hybrid have the same game key, but different pipelines and reservations.
    g_f4_flag=5;
    assert(f4_selected_bytes(720,2160)==236 && !f4_selected_bytes(720,1440));
    assert(f4_selected_bytes(1080,2160)==236);
    tick();assert(g_f4.phase==F4P_NONE);
    tick();assert(g_f4.phase==F4P_BUILDING && g_f4.var==3);
    g_f4.phase=F4P_READY;tick();assert(g_f4_live_var==3);
    g_f4_flag=4;tick();assert(g_f4_live_var==-1 && g_f4.phase==F4P_DRAINING);
    // The tiled diagnostic drains and rebuilds K and Hybrid, resizes both, and leaves GAME TAA alone.
    g_f4.phase=F4P_READY;g_f4.var=2;tick();assert(g_f4_live_var==2);
    hxk_requested_tiled=true;now+=2000000000ull;g_f4c.calls+=100;
    assert(hxk_format_changed(4) && hxk_format_changed(5) && !hxk_format_changed(3) && !hxk_format_changed(0));
    tick();assert(!hxk_tiled && g_f4.phase==F4P_DRAINING && g_f4_live_var==-1);
    g_f4.phase=F4P_NONE;g_f4.var=-1;g_f4.failed[3]=true;hxk_rg16=hxk_requested_rg16=false;
    f4_var_tab[3].scratch=0;g_f4_flag=0;tick();
    assert(hxk_tiled && !hxk_format_changed(4) && !hxk_format_changed(5));
    assert(!g_f4.failed[3] && f4_var_tab[3].scratch==236 && f4_var_tab[2].scratch==1);
    // LS1 finish: only Hybrid drains for it, and it is applied once the old chain is gone. The sharpness counts too.
    hxk_4k_held=true;
    hxk_requested_ls1=3;
    assert(hxk_format_changed(5) && !hxk_format_changed(4) && !hxk_format_changed(0));
    tick();assert(hxk_ls1==3 && !hxk_format_changed(5) && f4_var_tab[3].scratch==280);
    assert(g_f4.left_out[3] && g_f4.left_out[4]);
    hxk_4k_held=false;
    hxk_requested_ls1=5;assert(hxk_format_changed(5));tick();assert(hxk_ls1==5 && f4_var_tab[3].scratch==280);
    assert(!g_f4.left_out[3] && !g_f4.left_out[4]);
    hxk_requested_ls1=0;tick();assert(!hxk_ls1 && f4_var_tab[3].scratch==236);
    // EASU, Lanczos2-AR, Catmull-Rom and Jinc2-AR: the READY chain stays live and nothing is freed or built.
    g_f4_flag=5;g_f4.phase=F4P_READY;g_f4.var=3;tick();assert(g_f4_live_var==3);
    {
        const int freed0=freed,steps0=steps;
        for(int f=HX_FIN_EASU;f<HX_FIN_LS1;++f){
            hxk_finish=f;
            assert(!hxk_format_changed(5));
            tick();assert(g_f4_live_var==3 && g_f4.phase==F4P_READY && freed==freed0 && steps==steps0);
        }
        hxk_finish=HX_FIN_LS1;hxk_requested_ls1=3;now+=2000000000ull;g_f4c.calls+=100;
        tick();assert(g_f4_live_var==-1 && g_f4.phase==F4P_DRAINING);
    }
    // Reset-in-progress guard: F4P_NONE defers starting a new build while ul_reset_open() is true.
    g_f4.phase=F4P_NONE;g_f4.var=-1;hxk_requested_ls1=hxk_ls1=0;g_f4_flag=5;K.lw=1280;K.lh=720;K.ow=3840;K.oh=2160;
    // Even while TAA warms (want >= 0), the drained pair cannot be rebuilt.
    g_f4_reset_pending=true;g_f4_live_var=3;g_f4_last_skip=++g_f4c.calls;
    assert(f4_taa_warming());tick();assert(g_f4.phase==F4P_NONE);
    g_f4_reset_pending=false;g_f4_live_var=-1;g_f4c.calls+=9;
    g_ul_req_open_mock=true;tick();assert(g_f4.phase==F4P_NONE);
    g_ul_req_open_mock=false;tick();assert(g_f4.phase==F4P_BUILDING);
    auto switch_inputs=[] {
        for (int target : {4,3}) {
            g_f4.phase=F4P_READY;tick();
            assert(g_f4_live_var==7-target);
            K.lw=f4_var_tab[target].lw;K.lh=f4_var_tab[target].lh;
            tick();assert(g_f4.phase==F4P_DRAINING && g_f4_live_var==-1);
            marker=g_f4c.last_seq;now+=5000000000ull;g_f4c.calls+=100;
            tick();assert(g_f4.phase==F4P_NONE);
            tick();assert(g_f4.phase==F4P_BUILDING && g_f4.var==target);
        }
    };
    switch_inputs();
    // The same game-facing output also stays constant on direct K switches.
    hold_4k=false;g_f4_flag=4;K.ow=2560;K.oh=1440;
    for(int i : {3,4}) {
        f4_var_tab[i].family=3;f4_var_tab[i].ow=2560;f4_var_tab[i].oh=1440;
    }
    switch_inputs();
    // HELIXSR E, E FAST and K Hybrid at the same sizes: the game's key is the same, the rows and the memory are not.
    static const Variant e4k={1280,720,3840,2160,2,1,1,{}};
    g_f4=decltype(g_f4)();g_f4_reset_pending=false;hold_4k=false;have=true;hxk_4k_held=false;
    f4_var_tab[0]=e4k;f4_var_tab[3]={1280,720,3840,2160,4,236,35,{}};
    K={1280,720,3840,2160};
    const auto drain=[&]{ // the old chain's last block has run on the GPU
        assert(g_f4.phase==F4P_DRAINING && g_f4_live_var==-1);
        marker=g_f4c.last_seq;now+=5000000000ull;g_f4c.calls+=100;
        const int before=freed;tick();assert(freed==before+1 && g_f4.phase==F4P_NONE);
    };
    int from=-1;
    f4_var_tab[2]={1280,720,3840,2160,3,2,1,{}};
    for(int step : {3,6,3,6,5,6,2,6,4,6}) { // modes: E, E FAST, Hybrid, FSR4 FULL, K
        g_f4_flag=step;
        if(from>=0){now+=2000000000ull;g_f4c.calls+=100;tick();drain();}
        tick();
        const int want=step==3?0:step==6?8:step==5?3:step==2?1:2;
        assert(g_f4.phase==F4P_BUILDING && g_f4.var==want && f4_var_tab[want].family==step-1);
        g_f4.phase=F4P_READY;tick();assert(g_f4_live_var==want);
        from=want;
    }
    // Cancelled while it loads: E FAST picked, then HELIXSR E before a block ran, and the other way round.
    g_f4.phase=F4P_BUILDING;g_f4_flag=3;tick();assert(g_f4.phase==F4P_NONE);tick();assert(g_f4.var==0);
    g_f4_flag=6;tick();assert(g_f4.phase==F4P_NONE);tick();assert(g_f4.var==8 && g_f4.phase==F4P_BUILDING);
    // Output 1440p and the three renders: always the row of that size, never another family's.
    g_f4.phase=F4P_NONE;g_f4.var=-1;
    for(int i=0;i<6;++i){const Variant &v=f4_var_tab[F4_FAST_AT+i];K={v.lw,v.lh,v.ow,v.oh};
        tick();assert(g_f4.phase==F4P_BUILDING && g_f4.var==F4_FAST_AT+i);
        assert(f4_selected_bytes(v.lh,v.oh)!=0);
        g_f4.phase=F4P_NONE;g_f4.var=-1;}
    // E FAST's LS1 drains E FAST alone and resizes its 4K rows; K's switches leave it alone, and its own leave K alone.
    K={1920,1080,3840,2160};tick();g_f4.phase=F4P_READY;tick();assert(g_f4_live_var==9);
    hxk_requested_tiled=!hxk_tiled;hxk_requested_rg16=!hxk_rg16;hxk_requested_ls1=hxk_ls1+1;
    assert(!hxk_format_changed(6) && !hx_fast_changed(6));
    now+=2000000000ull;g_f4c.calls+=100;tick();assert(g_f4_live_var==9 && g_f4.phase==F4P_READY);
    hxk_requested_tiled=hxk_tiled;hxk_requested_rg16=hxk_rg16;hxk_requested_ls1=hxk_ls1;
    hx_fast_requested_ls1=3;
    for(int m=0;m<6;++m) assert(!hx_fast_changed(m) && !hxk_format_changed(m));
    assert(hx_fast_changed(6));
    now+=2000000000ull;g_f4c.calls+=100;tick();drain();
    g_f4.failed[9]=f4_wait[9].memory=true;hxk_4k_held=true;fast_probes=0;
    tick();assert(fast_probes==1 && hx_fast_ls1==3 && f4_var_tab[9].scratch==264 && f4_var_tab[6].scratch==194);
    assert(!g_f4.failed[9] && g_f4.left_out[8] && g_f4.left_out[10] && !g_f4.left_out[6]); // Frame gen holds 4K
    assert(g_f4.phase==F4P_NONE);
    hxk_4k_held=false;hx_fast_requested_ls1=0;tick();
    assert(fast_probes==2 && f4_var_tab[9].scratch==222 && !g_f4.left_out[9] && g_f4.phase==F4P_BUILDING && g_f4.var==9);
    puts("model_switch_test: E, E FAST and K Hybrid switches, cancelled loads, sizes, separate LS1 passed");
    puts("model_switch_test: cancellation, stale key, pause, drain, retry, K format, tiled images, LS1 finish, live finishes, reset guard and 4K hold passed");
}
