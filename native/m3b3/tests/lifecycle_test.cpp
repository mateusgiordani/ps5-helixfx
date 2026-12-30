// SPDX-License-Identifier: GPL-3.0-only
// Production hook and teardown code with synthetic spans, views, switches and game writes.
#include <atomic>
#include <fcntl.h>
#include <unistd.h>
#include <fstream>
#include <string>
#include <initializer_list>
#define TR_SP_IDLE 0
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <thread>
#include <chrono>
#include <pthread.h>
#include "../../one/trainer_rows.h"

#define G6_MVVIEW 1
#define G6_FSR3 1
#define LH_VIEWS 10
#define LH_BUDGET 5
static bool g_es_on=true, g_lh_post_ok;
static int g_lh_state;
static uint32_t g_lh_installed, g_lh_installed_fmt, g_lh_fmt;
static uintptr_t g_lh_view[LH_VIEWS], g_lh_addr[LH_VIEWS], installed;
static void lh_words(uintptr_t addr,uint32_t,uint32_t*) { assert(addr); }
static void ps5vk_ps5_set_raw_view(uintptr_t v,uint32_t *words) {
    if (!words) assert(installed==v);
    installed=words?v:0;
}
#define REG_MAGIC_MIRROR 123
struct reg_shared { uint64_t magic,expanded,game_bufs[2],our_start; };

static void mpad_lock() {}
static void mpad_unlock() {}
static bool armed, edge, freeze, g_tr_story, writable=true;
static uint8_t pending, resetting;
#define UL_RESET_PENDING (&pending)
#define UL_IN_RESET (&resetting)
#define TSC_NS(a,b) ((b)-(a))
#define TR_VEHICLE_FILE "vehicle"
#define flog(...) ((void)0)
static int entered,g_tr_spawn_st,g_tr_freeze_want,g_menu_change,g_tr_veh_pick;
static unsigned g_tr_req_spawn,g_tr_qw,g_tr_qr;
static struct {bool spawn_ok;} g_tr_shared{true};
static bool tr_bound(uint64_t) { return true; }
static bool ul_reset_open() {return armed;}
static bool sw_on(const char*) {return freeze;}
#define stat(...) edge_stat(__VA_ARGS__)
static int edge_stat(const char*, struct stat*) {return edge ? 0 : -1;}
static int remove_edge(const char*) {if (!writable) return -1; edge=false; return 0;}
#define unlink remove_edge
static int menu_read_file(const char*,char *buf,size_t) {strcpy(buf,"burrito\n");return 8;}

static unsigned writes;
static uint8_t game[18];
static int wr(pid_t,uintptr_t at,const void* b,size_t n) {
    memcpy(game+at,b,n);
    return ++writes==1 ? -1 : 0;
}
static bool thunk_ready;
static int attempts;
static void sleep_ms(int ms) { if (ms==500) ++attempts; }
static int install_stat(const char *path, struct stat*) {
    return !thunk_ready && strstr(path,"thunk") ? -1 : 0;
}
static std::atomic<int> active, probes;
static void probe() {
    assert(++active==1);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    ++probes;
    --active;
}
static int g_nlarge, g_pending_chunks;
#define G6_FSR4_F4 1
#define G6_FSR4_FG 1
#define EV(...) ((void)0)
static unsigned g_f4q_fg_hold;
static bool f4_apply_reset_busy();
static uint32_t *(*sceAgcCbNop)(void*,uint32_t) = [](void*,uint32_t)->uint32_t* { abort(); };
static bool g_menu_open, g_mk_mask, g_pad_on=true;
static unsigned g_mpad_lock, g_menu_pad_calls, g_menu_masked;
using pad_read_fn=int32_t(*)(int32_t,void*);
static int32_t pad_error(int32_t,void*) { return -9; }
static pad_read_fn g_menu_orig_pad=pad_error;
static void antilag_on_pad_pre(int,bool) {}
static void pad_apply(uint8_t*) { abort(); }
static void menu_input(uint32_t,uint64_t) { abort(); }
static uint64_t tsc() { return 0; }
static uint32_t menu_pad_merge(int,uint32_t,uint64_t) { abort(); }
static void tr_spawn_caller(void);
static uint32_t early_views[3][8];
static bool mv_snapshot(uint32_t words[3][8], uint64_t *) {
    memcpy(words,early_views,sizeof(early_views));
    return true;
}
#include "hooks.inc"

static void *cache_owner(void*) {
    __atomic_store_n(&f4sc_scope,1,__ATOMIC_RELEASE);
    assert(f4sc_active());
    std::thread other([] { assert(!f4sc_active()); });
    other.join();
    __atomic_store_n(&f4sc_scope,0,__ATOMIC_RELEASE);
    return nullptr;
}

static void worker_checks() {
    pthread_t th;
    pthread_attr_t attr;
    assert(!pthread_attr_init(&attr));
    assert(!pthread_attr_setstack(&attr,g_worker_stack,sizeof g_worker_stack));
    assert(!pthread_create(&th,&attr,cache_owner,nullptr));
    assert(!pthread_join(th,nullptr));
    pthread_attr_destroy(&attr);
    g_heap_notes=160;
    g_nlarge=383;
    heap_lock(); heap_unlock();
    assert(!g_records_warned);
    ++g_pending_chunks;
    heap_lock(); heap_unlock();
    heap_lock(); heap_unlock();
    std::ifstream file("heap.log");
    std::string msg;
    assert(std::getline(file,msg) && msg.find("384")!=std::string::npos);
    assert(!std::getline(file,msg));
}

static uint64_t size_call(uint64_t,uint64_t b,uint64_t,uint64_t,uint64_t,uint64_t) {
    *(uint32_t*)b=2;
    return 0;
}
static uint32_t rest;
static uint64_t write_call(uint64_t,uint64_t b,uint64_t,uint64_t,uint64_t,uint64_t) {
    auto &span=*(es_span*)b;
    rest=span.words;
    for(unsigned i=0;i<rest;++i) span.ptr[i]=42;
    return 0;
}
static void snapshot(unsigned capacity) {
    g_es_orig_size=(uintptr_t)size_call;
    g_es_orig_write=(uintptr_t)write_call;
    g_es_next_frame=1;
    g_es_live_block=false;
    g_es_slots[1]={ES_READY,1,4,{}};
    uint32_t size=0, words[7]={1,2,3,4,5,6,7};
    es_size_hook(0,(uintptr_t)&size,0,0,0,0);
    assert(size==6);
    if (capacity==6) es_live_stop();
    assert(!es_live_idle());
    es_span span{words,capacity};
    es_write_hook(0,(uintptr_t)&span,0,0,0,0);
    assert(es_live_idle() && !g_es_hits && !g_es_last_hit);
    assert(words[capacity]==capacity+1);
    assert(words[0]==(capacity==1 ? 0x80000000u : 0xc0021000u));
    assert(rest==(capacity==6 ? 2 : 0));
    if (rest) assert(words[4]==42 && words[5]==42);
}
static void abandoned_size() {
    g_es_live_block=false;
    const auto misses=g_es_misses;
    auto size=[](unsigned i) {
        g_es_next_frame=i;
        g_es_slots[i]={ES_READY,i,4,{99}};
        uint32_t n=0;
        es_size_hook(0,(uintptr_t)&n,0,0,0,0);
        assert(n==6 && g_es_pending==&g_es_slots[i]);
    };
    size(1); size(2);
    assert(g_es_slots[1].state==ES_NONE && g_es_misses==misses+1);
    uint32_t words[6]={};
    es_span span{words,6};
    es_write_hook(0,(uintptr_t)&span,0,0,0,0);
    assert(rest==2 && words[0]==99 && g_es_last_hit==2 && g_es_inserted[2]==2);
    size(3);
    early_views[1][0] = 1; // changed after reservation, before insertion
    span.words=6;
    es_write_hook(0,(uintptr_t)&span,0,0,0,0);
    assert(words[0]==0xc0021000u && g_es_last_hit==2 && g_es_inserted[0]!=3);
    early_views[1][0] = 0;
    size(3);
    g_es_on=false;
    uint32_t n=0;
    es_size_hook(0,(uintptr_t)&n,0,0,0,0);
    assert(n==2 && !g_es_pending);
    span.words=n;
    es_write_hook(0,(uintptr_t)&span,0,0,0,0);
    assert(rest==2 && words[0]==42);
    g_es_on=true;
    size(4);
    es_live_stop();
    assert(!es_live_idle());
    { es_guard guard; assert(!es_live_idle()); }
    assert(!es_live_idle() && es_live_idle() && !g_es_pending && g_es_slots[4].state==ES_NONE);
    // A delayed write after teardown still needs NOPs, even if the slot was reused.
    g_es_slots[4].words=1;
    g_es_live_block=false;
    span.words=6;
    es_write_hook(0,(uintptr_t)&span,0,0,0,0);
    assert(rest==2 && words[0]==0xc0021000u && g_es_last_hit==2);
}
static void reset_hooks() {
    // T3. Neither a reset byte nor a pre-hold may let the hook reserve a NOP.
    uint32_t dcb=42;
    auto &slot=g_slots[1];
    for (unsigned hold : {0u, 1u, F4Q_HOLD_RESET_PRE, F4Q_HOLD_VIDEOOUT}) {
        pending=!hold;
        g_f4q_fg_hold=hold;
        slot.state=SLOT_READY; slot.seq=1; slot.gens=1;
        inline_chain_into(&dcb,&dcb,1);
        assert(slot.state==SLOT_MISSED && dcb==42 && !g_inline_calls);
    }
    // Copy-only blocks still go into the DCB.
    uint32_t words[12]={};
    agc_cb_head cb{words,words+12,words+8,words+12};
    sceAgcCbNop=[](void *ptr,uint32_t count) {
        auto &head=*static_cast<agc_cb_head*>(ptr);
        auto *start=head.up;
        head.up+=count;
        return start;
    };
    slot.state=SLOT_READY; slot.gens=0; slot.words=1; slot.buf[0]=99;
    inline_chain_into(&cb,words,1);
    assert(slot.state==SLOT_CALLED && words[8]==99 && g_inline_calls==1);
    // T4. The original size survives and the ES reservation stays untouched.
    g_f4q_fg_hold=0; pending=1;
    g_es_orig_size=(uintptr_t)size_call;
    g_es_next_frame=1; g_es_slots[1]={ES_READY,1,4,{}};
    const auto misses=g_es_misses;
    uint32_t size=0;
    es_size_hook(0,(uintptr_t)&size,0,0,0,0);
    assert(size==2 && !g_es_reserved_words && g_es_slots[1].state==ES_READY && g_es_misses==misses+1);
    pending=0;
    // T8. An error returns even with the pad lock already occupied.
    g_mpad_lock=1;
    unsigned char data[96]; memset(data,0xa5,sizeof(data));
    assert(menu_pad_hook(1,data)==-9 && g_mpad_lock==1 && g_menu_pad_calls==1);
    for (auto byte:data) assert(byte==0xa5);
    g_mpad_lock=0;
}
int main() {
    reset_hooks();
    worker_checks();
    snapshot(6); snapshot(4); snapshot(1); abandoned_size();
    for (int v:{1,2}) {
        g_lh_post_ok=true; g_lh_state=1; g_lh_fmt=50;
        g_lh_view[0]=v; g_lh_addr[0]=v*10;
        assert(lh_install(1,50) && installed==unsigned(v));
        lh_forget();
        assert(!installed && !g_lh_state && !g_lh_fmt && !g_lh_post_ok && !g_lh_view[0] && !g_lh_addr[0]);
    }
    reg_shared reg={123,1,{0x10000,0x20000},2};
    assert(game_registration(&reg,true));
    reg.magic=0; reg.game_bufs[0]=0x30000;
    assert(!game_registration(&reg,false) && g_game_bufs[0]==0x10000);
    reg.magic=123; assert(game_registration(&reg,false) && g_game_bufs[0]==0x30000);
    reg.game_bufs[1]=~0ull;
    assert(!game_registration(&reg,false) && g_game_bufs[1]==0x20000);
    uint8_t orig[18]={1,2}, patch[18]={};
    assert(tr_write3(1,0,orig,patch,18)==-1 && writes==2 && !memcmp(game,orig,8));
    constexpr uintptr_t base=0x400000;
    trainer_install(1,base); look_install(1,base);
    assert(attempts==80 && !g_trainer_tried && !g_look_tried && !probes);
    trainer_try_live(1,base); look_try_live(1,base);
    assert(attempts==80);
    thunk_ready=true;
    std::thread a(trainer_try_live,1,base), b(look_try_live,1,base), c(trainer_try_live,1,base);
    a.join(); b.join(); c.join();
    assert(probes==2 && g_trainer_installed && g_look_installed);
    freeze=true; tr_freeze_level(false); assert(!g_tr_freeze_want);
    tr_freeze_level(true); assert(g_tr_freeze_want);
    g_tr_freeze_want=0; tr_freeze_level(true); assert(g_tr_freeze_want);
    freeze=false; tr_freeze_level(false); assert(!g_tr_freeze_want);
    g_tr_freeze_want=1; tr_freeze_level(true); assert(g_tr_freeze_want);
    edge=g_tr_story=true;
    for (int i=0;i<3;++i) {
        pending=i==0; resetting=i==1; armed=i==2;
        tr_tick_body(1); tr_spawn_caller(); tr_spawn_edge(1,true);
        assert(!entered && edge && !g_tr_req_spawn);
    }
    armed=false; tr_tick_body(1); tr_spawn_caller(); assert(entered==2);
    tr_spawn_edge(2,false); assert(edge);
    writable=false; tr_spawn_edge(3,true); assert(edge && !g_tr_req_spawn);
    writable=true; tr_spawn_edge(4,true); tr_spawn_edge(5,true);
    assert(!edge && g_tr_req_spawn==1 && !strcmp(TR_VEHS[g_tr_veh_pick].name,"burrito"));
    edge=true; tr_spawn_edge(6,false); tr_spawn_edge(30000000006ull,true);
    assert(!edge && g_tr_req_spawn==1);
    puts("lifecycle_test PASS: worker cache, heap pressure, ES, HDR, registration, install, reset, freeze, spawn");
}
