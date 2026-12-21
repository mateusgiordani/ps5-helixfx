// SPDX-License-Identifier: GPL-3.0-only
// Off-screen Model E bring-up via ViceFX's isolated F1 test-thread entry.
#define HELIXSR_PS5
#ifndef HELIXSR_PROFILE
#define HELIXSR_STEP
#endif
#ifdef HELIXSR_EMBEDDED
// One writer. The startup thread hands ownership to the replay worker.
static int hx_log_fd=-1;
static void hx_close_log(){
    if(hx_log_fd>=0)close(hx_log_fd);
    hx_log_fd=-1;
}
static void hx_open_log(){
    hx_log_fd=open("/data/ps5-framegen-logs/helixsr.txt",O_WRONLY|O_CREAT|O_TRUNC,0600);
}
static bool hx_write_log(int fd,const char *s,size_t n){
    while(n){
        ssize_t done=write(fd,s,n);
        if(done<=0)return false;
        s+=done;
        n-=size_t(done);
    }
    return true;
}
struct hx_log_guard { ~hx_log_guard(){hx_close_log();} };
#endif
static void hx_log(const char *fmt,...){
    char line[384];
    va_list args;
    va_start(args,fmt);
    int n=vsnprintf(line,sizeof(line),fmt,args);
    va_end(args);
    if(n<=0)return;
    if(n>=int(sizeof(line)))n=sizeof(line)-1;
#ifdef HELIXSR_EMBEDDED
    if(hx_log_fd>=0){
        if(hx_write_log(hx_log_fd,line,size_t(n)))return;
        hx_close_log();
    }
    // stderr availability depends on the host. Never require a log file.
    if(hx_write_log(2,"HelixSR: ",9))hx_write_log(2,line,size_t(n));
#else
    flog("/data/ps5-framegen-logs/helixsr.txt","%s",line);
#endif
}
#define HX_LOG(...) hx_log(__VA_ARGS__)
#include "helixsr_replay.inc"

static hx_replay hx_test;
static VkPhysicalDevice hx_gpu;
static VkDevice hx_dev;
static unsigned hx_family;

static bool hx_file(const char *path,void *data,size_t bytes,bool output){
    int fd=open(path,output ? O_WRONLY|O_CREAT|O_TRUNC : O_RDONLY,0600);
    if(fd<0)return false;
    auto p=static_cast<unsigned char*>(data);
    while(bytes){
        ssize_t n=output ? write(fd,p,bytes) : read(fd,p,bytes);
        if(n<=0)break;
        bytes-=size_t(n);
        p+=n;
    }
    close(fd);
    return bytes==0;
}

static void *hx_worker(void*){
#ifdef HELIXSR_EMBEDDED
    hx_log_guard log_guard;
    static_assert(sizeof(hx_embedded)==HX_BYTES+1);
    HX_LOG("Embedded sequence: %u bytes\n",HX_BYTES);
    int rc=hx_test.run(hx_gpu,hx_dev,hx_family,hx_embedded);
#else
    auto data=static_cast<unsigned char*>(malloc(HX_BYTES));
    if(!data||!hx_file("/data/helixsr-frame.bin",data,HX_BYTES,false)){
        HX_LOG("Unable to load frame (%u bytes)\n",HX_BYTES);
        free(data);
        return nullptr;
    }
    int rc=hx_test.run(hx_gpu,hx_dev,hx_family,data);
    free(data);
#endif
    if(rc){
        HX_LOG("Stopped at replay line %d\n",rc);
        return nullptr;
    }
#ifdef HELIXSR_EMBEDDED
#if !defined(HELIXSR_BENCH) && !defined(HELIXSR_MVLO_TEST)
    hx_test.checkOutput();
#endif
#else
    bool saved=hx_file("/data/helixsr-result.rgba16",hx_test.output.words,HX_OUT_W*HX_OUT_H*8*HX_FRAMES,true);
    HX_LOG("Readback %s, %ux%u, frames %u\n",saved?"saved":"failed",HX_OUT_W,HX_OUT_H,unsigned(HX_FRAMES));
#ifdef HELIXSR_PROFILE
    bool stateSaved=hx_file("/data/helixsr-state.bin",hx_test.state.words,HX_STATE_BYTES*HX_FRAMES,true);
    HX_LOG("Intermediate state %s, %u bytes\n",stateSaved?"saved":"failed",HX_STATE_BYTES*HX_FRAMES);
#endif
#endif
    return nullptr;
}

static int fsr4_f1_start(VkPhysicalDevice pd,VkDevice device,VmaAllocator,uint32_t family){
#ifndef HELIXSR_EMBEDDED
    ftrunc("/data/ps5-framegen-logs/helixsr.txt");
#endif
    hx_gpu=pd;hx_dev=device;hx_family=family;
    pthread_attr_t attr;
    pthread_t thread{};
    constexpr size_t bytes=8u*1024u*1024u;
    void *stack=malloc(bytes);
    if(!stack||pthread_attr_init(&attr))return 30;
#ifdef HELIXSR_EMBEDDED
    hx_open_log();
#endif
    HX_LOG("Model E off-screen test, %ux%u to %ux%u\n",HX_W,HX_H,HX_OUT_W,HX_OUT_H);
    int rc=pthread_attr_setstack(&attr,stack,bytes);
    if(!rc)rc=pthread_create(&thread,&attr,hx_worker,nullptr);
    pthread_attr_destroy(&attr);
    if(rc){
        HX_LOG("Thread creation failed %d\n",rc);
#ifdef HELIXSR_EMBEDDED
        hx_close_log();
#endif
        return 30;
    }
    write_marker("HelixSR off-screen test started\n");
    return 0;
}
#undef HX_LOG
