// SPDX-License-Identifier: GPL-3.0-only
#include "../f4_load.h"
#include <cassert>
#include <cstring>
#define F4L(...) ((void)0)
#define F4_NVAR 3
#define F4_RING 2u
#define F4_MARK_BLOCKS 120u
#define TSC_NS(a,b) ((b)-(a))
enum { F4P_NONE, F4P_BUILDING, F4P_READY, F4P_DRAINING, F4S_READY, F4S_NONE };
static struct Key {uint32_t lw,lh,ow,oh;} K{1280,720,3840,2160};
struct Kernel {const void *spv;};
struct Variant {uint32_t lw,lh,ow,oh; int family,scratch,nk; Kernel k[1];};
static Variant f4_var_tab[]={{1280,720,3840,2160,2,1,1,{}},{1280,720,3840,2160,1,1,1,{}},
                             {1920,1080,3840,2160,2,1,1,{}}};
static struct { int phase,mode_prev,var=-1,step,base=1,bytes;
    const char *failure[3]; bool failed[3],retried[3],left_out[3],dead,said_inflight; uint64_t drain_t0,drain_calls; } g_f4;
static struct {int state;} g_f4_slots[2];
static struct {uint64_t inserted,calls,last_seq;} g_f4c;
static int g_f4_flag=3,g_ul_on=1,g_f4_live_var=-1,g_f4_inflight,steps,freed,filled;
static uint64_t g_f4_mark_at,g_f4_ns0,now,call;
static bool f4sc_marked,have=true;
static uint32_t marker;
static uint32_t *f4_marker(){return &marker;}
static uint64_t tsc(){return now;}
static uint64_t f4_ns(){return now;}
static uint64_t (*f4sc_clock)();
static bool f4v_staged(){return false;}
static void f4sc_start(char*,size_t){}
static void f4sc_mark(bool b){f4sc_marked=b;}
static void f4_base_step(){}
static void f4_build_tick(){steps++;}
static void (*f4sc_missed)(void);
static void f4_cache_missed(void) {}
static void f4_variant_destroy(){freed++;g_f4.var=-1;g_f4.phase=F4P_NONE;}
static void ps5vk_flush_cpu_cache(const void*,int){}
static void f4_fill(uint64_t,Key){filled++;}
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
    marker=8;g_f4_inflight=1;tick();assert(freed==4);
    g_f4_inflight=0;tick();assert(freed==5);
    g_f4.failed[1]=true;tick();assert(g_f4.phase==F4P_NONE);
    g_f4_flag=0;tick();g_f4_flag=2;tick();assert(g_f4.phase==F4P_BUILDING && !g_f4.failed[1]);
    puts("model_switch_test: cancellation, stale key, pause, drain, retry passed");
}
