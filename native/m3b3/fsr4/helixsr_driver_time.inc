// SPDX-License-Identifier: GPL-3.0-only
// Link-time timing counters for the isolated benchmark's own ps5vk calls.
// No logging, allocation or synchronization changes inside the measured calls.
struct hx_counter {
    uint64_t ticks, calls;
    void add(uint64_t start){
        auto delta=tsc()-start;
        __atomic_fetch_add(&ticks,delta,__ATOMIC_RELAXED);
        __atomic_fetch_add(&calls,1,__ATOMIC_RELAXED);
    }
};
struct hx_driver_snapshot {
    hx_counter c[4];
    uint64_t bytes;
};
static hx_driver_snapshot hx_metrics;
static hx_driver_snapshot hx_snapshot(){
    hx_driver_snapshot result{};
    for(int i=0;i<4;i++){
        result.c[i].ticks=__atomic_load_n(&hx_metrics.c[i].ticks,__ATOMIC_RELAXED);
        result.c[i].calls=__atomic_load_n(&hx_metrics.c[i].calls,__ATOMIC_RELAXED);
    }
    result.bytes=__atomic_load_n(&hx_metrics.bytes,__ATOMIC_RELAXED);
    return result;
}
extern "C" int32_t __real_sceAgcDriverSubmitDcb(void*);
extern "C" int32_t __real_sceAgcSuspendPoint();
extern "C" int __real_sceKernelUsleep(uint32_t);
extern "C" void __real_ps5vk_flush_cpu_cache(const void*,size_t);
extern "C" int32_t __wrap_sceAgcDriverSubmitDcb(void* d){
    auto start=tsc();
    auto rc=__real_sceAgcDriverSubmitDcb(d);
    hx_metrics.c[0].add(start);
    return rc;
}
extern "C" int32_t __wrap_sceAgcSuspendPoint(){
    auto start=tsc();
    auto rc=__real_sceAgcSuspendPoint();
    hx_metrics.c[1].add(start);
    return rc;
}
extern "C" int __wrap_sceKernelUsleep(uint32_t us){
    auto start=tsc();
    auto rc=__real_sceKernelUsleep(us);
    hx_metrics.c[2].add(start);
    return rc;
}
extern "C" void __wrap_ps5vk_flush_cpu_cache(const void* p,size_t n){
    auto start=tsc();
    __real_ps5vk_flush_cpu_cache(p,n);
    hx_metrics.c[3].add(start);
    __atomic_fetch_add(&hx_metrics.bytes,uint64_t(n),__ATOMIC_RELAXED);
}
static void hx_report_driver(unsigned frame,const hx_driver_snapshot &a,const hx_driver_snapshot &b){
    for(unsigned i=0;i<4;i++)
        HX_LOG("Driver frame %u part %u calls %llu ns %llu\n",frame,i,
            (unsigned long long)(b.c[i].calls-a.c[i].calls),
            (unsigned long long)TSC_NS(a.c[i].ticks,b.c[i].ticks));
    HX_LOG("Driver frame %u cache bytes %llu\n",frame,(unsigned long long)(b.bytes-a.bytes));
}
