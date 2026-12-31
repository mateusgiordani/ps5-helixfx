/* fsr4_f4.inc - F4 of the FSR4 fork (THIET-KE-FSR4-MVFG.md): the student chain on screen, in place of the game's TAA
 * output, switched live from the menu (Upscaling > Upscaler > FSR4, /data/ps5-fg-upscaler-fsr4).
 *
 * Built only with G6_FSR4_F4=1 (toolchain/fsr4/build-f1-wsl.sh), in the FULL module (menu, live upscaler switch);
 * frame generation is forced off in this build (loop_label_inline.inc: gens 0).
 *
 * FSR4 rides on GAME TAA's machinery (upscale_live.inc): the game renders small and its TAA upscales to the output,
 * as with GAME TAA. Then, each frame, right after the game's upscaler recorded its commands (mv_apply_hook), a block
 * built ahead by the frame worker is copied into the game's own command buffer: the exposure (1 small kernel), then
 * the kernels of the chain (13: the student; 14: the teacher), reading the game's colour / depth / motion through the game's own descriptors and
 * storing the result over the TAA's output, through its descriptor too. What the game does after its upscaler
 * (post-processing, UI) then runs on FSR4's picture. A frame without a block shows the TAA's picture: never a hole.
 * F4e: only rgb is replaced - the last kernel loads each texel's alpha and stores it back (up to F4d it stored 0; the
 * game's TAA writes real data there, F2b's dumps: mean ~4.7k, correlated with luminance, so something may read it).
 *
 * F4c: a second family, the TEACHER - FSR4-Lite FP16, chain fp16P5h, 14 kernels (Upscaler > FSR4 FULL,
 * /data/ps5-fg-upscaler-fsr4full) - for the same three pairs (P5h_q, P5h_4, P5h_4q), through the same insertion, the
 * same exposure kernel and the same 112-byte UBO (the two generators write the same struct). Only the chain picked
 * holds memory; FSR4 <-> FSR4 FULL frees one and builds the other (GAME TAA shows for those seconds). And a test
 * switch, /data/ps5-fg-fsr4-jitflip (menu: FSR4 jitter FLIPPED): the jitter negated in the UBO, for both families.
 *
 * F4d: both families also for the game's LAUNCH render profiles (Game patches > Launch resolution: BALANCED 2240x1260,
 * FAST 2112x1188, PERF 1984x1116, each into 2560x1440; the game then renders that size from boot and no live render
 * switch - no reset of the game's - is needed). They are the 1080p -> 1440p kernels as they are: the render size
 * reaches a chain through its UBO and the game's descriptors only, so all pairs of a family with the same output
 * share kernels, images and scratch. The negated jitter is now the default (the owner's eye on the console: clearly
 * less ghosting and flicker); the test row has four values (F4_FLAG_JIT_*).
 *
 * Three chains a family, by the live (render, output) pair: 1920x1080 -> 2560x1440 (S3_stuq), 1920x1080 -> 3840x2160
 * (S3_stu4) and 2560x1440 -> 3840x2160 (S3_stu4q; today's live upscaler switch renders 1080p or 720p at a 4K output,
 * upscale_live.inc's ul_switch_mode, so this pair only shows up once that offers 1440p). Any other pair: nothing is
 * inserted (the TAA shows). Only the pair in use holds memory; a change of pair frees the old chain (after the GPU ran
 * its last block) and builds the other (~2 s, the TAA shows meanwhile). The two 4K chains are the same kernels and
 * the same output-size images: going from one to the other keeps everything (f4_tick).
 *
 * Threads:
 *   frame worker (f4_poll twice a second, f4_tick every loop): every Vulkan call - compiles (one kernel a tick),
 *     allocations, and each frame's block: recorded into one of F4_RING command buffers and turned into words
 *     (ps5vk_ps5_build_inline), at most 2 blocks ahead of the game.
 *   the game's render thread (f4_apply_before / f4_apply_after, from mv_apply_hook): memory only - it compares the
 *     live descriptors with the ones the next block was built for, writes the frame's constants into the block's own
 *     UBO, and copies the words (sceAgcCbNop + memcpy). It never waits, allocates, logs or calls Vulkan.
 *   status thread: /data/ps5-fg-status.txt once a second (the OnionHEN Mod overlay), the counters every 15 s.
 *
 * In-stream order: every dispatch ps5vk records ends with a barrier (a RELEASE_MEM writing a fence value at the end of
 * the pipe + a wait for it). In a block replayed from the game's stream those must not use the device's fence: the
 * module's own queue (the menu's blend) writes it too, in another order, and a wait could then never pass. So the
 * block's barriers are rewritten to a fence of our own (a qword in the frame-label page) with values that rise in
 * build order = run order, and one more barrier opens the block: everything the game recorded before it (its TAA) has
 * finished and is in memory before the chain reads and overwrites it.
 *
 * Exposure: F2b measured it on the CPU from a readback (mean luminance; 1 inside 0.02..2.0, else 0.18 / mean). Here
 * the same formula runs on the GPU inside the block - no readback, nothing waits. F4f: ONE kernel, one dispatch of one
 * workgroup (f4_exp.comp); up to F4e it was two (f4_exp_a.comp, f4_exp_b.comp), each with its barrier in front of the
 * chain's first kernel. A block is now the chain's kernels + 1 dispatch, with as many in-stream barriers.
 * F4e: it follows the scene smoothly (1/16 of the way a frame, in the log domain) and the chain's history is never
 * reset for it, as FSR4 runs in a game whose auto-exposure drifts. Up to F4d it was held and moved in steps: only
 * when the scene changed by a stop, and the kernel then reset the chain's history itself - with GTA's mean of ~13 that
 * was a full reset at every stop (panning sky <-> street), on the GPU, counted nowhere. That is still there as
 * /data/ps5-fg-fsr4-exp-step (menu: FSR4 exposure STEP), to compare. Resets the GPU raised are now counted: the
 * render thread reads a block's reset word back when it takes that block's UBO again, 8 blocks later (f4_apply_after).
 * The game's own exposure is not used: where it lives in the upscaler's inputs was never identified.
 * i6 (issue #6, HDR flicker): the default follows K / the GEOMETRIC mean (log luminance, dark samples weighted out)
 * and only moves when it is 1/4 stop off, then stops within 1/32 stop: bit-identical in a steady scene, and F2b's
 * x11 cliff at a mean of 2.0 is gone. UBO word 27 is now a mode: 0 that, 1 STEP, 2 SMOOTH F7C (F4e..F7c's default,
 * /data/ps5-fg-fsr4-exp-f7c), 3 HOLD (a diagnostic: the exposure never moves, /data/ps5-fg-fsr4-exp-hold). The
 * state image is 8 x 1 (4 x 1 up to F7c). i6b: mode 0 also holds once the target is within 1/8 stop or has crossed
 * to the other side (i6 chased a still scene's wandering target by a hair a frame: still trees flickered in i6, not
 * in HOLD); 4 SMOOTH i6a keeps i6's rule (/data/ps5-fg-fsr4-exp-i6a), and the kernel writes back into word 27 what
 * it did, counted on the 15 s exposure line. All in f4_exp.comp's header. The UBO's preExposure / previous preExposure
 * stay {1, 1}: FSR4's kernels divide pre and post alike by preExposure and none reads the previous one, so they cannot
 * carry an exposure change into the history. */

#define F4_LOG "/data/ps5-framegen-logs/ps5-fsr4-f4.txt"
#define F4_STATUS "/data/ps5-fg-status.txt"
#define F4_FLAG "/data/ps5-fg-upscaler-fsr4" /* the menu's Upscaler row: FSR4 (with /data/ps5-fg-upscaler-taa) */
#define F4_FLAG_FULL "/data/ps5-fg-upscaler-fsr4full" /* F4c: FSR4 FULL, the teacher chain (with ...-upscaler-taa) */
/* F4d: the jitter's sign in the UBO. No switch: BOTH components negated (the default since F4d). The three switches,
 * the first one found: as the game holds it / only x negated / only y negated. F4c's /data/ps5-fg-fsr4-jitflip may
 * still be on a console: it is not read any more and changes nothing. */
#define F4_FLAG_JIT_GAME "/data/ps5-fg-fsr4-jit-game"
#define F4_FLAG_JIT_X "/data/ps5-fg-fsr4-jit-x"
#define F4_FLAG_JIT_Y "/data/ps5-fg-fsr4-jit-y"
/* F4e: the exposure moves in steps of a stop and resets the chain's history (F4c / F4d); no switch: smoothly. i6: the
 * first of the three found; none: the i6 exposure (f4_exp.comp mode 0) */
#define F4_FLAG_EXP_STEP "/data/ps5-fg-fsr4-exp-step"
#define F4_FLAG_EXP_F7C "/data/ps5-fg-fsr4-exp-f7c"   /* i6: F4e..F7c's smooth exposure (F2b's formula), as it was */
#define F4_FLAG_EXP_HOLD "/data/ps5-fg-fsr4-exp-hold" /* i6, a diagnostic: the exposure never moves */
#define F4_FLAG_EXP_I6A "/data/ps5-fg-fsr4-exp-i6a"   /* i6b, a diagnostic: i6's mode 0 (stops within 1/32 stop) */
#define F4_FLAG_GAP_RESET "/data/ps5-fg-fsr4-gap-reset" /* 2d, a diagnostic: any gap starts the history over (F7c) */
#define F4_FLAG_RCAS_HDR_OFF "/data/ps5-fg-fsr4-rcas-hdr-off" /* 2c, a diagnostic: RCAS sharpens HDR highlights (F4l) */
#define F4_FLAG_RCAS_DARK_OFF "/data/ps5-fg-fsr4-rcas-dark-off" /* 2e: RCAS sharpens low light as before (night grain) */
#define F4_FLAG_HIST_OFF "/data/ps5-fg-fsr4-hist-off" /* 2b, a diagnostic: the history keeps its exposure (F7c) */
#define F4_GAP_BRIDGE 3u /* 2d: a block this many applies after the last one (two frames with none) keeps the history */
#define F4_FLAG_NOTS "/data/ps5-fsr4-nots"   /* no GPU timestamps around the block */
/* F4f, default SKIP for a verified insertion, opt out with Game TAA = RUN: the game's TAA is recorded
 * by the game as always, but on a frame where OUR block went into the stream its DISPATCH packets are turned into NOP
 * packets of the same length, so its compute does not run - the chain overwrites its output anyway. See the insertion
 * in f4_apply_after for when it patches and when it does not. Known side effects:
 *   - the output image's alpha is no longer written by the game: the chain's last kernel keeps the alpha it finds
 *     (F4e), which is then whatever an earlier frame left there;
 *   - the TAA's own history is not updated while frames are skipped: after SKIP -> RUN, after FSR4 -> GAME TAA, and on
 *     any single frame our block misses (not ready, other images, no room), the TAA runs on a stale history and its
 *     picture may ghost for a few frames;
 *   - anything else the upscaler's compute passes write besides the output image is not written either. */
#define F4_FLAG_RUN_TAA "/data/ps5-fg-fsr4-run-taa"
#define F4L(...) flog(F4_LOG, __VA_ARGS__)
#define F4_RING 8u
#define F4_MAX_WORDS 16384u
#define F4_HEAD 25u /* a timestamp (8) + the opening barrier (17) */
#define F4_TAIL 8u  /* a timestamp */
#if G6_HELIXSR_K_BYOF
#define F4_KMAX 35 /* K stages 0..32, parameter copy 33, optional spatial finish 34 */
#elif G6_HELIXSR_BYOF
#define F4_KMAX 24 /* HelixSR Model E needs up to 20 pipelines (up to 24 supported) */
#else
#define F4_KMAX 14 /* a chain's kernels at the most: the student has 13, the teacher 14 (pre, 12 passes, post) */
#endif
#define F4_KTAB 14 /* f4_variant's own kernels (FSR4: the teacher's 14): not F4_KMAX, 2 KiB a row for nothing */
#if G6_HX_DF
#define F4_NPIPE (F4_KMAX + 4) /* ... + HelixSR E's dark-spot fix (hx_df.comp, in front of Model E) */
#else
#define F4_NPIPE (F4_KMAX + 3) /* + the exposure kernel (F4f) + the RCAS kernel (F4l) + the history's rescale (2b) */
#endif
#define F4_PIPE_EXP F4_KMAX
#define F4_PIPE_RCAS (F4_KMAX + 1) /* F4l: FSR4's own sharpening + F4u's colour grade: the last dispatch while either row is on */
#define F4_PIPE_HIST (F4_KMAX + 2) /* 2b (issue #6): f4_hist.comp, the history follows the exposure: right after f4_exp */
#if G6_HX_DF
#define F4_PIPE_DF (F4_KMAX + 3) /* hx_df.comp: made with the shared part, kept for the session (hx_df.inc) */
#endif
#define F4_HIST_GX 64u /* f4_hist.comp's fixed grid (its GRID): it walks the history in strides */
#define F4_HIST_GY 36u
#define F4_NOP1 0xffff1000u /* a one-word type-3 NOP */
/* F4f: the game's own TAA is timed too - one more timestamp packet (the block's own, 8 words) goes into the game's
 * command buffer BEFORE its upscaler records (f4_apply_before), only while a chain is live and the insertion is proven
 * (g_f4_layout == 1), and only with this much room left in the buffer (words), so that it is never these 8 words that
 * fill it */
#define F4_TAA_TS_ROOM 8192u

enum { F4K_SSBO, F4K_UBO, F4K_SIMG, F4K_TEX, F4K_SAMP };
enum
{
    F4R_HIST,
    F4R_VEL,
    F4R_DEPTH,
    F4R_COLOR,
    F4R_RECUR,
    F4R_EXP,
    F4R_REPROJ,
    F4R_SCRATCH,
    F4R_UBO,
    F4R_SAMP,
    F4R_OUT,
    F4R_W /* + the weight buffer's index */
};
struct f4_blob
{
    const char *name;
    const uint8_t *data;
    uint32_t bytes;
};
struct f4_bind
{
    uint16_t n;
    uint8_t kind, role;
};
struct f4_kern
{
    const char *name;
    const uint32_t *spv;
    uint32_t words, gx, gy, nb;
    f4_bind b[12];
};
struct f4_variant
{
    const char *name, *what;
    int family; /* 0: the student (menu FSR4), 1: the teacher (menu FSR4 FULL) */
    uint32_t ow, oh, lw, lh, scratch;
    int nk;
    f4_kern k[F4_KTAB]; /* an FSR4 chain's; a HelixSR row has none here (its pack's tables) */
};
#define HX_BYOF_PAIRS 6
/* HELIXSR E FAST: Model E's 1440p packs and K Hybrid's finish passes, so it needs both parts of the build */
#ifndef G6_HX_FAST
#if G6_HELIXSR_BYOF && G6_HELIXSR_K_BYOF
#define G6_HX_FAST 1
#else
#define G6_HX_FAST 0
#endif
#endif
#if G6_HX_FAST
#define HX_FAST_NVAR 6 /* 720p, 1080p, 1440p into 1440p, then the same three into 4K */
#else
#define HX_FAST_NVAR 0
#endif
#if G6_HELIXSR_K_BYOF
#define HXK_BYOF_NVAR 8
#else
#define HXK_BYOF_NVAR 0
#endif
/* Prism5's FSR 3.1.6 (prism5_fsr31.inc): off unless the build asks; it uses the finish passes' compile (K's part) */
#ifndef G6_PRISM5_FSR31
#define G6_PRISM5_FSR31 0
#endif
#if G6_PRISM5_FSR31 && !(G6_HELIXSR_BYOF && G6_HELIXSR_K_BYOF)
#error "G6_PRISM5_FSR31 needs G6_HELIXSR_BYOF and G6_HELIXSR_K_BYOF"
#endif
#if G6_PRISM5_FSR31
#define P5_FSR31_NVAR 4 /* 720p and 1080p into 1440p, then into 4K: the table's last rows */
#else
#define P5_FSR31_NVAR 0
#endif
#if G6_HELIXSR_BYOF_ONLY
#include "fsr4_byof_stub.h"
#define F4_NVAR (HX_BYOF_PAIRS + HXK_BYOF_NVAR + HX_FAST_NVAR + P5_FSR31_NVAR)
static f4_variant f4_var_tab[F4_NVAR] = {};
#elif G6_HELIXSR_BYOF
#define f4_var_tab f4_fsr4_var_tab
#include "fsr4_f4_data.h"
#undef f4_var_tab
static constexpr int F4_FSR4_NVAR = F4_NVAR;
#undef F4_NVAR
#define F4_NVAR (F4_FSR4_NVAR + HX_BYOF_PAIRS + HXK_BYOF_NVAR + HX_FAST_NVAR + P5_FSR31_NVAR)
static f4_variant f4_var_tab[F4_NVAR] = {};
#else
#include "fsr4_f4_data.h"
#endif
/* The families (f4_variant.family, always the mode - 1): 0 FSR4, 1 FSR4 FULL, 2 HELIXSR E, 3 K, 4 K Hybrid, 5 E FAST,
 * 6 Prism5's FSR 3.1.6 */
static inline constexpr bool f4_fam_e(int f) { return f == 2 || f == 5; } /* Model E's runtime, helixsr_byof.inc */
static inline constexpr bool f4_fam_k(int f) { return f == 3 || f == 4; } /* Model K's, helixsr_k_f4.inc */
static inline constexpr bool f4_fam_p5(int f) { return f == 6; } /* prism5_fsr31.inc; no such row when it is not built */
#if G6_PRISM5_FSR31
static constexpr int F4_P5_AT = F4_NVAR - P5_FSR31_NVAR;
#endif
#if G6_HELIXSR_K_BYOF
static constexpr int F4_HXK_HYBRID_AT = F4_FSR4_NVAR + HX_BYOF_PAIRS + HXK_BYOF_NVAR - 2; /* K Hybrid's two rows */
#endif
#if G6_HX_FAST
static constexpr int F4_FAST_AT = F4_FSR4_NVAR + HX_BYOF_PAIRS + HXK_BYOF_NVAR;
#endif
#if G6_HELIXSR_BYOF
/* the Model E pack (g_hx_pairs) a row of either Model E family runs */
static inline constexpr int f4_e_pair(int v)
{
#if G6_HX_FAST
    if (v >= F4_FAST_AT) /* 720p, 1080p, 1440p: HX_1440p, HX_1440q, HX_1440aa */
        return (v - F4_FAST_AT) % 3 == 0 ? 1 : (v - F4_FAST_AT) % 3 == 1 ? 0 : 2;
#endif
    return v - F4_FSR4_NVAR;
}
#endif
static_assert(F4_MAXK <= F4_KMAX, "fsr4_f4_data.h: a chain with more kernels than F4_KMAX");
/* F4g: the student (FSR4) was trained for 1.333x-2.0x; a chain of it above 2.0x (720p into 4K, 3.0x) or at 1.0x (F4m,
 * native AA) runs, outside that range - the logs and the menu's pairs line say so. FSR4 FULL is FSR4's own model: 3.0x is its Ultra Performance,
 * and since F7c (make_teacher_chain.py --ultra-4u, gen_f4_h.py F4_TEACHER_ULTRA_4U) FULL runs that model there - up to F7b it
 * ran the quality model at 3.0x too, which breaks into blocks of 3x3 while the camera moves */
/* F4m: render = output - FSR4 as native AA (the game's TAA does not upscale there; QUALITY 1440P + Render 1440P) */
static inline bool f4_native(const f4_variant &V)
{
    return V.lw == V.ow && V.lh == V.oh;
}
/* F4m: also 1.0x (native AA) is outside the student's trained range - unless its checkpoint was trained at 1.0 too
 * (t10n, 12-05: gen_f4_h.py F4_STU_NATIVE from the checkpoint's "trained scales") */
static inline bool f4_untrained(const f4_variant &V)
{
    return V.family == 0 && (V.oh > 2u * V.lh || (f4_native(V) && !F4_STU_NATIVE));
}

/* the four game images a block is built for, and the sizes the upscaler runs at */
struct f4_key
{
    uint32_t w[4][8]; /* colour, depth, motion, the TAA's output */
    uint32_t lw, lh, ow, oh;
};
enum { F4S_NONE = 0, F4S_READY = 1, F4S_CALLED = 2, F4S_MISSED = 3 };
struct f4_slot
{
    volatile int state;
    uint64_t seq;
    uint32_t words;
    int var;
    uint32_t build;
#if G6_HELIXSR_BYOF
    uint32_t hx_phase;
#if G6_HELIXSR_K_BYOF
    bool hxk_reset, hxk_origin;
#endif
#if G6_HX_STABILITY
    bool hx_filter;
#endif
#if G6_HX_DF
    bool hx_df; /* the block starts with the dark-spot fix (hx_df.inc): its UBO gets the level as it goes in */
#endif
#endif
    void *ubo; /* this block's own 112-byte UBO, mapped */
    bool rcas; /* F4l: the block ends with the RCAS dispatch (F4u: RCAS and / or the colour grade) */
    /* F4e, the render thread's own (the worker never touches them): the block it last inserted from this slot (0:
     * none), the reset word it wrote into the UBO for it, and which UBO that was */
    uint64_t rt_seq;
    uint32_t rt_w18, rt_build;
    void *rt_ubo;
    f4_key key;
    uint32_t buf[F4_MAX_WORDS];
};
enum { F4P_NONE = 0, F4P_BUILDING, F4P_READY, F4P_DRAINING };

static struct
{
    VkDevice dev;
    VmaAllocator va;
    uint32_t qf;
    uint32_t max_extent_2d;
    bool deferred, dead;
    int base, base_step; /* base: 0 not made, 1 made, -1 failed */
    VkCommandPool cpool;
    VkCommandBuffer cmd[F4_RING];
    VkDescriptorPool dpool;
    VkSampler samp;
    VkImage dimg[4]; /* 8x8 images whose views carry the game's descriptors: motion, depth, colour, TAA output */
    VmaAllocation dimg_a[4];
    VkImageView dview[4];
    VkImage ximg; /* the exposure: the 8x1 state (4x1 up to F7c; f4_exp.comp) */
    VmaAllocation ximg_a;
    VkImageView xview;
    VkPipeline pipe[F4_NPIPE];
    VkPipelineLayout pl[F4_NPIPE];
    VkDescriptorSetLayout dsl[F4_NPIPE];
    VkShaderModule sm[F4_NPIPE];
    /* the chain in use */
    int var, phase, step;
    bool failed[F4_NVAR], retried[F4_NVAR];
    const char *failure[F4_NVAR]; /* stable literals only, read by the menu */
    bool left_out[F4_NVAR]; /* F4c: a teacher pair the reservation has no room for (f4_defer) */
    VkImage vimg[3]; /* history, reprojected, recurrent */
    VmaAllocation vimg_a[3];
    VkImageView vview[3];
    VkBuffer scratch, wbuf[F4_NW], ubo[F4_RING];
    VmaAllocation scratch_a, wbuf_a[F4_NW], ubo_a[F4_RING];
    void *ubo_map[F4_RING];
    VkDescriptorSet set_mid[F4_KMAX], set_slot[F4_RING][4]; /* per block: pre, head, the exposure, RCAS (F4l) */
    uint64_t bytes, drain_t0, drain_calls, drain_label_target;
    uint32_t build_id, fence_val;
    uint64_t next_call;
    /* the last descriptors seen, by apply call (the worker's prediction of the next frame's) */
    f4_key hk[4];
    uint64_t hk_call[4];
    bool said_key, said_barriers, said_first, said_profile, said_inflight;
    bool said_native; /* F4m: the native AA key line (render = output), again after each game reset */
    bool rcas_ok, said_rcas; /* F4l: the RCAS pipeline (and this chain's sets for it) are there; its first block said */
    bool hist_ok;              /* 2b: f4_hist.comp compiled */
    VkDescriptorSet set_hist; /* 2b: its set for this chain (history + exposure state, no per-block part); 0 = none */
    /* F4b: the memory reserved at module start (one block, every chain's images and buffers are cut from it) */
    VmaPool pool;
    uint64_t pool_bytes, last_want;
    int mode_prev;
} g_f4;

static f4_slot g_f4_slots[F4_RING];
static volatile int g_f4_flag = 0;      /* the worker's poll: 0 no FSR4, 1 FSR4 (the student), 2 FSR4 FULL (the teacher) */
/* F4r (THIET-KE-F4R P3): a test factor on the motion's scale in the UBO (floats 8-9, 1/LW and 1/LH), per mille:
 * 1000 as before (the default, bit for bit); /data/ps5-fg-fsr4-mvk holds a number, clamped to -2000..2000. The kit's
 * render-switch set forces its own (g_f4r_mvk_force, F4R_MVK_NONE: not forced) */
#define F4R_MVK_FILE "/data/ps5-fg-fsr4-mvk"
#define F4R_MVK_NONE (-100000)
static volatile int g_f4r_mvk = 1000, g_f4r_mvk_force = F4R_MVK_NONE;
static inline int f4r_mvk_now(void)
{
    const int f = __atomic_load_n(&g_f4r_mvk_force, __ATOMIC_ACQUIRE);
    return f != F4R_MVK_NONE ? f : __atomic_load_n(&g_f4r_mvk, __ATOMIC_ACQUIRE);
}
/* a small number in a file (def: no file, or nothing readable in it) */
static int f4r_read_int(const char *path, int def)
{
    const int fd = open(path, O_RDONLY);
    if (fd < 0)
        return def;
    char t[24];
    const ssize_t n = read(fd, t, sizeof(t) - 1u);
    close(fd);
    if (n <= 0)
        return def;
    t[n] = 0;
    char *e = nullptr;
    const long v = strtol(t, &e, 10);
    return e == t ? def : v < -2000 ? -2000 : v > 2000 ? 2000 : (int)v;
}
static volatile int g_f4_jitmode = 0;   /* F4d: 0 both negated (default), 1 as the game holds it, 2 x negated, 3 y negated */
static const char *const k_f4_jitname[4] = {"BOTH FLIPPED (the default)", "GAME: as the game holds it", "X FLIPPED",
                                            "Y FLIPPED"};
static volatile uint32_t g_f4_jit[2] = {0u, 0u}; /* the jitter last written into a UBO (float bits), for the log */
static volatile int g_f4_expmode = 0; /* UBO word 27 (i6): 0 SMOOTH (default), 1 STEP (F4d), 2 SMOOTH F7C, 3 HOLD,
                                       * 4 SMOOTH i6a (i6b) */
static const char *const k_f4_expname[5] = {"SMOOTH (the default since i6b: the geometric mean, held within 1/4 stop, "
                                            "stops within 1/8 or when the target crosses)",
                                            "STEP (a reset at each stop, as F4d)",
                                            "SMOOTH F7C (F4e..F7c's: F2b's formula, 1/16 of the way a frame)",
                                            "HOLD (a diagnostic: the exposure never moves)",
                                            "SMOOTH i6a (a diagnostic: i6's rule, stops within 1/32 stop only)"};
static volatile int g_f4_live_var = -1; /* the chain whose blocks the render thread may insert */
static volatile int g_f4_layout = 0;    /* the game's command buffer: 0 not checked yet, 1 as expected, -1 not: off */
static volatile int g_f4_nots = 0;
static volatile int g_f4_gapreset = 0; /* 2d: F4_FLAG_GAP_RESET */
static volatile int g_f4_rcashdr_off = 0; /* 2c: F4_FLAG_RCAS_HDR_OFF */
static volatile int g_f4_rcasdark_off = 0; /* 2e: F4_FLAG_RCAS_DARK_OFF */
static volatile int g_f4_hist_off = 0; /* 2b: F4_FLAG_HIST_OFF */
/* F4l: the menu's Sharpness row (the /data/ps5-fg-rcas-low|med|high switches, f4_poll) drives FSR4's own RCAS, the
 * block's last dispatch: OFF / LOW / MED / HIGH = s 0 / 0.35 / 0.70 / 0.95 on AMD's 0..1 scale, the strength
 * exp2(-(2 - 2 s)) = 0 / 0.406 / 0.660 / 0.933 (the display RCAS of the plain mvfg builds used 0 / 0.40 / 0.68 / 0.92).
 * g_f4_sharp_force (F4k): -1 follows the menu, 0 forces OFF for the comparison's upscaler shots. */
static volatile int g_f4_sharp = 0;
static volatile int g_f4_sharp_force = -1;
static const float k_f4_sharp_s[4] = {0.0f, 0.35f, 0.70f, 0.95f};
static const float k_f4_sharp_con[4] = {0.0f, 0.40613f, 0.65975f, 0.93303f}; /* exp2(2 s - 2), as logged */
static const char *const k_f4_sharp_name[4] = {"OFF", "LOW", "MED", "HIGH"};
static inline int f4_sharp_now(void)
{
    const int f = __atomic_load_n(&g_f4_sharp_force, __ATOMIC_ACQUIRE);
    const int v = f >= 0 ? f : __atomic_load_n(&g_f4_sharp, __ATOMIC_ACQUIRE);
    return v < 0 ? 0 : v > 3 ? 3 : v;
}
/* F4u: the menu's Color & contrast row (the /data/ps5-fg-color-subtle|vivid|cinema switches, f4_poll) grades the
 * colour in the same last dispatch, after RCAS, on the game's TAA output while it is still scene-linear (before the
 * game's post, tonemap and HUD). OFF / SUBTLE / VIVID / CINEMA = contrast 0 / 0.16 / 0.26 / 0.42 (an S-curve in stops
 * around the exposure state's smoothed mean luminance, texel 1), vibrance 0 / 0.45 / 1.00 / 0.30 (design
 * THIET-KE-F4U-COLOR.md). The levels go to the kernel in UBO byte 100 (f4_grade_word): bits 0..9 contrast x 1000,
 * bits 10..20 vibrance x 1000, bit 31 the test split (/data/ps5-fg-color-split: the left half graded only).
 * g_f4_color_force (F4k): -1 follows the menu, 0..3 forces that level for the comparison's shots. */
static volatile int g_f4_color = 0;
static volatile int g_f4_color_force = -1;
static volatile int g_f4_color_split = 0;
static const float k_f4_color_con[4] = {0.0f, 0.16f, 0.26f, 0.42f};
static const float k_f4_color_vib[4] = {0.0f, 0.45f, 1.00f, 0.30f};
static const char *const k_f4_color_name[4] = {"OFF", "SUBTLE", "VIVID", "CINEMA"};
static inline int f4_color_now(void)
{
    const int f = __atomic_load_n(&g_f4_color_force, __ATOMIC_ACQUIRE);
    const int v = f >= 0 ? f : __atomic_load_n(&g_f4_color, __ATOMIC_ACQUIRE);
    return v < 0 ? 0 : v > 3 ? 3 : v;
}
/* the level's word without the split bit (also for the log) */
static inline uint32_t f4_grade_level_word(int lv)
{
    if (lv <= 0 || lv > 3)
        return 0u;
    const uint32_t con = (uint32_t)(k_f4_color_con[lv] * 1000.0f + 0.5f);
    const uint32_t vib = (uint32_t)(k_f4_color_vib[lv] * 1000.0f + 0.5f);
    return (con > 1023u ? 1023u : con) | (vib > 2047u ? 2047u : vib) << 10;
}
/* the render thread's read: atomics and constants only (no wait, no log, no Vulkan) */
static inline uint32_t f4_grade_word(void)
{
    const uint32_t w = f4_grade_level_word(f4_color_now());
    if (w == 0u)
        return 0u;
    return w | (__atomic_load_n(&g_f4_color_split, __ATOMIC_ACQUIRE) ? 0x80000000u : 0u);
}
static volatile int g_f4_skiptaa = 1;
static volatile uint64_t g_f4_last_skip = 0;
static volatile uint64_t g_f4_use = 1;  /* the next block the render thread takes (it alone writes this) */
/* F4e: render threads between "may I insert" and "inserted" (f4_apply_after). The worker frees a chain only while
 * this is 0, read after it took g_f4_live_var away: a thread held up for longer than the drain's 200 ms between taking
 * a block and noting it (last_seq) could else have its chain freed under it. The render thread only counts (one locked
 * add each way): it never waits. Both sides use the strongest ordering - the count goes up BEFORE g_f4_live_var is
 * read, g_f4_live_var goes to -1 BEFORE the count is read - so one of the two always sees the other. */
static volatile int g_f4_inflight = 0;
struct f4_inflight_scope
{
    f4_inflight_scope() { __atomic_add_fetch(&g_f4_inflight, 1, __ATOMIC_SEQ_CST); }
    ~f4_inflight_scope() { __atomic_sub_fetch(&g_f4_inflight, 1, __ATOMIC_SEQ_CST); }
    f4_inflight_scope(const f4_inflight_scope &) = delete;
    f4_inflight_scope &operator=(const f4_inflight_scope &) = delete;
};
static volatile uint64_t g_f4_built = 0; /* the last block built (the worker alone writes this) */
static struct
{
    volatile uint64_t calls, inserted, notready, keymiss, noroom, nocb, layout_bad, resets, words;
    volatile uint64_t last_seq; /* the last block inserted */
    volatile uint64_t builds, build_fails, key_bad, rebuilds;
#if G6_PRISM5_FSR31
    uint64_t p5_build_fails;
#endif
    volatile uint64_t gpu_resets; /* F4e: resets f4_exp.comp raised (read back from the UBO), not the CPU's */
    /* i6b: f4_exp.comp's word 27 read back the same way: the frames read, those after which the exposure was moving,
     * those in which it changed */
    volatile uint64_t exp_frames, exp_moving, exp_changed;
    /* 2d (issue #6): blocks that went in after a gap of one or two frames with no block and kept the history */
    volatile uint64_t bridged;
    volatile uint64_t taa_ts;     /* F4f: timestamps put in front of the game's upscaler */
    /* F4f, SKIP: frames whose TAA dispatches were turned into NOPs, how many packets that was, and frames on which
     * the block went in but the TAA's words did not pass the list (nothing patched, the TAA ran) */
    volatile uint64_t skip_frames, skip_disp, skip_refused;
    volatile uint64_t rcas_blocks; /* F4l: blocks with the RCAS dispatch that went into the game's stream */
    volatile uint64_t color_blocks; /* F4u: of those, blocks whose UBO carried a colour grade (byte 100 != 0) */
} g_f4c;
// Worker only. Keep rendering the old chain while the game rebuilds temporal history.
static bool f4_taa_warming()
{
    if (__atomic_load_n(&g_f4_live_var, __ATOMIC_ACQUIRE) < 0) return false;
    const uint64_t last = __atomic_load_n(&g_f4_last_skip, __ATOMIC_ACQUIRE);
    if (!last || __atomic_load_n(&g_f4c.calls, __ATOMIC_ACQUIRE) - last > 8) return false;
    static uint64_t start, skip;
    if (skip != last) { skip = last; start = tsc(); }
    return TSC_NS(start, tsc()) < 1000000000ull;
}
static bool f4_reset_warming()
{
    if (!f4_taa_warming()) return false;
    __atomic_store_n(&g_f4_skiptaa, 0, __ATOMIC_RELEASE);
    return true;
}

/* ul_poll before any requested reset: the chain is gone (f4_tick drains it as soon as the game's TAA has
 * warmed up). 5 s is a reporting threshold only. A build with no submissions cancels in f4_tick */
static uint64_t g_f4_rdrain_t0 = 0; /* the worker's; f4_tick clears it when no such way is on */
static bool g_f4_rdrain_said = false, g_f4_rdrain_long = false;
static inline volatile uint32_t *f4_marker(void);
static bool f4_reset_drained()
{
    if (g_f4.phase == F4P_NONE) return true;
    if (!g_f4_rdrain_t0)
    {
        g_f4_rdrain_t0 = tsc();
        g_f4_rdrain_said = g_f4_rdrain_long = false;
    }
    const uint64_t ns = TSC_NS(g_f4_rdrain_t0, tsc());
    if ((!g_f4_rdrain_said && ns >= 5000000000ull) || (!g_f4_rdrain_long && ns >= 30000000000ull))
    {
        const int busy = __atomic_load_n(&g_f4_inflight, __ATOMIC_SEQ_CST);
        const uint64_t last = __atomic_load_n(&g_f4c.last_seq, __ATOMIC_ACQUIRE);
        const uint64_t calls = __atomic_load_n(&g_f4c.calls, __ATOMIC_ACQUIRE);
        if (g_label)
        {
            ps5vk_flush_cpu_cache((const void *)g_label, 4);
            ps5vk_flush_cpu_cache((const void *)f4_marker(), 4);
        }
        const bool ran = !last || (g_label && (int32_t)(*f4_marker() - (uint32_t)last) >= 0);
        flog("/data/ps5-framegen-logs/ps5-worker.txt",
             "upscale: waiting for GPU retirement after %d s (phase=%d busy=%d ran=%d label=%lld calls=%llu)\n",
             g_f4_rdrain_said ? 30 : 5, g_f4.phase, busy, (int)ran, g_label ? (long long)*g_label : -1ll,
             (unsigned long long)(g_f4.phase == F4P_DRAINING ? calls - g_f4.drain_calls : calls));
        if (g_f4_rdrain_said) g_f4_rdrain_long = true;
        g_f4_rdrain_said = true;
    }
    return false;
}

#if G6_FSR4_FG
static bool marker_reached(uint64_t seq);
static bool f4fg_lsfg_done(uint64_t submitted);
static uint64_t g_pre_tsc, g_pre_real, g_pre_called;
static bool g_pre_warned;

static void f4fg_prehold()
{
    const uint32_t held = __atomic_fetch_or(&g_f4q_fg_hold, F4Q_HOLD_RESET_PRE, __ATOMIC_ACQ_REL);
    if (g_fg_admitting && (held & F4Q_HOLD_RESET_PRE)) return;
    g_fg_admitting = true;
    g_pre_tsc = tsc();
    g_pre_real = g_reset_real_flips;
    g_pre_warned = g_pre_timeout = false;
    es_live_stop();
}

static bool f4fg_reset_quiesced()
{
    if (!(__atomic_load_n(&g_f4q_fg_hold, __ATOMIC_ACQUIRE) & F4Q_HOLD_RESET_PRE)) return false;
    // Only successful inserts survive slot reuse via g_inline_submitted.
    // A hook that failed its layout check rolls CALLED back to MISSED.
    g_pre_called = 0;
    for (auto &s : g_slots)
    {
        int state = __atomic_load_n(&s.state, __ATOMIC_ACQUIRE);
        if (state == SLOT_READY && s.gens &&
            __atomic_compare_exchange_n(&s.state, &state, SLOT_MISSED, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            continue;
        /* A failed CAS samples the hook's winning state. */
        if (state == SLOT_CALLED && s.seq > g_pre_called) g_pre_called = s.seq;
    }
    const uint64_t submitted = __atomic_load_n(&g_inline_submitted, __ATOMIC_ACQUIRE);
    if (submitted > g_pre_called) g_pre_called = submitted;
    /* All blocks signal the same ordered marker, so the latest covers every CALLED slot. */
    const bool called = !g_pre_called || marker_reached(g_pre_called);
    const uint64_t seq = __atomic_load_n(&g_flip_seq, __ATOMIC_ACQUIRE);
    const bool jobs = __atomic_load_n(&g_fjobs_taken, __ATOMIC_ACQUIRE) ==
                      __atomic_load_n(&g_fjobs_pushed, __ATOMIC_ACQUIRE);
    const bool shown = !seq || __atomic_load_n(&g_present_done, __ATOMIC_ACQUIRE) >= seq - 1;
    bool es = es_live_idle() && es_live_gpu_done();
    if (es)
    {
        /* TAKEN persists after a write/fallback. With admission stopped, no pending
         * reservation, hooks idle and its marker retired, the slot can be recycled. */
        for (auto &s : g_es_slots)
        {
            int taken = ES_TAKEN;
            (void)__atomic_compare_exchange_n(&s.state, &taken, ES_NONE, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
            if (__atomic_load_n(&s.state, __ATOMIC_ACQUIRE) != ES_NONE) es = false;
        }
    }
    const uint64_t real = g_reset_real_flips - g_pre_real;
    const bool lsfg = f4fg_lsfg_done(submitted);
    // A stopped loop routes flips to the game. It cannot produce worker
    // frames, but still has to retire every queued CPU and GPU user.
    if (called && jobs && shown && es && lsfg &&
        (real >= 3 || __atomic_load_n(&g_stopped, __ATOMIC_ACQUIRE))) return true;
    const uint64_t ns = TSC_NS(g_pre_tsc, tsc());
    if ((!g_pre_warned && ns >= 5000000000ull) || (!g_pre_timeout && ns >= 30000000000ull))
    {
        g_pre_warned = true;
        g_pre_timeout = ns >= 30000000000ull;
        flog(UL_LOG, "upscale: FG wait %d s: called=%d jobs=%d shown=%d ES=%d LSFG=%d real=%llu/3%s\n",
             g_pre_timeout ? 30 : 5, called, jobs, shown, es, lsfg, (unsigned long long)real,
             g_pre_timeout ? " - abandoning unposted reset until next pick" : "");
    }
    return false;
}
#endif

/* i6b: the window's log2 of the exposure / the geometric mean / the arithmetic mean, from the same read-back. The log
 * thread asks for a new window (req); the render thread starts it over when it sees the request. A figure caught
 * mid-change is one window's line at the most */
static struct
{
    volatile double s[3];
    volatile float mn[3], mx[3];
    volatile uint32_t n, seen;
} g_f4_expw;
static volatile uint32_t g_f4_expw_req = 0;
static float f4_half14(uint32_t h14) /* a half float's top 14 bits (f4_exp.comp) */
{
    const uint32_t h = h14 << 2, e = (h >> 10) & 31u, m = h & 1023u;
    float v;
    if (e == 0u)
        v = (float)m * (1.0f / 16777216.0f);
    else if (e == 31u)
        v = 65504.0f;
    else
    {
        const uint32_t b = ((e + 112u) << 23) | (m << 13);
        memcpy(&v, &b, 4);
    }
    return (h & 0x8000u) ? -v : v;
}
/* F4f: why SKIP did not patch, the first time (the render thread writes the fields, then `set`; said once) */
static struct
{
    volatile uint32_t set;
    uint32_t verdict, why_h, why_at, words, flags;
    uint64_t call;
    uint32_t nwait; /* F4h: the range's waits and their verdicts */
    struct
    {
        uint32_t at, ctl, ref, mask, why, wr_at, wr_op, wr_val;
        uint64_t addr;
    } wait[4];
} g_f4_skip_why;
/* the live sizes and descriptors, for the worker and the status file (a sequence lock: odd while written) */
static struct
{
    volatile uint64_t seq;
    uint32_t words[sizeof(f4_key) / sizeof(uint32_t)];
    uint64_t call, tsc;
} g_f4_pub;
/* the render thread's own */
static uint64_t g_f4_cb = 0, g_f4_up0 = 0, g_f4_fs_ok = 0, g_f4_ctx_ok = 0, g_f4_last_call = 0;
static int g_f4_taa_ts_bad = 0; /* F4f: sceAgcCbNop(8) did not move the pointer by 8 or 9: no more TAA timestamps */
/* F4e: the jitter's phase, a log only. f4_apply_after takes the jitter from the upscaler (+0xf8, +0xfc) AFTER the
 * game's apply; if the apply moves it on (its frame counter is +0x1c8, modulo +0x1c0; the jitter comes from the table
 * at +0x190 - fsr4_f2.inc, F3), that would be the next frame's. For the 12 apply calls after a chain became READY,
 * and after each change of the FSR4 jitter row, the render thread notes those words before and after the apply into
 * a ring (memory only, the upscaler object's own fields, which F3 read every frame); the status thread writes them. */
struct f4_jrec
{
    uint64_t call;
    uint32_t cnt[2], mod[2], jit[2][2]; /* [0] before the apply, [1] after it */
    uint32_t tab[4];                    /* +0x190..+0x19f after the apply, as they are */
    uint32_t ubo[2];                    /* the jitter written into the block's UBO (float bits) */
    uint32_t inserted;
};
#define F4_JLOG 32u
#define F4_JLOG_CALLS 12u
static f4_jrec g_f4_jlog[F4_JLOG];
static volatile uint64_t g_f4_jlog_w = 0;   /* records in the ring so far (the render thread alone writes) */
static volatile uint32_t g_f4_jlog_req = 0; /* the worker: a new value asks for F4_JLOG_CALLS more */
static f4_jrec g_f4_jpend;                  /* the render thread's: the call being noted */
static uint32_t g_f4_jlog_seen = 0, g_f4_jlog_left = 0;
static int g_f4_jopen = 0; /* 0 nothing, 1 the "before" half is in g_f4_jpend, 2 complete: goes out at the next call */

/* our part of the frame-label page (GPU-visible direct memory, lsfg_test.cpp): the fence, the marker, timestamps */
static inline volatile uint64_t *f4_fence(void)
{
    return (volatile uint64_t *)((volatile uint8_t *)g_label + 0x1000);
}
static inline volatile uint32_t *f4_marker(void)
{
    return (volatile uint32_t *)((volatile uint8_t *)g_label + 0x1040);
}
static inline volatile uint64_t *f4_ts(uint32_t slot, uint32_t which)
{
    return (volatile uint64_t *)((volatile uint8_t *)g_label + 0x1100 + slot * 16u + which * 8u);
}
/* F4f: where the timestamp in front of the game's upscaler goes, for the call that takes the block of `slot` (right
 * after f4_ts's F4_RING pairs: one flush covers both) */
static inline volatile uint64_t *f4_ts_taa(uint32_t slot)
{
    return (volatile uint64_t *)((volatile uint8_t *)g_label + 0x1100 + F4_RING * 16u + slot * 8u);
}
/* F4l: the timestamp between the chain's last kernel and the RCAS dispatch of the block in `slot` (0x11C0..0x1200 of
 * the label page; nothing else uses 0x1000 and up but this module). The three kinds: one flush of F4_RING * 32 bytes. */
static inline volatile uint64_t *f4_ts_rcas(uint32_t slot)
{
    return (volatile uint64_t *)((volatile uint8_t *)g_label + 0x1100 + F4_RING * 24u + slot * 8u);
}

static inline void f4_desc(uint64_t obj, uint32_t w[8])
{
    const uint64_t desc = mv_ld(mv_ld(mv_ld(obj, 8), 0x28), 0x18);
    for (int j = 0; j < 4; j++)
    {
        const uint64_t q = mv_ld(desc, (uint64_t)j * 8u);
        w[2 * j] = (uint32_t)q;
        w[2 * j + 1] = (uint32_t)(q >> 32);
    }
}
static bool f4_pub_read(f4_key *k, uint64_t *call, uint64_t *t)
{
    for (int tries = 0; tries < 8; tries++)
    {
        const uint64_t s0 = __atomic_load_n(&g_f4_pub.seq, __ATOMIC_ACQUIRE);
        if (s0 & 1u)
            continue;
        uint32_t words[sizeof(f4_key) / sizeof(uint32_t)];
        for (unsigned i = 0; i < sizeof(words) / sizeof(words[0]); ++i)
            words[i] = __atomic_load_n(&g_f4_pub.words[i], __ATOMIC_RELAXED);
        memcpy(k, words, sizeof(*k));
        *call = __atomic_load_n(&g_f4_pub.call, __ATOMIC_RELAXED);
        *t = __atomic_load_n(&g_f4_pub.tsc, __ATOMIC_RELAXED);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (__atomic_load_n(&g_f4_pub.seq, __ATOMIC_ACQUIRE) == s0)
            return *call != 0;
    }
    return false;
}

static const uint32_t k_f4_ts_packet[3] = {0xc0064900u, 0x0030c528u, 0x63000000u}; /* ps5vk_encode_trace_timestamp */

/* ================================================================ F4f / F4h: what the game's upscaler recorded
 * fsr4_f4_pm4.h: the words between the command buffer's write pointer before the game's apply (g_f4_up0) and the
 * point our block is inserted at, read as PM4 packets - f4_taa_walk, the list of packets SKIP lives with, the rule a
 * WAIT_REG_MEM has to pass (F4h), and the census' text. Plain C++ over the words, so a host test runs it
 * (fsr4/tests/pm4_walk_test.cpp).
 * The census (a log only): for the first F4_CEN_FRAMES inserted frames after a chain became READY the render thread
 * keeps the walk's result in a ring, the status thread writes it; F4h: the first of those frames' words are kept
 * whole too (g_f4_dump) and written in hex with every packet decoded. Memory only on the render thread: it reads the
 * words it has just recorded itself. */
#include "fsr4_f4_pm4.h"
#define F4_CEN 16u       /* the ring: two requests' worth, so the status thread (once a second) is never lapped */
#define F4_CEN_FRAMES 8u /* inserted frames noted after each READY */
static f4_taa_rec g_f4_cen[F4_CEN];
static volatile uint64_t g_f4_cen_w = 0;   /* records in the ring so far (the render thread alone writes) */
static volatile uint32_t g_f4_cen_req = 0; /* the worker: a new value asks for F4_CEN_FRAMES more */
static f4_taa_rec g_f4_walk;               /* the render thread's: this call's walk */
/* F4h: the whole range of the first census frame after a READY, as the game recorded it (before any patch). The
 * render thread writes the fields, then seq (odd while it writes); the status thread copies and checks seq */
#define F4_DUMP_WORDS 512u
static struct
{
    volatile uint32_t seq;
    uint32_t n, total;
    uint64_t call;
    uint32_t w[F4_DUMP_WORDS];
} g_f4_dump;
/* F4r (THIET-KE-F4R P4): at one jitter phase (the counter after the apply, modulo its cycle, = 3), the first time a
 * chain is live and at the first such apply after each reset of the game's: the upscaler object +0x40..+0x1ff, the
 * apply's 22 inputs, the TAA's 208-byte constants (the source of the range's first DMA_DATA, when readable). The
 * render thread fills it between two moves of g_f4r_seq (odd while written); the status thread writes it out, and
 * the words that differ from the first one when the sizes are the same (the clean state against a broken one) */
#define F4R_OBJ_WORDS 112u
#define F4R_CB_WORDS 52u
struct f4r_dump
{
    uint64_t gen, call, cb_src; /* gen: the slot-10 calls inside resets at the capture */
    uint32_t lw, lh, ow, oh, cnt, cyc, cb_ok, cb_ctl, cb_bytes, ndma;
    uint32_t obj[F4R_OBJ_WORDS];
    uint64_t in[22];
    uint32_t cb[F4R_CB_WORDS];
};
static volatile uint32_t g_f4r_seq = 0;
static f4r_dump g_f4r_dump;
static uint64_t g_f4r_gen_done = ~0ull; /* the render thread's: the reset generation last dumped */
static void f4r_capture(uint64_t b, uint64_t gen, uint64_t call, const f4_key &K, bool walked, uint32_t cnt, uint32_t cyc)
{
    const uint32_t sq = g_f4r_seq;
    __atomic_store_n(&g_f4r_seq, sq + 1u, __ATOMIC_RELEASE);
    __atomic_thread_fence(__ATOMIC_RELEASE);
    f4r_dump &d = g_f4r_dump;
    d.gen = gen;
    d.call = call;
    d.lw = K.lw, d.lh = K.lh, d.ow = K.ow, d.oh = K.oh, d.cnt = cnt, d.cyc = cyc;
    for (uint32_t i = 0; i < F4R_OBJ_WORDS; i++)
        d.obj[i] = ul_ld32(b, 0x40u + 4u * (uint64_t)i);
    memcpy(d.in, g_mv_in, sizeof(d.in));
    d.cb_src = 0, d.cb_ok = 0, d.cb_ctl = 0, d.cb_bytes = 0, d.ndma = walked ? g_f4_walk.ndma : 0u;
    memset(d.cb, 0, sizeof(d.cb));
    if (walked && g_f4_walk.ndma != 0u)
    {
        d.cb_ctl = g_f4_walk.dma_ctl;
        d.cb_src = g_f4_walk.dma_src;
        d.cb_bytes = g_f4_walk.dma_bytes;
        const uint32_t sm = f4pm_dma_src(d.cb_ctl); /* 0 an address, 3 an address via L2; 1 GDS, 2 immediate data */
        if ((sm == 0u || sm == 3u) && mv_plausible(d.cb_src) && dcbp_readable(d.cb_src, F4R_CB_WORDS * 4u))
        {
            memcpy(d.cb, (const void *)(uintptr_t)d.cb_src, F4R_CB_WORDS * 4u);
            d.cb_ok = 1u;
        }
    }
    __atomic_thread_fence(__ATOMIC_RELEASE);
    __atomic_store_n(&g_f4r_seq, sq + 2u, __ATOMIC_RELEASE);
}
/* F4h: the first frame SKIP patched - its waits, for the log (the render thread writes, then `set`) */
static struct
{
    volatile uint32_t set;
    uint32_t nwait, ndisp, words;
    uint64_t call;
    f4_taa_wait wait[F4_TAA_MAX_WAIT];
} g_f4_skip_ok;
static uint32_t g_f4_cen_seen = 0, g_f4_cen_left = 0;
/* F4q (THIET-KE-F4Q 6.4-6.5): the upscaler range's shape, apply by apply (the render thread writes; the worker logs) */
#define F4Q_SH_EV 8u
struct f4q_sh_ev
{
    uint64_t call;
    uint32_t ok, nd, words, pnd, pwords, verdict;
    uint32_t mid;     /* 6.6: the range has the place right behind the second pass and focus-mid is on */
    uint32_t d[3][3]; /* the first three dispatches: x groups, y groups, initiator */
};
static struct
{
    volatile uint64_t known, other, held, back_resets; /* applies walked with the plain shape / another; blocks held
                                                        * for it; history resets on the first block back */
    volatile uint64_t first_other;                     /* the apply the last odd run began at */
    volatile uint32_t last_nd, ex_w, ex_h;             /* the last odd range: its dispatches, the extra pass's grid */
    volatile uint64_t ev_w;                            /* change events written */
    volatile uint64_t mid, mid_bad;                    /* 6.6: blocks put before the extra pass; frames where the
                                                        * reserved words were not right behind the range (none) */
    volatile uint64_t mid_ud;                          /* 6.7: blocks held: the game's USER_DATA_0/1 not found */
    f4q_sh_ev ev[F4Q_SH_EV];
} g_f4q_sh;
/* 6.7: what the user data looked like at the first focus-mid frame of each odd run (the render thread writes it, the
 * worker logs it) */
static struct
{
    volatile uint64_t seq; /* odd: being written */
    uint64_t call;
    uint32_t ours_ok, game_ok, ours, known, ud0, ud1;
    int rst;
} g_f4q_udn;
static bool g_f4q_udn_run = false; /* the render thread's: noted in this odd run */
static void f4q_ud_note(uint64_t call, bool ours_ok, bool game_ok, uint32_t ours, const f4q_ud &g, int rst)
{
    if (g_f4q_udn_run)
        return;
    g_f4q_udn_run = true;
    const uint64_t q = g_f4q_udn.seq;
    __atomic_store_n(&g_f4q_udn.seq, q + 1u, __ATOMIC_RELEASE);
    g_f4q_udn.call = call;
    g_f4q_udn.ours_ok = ours_ok ? 1u : 0u;
    g_f4q_udn.game_ok = game_ok ? 1u : 0u;
    g_f4q_udn.ours = ours;
    g_f4q_udn.known = g.known;
    g_f4q_udn.ud0 = g.v[0];
    g_f4q_udn.ud1 = g.v[1];
    g_f4q_udn.rst = rst;
    __atomic_store_n(&g_f4q_udn.seq, q + 2u, __ATOMIC_RELEASE);
}
static int g_f4q_sh_pok = -1; /* the render thread's: the previous range plain (1) / odd (0) / none yet (-1) */
static uint32_t g_f4q_sh_pnd = 0, g_f4q_sh_pwords = 0;
static bool g_f4q_sh_heldrun = false; /* a block was held since the last one went in */
static void f4q_shape_note(bool ok, bool mid, uint64_t call)
{
    const f4_taa_rec &r = g_f4_walk;
    __atomic_store_n(&g_f4q_shape_now, ok ? 0u : 1u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_f4q_shape_nd, r.ndisp, __ATOMIC_RELEASE);
    __atomic_store_n(&g_f4q_shape_tsc, tsc(), __ATOMIC_RELEASE);
    if (ok)
    {
        __atomic_store_n(&g_f4q_sh.known, g_f4q_sh.known + 1u, __ATOMIC_RELEASE);
        g_f4q_udn_run = false; /* 6.7: the next odd run notes its user data again */
    }
    else
    {
        __atomic_store_n(&g_f4q_sh.other, g_f4q_sh.other + 1u, __ATOMIC_RELEASE);
        g_f4q_sh.last_nd = r.ndisp;
        g_f4q_sh.ex_w = r.ndisp > 2u ? r.disp_w[2][0] : 0u;
        g_f4q_sh.ex_h = r.ndisp > 2u ? r.disp_w[2][1] : 0u;
        if (g_f4q_sh_pok != 0)
            g_f4q_sh.first_other = call;
    }
    if (g_f4q_sh_pok == (ok ? 1 : 0) && g_f4q_sh_pnd == r.ndisp)
        return;
    /* a change (or an odd first range): one event for the log, and the census once more - its first frame's words
     * whole (the dump below, this same apply) */
    if (g_f4q_sh_pok >= 0 || !ok)
    {
        const uint64_t w = g_f4q_sh.ev_w;
        f4q_sh_ev &e = g_f4q_sh.ev[w % F4Q_SH_EV];
        e.call = call;
        e.ok = ok ? 1u : 0u;
        e.nd = r.ndisp;
        e.words = r.words;
        e.pnd = g_f4q_sh_pnd;
        e.pwords = g_f4q_sh_pwords;
        e.verdict = r.verdict;
        e.mid = mid ? 1u : 0u;
        for (uint32_t d = 0; d < 3u; d++)
        {
            const bool have = d < r.ndisp && d < F4_TAA_MAX_DISP;
            e.d[d][0] = have ? r.disp_w[d][0] : 0u;
            e.d[d][1] = have ? r.disp_w[d][1] : 0u;
            e.d[d][2] = have ? r.disp_w[d][3] : 0u;
        }
        __atomic_store_n(&g_f4q_sh.ev_w, w + 1u, __ATOMIC_RELEASE);
        g_f4_cen_left = F4_CEN_FRAMES;
    }
    g_f4q_sh_pok = ok ? 1 : 0;
    g_f4q_sh_pnd = r.ndisp;
    g_f4q_sh_pwords = r.words;
}
/* the last walked range was odd, and lately (a stale value - FSR4 off, nothing walked - says nothing) */
static inline bool f4q_shape_odd_now(void)
{
    return __atomic_load_n(&g_f4q_shape_now, __ATOMIC_ACQUIRE) != 0u &&
           TSC_NS(__atomic_load_n(&g_f4q_shape_tsc, __ATOMIC_ACQUIRE), tsc()) < 1000000000ull;
}

/* ================================================================ the game's render thread: memory only */
static void f4_apply_before(uint64_t b)
{
    g_f4_cb = 0;
    /* F4e, the jitter's phase: the note of the call before this one goes into the ring, complete; then this call's
     * "before" half, while notes are asked for */
    if (g_f4_jopen == 2)
    {
        const uint64_t w = g_f4_jlog_w;
        g_f4_jlog[w % F4_JLOG] = g_f4_jpend;
        __atomic_store_n(&g_f4_jlog_w, w + 1u, __ATOMIC_RELEASE);
    }
    g_f4_jopen = 0;
    {
        const uint32_t rq = __atomic_load_n(&g_f4_jlog_req, __ATOMIC_ACQUIRE);
        if (rq != g_f4_jlog_seen)
        {
            g_f4_jlog_seen = rq;
            g_f4_jlog_left = F4_JLOG_CALLS;
        }
    }
    {
        const uint32_t rq = __atomic_load_n(&g_f4_cen_req, __ATOMIC_ACQUIRE); /* F4f: the census, as the phase note */
        if (rq != g_f4_cen_seen)
        {
            g_f4_cen_seen = rq;
            g_f4_cen_left = F4_CEN_FRAMES;
        }
    }
    if (g_f4_jlog_left != 0 && b == MV_OBJ_FALLBACK && mv_plausible(b))
    {
        memset(&g_f4_jpend, 0, sizeof(g_f4_jpend));
        g_f4_jpend.cnt[0] = ul_ld32(b, 0x1c8);
        g_f4_jpend.mod[0] = ul_ld32(b, 0x1c0);
        g_f4_jpend.jit[0][0] = ul_ld32(b, 0xf8);
        g_f4_jpend.jit[0][1] = ul_ld32(b, 0xfc);
        g_f4_jopen = 1;
    }
    if (__atomic_load_n(&g_f4_live_var, __ATOMIC_ACQUIRE) < 0)
        return;
    const uint64_t fs = dcbp_fs();
    uint64_t ctx = 0;
    if (fs == g_f4_fs_ok && fs != 0)
    {
        ctx = *(const volatile uint64_t *)(uintptr_t)(fs - 0x28);
        if (ctx != g_f4_ctx_ok)
            ctx = dcbp_readable(ctx + 0x12610, 0x30) ? ctx : 0;
    }
    else if (dcbp_readable(fs - 0x28, 8))
    {
        ctx = *(const volatile uint64_t *)(uintptr_t)(fs - 0x28);
        if (!dcbp_readable(ctx + 0x12610, 0x30))
            ctx = 0;
    }
    if (ctx == 0)
        return;
    g_f4_fs_ok = fs;
    g_f4_ctx_ok = ctx;
    g_f4_cb = ctx + 0x12610;
    /* F4f: a GPU timestamp in front of the upscaler's own commands, to time the game's TAA: with the block's head
     * timestamp (right after the TAA) it brackets what the upscaler records. Memory only, as the block's insertion:
     * sceAgcCbNop for 8 words, the packet written over them. Only once a block went in the same way (g_f4_layout == 1:
     * the buffer and sceAgcCbNop are what this code knows), with timestamps on, and with room to spare. It lands in
     * the slot of the block this call takes if it takes one (g_f4_use: this thread alone moves it); a call that takes
     * none leaves a timestamp no block pairs with (the status thread only pairs a head that follows it closely).
     * Only for the upscaler object f4_apply_after inserts for. g_f4_up0 is read AFTER it: "the upscaler's own words"
     * (f4_apply_after) never counts these 8. */
    {
        agc_cb_head *const c = (agc_cb_head *)(uintptr_t)g_f4_cb;
        if (b == MV_OBJ_FALLBACK && mv_plausible(b) && !g_f4_taa_ts_bad &&
            __atomic_load_n(&g_f4_layout, __ATOMIC_ACQUIRE) == 1 &&
            !__atomic_load_n(&g_f4_nots, __ATOMIC_ACQUIRE) && sceAgcCbNop != nullptr && g_label != nullptr &&
            c->bottom <= c->up && c->up <= c->down && (uint64_t)(c->down - c->up) >= F4_TAA_TS_ROOM)
        {
            uint32_t *const p = sceAgcCbNop((void *)c, 8u);
            const int64_t delta = p ? (int64_t)(c->up - p) : -1;
            if (p && (delta == 8 || delta == 9))
            {
                const uint64_t at = (uint64_t)(uintptr_t)f4_ts_taa((uint32_t)(g_f4_use % F4_RING));
                p[0] = k_f4_ts_packet[0];
                p[1] = k_f4_ts_packet[1];
                p[2] = k_f4_ts_packet[2];
                p[3] = (uint32_t)at;
                p[4] = (uint32_t)(at >> 32);
                p[5] = p[6] = p[7] = 0u;
                if (delta == 9)
                    p[8] = F4_NOP1;
                g_f4c.taa_ts++;
            }
            else
                g_f4_taa_ts_bad = 1; /* its NOP stays (harmless); the block's own insertion judges the layout */
        }
    }
    g_f4_up0 = (uint64_t)(uintptr_t)((const agc_cb_head *)(uintptr_t)g_f4_cb)->up;
}
#if G6_HELIXSR_BYOF
#if G6_HX_STABILITY
static void hx_filter_patch(uint8_t *u, int strength);
#endif
#if G6_HX_DF
static void hx_df_patch(uint8_t *u, bool reset);
#endif
static void hx_byof_patch_ubo(uint8_t *u, uint32_t phase, float jx, float jy, float px, float py, bool reset);
#if G6_HELIXSR_K_BYOF
static void hxk_f4_patch_ubo(uint8_t *u, uint32_t phase, float jx, float jy, bool reset);
static void hxk_f4_request_reset(void);
#endif
#if G6_PRISM5_FSR31
/* what a block of Prism5's FSR 3.1.6 needs of its frame (prism5_fsr31.inc) */
struct P5Frame
{
    uint32_t lw, lh, ow, oh, build, grade;
    float jx, jy;     /* the game's jitter as FSR4's constants take it: negated on both axes by default */
    float mv, sharp;  /* mv: 1, or the motion test's factor */
    bool reset, hard; /* hard: the exposure starts over too (a cut, a new chain) */
};
static void p5_patch_ubo(uint8_t *u, const P5Frame &f);
#endif
#endif
/* v1.3 (F1): record this apply's FX class into the per-frame ring for g_es_next_frame */
static inline void f4q_fx_record(uint8_t cls, bool reset, bool fxchg)
{
#if G6_MVFG
    const uint64_t fr = __atomic_load_n(&g_es_next_frame, __ATOMIC_ACQUIRE);
    if (fr != 0u)
        __atomic_store_n(&g_f4q_fxcls[fr & FXC_MASK], fx_cls_pack(fr, cls, reset, fxchg), __ATOMIC_RELEASE);
#else
    (void)cls;
    (void)reset;
    (void)fxchg;
#endif
}

/* after the game's upscaler recorded its commands. inputs_ok: mv_apply_hook read this call's descriptors;
 * cut: the game's own history reset, a field-of-view jump or a resize */
static bool f4_apply_reset_busy()
{
#if G6_MVVIEW
    return ul_reset_open() || *(volatile uint8_t *)(uintptr_t)UL_RESET_PENDING ||
           *(volatile uint8_t *)(uintptr_t)UL_IN_RESET;
#else
    return false;
#endif
}

static void f4_apply_after(uint64_t a, uint64_t b, bool inputs_ok, bool cut)
{
    if (b != MV_OBJ_FALLBACK || !mv_plausible(b) || !inputs_ok)
        return;
    const uint64_t call = g_f4c.calls + 1u;
    if (g_f4_jopen == 1) /* F4e, the jitter's phase: the "after" half (b is the upscaler object, checked above) */
    {
        g_f4_jpend.call = call;
        g_f4_jpend.cnt[1] = ul_ld32(b, 0x1c8);
        g_f4_jpend.mod[1] = ul_ld32(b, 0x1c0);
        g_f4_jpend.jit[1][0] = ul_ld32(b, 0xf8);
        g_f4_jpend.jit[1][1] = ul_ld32(b, 0xfc);
        for (int j = 0; j < 4; j++)
            g_f4_jpend.tab[j] = ul_ld32(b, 0x190 + 4u * (uint64_t)j);
        g_f4_jopen = 2;
        g_f4_jlog_left--;
    }
    f4_key K;
    for (int j = 0; j < 8; j++)
    {
        K.w[0][j] = g_mv_words[2][j]; /* colour */
        K.w[1][j] = g_mv_words[1][j]; /* depth */
        K.w[2][j] = g_mv_words[0][j]; /* motion */
    }
    f4_desc(mv_ld(a, 0), K.w[3]);
    K.lw = ul_ld32(b, 0x44);
    K.lh = ul_ld32(b, 0x48);
    K.ow = ul_ld32(b, 0x4c);
    K.oh = ul_ld32(b, 0x50);
    {
        const uint64_t ps = __atomic_load_n(&g_f4_pub.seq, __ATOMIC_RELAXED);
        __atomic_store_n(&g_f4_pub.seq, ps | 1u, __ATOMIC_RELEASE);
        __atomic_thread_fence(__ATOMIC_RELEASE);
        uint32_t words[sizeof(f4_key) / sizeof(uint32_t)];
        memcpy(words, &K, sizeof(K));
        for (unsigned i = 0; i < sizeof(words) / sizeof(words[0]); ++i)
            __atomic_store_n(&g_f4_pub.words[i], words[i], __ATOMIC_RELAXED);
        __atomic_store_n(&g_f4_pub.call, call, __ATOMIC_RELAXED);
        __atomic_store_n(&g_f4_pub.tsc, tsc(), __ATOMIC_RELAXED);
        __atomic_thread_fence(__ATOMIC_RELEASE);
        __atomic_store_n(&g_f4_pub.seq, (ps | 1u) + 1u, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&g_f4c.calls, call, __ATOMIC_RELEASE);
    const f4_inflight_scope inflight; /* F4e: from here to every way out of this function (see g_f4_inflight) */
    const int var = __atomic_load_n(&g_f4_live_var, __ATOMIC_SEQ_CST);
    if (var < 0 || __atomic_load_n(&g_f4_layout, __ATOMIC_ACQUIRE) < 0)
        return;
    if (f4_apply_reset_busy()) return;
    if (g_f4_cb == 0)
    {
        /* f4_apply_before did not see the render thread's command buffer (FSR4 came on between the two, or the
         * context is not readable): no block is taken, nothing is judged */
        g_f4c.nocb++;
        f4q_fx_record(FXC_NOBLOCK, false, g_mv_fxchg_last);
        return;
    }
    agc_cb_head *const c = (agc_cb_head *)(uintptr_t)g_f4_cb;
    const uint64_t up = c ? (uint64_t)(uintptr_t)c->up : 0;
    /* the upscaler's own words went into this buffer, just now (else this is not where its commands are) */
    const bool here = c != nullptr && sceAgcCbNop != nullptr && c->bottom <= c->up && c->up <= c->down &&
                      (uint64_t)(uintptr_t)c->bottom <= g_f4_up0 && g_f4_up0 < up && up - g_f4_up0 < (64u << 20);
    /* F4q (THIET-KE-F4Q 6.4): the TAA's own words, [g_f4_up0, up) - in this buffer, before where a block goes, written
     * by this thread during this call - walked on EVERY apply (97-143 words), before a block is taken: a range whose
     * shape is not the plain one (two direct dispatches, the render's grid of 8x8 then the output's; the game's Focus,
     * L3+R3, adds a third pass at half the render) gets no block, and the game's TAA picture is shown. After the third
     * pass the images the key names are not what it says any more (06/12: our block there made 64 KB tiles of garbage,
     * at RUN); the game's own picture in Focus was clean.
     * 6.6 (focus-mid, the default since 6.8): such a range that starts with the plain two passes gets the block right
     * behind the second one - where a plain frame has it - and the game's tail (its barrier and extra pass) after it
     * (fsr4_f4_pm4.h) */
    bool shape_ok = true;
    uint32_t mid_split = 0;
    if (here)
    {
        f4_taa_walk((const uint32_t *)(uintptr_t)g_f4_up0, (up - g_f4_up0) / 4u, &g_f4_walk);
        g_f4_walk.call = call;
        shape_ok = f4q_shape_ok(&g_f4_walk, K.lw, K.lh, K.ow, K.oh);
        if (!shape_ok && __atomic_load_n(&g_f4q_focus_mid, __ATOMIC_ACQUIRE))
            mid_split = f4q_mid_split(&g_f4_walk, K.lw, K.lh, K.ow, K.oh);
        f4q_shape_note(shape_ok, mid_split != 0u, call);
        if (g_f4_cen_left != 0) /* as the game recorded it: before anything is patched */
        {
            if (g_f4_cen_left == F4_CEN_FRAMES) /* F4h: the first one's words, whole */
            {
                const uint32_t total = g_f4_walk.words;
                const uint32_t nd = total < F4_DUMP_WORDS ? total : F4_DUMP_WORDS;
                const uint32_t sq = g_f4_dump.seq;
                __atomic_store_n(&g_f4_dump.seq, sq + 1u, __ATOMIC_RELEASE);
                memcpy(g_f4_dump.w, (const void *)(uintptr_t)g_f4_up0, (size_t)nd * 4u);
                g_f4_dump.n = nd;
                g_f4_dump.total = total;
                g_f4_dump.call = call;
                __atomic_store_n(&g_f4_dump.seq, sq + 2u, __ATOMIC_RELEASE);
            }
            const uint64_t cw = g_f4_cen_w;
            g_f4_cen[cw % F4_CEN] = g_f4_walk;
            __atomic_store_n(&g_f4_cen_w, cw + 1u, __ATOMIC_RELEASE);
            g_f4_cen_left--;
        }
    }
    {
        /* F4r (P4): the dump, at the phase where the jitter is (0, 0), once a chain is live and after each reset */
        const uint64_t gen = __atomic_load_n(&g_ul_s10_reset_calls, __ATOMIC_ACQUIRE);
        const uint32_t cyc = ul_ld32(b, 0x1c0), cnt = ul_ld32(b, 0x1c8);
        if (gen != g_f4r_gen_done && cyc != 0u && cyc <= 64u && cnt % cyc == 3u % cyc)
        {
            g_f4r_gen_done = gen;
            f4r_capture(b, gen, call, K, here, cnt, cyc);
        }
    }
    /* the next block, if it was built for exactly these images and sizes; one built for others is dropped */
    f4_slot *s = nullptr;
    uint64_t use = 0;
    for (int tries = 0; tries < 3; tries++)
    {
        use = g_f4_use;
        f4_slot &cs = g_f4_slots[use % F4_RING];
        if (__atomic_load_n(&cs.state, __ATOMIC_ACQUIRE) != F4S_READY || cs.seq != use)
            break;
        int ready = F4S_READY;
        if (cs.var == var && memcmp(&cs.key, &K, sizeof(K)) == 0)
        {
            if (__atomic_compare_exchange_n(&cs.state, &ready, F4S_CALLED, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
                s = &cs;
            break;
        }
#if G6_HELIXSR_BYOF
        const bool retry_initial = (f4_fam_e(f4_var_tab[cs.var].family) && cs.hx_phase == 0u)
#if G6_HELIXSR_K_BYOF
                                   || (f4_fam_k(f4_var_tab[cs.var].family) && cs.hxk_origin)
#endif
                                   ;
#endif
        if (!__atomic_compare_exchange_n(&cs.state, &ready, F4S_MISSED, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            break;
        g_f4c.keymiss++;
#if G6_HELIXSR_BYOF
        if (retry_initial)
            break; // No GPU submission. Keep the origin sequence and its descriptor slot.
#endif
        __atomic_store_n(&g_f4_use, use + 1u, __ATOMIC_RELEASE);
    }
    if (s == nullptr)
    {
        g_f4c.notready++;
        f4q_fx_record(FXC_NOBLOCK, false, g_mv_fxchg_last);
        return;
    }
    /* from here the block is ours: whatever happens, the next call looks at the next one */
    bool done = false;
    bool fx_held_this = false;
    bool fx_reset_this = false;
    /* 6.7: the game's third pass keeps the USER_DATA_0/1 its group's first dispatch set, from before the range; our
     * block's kernels write them. What the game's words leave there at the block's place is looked up, and put back
     * behind the block (fsr4_f4_pm4.h); not found, the block is held - the game's TAA picture, as (a) shows it */
    uint32_t rst[F4Q_RST_MAX];
    uint32_t rst_n = 0;
    bool mid_ud_hold = false;
    if (here && mid_split != 0u)
    {
        f4q_ud ours = {}, game = {};
        const bool ours_ok = f4q_ud_walk(s->buf, s->words, &ours);
        const bool game_ok =
            ours_ok && f4q_ud_at(c->bottom, (const uint32_t *)(uintptr_t)g_f4_up0 + mid_split, F4Q_UD_NEED, &game);
        const int r = game_ok ? f4q_ud_restore(&game, ours.wrote, F4Q_UD_NEED, rst) : -1;
        if (r < 0 || (uint32_t)r > F4Q_RST_MAX)
            mid_ud_hold = true;
        else
            rst_n = (uint32_t)r;
        f4q_ud_note(call, ours_ok, game_ok, ours.wrote, game, r);
    }
    if (!here)
    {
        g_f4c.nocb++;
        if (__atomic_load_n(&g_f4_layout, __ATOMIC_ACQUIRE) == 0) /* the first look: not the layout this code knows */
        {
            g_f4c.layout_bad++;
            __atomic_store_n(&g_f4_layout, -1, __ATOMIC_RELEASE);
        }
    }
    else if ((!shape_ok && mid_split == 0u && !__atomic_load_n(&g_f4q_focus_insert, __ATOMIC_ACQUIRE)) || mid_ud_hold)
    {
        if (mid_ud_hold)
            __atomic_store_n(&g_f4q_sh.mid_ud, g_f4q_sh.mid_ud + 1u, __ATOMIC_RELEASE);
        /* F4q: not the plain shape - no block this frame, the game's TAA picture is shown (`done` stays false: the
         * block is MISSED). Nothing to reset: g_f4_last_call moves only when a block goes in, so the first block back
         * resets the history by itself after a longer hold (see 2d below; one or two frames are bridged) */
        __atomic_store_n(&g_f4q_sh.held, g_f4q_sh.held + 1u, __ATOMIC_RELEASE);
        g_f4q_sh_heldrun = true;
        fx_held_this = true;
    }
    else if ((uint64_t)(c->down - c->up) < (uint64_t)s->words + rst_n + 64u)
        g_f4c.noroom++; /* never past the end: no call into the game's out-of-space handler from here */
    else
    {
        /* the frame's constants (fsr4_f2.inc's layout, make_student_chain.py's ue_frame): motion in render pixels,
         * the jitter in render pixels as the upscaler holds it after its apply (b + 0xf8), only when it looks like
         * one; the exposure comes from the block's own kernels (the texture), so both pre-exposures are 1 */
        /* 2d (issue #6): F4e..i6 started the history over after ANY frame with no block (not ready, no room, a frame of
         * another shape): one frame of the game's TAA, then a frame of FSR4 with no history - a flash in HDR. A gap of
         * one or two frames now keeps it: the history is the last block's output, one or two frames older than the
         * motion vectors expect, which the network takes as a little disocclusion where things moved, far less than a
         * cut. A camera cut, a longer gap (Focus' extra pass holds the block for as long as it lasts) or the
         * diagnostic switch still start it over. f4_exp.comp starts it over too for a state of another build. */
        const uint64_t gap = call - g_f4_last_call;
        const bool bridge = !cut && g_f4_last_call != 0u && gap >= 2u && gap <= F4_GAP_BRIDGE &&
                            !__atomic_load_n(&g_f4_gapreset, __ATOMIC_ACQUIRE);
#if G6_HELIXSR_BYOF
        static int hx_previous_jitter = -1;
        const int jmode = __atomic_load_n(&g_f4_jitmode, __ATOMIC_ACQUIRE);
        static uint64_t hx_previous_seq = 0;
        static uint32_t hx_previous_build = 0;
        static float hx_x = 0.0f, hx_y = 0.0f;
        const bool helix = f4_fam_e(f4_var_tab[var].family);
#if G6_HELIXSR_K_BYOF
        const bool helix_k = f4_fam_k(f4_var_tab[var].family);
#else
        const bool helix_k = false;
#endif
#if G6_PRISM5_FSR31
        const bool p5 = f4_fam_p5(f4_var_tab[var].family);
        const bool p5_new = p5 && hx_previous_build != s->build;
#endif
#if G6_HX_STABILITY
        static int last_filter = -1;
        const int strength = helix && s->hx_filter ? __atomic_load_n(&hx_filter_mode, __ATOMIC_ACQUIRE) : 0;
#endif
        const bool hx_cut_or_gap = gap != 1u || use != hx_previous_seq + 1u || hx_previous_build != s->build ||
                                   hx_previous_jitter != jmode;
        const bool reset = cut || (helix ? (hx_cut_or_gap ||
#if G6_HX_STABILITY
                                            last_filter != strength ||
#endif
                                            s->hx_phase == 0u)
                                   : helix_k ? (hx_cut_or_gap
#if G6_HELIXSR_K_BYOF
                                                || s->hxk_reset
#endif
                                               )
                                             :
#if G6_PRISM5_FSR31
                                   /* its history pair goes by the ring's parity: a sequence number left out is a reset */
                                   p5 ? (p5_new || use != hx_previous_seq + 1u || (gap != 1u && !bridge)) :
#endif
                                             (gap != 1u && !bridge));
#else
        const bool reset = cut || (gap != 1u && !bridge);
#endif
        const uint32_t jb[2] = {ul_ld32(b, 0xf8), ul_ld32(b, 0xfc)};
        float jx, jy;
        memcpy(&jx, &jb[0], 4);
        memcpy(&jy, &jb[1], 4);
        /* F4d: both components negated by default (F4c's test on the console: clearly less ghosting and flicker than
         * the game's own sign); the menu's FSR4 jitter row picks the game's sign or one axis, to confirm each */
#if !G6_HELIXSR_BYOF
        const int jmode = __atomic_load_n(&g_f4_jitmode, __ATOMIC_ACQUIRE);
#endif
        const float jsx = (jmode == 0 || jmode == 2) ? -1.0f : 1.0f, jsy = (jmode == 0 || jmode == 3) ? -1.0f : 1.0f;
        const float jxu = (jx == jx && jx > -1.0f && jx < 1.0f) ? jsx * jx : 0.0f;
        const float jyu = (jy == jy && jy > -1.0f && jy < 1.0f) ? jsy * jy : 0.0f;
        {
            uint32_t jb2[2];
            memcpy(&jb2[0], &jxu, 4);
            memcpy(&jb2[1], &jyu, 4);
            g_f4_jit[0] = jb2[0];
            g_f4_jit[1] = jb2[1];
            if (g_f4_jopen == 2)
                g_f4_jpend.ubo[0] = jb2[0], g_f4_jpend.ubo[1] = jb2[1];
        }
        uint8_t *const u = (uint8_t *)s->ubo;
        uint32_t gw = 0u;
#if G6_HELIXSR_BYOF
        if (helix)
        {
            const float px = reset ? jxu : hx_x, py = reset ? jyu : hx_y;
#if G6_HX_STABILITY
            if (s->hx_filter)
            {
                hx_filter_patch(u, strength);
            }
#endif
#if G6_HX_DF
            if (s->hx_df)
                hx_df_patch(u, reset); /* the level, live: never a reason for HelixSR's reset (hx_df.inc) */
#endif
            hx_byof_patch_ubo(u, s->hx_phase, jxu, jyu, px, py, reset);
            s->rt_seq = 0;
        }
#if G6_HELIXSR_K_BYOF
        else if (helix_k)
        {
            if ((cut || hx_cut_or_gap) && !s->hxk_reset)
                hxk_f4_request_reset();
            hxk_f4_patch_ubo(u, s->hx_phase, jxu, jyu, reset);
            s->rt_seq = 0;
        }
#endif
#if G6_PRISM5_FSR31
        else if (p5)
        {
            gw = f4_grade_word();
            p5_patch_ubo(u, {.lw = K.lw, .lh = K.lh, .ow = K.ow, .oh = K.oh, .build = s->build, .grade = gw, .jx = jxu,
                             .jy = jyu, .mv = (float)f4r_mvk_now() / 1000.0f, .sharp = k_f4_sharp_s[f4_sharp_now()],
                             .reset = reset, .hard = cut || p5_new});
            s->rt_seq = 0;
        }
#endif
        else
#endif
        {
            const float OW = (float)K.ow, OH = (float)K.oh, LW = (float)K.lw, LH = (float)K.lh;
            const float sx = OW / LW, sy = OH / LH;
            const float mk = (float)f4r_mvk_now() / 1000.0f; /* F4r P3: 1 unless the test asks (x 1.0f: the same bits) */
            const float u16[16] = {1.0f / OW, 1.0f / OH, sx, sy, 1.0f / sx, 1.0f / sy, jxu, jyu,
                                   (1.0f / LW) * mk, (1.0f / LH) * mk, OW, OH, LW, LH, 0.0f, 0.0f};
            /* F4e: did the GPU raise the reset of the block that used this UBO before (f4_exp.comp writes word 18)?
             * Only when that block has run to its end - the marker, written by the last packet of a block, is at it or
             * past it - and only for a word the CPU wrote as 0. Both are GPU-written memory: the CPU's lines are dropped
             * first, then read (as the status thread reads the marker, the fence and the timestamps); this thread flushed
             * the UBO's lines after its own write, so the read comes from memory. */
            if (s->rt_seq != 0 && s->rt_ubo == s->ubo && s->rt_build == s->build)
            {
                ps5vk_flush_cpu_cache((const void *)f4_marker(), 4);
                if ((int32_t)(*f4_marker() - (uint32_t)s->rt_seq) >= 0)
                {
                    ps5vk_flush_cpu_cache(u + 72, 4);
                    const uint32_t w18 = *(const volatile uint32_t *)(u + 72);
                    if (s->rt_w18 == 0u && w18 != 0u)
                        g_f4c.gpu_resets++;
                    ps5vk_flush_cpu_cache(u + 88, 4);
                    ps5vk_flush_cpu_cache(u + 108, 4);
                    const uint32_t w27 = *(const volatile uint32_t *)(u + 108);
                    if (w27 & 0x80000000u) /* i6b: the exposure kernel wrote it (the CPU writes the mode alone) */
                    {
                        g_f4c.exp_frames++;
                        g_f4c.exp_moving += (w27 >> 30) & 1u;
                        g_f4c.exp_changed += (w27 >> 29) & 1u;
                        float v[3];
                        memcpy(&v[0], (const void *)(u + 88), 4); /* log2 of the exposure (word 22) */
                        v[1] = f4_half14(w27 & 0x3fffu);         /* log2 of the geometric mean, smoothed */
                        v[2] = f4_half14((w27 >> 14) & 0x3fffu); /* log2 of the arithmetic mean, smoothed */
                        const uint32_t rq = __atomic_load_n(&g_f4_expw_req, __ATOMIC_ACQUIRE);
                        if (g_f4_expw.seen != rq)
                        {
                            g_f4_expw.seen = rq;
                            g_f4_expw.n = 0u;
                            for (int i = 0; i < 3; i++)
                                g_f4_expw.s[i] = 0.0, g_f4_expw.mn[i] = 1e9f, g_f4_expw.mx[i] = -1e9f;
                        }
                        if (v[0] > -90.0f && v[0] < 90.0f)
                        {
                            g_f4_expw.n++;
                            for (int i = 0; i < 3; i++)
                            {
                                g_f4_expw.s[i] += v[i];
                                g_f4_expw.mn[i] = v[i] < g_f4_expw.mn[i] ? v[i] : g_f4_expw.mn[i];
                                g_f4_expw.mx[i] = v[i] > g_f4_expw.mx[i] ? v[i] : g_f4_expw.mx[i];
                            }
                        }
                    }
                }
            }
            s->rt_seq = 0; /* until this block is in the game's stream */
            memcpy(u, u16, 64);
            const uint32_t ui[5] = {K.ow, K.oh, reset ? 1u : 0u, K.lw, K.lh};
            memcpy(u + 64, ui, 20);
            const float pe[2] = {1.0f, 1.0f};
            memcpy(u + 84, pe, 8);
            const float rs[2] = {0.0f, k_f4_sharp_s[f4_sharp_now()]};
            memcpy(u + 92, rs, 8);
            gw = f4_grade_word() | (__atomic_load_n(&g_f4_rcashdr_off, __ATOMIC_ACQUIRE) ? 0x40000000u : 0u) |
                 (__atomic_load_n(&g_f4_rcasdark_off, __ATOMIC_ACQUIRE) ? 0x20000000u : 0u);
            memcpy(u + 100, &gw, 4);
            const int em = __atomic_load_n(&g_f4_expmode, __ATOMIC_ACQUIRE);
            const uint32_t tail[2] = {s->build, (uint32_t)(em >= 0 && em <= 4 ? em : 0)};
            memcpy(u + 104, tail, 8);
            ps5vk_flush_cpu_cache(u, 112);
        }
        const uint32_t total = s->words + rst_n; /* 6.7: the user data put back rides behind the block */
        uint32_t *const p = sceAgcCbNop((void *)c, total);
        const int64_t delta = p ? (int64_t)(c->up - p) : -1;
        uint32_t *const w0 = (uint32_t *)(uintptr_t)g_f4_up0;
        if (!p || (delta != (int64_t)total && delta != (int64_t)total + 1))
        {
            /* not what this code expects of sceAgcCbNop: its NOP stays (harmless), FSR4 is off for the session */
            g_f4c.layout_bad++;
            __atomic_store_n(&g_f4_layout, -1, __ATOMIC_RELEASE);
        }
        else if (mid_split != 0u && p != w0 + g_f4_walk.words)
        {
            /* 6.6: the reserved words are not right behind the walked range, so the tail cannot move down into them:
             * the NOP stays (harmless) and no block goes in this frame (the game's TAA picture, as (a) shows it) */
            __atomic_store_n(&g_f4q_sh.mid_bad, g_f4q_sh.mid_bad + 1u, __ATOMIC_RELEASE);
            __atomic_store_n(&g_f4q_sh.held, g_f4q_sh.held + 1u, __ATOMIC_RELEASE);
            g_f4q_sh_heldrun = true;
            fx_held_this = true;
        }
        else
        {
            if (mid_split != 0u) /* 6.6: the block behind the second pass, the game's tail behind it */
            {
                f4q_mid_place(w0, g_f4_walk.words, mid_split, s->buf, s->words, rst, rst_n);
                __atomic_store_n(&g_f4q_sh.mid, g_f4q_sh.mid + 1u, __ATOMIC_RELEASE);
            }
            else
                memcpy(p, s->buf, (size_t)s->words * sizeof(uint32_t));
            if (delta == (int64_t)total + 1)
                p[total] = F4_NOP1;
            if (__atomic_load_n(&g_f4_layout, __ATOMIC_ACQUIRE) == 0)
                __atomic_store_n(&g_f4_layout, 1, __ATOMIC_RELEASE);
            g_f4_last_call = call;
#if G6_HELIXSR_BYOF
            if (helix || helix_k)
            {
                hx_previous_jitter = jmode;
#if G6_HX_STABILITY
                last_filter = strength;
#endif
                hx_previous_seq = use;
                hx_previous_build = s->build;
                hx_x = jxu;
                hx_y = jyu;
            }
#if G6_PRISM5_FSR31
            if (p5)
            {
                hx_previous_seq = use;
                hx_previous_build = s->build;
            }
#endif
#endif
            if (g_f4_jopen == 2)
                g_f4_jpend.inserted = 1u;
            s->rt_seq = use;
            s->rt_w18 = reset ? 1u : 0u;
            s->rt_build = s->build;
            s->rt_ubo = s->ubo;
            g_f4c.resets += reset;
            g_f4c.bridged += bridge;
            g_f4c.words = s->words;
            if (g_f4q_sh_heldrun)
            {
                g_f4q_sh_heldrun = false;
                if (reset)
                    __atomic_store_n(&g_f4q_sh.back_resets, g_f4q_sh.back_resets + 1u, __ATOMIC_RELEASE);
            }
            __atomic_store_n(&g_f4c.last_seq, use, __ATOMIC_RELEASE);
            __atomic_store_n(&g_f4c.inserted, g_f4c.inserted + 1u, __ATOMIC_RELEASE);
            if (s->rcas)
                __atomic_store_n(&g_f4c.rcas_blocks, g_f4c.rcas_blocks + 1u, __ATOMIC_RELEASE);
            if (s->rcas && gw != 0u)
                __atomic_store_n(&g_f4c.color_blocks, g_f4c.color_blocks + 1u, __ATOMIC_RELEASE);
            done = true;
            fx_reset_this = reset;
            /* F4f: the TAA's own words were walked above (F4q: on every apply, before the block was taken) */
            const bool skip = __atomic_load_n(&g_f4_skiptaa, __ATOMIC_ACQUIRE) != 0;
            if (skip)
            {
                /* SKIP. Reached only here: our block is in the stream, right behind these words
                 * (the memcpy above), so this frame's picture is the chain's whether the TAA runs or not; on every
                 * way out before this point nothing is patched and the TAA runs as recorded. Nothing can run these
                 * words yet: they are in the buffer this thread is still recording into (`here`: g_f4_up0 and `up`
                 * lie in the buffer whose head we hold, and the upscaler's words landed between them) - the same
                 * ground the block's own insertion stands on. Only when the whole range passed the list (F4W_OK:
                 * every packet known, no call into other words, no wait, no CPU-visible write, no draw, 1..16
                 * dispatches of the known lengths; F4h: a DMA_DATA stays as it is, and a WAIT_REG_MEM only when a
                 * kept packet before it in this range writes a value that satisfies it - fsr4_f4_pm4.h; each frame
                 * is judged on its own words). The patch is ONE word a packet: the header becomes a type-3 NOP
                 * with the same count, so the packet keeps its length and its body is skipped as a NOP's payload;
                 * every other packet (state, events, releases) stays as the game wrote it. Memory writes only.
                 * F4q: the plain shape only - in the game's Focus the third pass would be NOPed with the rest, and its
                 * image never written (the 06/12 second fault); an odd range is left as the game recorded it */
                if (g_f4_walk.verdict == F4W_OK && shape_ok)
                {
                    uint32_t *const w0 = (uint32_t *)(uintptr_t)g_f4_up0;
                    for (uint32_t d = 0; d < g_f4_walk.ndisp; d++)
                        w0[g_f4_walk.disp_at[d]] = (g_f4_walk.disp_h[d] & 0x3fff0000u) | 0xc0001000u;
                    __atomic_store_n(&g_f4_last_skip, call, __ATOMIC_RELEASE);
                    __atomic_store_n(&g_f4c.skip_disp, g_f4c.skip_disp + g_f4_walk.ndisp, __ATOMIC_RELEASE);
                    __atomic_store_n(&g_f4c.skip_frames, g_f4c.skip_frames + 1u, __ATOMIC_RELEASE);
                    if (!g_f4_skip_ok.set) /* F4h: what the first patched frame stood on, for the log */
                    {
                        g_f4_skip_ok.nwait = g_f4_walk.nwait;
                        g_f4_skip_ok.ndisp = g_f4_walk.ndisp;
                        g_f4_skip_ok.words = g_f4_walk.words;
                        g_f4_skip_ok.call = call;
                        for (uint32_t k = 0; k < F4_TAA_MAX_WAIT; k++)
                            g_f4_skip_ok.wait[k] = g_f4_walk.wait[k];
                        __atomic_store_n(&g_f4_skip_ok.set, 1u, __ATOMIC_RELEASE);
                    }
                }
                else if (g_f4_walk.verdict != F4W_OK)
                {
                    __atomic_store_n(&g_f4c.skip_refused, g_f4c.skip_refused + 1u, __ATOMIC_RELEASE);
                    if (!g_f4_skip_why.set)
                    {
                        g_f4_skip_why.verdict = g_f4_walk.verdict;
                        g_f4_skip_why.why_h = g_f4_walk.why_h;
                        g_f4_skip_why.why_at = g_f4_walk.why_at;
                        g_f4_skip_why.words = g_f4_walk.words;
                        g_f4_skip_why.flags = g_f4_walk.flags;
                        g_f4_skip_why.call = call;
                        g_f4_skip_why.nwait = g_f4_walk.nwait;
                        for (uint32_t k = 0; k < 4u && k < F4_TAA_MAX_WAIT; k++)
                        {
                            const f4_taa_wait &q = g_f4_walk.wait[k];
                            g_f4_skip_why.wait[k].at = q.at, g_f4_skip_why.wait[k].ctl = q.ctl;
                            g_f4_skip_why.wait[k].ref = q.ref, g_f4_skip_why.wait[k].mask = q.mask;
                            g_f4_skip_why.wait[k].why = q.why, g_f4_skip_why.wait[k].wr_at = q.wr_at;
                            g_f4_skip_why.wait[k].wr_op = q.wr_op, g_f4_skip_why.wait[k].wr_val = q.wr_val;
                            g_f4_skip_why.wait[k].addr = q.addr;
                        }
                        __atomic_store_n(&g_f4_skip_why.set, 1u, __ATOMIC_RELEASE);
                    }
                }
            }
        }
    }
    f4q_fx_record(done ? (mid_split != 0u ? FXC_MID : FXC_PLAIN) : (fx_held_this ? FXC_HELD : FXC_NOBLOCK),
                  fx_reset_this, g_mv_fxchg_last);
    if (!done)
    {
#if G6_HELIXSR_BYOF
        const bool retry_initial = (f4_fam_e(f4_var_tab[s->var].family) && s->hx_phase == 0u)
#if G6_HELIXSR_K_BYOF
                                   || (f4_fam_k(f4_var_tab[s->var].family) && s->hxk_origin)
#endif
                                   ;
#endif
        __atomic_store_n(&s->state, F4S_MISSED, __ATOMIC_RELEASE);
#if G6_HELIXSR_BYOF
        if (retry_initial)
            return;
#endif
    }
    __atomic_store_n(&g_f4_use, use + 1u, __ATOMIC_RELEASE);
}

/* ================================================================ F4b: where the memory stands
 * The driver turns every failure of vkAllocateMemory into VK_ERROR_OUT_OF_DEVICE_MEMORY (-2): the kernel's own refusal
 * (sceKernelAllocateDirectMemory), a refused mapping, or an address outside what the GPU takes. This tells them apart,
 * from the module's side: what the kernel still has (the largest free block, and the free blocks walking up), a probe
 * allocation of the size that failed (taken and given straight back, never mapped), and what this module's Vulkan
 * allocator holds. One line in the F4 log; `worker` also puts it in the worker's log. */
extern "C" int64_t sceKernelGetDirectMemorySize(void);
extern "C" int32_t sceKernelAllocateDirectMemory(int64_t, int64_t, size_t, size_t, int, int64_t *);
extern "C" int32_t sceKernelAvailableDirectMemorySize(int64_t start, int64_t end, size_t alignment, int64_t *at, size_t *size)
    __attribute__((weak));
extern "C" int32_t sceKernelReleaseDirectMemory(int64_t start, size_t len) __attribute__((weak));
/* 2026-12-14 (a PS5 Pro, 13.40): with a device-memory pool (lsfg_test.cpp g_drv_pool_bytes: the launch hook's or the
 * flip hook's, a Pro only) every allocation of this module's Vulkan memory is a bump-take from that pool
 * (patch_driver_pool.py), and the kernel keeps only what the game left - 20 MiB on that console. Measured by the
 * kernel, FSR4's reservation and Frame gen were refused there with ~1 GiB of pool unused. The pool's room is its size
 * less the driver's bump pointer (g_ps5_pool_used, made global in build-lsfg.sh's copy of the driver); memory given
 * back is never taken again, so the room only shrinks. False on a base PS5 (no pool): the kernel's, as before. */
extern "C" __attribute__((visibility("hidden"))) uint64_t g_ps5_pool_used;
static bool f4_pool_room(uint64_t *room)
{
    if (!g_drv_pool_bytes)
        return false;
    const uint64_t used = __atomic_load_n(&g_ps5_pool_used, __ATOMIC_RELAXED);
    *room = used < g_drv_pool_bytes ? g_drv_pool_bytes - used : 0;
    return true;
}
/* F4W S0 (THIET-KE-F4W-ONE-GEN.md 0.1): heap.cpp's chunks - a third 64 MiB chunk is the kernel's "E64" */
extern "C" size_t lsfg_heap_room(size_t *tail, int *chunks);
/* the kernel's free direct memory: the largest block (2 MiB aligned) and the free blocks summed walking up from 0 (a
 * lower bound, as f4_mem_report says). What the GAME has: the gfx-up fuse's baseline reads this one */
/* v1.3.4: bounded both-sides range walk so sceKernelAvailableDirectMemorySize's largest-first order never skips
 * lower free holes (e.g. a 194 MiB hole below a 246 MiB tail). Fixed stack, zero heap allocation. */
struct f4_free_walk
{
    uint64_t sum;
    int blocks;
    bool complete;
};
static f4_free_walk f4_walk_kernel_free(int64_t total)
{
    struct span { int64_t lo, hi; };
    span st[32];
    int sp = 0, calls = 0;
    f4_free_walk r = {0, 0, false};
    if (total <= 0 || !sceKernelAvailableDirectMemorySize)
        return r;
    st[sp++] = {0, total};
    while (sp > 0)
    {
        const span x = st[--sp];
        if (x.hi - x.lo < 0x4000)
            continue;
        if (calls >= 257)
            return r;
        calls++;
        int64_t a2 = 0;
        size_t z2 = 0;
        if (sceKernelAvailableDirectMemorySize(x.lo, x.hi, 0x4000, &a2, &z2) != 0 || z2 == 0)
            continue;
        if (a2 < x.lo || a2 >= x.hi || z2 > (uint64_t)(x.hi - a2) || (a2 & 0x3fff) || (z2 & 0x3fff))
            return r;
        r.sum += z2;
        r.blocks++;
        span lo = {x.lo, a2}, hi = {a2 + (int64_t)z2, x.hi};
        if (lo.hi - lo.lo < hi.hi - hi.lo)
        {
            const span t = lo;
            lo = hi;
            hi = t;
        }
        if (sp > 30)
            return r;
        if (lo.lo < lo.hi)
            st[sp++] = lo;
        if (hi.lo < hi.hi)
            st[sp++] = hi;
    }
    r.complete = true;
    return r;
}
static void f4_kernel_free(uint64_t *big, uint64_t *sum)
{
    *big = *sum = 0;
    if (!sceKernelAvailableDirectMemorySize)
        return;
    const int64_t total = sceKernelGetDirectMemorySize();
    int64_t at = 0;
    size_t z = 0;
    if (sceKernelAvailableDirectMemorySize(0, total, 0x200000, &at, &z) == 0 && at >= 0 && at < total &&
        z <= (uint64_t)(total - at))
        *big = z;
    const f4_free_walk w = f4_walk_kernel_free(total);
    *sum = w.sum > *big ? w.sum : *big;
}
/* heap.cpp: its parts, and the live large blocks' most since the mark */
static void f4_device_free(uint64_t *big, uint64_t *sum)
{
    uint64_t room;
    if (f4_pool_room(&room)) *big = *sum = room;
    else f4_kernel_free(big, sum);
}
struct lsfg_heap_space_t { size_t kernel, tails, freed, live, peak; int chunks; };
extern "C" void lsfg_heap_space(lsfg_heap_space_t *s);
extern "C" void lsfg_heap_mark(void);
static void f4_mem_report(const char *when, uint64_t want, bool worker)
{
    const int64_t total = sceKernelGetDirectMemorySize();
    char s[1400]; /* F4W S0: + the module heap (a Pro with a probe line came near 900) */
    int n = snprintf(s, sizeof(s), "memory (%s): direct memory %lld MiB in all", when, (long long)(total >> 20));
    if (sceKernelAvailableDirectMemorySize)
    {
        int64_t at = 0;
        size_t big = 0;
        const int32_t rc = sceKernelAvailableDirectMemorySize(0, total, 0x200000, &at, &big);
        n += snprintf(s + n, sizeof(s) - (size_t)n, "; kernel: largest free block (2 MiB aligned) %.1f MiB at %#llx (rc 0x%08x)",
                      rc == 0 ? (double)big / 1048576.0 : 0.0, (unsigned long long)(rc == 0 ? at : 0), (unsigned)rc);
        const f4_free_walk w = f4_walk_kernel_free(total);
        n += snprintf(s + n, sizeof(s) - (size_t)n, ", %.1f MiB free in %d block(s)%s",
                      (double)w.sum / 1048576.0, w.blocks, w.complete ? "" : " (partial)");
    }
    else
        n += snprintf(s + n, sizeof(s) - (size_t)n, "; kernel: sceKernelAvailableDirectMemorySize did not resolve");
    {
        uint64_t room = 0;
        if (f4_pool_room(&room))
            n += snprintf(s + n, sizeof(s) - (size_t)n,
                          "; device-memory pool (a Pro): %.1f MiB free of %.1f - this module's Vulkan memory comes from "
                          "there, so FSR4 and Frame gen are sized against it, not the kernel's",
                          (double)room / 1048576.0, (double)g_drv_pool_bytes / 1048576.0);
    }
    if (want != 0)
    {
        const size_t len = (size_t)((want + 0x1fffffull) & ~0x1fffffull);
        if (sceKernelReleaseDirectMemory)
        {
            /* the driver's own call: type 0, 2 MiB alignment (driver/ps5vk_direct_memory.c) */
            int64_t phys = -1;
            const int32_t arc = sceKernelAllocateDirectMemory(0, total, len, 0x200000, 0, &phys);
            int32_t rrc = 0;
            if (arc == 0)
                rrc = sceKernelReleaseDirectMemory(phys, len);
            n += snprintf(s + n, sizeof(s) - (size_t)n, "; probe of the %.1f MiB that failed: rc 0x%08x%s", (double)len / 1048576.0,
                          (unsigned)arc,
                          arc == 0 ? " - the kernel HAS it now (given back): the failure was the mapping / the address, or "
                                     "memory came free since"
                                   : " - the kernel refuses it: no direct memory of this size is left");
            if (arc == 0 && rrc != 0)
                n += snprintf(s + n, sizeof(s) - (size_t)n, " (release rc 0x%08x!)", (unsigned)rrc);
        }
        else
            n += snprintf(s + n, sizeof(s) - (size_t)n, "; no probe (sceKernelReleaseDirectMemory did not resolve)");
    }
    {
        VmaBudget bud[VK_MAX_MEMORY_HEAPS] = {};
        vmaGetHeapBudgets(g_f4.va, bud);
        uint64_t blk = 0, used = 0;
        uint32_t nb = 0, na = 0;
        for (uint32_t i = 0; i < VK_MAX_MEMORY_HEAPS; i++)
        {
            blk += bud[i].statistics.blockBytes;
            used += bud[i].statistics.allocationBytes;
            nb += bud[i].statistics.blockCount;
            na += bud[i].statistics.allocationCount;
        }
        n += snprintf(s + n, sizeof(s) - (size_t)n,
                      "; this module's Vulkan memory: %.1f MiB in %u block(s), %.1f MiB of it used by %u allocation(s); of that "
                      "FSR4: reserved %.1f MiB, chain in use %.1f MiB (the menu's 17.25 MiB are in it; the driver's own "
                      "and the module image are not)",
                      (double)blk / 1048576.0, nb, (double)used / 1048576.0, na, (double)g_f4.pool_bytes / 1048576.0,
                      (double)g_f4.bytes / 1048576.0);
    }
    {
        size_t tail = 0;
        int chunks = 0;
        const size_t room = lsfg_heap_room(&tail, &chunks);
        n += snprintf(s + n, sizeof(s) - (size_t)n, " | module heap %d chunks, stack room %.1f MiB, chunk end %.1f MiB",
                      chunks, (double)room / 1048576.0, (double)tail / 1048576.0);
        lsfg_heap_space_t h;
        lsfg_heap_space(&h);
        n += snprintf(s + n, sizeof(s) - (size_t)n,
                      ", from the kernel %.1f MiB: live %.1f, freed %.1f, unused ends %.1f",
                      (double)h.kernel / 1048576.0, (double)h.live / 1048576.0, (double)h.freed / 1048576.0,
                      (double)h.tails / 1048576.0);
    }
    F4L("%s\n", s);
    if (worker)
        flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 F4 %s\n", s);
}

// Temporarily hidden while a generator layout prevents 4K.
static bool g_f4n_fg_out[F4_NVAR] = {};
#if G6_HELIXSR_K_BYOF
static bool hxk_4k_held; /* preserve the FG gate across K pack rescans */
#endif
static bool g_f4n_has_4k = false;

/* ================================================================ the frame worker: Vulkan */
/* F4b: from the block reserved at module start if there is one; else (or if it has no room, which its size rules out)
 * the lazy path of F4: the allocator's own blocks, then a block of its own. F4n: inside_only - never outside the block */
static bool f4_buffer(uint32_t bytes, VkBufferUsageFlags usage, VkBuffer *b, VmaAllocation *a, void **map, const char *what,
                      bool inside_only = false)
{
    VkBufferCreateInfo bci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = bytes ? bytes : 16;
    bci.usage = usage;
    VmaAllocationCreateInfo aci = {};
    aci.usage = VMA_MEMORY_USAGE_CPU_TO_GPU; /* the driver has one memory type: device-local, host-visible, coherent */
    aci.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info = {};
    g_f4.last_want = bytes;
    VkResult r = VK_ERROR_OUT_OF_DEVICE_MEMORY;
    inside_only = inside_only || g_f4.deferred;
    if (g_f4.pool)
    {
        aci.pool = g_f4.pool;
        r = vmaCreateBuffer(g_f4.va, &bci, &aci, b, a, &info);
        aci.pool = VK_NULL_HANDLE;
        if (r != VK_SUCCESS)
            F4L("  alloc %-22s %10u bytes: the reserved block gave %d - %s\n", what, bytes, (int)r,
                inside_only ? "not tried outside it (F4n: the kernel's free memory stays the game's)" : "trying outside it");
    }
    if (r != VK_SUCCESS && !inside_only)
    {
        r = vmaCreateBuffer(g_f4.va, &bci, &aci, b, a, &info);
        if (r == VK_ERROR_OUT_OF_DEVICE_MEMORY && bytes >= (1u << 20))
        {
            aci.flags |= VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
            r = vmaCreateBuffer(g_f4.va, &bci, &aci, b, a, &info);
        }
    }
    if (r != VK_SUCCESS || !info.pMappedData)
    {
        F4L("  alloc %-22s %10u bytes: FAILED %d\n", what, bytes, (int)r);
        if (r == VK_SUCCESS)
            vmaDestroyBuffer(g_f4.va, *b, *a);
        *b = VK_NULL_HANDLE;
        *a = VK_NULL_HANDLE;
        return false;
    }
    *map = info.pMappedData;
    if (bytes >= (1u << 20))
        F4L("  alloc %-22s %10u bytes (%.1f MiB) at %p\n", what, bytes, (double)bytes / 1048576.0, info.pMappedData);
    g_f4.bytes += bytes;
    return true;
}
/* F4n: first - a pool tried before the reserved block (the Frame gen pool, once its store is given); inside_only - never
 * outside those two */
static bool f4_image(uint32_t w, uint32_t h, VkFormat fmt, bool storage, bool sampled, VkImage *img, VmaAllocation *a,
                     VkImageView *view, const char *what, VmaPool first = VK_NULL_HANDLE, bool inside_only = false,
                     bool use_pool = true, VkImageUsageFlags extra = 0)
{
    VkImageCreateInfo ici = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = fmt;
    ici.extent = {w, h, 1};
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                (storage ? VK_IMAGE_USAGE_STORAGE_BIT : 0) | (sampled ? VK_IMAGE_USAGE_SAMPLED_BIT : 0) | extra;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo aci = {};
    aci.usage = VMA_MEMORY_USAGE_GPU_ONLY;
    bool dedicated = false;
    // Base views and exposure are persistent, explicitly allocated before a pair exists.
    inside_only = inside_only || (use_pool && g_f4.deferred);
    g_f4.last_want = (uint64_t)w * h * (fmt == VK_FORMAT_R16G16B16A16_SFLOAT ? 8u : fmt == VK_FORMAT_R16_SFLOAT ? 2u : 4u);
    VkResult r = VK_ERROR_OUT_OF_DEVICE_MEMORY;
    const char *where = "";
    if (first)
    {
        aci.pool = first;
        r = vmaCreateImage(g_f4.va, &ici, &aci, img, a, nullptr);
        aci.pool = VK_NULL_HANDLE;
        if (r == VK_SUCCESS)
            where = " in the Frame gen pool (F4n)";
        else
            F4L("  alloc %-22s %ux%u: the Frame gen pool gave %d - trying the reserved block\n", what, w, h, (int)r);
    }
    if (r != VK_SUCCESS && use_pool && g_f4.pool)
    {
        aci.pool = g_f4.pool;
        r = vmaCreateImage(g_f4.va, &ici, &aci, img, a, nullptr);
        aci.pool = VK_NULL_HANDLE;
        if (r != VK_SUCCESS)
            F4L("  alloc %-22s %ux%u: the reserved block gave %d - %s\n", what, w, h, (int)r,
                inside_only ? "not tried outside it (F4n: the kernel's free memory stays the game's)" : "trying outside it");
    }
    if (r != VK_SUCCESS && !inside_only)
    {
        r = vmaCreateImage(g_f4.va, &ici, &aci, img, a, nullptr);
        if (r == VK_ERROR_OUT_OF_DEVICE_MEMORY)
        {
            aci.flags |= VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
            r = vmaCreateImage(g_f4.va, &ici, &aci, img, a, nullptr);
            dedicated = true;
        }
    }
    if (r != VK_SUCCESS)
    {
        F4L("  alloc %-22s %ux%u fmt %d: FAILED %d\n", what, w, h, (int)fmt, (int)r);
        *img = VK_NULL_HANDLE;
        *a = VK_NULL_HANDLE;
        *view = VK_NULL_HANDLE;
        return false;
    }
    VkImageViewCreateInfo vci = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vci.image = *img;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = fmt;
    vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    r = vkCreateImageView(g_f4.dev, &vci, nullptr, view);
    if (r != VK_SUCCESS)
    {
        F4L("  view  %-22s: FAILED %d\n", what, (int)r);
        vmaDestroyImage(g_f4.va, *img, *a);
        *img = VK_NULL_HANDLE;
        *a = VK_NULL_HANDLE;
        *view = VK_NULL_HANDLE;
        return false;
    }
    VkMemoryRequirements req = {};
    vkGetImageMemoryRequirements(g_f4.dev, *img, &req);
    if (req.size >= (1u << 20))
    {
        VmaAllocationInfo ai = {};
        vmaGetAllocationInfo(g_f4.va, *a, &ai);
        F4L("  alloc %-22s %ux%u: %llu bytes (%.1f MiB) at offset %#llx%s%s\n", what, w, h, (unsigned long long)req.size,
            (double)req.size / 1048576.0, (unsigned long long)ai.offset, where,
            dedicated ? " (its own memory block, after an out-of-memory in the pool)" : "");
    }
    g_f4.bytes += req.size;
    return true;
}
#include "shader_cache.h"
#include "f4_stream.h"
#include "f4_load.h"
/* /data/ps5-fg-driver-dbg, looked at as each load starts: the driver's step markers for cached shaders too */
static bool g_f4_drv_dbg = false;
static uint64_t f4_ns(void);
#if G6_HELIXSR_BYOF
#include "helixsr_byof.inc"
#if G6_HELIXSR_K_BYOF
#include "helixsr_k_f4.inc"
static void hxk_f4_request_reset(void) { __atomic_store_n(&hxk_live.need_reset, 1u, __ATOMIC_RELEASE); }
#endif
#if G6_PRISM5_FSR31
#include "prism5_fsr31.inc"
#endif
#if G6_F4_EXTERNAL
#include "f4_external.h"
#endif
#if G6_HX_STABILITY
static void hx_filter_patch(uint8_t *u, int strength)
{
    const float params[4] = {strength == 2 ? 0.85f : strength == 1 ? 0.45f : 0.f};
    memcpy(u + HX_UBO_BYTES, params, sizeof(params));
    ps5vk_flush_cpu_cache(u + HX_UBO_BYTES, sizeof(params));
}
#endif
static void hx_byof_init_variants(void)
{
#if !G6_HELIXSR_BYOF_ONLY
    for (int i = 0; i < F4_FSR4_NVAR; i++)
        f4_var_tab[i] = f4_fsr4_var_tab[i];
#endif
#if G6_F4_EXTERNAL
    for (unsigned family = 0; family < 2; ++family)
    {
        const bool found = f4_ext_read(family, false);
        __atomic_store_n(&f4_ext_found[family], found, __ATOMIC_RELEASE);
        F4L("FSR4 external %s header %s\n", f4_ext_path[family], found ? "OK" : "missing or invalid");
    }
#endif
    hx_byof_probe();
#if G6_HX_DF
    hx_df_poll();
#endif
    for (int i = 0; i < HX_BYOF_PAIRS; i++)
    {
        const HxByofPair &P = g_hx_pairs[i];
        f4_variant &V = f4_var_tab[F4_FSR4_NVAR + i];
        V = {};
        V.name = P.name;
        V.what = P.what;
        V.family = 2;
        V.ow = P.ow;
        V.oh = P.oh;
        V.lw = P.lw;
        V.lh = P.lh;
        V.scratch = P.present ? P.vram_bytes : 0u;
#if G6_HX_STABILITY
        if (P.present && hx_filter_pair(P.lw, P.lh, P.ow, P.oh)) V.scratch += 8u << 20;
#endif
        V.nk = (int)P.n_pipes;
    }
#if G6_HELIXSR_K_BYOF
    static_assert(HXK_BYOF_NVAR == HXK_BYOF_PAIRS + 2, "K variant count");
    hxk_requested_rg16 = hxk_rg16 = sw_on(HXK_RG16_FLAG);
    hxk_requested_tiled = hxk_tiled = sw_on(HXK_TILED_FLAG);
    hxk_finish_poll();
    hxk_ls1 = hxk_requested_ls1;
    hxk_native_4k = sw_on(HXK_NATIVE_4K_FLAG);
    hxk_f4_probe(g_f4.max_extent_2d);
    for (int i = 0; i < HXK_BYOF_PAIRS; i++)
    {
        const HxkByofPair &P = g_hxk_pairs[i];
        f4_variant &V = f4_var_tab[F4_FSR4_NVAR + HX_BYOF_PAIRS + i];
        V = {};
        V.name = P.name;
        V.what = P.what;
        V.family = 3;
        V.ow = P.ow;
        V.oh = P.oh;
        V.lw = P.lw;
        V.lh = P.lh;
        V.scratch = P.present ? P.vram_bytes : 0u;
        V.nk = (int)P.n_pipes;
    }
    // Hybrid follows the six physical rows in the same input order as 1440p.
    for (int i = 0; i < 2; ++i)
    {
        f4_variant &H = f4_var_tab[F4_HXK_HYBRID_AT + i];
        H = {};
        H.name = i ? "HXK_HYBRID_1080" : "HXK_HYBRID";
        H.what = i ? "1080p -> 1440p -> 4K" : "720p -> 1440p -> 4K";
        H.family = 4;
        H.lw = g_hxk_pairs[i].lw; H.lh = g_hxk_pairs[i].lh;
        H.ow = 3840; H.oh = 2160;
        H.scratch = hxk_hybrid_bytes[i];
        H.nk = 35;
    }
#endif
#if G6_HX_FAST
    hx_fast_poll();
    hx_fast_rows();
#endif
#if G6_PRISM5_FSR31
    p5_rows();
#endif
}
#endif
static void f4_cache_missed(void) /* shader_cache.h: a compile follows, and its markers say where it died */
{
    __atomic_store_n(&g_drv_quiet, 0, __ATOMIC_RELEASE);
}
static bool f4_pipeline(int k, const char *name, const uint32_t *spv, uint32_t words, const f4_bind *b, uint32_t nb)
{
    VkDescriptorSetLayoutBinding lb[32] = {};
#if G6_HELIXSR_BYOF
    if (b == nullptr)
    {
        if (!hx_live.loaded || (uint32_t)k >= hx_live.view.hdr.n_pipes)
            return false;
        const HxBinPipe &hp = hx_live.view.pipes[k];
        if (hp.layout_count > 32u)
            return false;
        nb = hp.layout_count;
        for (uint32_t i = 0; i < nb; i++)
        {
            const HxBinLayout &l = hx_live.view.layouts[hp.layout_first + i];
            lb[i] = {l.slot, VkDescriptorType(l.type), l.count, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        }
    }
    else
#endif
    {
        static const VkDescriptorType T[5] = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                                              VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                                              VK_DESCRIPTOR_TYPE_SAMPLER};
        for (uint32_t i = 0; i < nb && i < 12; i++)
        {
            lb[i].binding = b[i].n;
            lb[i].descriptorType = T[b[i].kind];
            lb[i].descriptorCount = 1;
            lb[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
    }
    VkDescriptorSetLayoutCreateInfo lci = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    lci.bindingCount = nb;
    lci.pBindings = lb;
    VkResult r = vkCreateDescriptorSetLayout(g_f4.dev, &lci, nullptr, &g_f4.dsl[k]);
    if (r != VK_SUCCESS) g_f4.dsl[k] = VK_NULL_HANDLE;
    if (r == VK_SUCCESS)
    {
        VkPipelineLayoutCreateInfo pci = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pci.setLayoutCount = 1;
        pci.pSetLayouts = &g_f4.dsl[k];
        r = vkCreatePipelineLayout(g_f4.dev, &pci, nullptr, &g_f4.pl[k]);
        if (r != VK_SUCCESS) g_f4.pl[k] = VK_NULL_HANDLE;
    }
    if (r == VK_SUCCESS)
    {
        VkShaderModuleCreateInfo smi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        smi.codeSize = (size_t)words * 4u;
        smi.pCode = spv;
        r = vkCreateShaderModule(g_f4.dev, &smi, nullptr, &g_f4.sm[k]);
        if (r != VK_SUCCESS) g_f4.sm[k] = VK_NULL_HANDLE;
    }
    if (r != VK_SUCCESS)
    {
        F4L("  %s: layout/module FAILED %d\n", name, (int)r);
        return false;
    }
    F4L("  compile %-10s (%6u bytes SPIR-V) ...\n", name, words * 4u); /* a crash in the compiler names its kernel */
    VkComputePipelineCreateInfo ci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    ci.stage.module = g_f4.sm[k];
    ci.stage.pName = "main";
    ci.layout = g_f4.pl[k];
    const uint64_t t0 = tsc();
    const f4sc_counts c0 = f4sc_n;
    lsfg_heap_scope(1); /* the compiler's small blocks from the compile arena (heap.cpp), not the game's heap */
    __atomic_store_n(&f4sc_scope, 1, __ATOMIC_RELEASE); /* the driver's disk cache, for this pipeline (shader_cache.h) */
    __atomic_store_n(&g_drv_quiet, g_f4_drv_dbg || !f4sc_dir[0] ? 0 : 1, __ATOMIC_RELEASE); /* lsfg_test.cpp */
    r = vkCreateComputePipelines(g_f4.dev, VK_NULL_HANDLE, 1, &ci, nullptr, &g_f4.pipe[k]);
    __atomic_store_n(&g_drv_quiet, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&f4sc_scope, 0, __ATOMIC_RELEASE);
    lsfg_heap_scope(-1);
    const uint64_t t1 = tsc();
    g_f4_load.compile_ns += TSC_NS(t0, t1);
    g_f4_load.kernels++;
    const char *const how = f4sc_n.hits != c0.hits                   ? "from the cache"
                            : f4sc_n.bad != c0.bad                   ? "compiled, the cached one was bad"
                            : f4sc_n.store_failed != c0.store_failed ? "compiled, NOT cached"
                            : f4sc_n.stored != c0.stored             ? "compiled, cached"
                                                                     : "compiled";
    size_t a_size = 0, a_used = 0, a_live = 0, a_peak = 0, a_miss_max = 0;
    unsigned long long a_allocs = 0, a_full = 0, a_miss_bytes = 0;
    lsfg_heap_arena_stats(&a_size, &a_used, &a_live, &a_peak, &a_allocs, &a_full);
    lsfg_heap_arena_misses(&a_miss_bytes, &a_miss_max);
    F4L("  compile %-10s -> %d in %llu ms | arena cut %zu/%zu KiB, held %zu KiB, %llu requests without room so far "
        "(%llu KiB) | %s\n",
        name, (int)r, (unsigned long long)(TSC_NS(t0, t1) / 1000000ull), a_used >> 10, a_size >> 10, a_live >> 10, a_full,
        a_miss_bytes >> 10, how);
    /* a pipeline keeps nothing of its module (ps5vk_compute.c): the SPIR-V copy, 1 to 4 MB a chain, goes back now */
    vkDestroyShaderModule(g_f4.dev, g_f4.sm[k], nullptr);
    g_f4.sm[k] = VK_NULL_HANDLE;
    if (r != VK_SUCCESS)
        g_f4.pipe[k] = VK_NULL_HANDLE;
    return r == VK_SUCCESS;
}
static void f4_pipeline_destroy(int k)
{
    if (g_f4.pipe[k])
        vkDestroyPipeline(g_f4.dev, g_f4.pipe[k], nullptr);
    if (g_f4.sm[k])
        vkDestroyShaderModule(g_f4.dev, g_f4.sm[k], nullptr);
    if (g_f4.pl[k])
        vkDestroyPipelineLayout(g_f4.dev, g_f4.pl[k], nullptr);
    if (g_f4.dsl[k])
        vkDestroyDescriptorSetLayout(g_f4.dev, g_f4.dsl[k], nullptr);
    g_f4.pipe[k] = VK_NULL_HANDLE;
    g_f4.sm[k] = VK_NULL_HANDLE;
    g_f4.pl[k] = VK_NULL_HANDLE;
    g_f4.dsl[k] = VK_NULL_HANDLE;
}
/* a set of pipeline k: each binding's resource by its role (block: whose UBO) */
static VkDescriptorSet f4_set(int k, const f4_bind *b, uint32_t nb, uint32_t block)
{
    VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = g_f4.dpool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &g_f4.dsl[k];
    VkDescriptorSet set = VK_NULL_HANDLE;
    if (vkAllocateDescriptorSets(g_f4.dev, &ai, &set) != VK_SUCCESS)
        return VK_NULL_HANDLE;
    VkWriteDescriptorSet w[12] = {};
    VkDescriptorBufferInfo bi[12] = {};
    VkDescriptorImageInfo ii[12] = {};
    const f4_variant &V = f4_var_tab[g_f4.var];
    for (uint32_t i = 0; i < nb && i < 12; i++)
    {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = set;
        w[i].dstBinding = b[i].n;
        w[i].descriptorCount = 1;
        const uint32_t role = b[i].role;
        if (b[i].kind == F4K_SSBO || b[i].kind == F4K_UBO)
        {
            w[i].descriptorType =
                b[i].kind == F4K_UBO ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            if (role == F4R_SCRATCH)
                bi[i] = {g_f4.scratch, 0, V.scratch};
            else if (role == F4R_UBO)
                bi[i] = {g_f4.ubo[block], 0, 112};
            else if (role >= F4R_W && role < F4R_W + F4_NW && g_f4.wbuf[role - F4R_W] != VK_NULL_HANDLE)
                bi[i] = {g_f4.wbuf[role - F4R_W], 0, f4_w_tab[role - F4R_W].bytes};
            else
                return VK_NULL_HANDLE;
            w[i].pBufferInfo = &bi[i];
        }
        else if (b[i].kind == F4K_SAMP)
        {
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
            ii[i] = {g_f4.samp, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
            w[i].pImageInfo = &ii[i];
        }
        else
        {
            VkImageView v = VK_NULL_HANDLE;
            switch (role)
            {
            case F4R_HIST: v = g_f4.vview[0]; break;
            case F4R_REPROJ: v = g_f4.vview[1]; break;
            case F4R_RECUR: v = g_f4.vview[2]; break;
            case F4R_VEL: v = g_f4.dview[0]; break;
            case F4R_DEPTH: v = g_f4.dview[1]; break;
            case F4R_COLOR: v = g_f4.dview[2]; break;
            case F4R_OUT: v = g_f4.dview[3]; break;
            case F4R_EXP: v = g_f4.xview; break;
            default: break;
            }
            if (v == VK_NULL_HANDLE)
                return VK_NULL_HANDLE;
            const bool st = b[i].kind == F4K_SIMG;
            w[i].descriptorType = st ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            ii[i] = {VK_NULL_HANDLE, v, st ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            w[i].pImageInfo = &ii[i];
        }
    }
    vkUpdateDescriptorSets(g_f4.dev, nb, w, 0, nullptr);
    return set;
}

/* the sets of one chain: up to 12 shared + 3 per block (pre, head / post, the exposure) = 36 */
static VkResult f4_dpool_make(void)
{
#if G6_HELIXSR_BYOF
    VkDescriptorPoolSize ps[] = {
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, HX_POOL_COUNTS[VK_DESCRIPTOR_TYPE_STORAGE_BUFFER]},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, HX_POOL_COUNTS[VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER]},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, HX_POOL_COUNTS[VK_DESCRIPTOR_TYPE_STORAGE_IMAGE]},
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, HX_POOL_COUNTS[VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE]},
        {VK_DESCRIPTOR_TYPE_SAMPLER, HX_POOL_COUNTS[VK_DESCRIPTOR_TYPE_SAMPLER]},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, HX_POOL_COUNTS[VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER]}};
    VkDescriptorPoolCreateInfo dci = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dci.maxSets = HX_POOL_SETS;
#else
    VkDescriptorPoolSize ps[5] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 96}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 32},
                                  {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 96}, {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 128},
                                  {VK_DESCRIPTOR_TYPE_SAMPLER, 16}};
    VkDescriptorPoolCreateInfo dci = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dci.maxSets = 64;
#endif
    dci.poolSizeCount = sizeof(ps) / sizeof(ps[0]);
    dci.pPoolSizes = ps;
    g_f4.dpool = VK_NULL_HANDLE;
    return vkCreateDescriptorPool(g_f4.dev, &dci, nullptr, &g_f4.dpool);
}
/* once a session, when FSR4 is first picked: what the chains share. One step a tick (a compile each) */
/* f4_exp.comp: the game's colour, the exposure state, the block's UBO as a storage buffer (it writes the reset word) */
static const f4_bind k_f4_exp_b[3] = {{0, F4K_TEX, F4R_COLOR}, {1, F4K_SIMG, 0}, {2, F4K_SSBO, F4R_UBO}};
/* f4_rcas.comp (F4l): the chain's history (this frame's model colour, read only), the exposure state, the game's TAA
 * output (rgb replaced, alpha kept), the block's UBO */
static const f4_bind k_f4_rcas_b[4] = {
    {0, F4K_TEX, F4R_HIST}, {1, F4K_TEX, F4R_EXP}, {2, F4K_SIMG, F4R_OUT}, {3, F4K_UBO, F4R_UBO}};
/* f4_hist.comp (2b): the chain's history (read-write, in place), the exposure state (texel 0 now, texel 6 before) */
static const f4_bind k_f4_hist_b[2] = {{0, F4K_SIMG, F4R_HIST}, {1, F4K_TEX, F4R_EXP}};
// Fatal startup only. No command buffer or shared object has been submitted.
#if G6_HX_DF
/* the dark-spot fix's pipeline (hx_df.inc), with the shared part; without it Model E runs as before */
static void hx_df_compile(void)
{
    static const f4_bind b[7] = {{0, F4K_UBO, 0},  {1, F4K_TEX, 0},  {2, F4K_TEX, 0}, {3, F4K_TEX, 0},
                                 {4, F4K_SIMG, 0}, {5, F4K_SIMG, 0}, {6, F4K_TEX, 0}};
    hx_df_ready = f4_pipeline(F4_PIPE_DF, "HX df", hx_df_spv, (uint32_t)(sizeof(hx_df_spv) / 4u), b, 7);
    if (!hx_df_ready)
        f4_pipeline_destroy(F4_PIPE_DF);
    F4L("HX dark-spot fix pipeline ready=%d\n", (int)hx_df_ready);
}
#endif
static void f4_base_unwind(void)
{
#if G6_HX_DF
    f4_pipeline_destroy(F4_PIPE_DF);
    hx_df_ready = false;
#endif
    f4_pipeline_destroy(F4_PIPE_EXP);
    auto release = [](VkImage &img, VmaAllocation &alloc, VkImageView &view) {
        if (view) vkDestroyImageView(g_f4.dev, view, nullptr);
        if (img) vmaDestroyImage(g_f4.va, img, alloc);
        view = VK_NULL_HANDLE;
        img = VK_NULL_HANDLE;
        alloc = VK_NULL_HANDLE;
    };
    release(g_f4.ximg, g_f4.ximg_a, g_f4.xview);
    for (int i = 3; i >= 0; --i)
        release(g_f4.dimg[i], g_f4.dimg_a[i], g_f4.dview[i]);
    g_f4.bytes = 0;
    if (g_f4.samp) vkDestroySampler(g_f4.dev, g_f4.samp, nullptr);
    if (g_f4.dpool) vkDestroyDescriptorPool(g_f4.dev, g_f4.dpool, nullptr);
    if (g_f4.cpool) vkDestroyCommandPool(g_f4.dev, g_f4.cpool, nullptr);
    g_f4.samp = VK_NULL_HANDLE;
    g_f4.dpool = VK_NULL_HANDLE;
    g_f4.cpool = VK_NULL_HANDLE;
    memset(g_f4.cmd, 0, sizeof(g_f4.cmd)); // freed with the command pool
}

static void f4_base_step(void)
{
    bool ok = true;
    if (g_f4.base_step == 0)
    {
        F4L("F4 (FSR4 fork): FSR4 picked for the first time - the shared part (frame generation: see F4i / F4s below); "
            "student weights: %s; teacher: %s\n", F4_WEIGHTS, F4_TEACHER);
        f4_mem_report("FSR4 first picked", 0, false);
        VkCommandPoolCreateInfo pci = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pci.queueFamilyIndex = g_f4.qf;
        VkResult r = vkCreateCommandPool(g_f4.dev, &pci, nullptr, &g_f4.cpool);
        if (r != VK_SUCCESS) g_f4.cpool = VK_NULL_HANDLE;
        if (r == VK_SUCCESS)
        {
            VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            ai.commandPool = g_f4.cpool;
            ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            ai.commandBufferCount = F4_RING;
            r = vkAllocateCommandBuffers(g_f4.dev, &ai, g_f4.cmd);
        }
        if (r == VK_SUCCESS)
        {
            r = f4_dpool_make();
            if (r != VK_SUCCESS) g_f4.dpool = VK_NULL_HANDLE;
        }
        if (r == VK_SUCCESS)
        {
            VkSamplerCreateInfo sci = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
            sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
            sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            sci.maxLod = 0.0f;
            r = vkCreateSampler(g_f4.dev, &sci, nullptr, &g_f4.samp);
            if (r != VK_SUCCESS) g_f4.samp = VK_NULL_HANDLE;
        }
        ok = r == VK_SUCCESS;
        static const VkFormat df[4] = {VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_R32_SFLOAT, VK_FORMAT_R16G16B16A16_SFLOAT,
                                       VK_FORMAT_R16G16B16A16_SFLOAT};
        static const char *const dn[4] = {"view: motion", "view: depth", "view: colour", "view: TAA output"};
        for (int i = 0; i < 4 && ok; i++)
            ok = f4_image(8, 8, df[i], i == 3, i != 3, &g_f4.dimg[i], &g_f4.dimg_a[i], &g_f4.dview[i], dn[i],
                          VK_NULL_HANDLE, false, false);
        ok = ok && f4_image(8, 1, VK_FORMAT_R32_SFLOAT, true, true, &g_f4.ximg, &g_f4.ximg_a, &g_f4.xview,
                            "exposure: state", VK_NULL_HANDLE, false, false);
        F4L("  command pool, %u command buffers, descriptor pool, sampler, 4 raw views, exposure state: %s (%d)\n",
            F4_RING, ok ? "ok" : "FAILED", (int)r);
    }
#if G6_HELIXSR_BYOF_ONLY
#if G6_HX_STABILITY
    static const f4_bind filter_bind[] = {{0, F4K_UBO, 0}, {1, F4K_TEX, 0}, {2, F4K_SIMG, 0}};
    hx_filter_ready = ok && f4_pipeline(F4_PIPE_EXP, "HX filter", hx_filter_spv, sizeof(hx_filter_spv)/4u, filter_bind, 3);
    F4L("HX stability pipeline ready=%d\n", (int)hx_filter_ready);
#endif
#if G6_HX_DF
    if (ok)
        hx_df_compile();
#endif
    g_f4.rcas_ok = false;
    g_f4.hist_ok = false;
    if (!ok)
    {
        f4_base_unwind();
        g_f4.base = -1;
        g_f4.dead = true;
        F4L("F4: the shared part could not be made - HelixSR BYOF is off for this session (GAME TAA shows)\n");
        return;
    }
    if (++g_f4.base_step == 1)
        g_f4.base = 1;
#else
    else if (g_f4.base_step == 1)
        ok = f4_pipeline(F4_PIPE_EXP, "exp", f4_spv_exp, (uint32_t)(sizeof(f4_spv_exp) / 4u), k_f4_exp_b, 3);
    else if (g_f4.base_step == 2)
    {
        /* F4l: RCAS. Without it FSR4 runs as F4k and the Sharpness row does nothing this session */
        g_f4.rcas_ok = f4_pipeline(F4_PIPE_RCAS, "rcas", f4_spv_rcas, (uint32_t)(sizeof(f4_spv_rcas) / 4u), k_f4_rcas_b, 4);
        if (!g_f4.rcas_ok)
            F4L("F4l: the RCAS kernel did not compile - Sharpness and Color do nothing this session, FSR4 runs\n");
    }
    else
    {
        /* 2b: the history's rescale. Without it FSR4 runs as F7c did (the history keeps the exposure it was made at) */
        g_f4.hist_ok = f4_pipeline(F4_PIPE_HIST, "hist", f4_spv_hist, (uint32_t)(sizeof(f4_spv_hist) / 4u), k_f4_hist_b, 2);
        if (!g_f4.hist_ok)
            F4L("2b: the history's rescale did not compile - the history keeps its exposure this session, FSR4 runs\n");
#if G6_HX_DF
        hx_df_compile(); /* never fatal: false leaves Model E as it was */
#endif
    }
    if (!ok)
    {
        f4_base_unwind();
        g_f4.base = -1;
        g_f4.dead = true;
        F4L("F4: the shared part could not be made - FSR4 is off for this session (GAME TAA shows)\n");
        return;
    }
    if (++g_f4.base_step == 4)
        g_f4.base = 1;
#endif
}

/* the shader cache's marker goes once the chain's first blocks have run (shader_cache.h) */
#define F4_MARK_BLOCKS 120u
static f4sc_counts g_f4_cache0;  /* shader_cache.h's counters when the load began */
static uint64_t g_f4_mark_at = 0; /* g_f4c.inserted when the chain became READY */
static uint64_t g_f4_ns0 = 0; /* set before the first call (f4_tick), so that the product in TSC_NS stays small */
extern "C" size_t lsfg_heap_reclaim(void); /* heap.cpp: release 100%-empty direct-memory chunks back to kernel */
static uint64_t f4_ns(void)
{
    return TSC_NS(g_f4_ns0, tsc());
}
// Either F4t or the neural base may be first. Never run the stale-marker
// recovery or the size sweep a second time during a live generator switch.
static void f4_cache_start_once()
{
    static bool started;
    if (started) return;
    started = true;
    char what[256];
    g_f4_ns0 = tsc();
    f4sc_clock = f4_ns;
    f4sc_missed = f4_cache_missed;
    (void)f4sc_start(what, sizeof what);
    F4L("shader cache: %s\n", what);
}
static void f4_pool_release(const char *why);
static uint64_t f4_variant_pool_bytes(int v);
struct f4_retry
{
    uint64_t at, big, sum;
    bool memory;
    bool due() const { return TSC_NS(at, tsc()) >= 2000000000ull; }
    bool enough(uint64_t largest, uint64_t total, uint64_t block, uint64_t need) const
    {
        return (largest >= block && total >= need + (80ull << 20)) ||
               largest >= big + (16ull << 20) || total >= sum + (16ull << 20);
    }
};
static f4_retry f4_wait[F4_NVAR];
/* Sample only after insertion quiesces. A later flip on this in-order queue
 * also retires recordings that never reached submission. Time alone proves nothing. */
static bool f4_later_label(uint64_t &target, uint64_t ns, uint64_t calls, bool neural = false)
{
    if (!target) target = __atomic_load_n(&g_flip_seq, __ATOMIC_ACQUIRE) + 2;
    /* Loading screens can keep flipping without calling the upscaler. Require
     * four additional completed flips in that case. FG teardown keeps its own gate. */
    if (!g_label || ns < 3000000000ull) return false;
    if (calls < 30 && (!neural || ns < 10000000000ull)) return false;
    ps5vk_flush_cpu_cache((const void *)g_label, 4);
    return (int32_t)(*g_label - (uint32_t)(target + (calls < 30 ? 4u : 0u))) >= 0;
}
static bool f4_retired(bool cpu, bool gpu, uint64_t ns, bool &warned, const char *name)
{
    if (cpu && gpu) { warned = false; return true; }
    if (!warned && ns >= 3000000000ull)
    {
        warned = true;
        F4L("%s quarantined: CPU=%d GPU/ES=%d, retaining resources until completion\n", name, cpu, gpu);
    }
    return false;
}
static bool f4_pool_ensure(int v);
#if G6_HX_DF
static bool f4_pool_ensure_e(int v);
#endif

/* the chain's own memory and pipelines back (no block of it is in the game's stream any more) */
static void f4_variant_destroy(void)
{
    f4sc_mark(false); /* the GPU ran the last block, or there was none */
    if (__atomic_load_n(&g_f4_load.state, __ATOMIC_ACQUIRE) != F4L_FAILED)
        __atomic_store_n(&g_f4_load.state, F4L_NONE, __ATOMIC_RELEASE);
    if (g_f4.dpool)
    {
        /* its sets go with the pool (destroy + create: the calls F1 / F2b used on the console) */
        vkDestroyDescriptorPool(g_f4.dev, g_f4.dpool, nullptr);
        g_f4.set_hist = VK_NULL_HANDLE; /* 2b: went with the pool; no block may bind it now */
        if (f4_dpool_make() != VK_SUCCESS)
        {
            g_f4.dead = true;
            F4L("F4: the descriptor pool could not be made again - FSR4 is off for this session\n");
        }
    }
#if G6_HELIXSR_BYOF
#if G6_F4_EXTERNAL
    f4_ext_release();
#endif
    hx_byof_release();
#if G6_HELIXSR_K_BYOF
    hxk_f4_release();
#endif
#if G6_PRISM5_FSR31
    p5_release();
#endif
#endif
    for (int k = 0; k < F4_KMAX; k++)
        f4_pipeline_destroy(k);
    for (int i = 0; i < 3; i++)
    {
        if (g_f4.vview[i])
            vkDestroyImageView(g_f4.dev, g_f4.vview[i], nullptr);
        if (g_f4.vimg[i])
            vmaDestroyImage(g_f4.va, g_f4.vimg[i], g_f4.vimg_a[i]);
        g_f4.vview[i] = VK_NULL_HANDLE;
        g_f4.vimg[i] = VK_NULL_HANDLE;
    }
    if (g_f4.scratch)
        vmaDestroyBuffer(g_f4.va, g_f4.scratch, g_f4.scratch_a);
    g_f4.scratch = VK_NULL_HANDLE;
    for (int i = 0; i < F4_NW; i++)
    {
        if (g_f4.wbuf[i])
            vmaDestroyBuffer(g_f4.va, g_f4.wbuf[i], g_f4.wbuf_a[i]);
        g_f4.wbuf[i] = VK_NULL_HANDLE;
    }
    for (uint32_t i = 0; i < F4_RING; i++)
    {
        if (g_f4.ubo[i])
            vmaDestroyBuffer(g_f4.va, g_f4.ubo[i], g_f4.ubo_a[i]);
        g_f4.ubo[i] = VK_NULL_HANDLE;
        g_f4.ubo_map[i] = nullptr;
    }
    const bool had = g_f4.var >= 0;
    if (had)
        F4L("chain %s: freed (%.1f MiB)\n", f4_var_tab[g_f4.var].name, (double)g_f4.bytes / 1048576.0);
    g_f4.bytes = 0;
    if (had)
        f4_mem_report("after a chain was freed", 0, false); /* F4c: what the game itself holds now */
    g_f4.var = -1;
    g_f4.phase = F4P_NONE;
    g_f4.step = 0;
    if (g_f4.pool && !f4v_staged())
        f4_pool_release("chain freed");
}
static void f4_variant_fail(const char *why, bool mem = false, bool pool_failure = false)
{
    const int v = g_f4.var;
    f4_load_failed(mem ? "not enough memory" : why);
    const char *reason = mem ? "not enough memory" : why;
#if G6_HELIXSR_BYOF
    if (reason == hx_live.last_err
#if G6_HELIXSR_K_BYOF
        || reason == hxk_live.last_err
#endif
    ) /* mutable scratch used again for the next size */
        reason = "model file unavailable or invalid";
#endif
    if (mem) reason = "NOT ENOUGH MEMORY";
    __atomic_store_n(&g_f4.failure[v], reason, __ATOMIC_RELEASE);
    F4L("chain %s: %s - this size pair shows GAME TAA; %s\n", f4_var_tab[v].name, why,
        mem ? "waiting for memory" : "retry once after another size runs or reselect");
    if (mem)
        f4_mem_report(pool_failure ? "pool unavailable (see pool reason)"
                                   : "after the failed allocation, before the chain is freed",
                      pool_failure ? 0 : g_f4.last_want, true);
    f4_variant_destroy();
    g_f4.failed[v] = true;
    f4_retry &retry = f4_wait[v];
    retry.memory = mem;
    retry.at = tsc();
    if (mem) f4_device_free(&retry.big, &retry.sum);
}
/* does chain V read weight buffer i */
static bool f4_w_used(const f4_variant &V, int i)
{
    for (int k = 0; k < V.nk && k < F4_KTAB; k++)
        for (uint32_t j = 0; j < V.k[k].nb; j++)
            if (V.k[k].b[j].role == (uint32_t)(F4R_W + i))
                return true;
    return false;
}
/* the steps a build takes: the kernels, the memory, the sets (HelixSR: one a ring slot, and the first block's) */
static int f4_build_steps(const f4_variant &V)
{
    return V.nk + (f4_fam_e(V.family) ? 2 + (int)F4_RING : 2);
}
/* one step: one of the chain's compiles (13 or 14), the memory, the sets */
static void f4_build_step(void)
{
#if G6_HX_DF
    bool pool_ok = g_f4.step != 0 || f4_pool_ensure_e(g_f4.var);
#else
    bool pool_ok = g_f4.step != 0 || f4_pool_ensure(g_f4.var);
#endif
#if G6_HELIXSR_K_BYOF
    if (!pool_ok && f4_var_tab[g_f4.var].family == 4 && hxk_ls1_drop("not enough VRAM"))
        pool_ok = f4_pool_ensure(g_f4.var); /* the smaller EASU chain */
#endif
#if G6_HX_FAST
    if (!pool_ok && f4_var_tab[g_f4.var].family == 5 && hx_fast_ls1_drop("not enough VRAM")) /* then with Catmull-Rom */
#if G6_HX_DF
        pool_ok = f4_pool_ensure_e(g_f4.var);
#else
        pool_ok = f4_pool_ensure(g_f4.var);
#endif
#endif
    if (!pool_ok)
    {
        f4_variant_fail("NOT ENOUGH MEMORY", true, true);
        return;
    }
#if G6_F4_EXTERNAL
    const unsigned family = f4_var_tab[g_f4.var].family;
    if (family < 2 && g_f4.step == 0)
    {
        const uint64_t r0 = f4_ns();
        const bool ok = f4_ext_read(family, true);
        g_f4_load.read_ns += f4_ns() - r0;
        if (!ok)
        {
            f4_variant_fail("model file missing or damaged");
            return;
        }
        F4L("FSR4 external %s verified\n", f4_ext_path[family]);
    }
#endif
    const f4_variant &V = f4_var_tab[g_f4.var];
#if G6_HELIXSR_BYOF
    if (f4_fam_e(V.family))
    {
#if G6_HX_FAST
        const bool finish = V.family == 5 && V.oh == 2160u; /* E FAST at Output 4K: a 1440p pack, then the finish */
#endif
        if (g_f4.step == 0)
        {
#if G6_HX_FAST
            hx_finish_begin(hx_live.fin, finish, HX_FIN_CATMULL_ROM, finish && hx_fast_ls1_ready);
#endif
            F4L("chain %s (HELIXSR E BYOF, %s): loading external .hxbin bundle ...\n", V.name, V.what);
            const HxByofPair &P = g_hx_pairs[f4_e_pair(g_f4.var)];
            const uint64_t r0 = f4_ns();
            const bool ok = hx_byof_load_file(P.lw, P.lh, P.ow, P.oh, P.vram_bytes);
            g_f4_load.read_ns += f4_ns() - r0;
            if (!ok)
            {
                f4_variant_fail(hx_live.last_err);
                return;
            }
        }
        const int k = g_f4.step++;
        if (k < (int)hx_live.view.hdr.n_pipes)
        {
            const uint64_t r0 = f4_ns();
            const uint32_t *const spv = hx_byof_spirv((uint32_t)k);
            g_f4_load.read_ns += f4_ns() - r0;
#if G6_HX_FAST
            if (spv && k == 0)
                hx_live.fin.wave32 = spv[2] == 0x4832u; /* the pack's generator tag */
#endif
            if (!spv)
                f4_variant_fail("model file read error");
            else if (!f4_pipeline(k, "HelixSR E", spv, hx_live.view.pipes[k].spv_words, nullptr, 0))
                f4_variant_fail("a shader did not compile");
            return;
        }
        int done = (int)hx_live.view.hdr.n_pipes; /* the steps before the memory */
#if G6_HX_FAST
        if (finish && k == done++) /* the finish: a pipeline a step, all under this step's number */
        {
            const HxFinishStep r = hx_finish_compile(hx_live.fin, hx_fast_ls1 - 1);
            if (r == HX_FS_FAILED)
                f4_variant_fail("the 1440P to 4K shader did not compile");
            else if (r == HX_FS_LS1_FAILED)
                hx_fast_ls1_drop("its pack or a pipeline failed");
            else if (r == HX_FS_MORE)
                --g_f4.step;
            return;
        }
#endif
        if (k == done)
        {
            const uint64_t t0 = tsc();
            const bool ok = hx_byof_resources();
            g_f4_load.memory_ns += TSC_NS(t0, tsc());
            if (!ok && hx_live.last_err[0])
                f4_variant_fail(hx_live.last_err);
            else if (!ok)
                f4_variant_fail("HelixSR memory", true);
            return;
        }
        const uint32_t offset = (uint32_t)(k - done - 1);
        const uint32_t slot = (uint32_t)((hx_live.origin + offset) % F4_RING);
        if (offset < F4_RING)
        {
            if (!hx_byof_descriptors(slot, (offset & 1u) ? 1u : 2u, hx_live.sets[slot]))
                f4_variant_fail("descriptor sets");
            return;
        }
        if (!hx_byof_descriptors(slot, 0u, hx_live.initial))
        {
            f4_variant_fail("descriptor sets");
            return;
        }
#if G6_HX_FAST
        if (finish)
        {
            const bool ls1 = hx_live.fin.ls1;
            if (!hx_finish_sets(hx_live.fin))
            {
                f4_variant_fail("descriptor sets");
                return;
            }
            if (ls1 && !hx_live.fin.ls1)
                hx_fast_ls1_drop("descriptor sets");
            F4L("E FAST finish: %s\n", hx_finish_name(hx_live.fin, __atomic_load_n(&hx_fast_finish, __ATOMIC_ACQUIRE)));
        }
#endif
        hx_byof_free_file();
        F4L("HelixSR E BYOF LIVE %ux%u -> %ux%u: %d pipelines, %.1f MiB VRAM, ring ready\n", V.lw, V.lh, V.ow, V.oh,
            V.nk, (double)g_f4.bytes / 1048576.0);
    }
#if G6_HELIXSR_K_BYOF
    else if (f4_fam_k(V.family))
    {
        if (g_f4.step == 0)
        {
            F4L("chain %s (HELIXSR K BYOF, %s): loading external HXPS5K01 bundle ...\n", V.name, V.what);
            const uint64_t r0 = f4_ns();
            const bool ok = hxk_f4_load_header(g_f4.var - (V.family == 4 ? F4_HXK_HYBRID_AT : F4_FSR4_NVAR + HX_BYOF_PAIRS), V.family == 4);
            g_f4_load.read_ns += f4_ns() - r0;
            if (!ok)
            {
                f4_variant_fail(hxk_live.last_err);
                return;
            }
        }
        const int k = g_f4.step++;
        if (k < V.nk)
        {
            if (!hxk_f4_compile_stage(k))
            {
                f4_variant_fail(hxk_live.last_err[0] ? hxk_live.last_err : "a Model K shader did not compile");
                return;
            }
            return;
        }
        if (k == V.nk)
        {
            const uint64_t t0 = tsc();
            const bool ok = hxk_f4_resources();
            g_f4_load.memory_ns += TSC_NS(t0, tsc());
            if (!ok && hxk_live.last_err[0])
                f4_variant_fail(hxk_live.last_err);
            else if (!ok)
                f4_variant_fail("HelixSR K VRAM", true);
            return;
        }
        if (!hxk_f4_descriptors())
        {
            f4_variant_fail("Model K descriptor sets");
            return;
        }
        F4L("HelixSR K BYOF LIVE %ux%u -> %ux%u: %d pipelines (%s), %.2f MiB VRAM, ring ready\n",
            V.lw, V.lh, V.ow, V.oh, V.nk, hxk_live.wave32 ? "Wave32" : "base", (double)g_f4.bytes / 1048576.0);
    }
#endif
#if G6_PRISM5_FSR31
    else if (f4_fam_p5(V.family))
    {
        if (!p5_build_step(V))
            return;
    }
#endif
    else
#endif
    {
        if (g_f4.step == 0)
            F4L("chain %s (%s, %s): building - %d kernels, one a step; GAME TAA shows meanwhile\n", V.name,
                V.family ? "FSR4 FULL, the teacher" : "FSR4, the student", V.what, V.nk);
        if (g_f4.step < V.nk)
        {
            const f4_kern &K = V.k[g_f4.step];
#if G6_F4_EXTERNAL
            const uint64_t r0 = f4_ns();
            const uint32_t *code = f4_ext_data(K.spv, size_t(K.words) * 4);
            g_f4_load.read_ns += f4_ns() - r0;
#else
            const uint32_t *code = K.spv;
#endif
            if (!code)
            {
                f4_variant_fail("model file read error");
                return;
            }
            if (!f4_pipeline(g_f4.step, K.name, code, K.words, K.b, K.nb))
            {
                f4_variant_fail("a shader did not compile");
                return;
            }
            g_f4.step++;
            return;
        }
        if (g_f4.step == V.nk)
        {
            const uint64_t m0 = f4_ns();
            bool ok = f4_image(V.ow, V.oh, VK_FORMAT_R16G16B16A16_SFLOAT, true, true, &g_f4.vimg[0], &g_f4.vimg_a[0],
                               &g_f4.vview[0], "history", VK_NULL_HANDLE, true);
            ok = ok && f4_image(V.ow, V.oh, VK_FORMAT_R16G16B16A16_SFLOAT, true, true, &g_f4.vimg[1], &g_f4.vimg_a[1],
                                &g_f4.vview[1], "reprojected", VK_NULL_HANDLE, true);
            ok = ok && f4_image(V.ow, V.oh, VK_FORMAT_R8G8B8A8_UNORM, true, true, &g_f4.vimg[2], &g_f4.vimg_a[2],
                                &g_f4.vview[2], "recurrent", VK_NULL_HANDLE, true);
            void *m = nullptr;
            ok = ok && f4_buffer(V.scratch, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &g_f4.scratch, &g_f4.scratch_a, &m,
                                 "scratch", true);
            if (ok)
            {
                memset(m, 0, V.scratch);
                ps5vk_flush_cpu_cache(m, V.scratch);
            }
            for (int i = 0; i < F4_NW && ok; i++)
            {
                if (!f4_w_used(V, i))
                    continue;
                ok = f4_buffer(f4_w_tab[i].bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &g_f4.wbuf[i], &g_f4.wbuf_a[i],
                               &m, f4_w_tab[i].name, true);
                if (ok)
                {
#if G6_F4_EXTERNAL
                    if (!f4_ext_copy(f4_w_tab[i].data, m, f4_w_tab[i].bytes))
                    {
                        f4_variant_fail("model file read error");
                        return;
                    }
#else
                    memcpy(m, f4_w_tab[i].data, f4_w_tab[i].bytes);
#endif
                    ps5vk_flush_cpu_cache(m, f4_w_tab[i].bytes);
                }
            }
#if G6_F4_EXTERNAL
            if (ok && !f4_stream_same(&f4_ext_file))
            {
                f4_variant_fail("model replaced while loading");
                return;
            }
            f4_ext_release();
#endif
            for (uint32_t i = 0; i < F4_RING && ok; i++)
            {
                ok = f4_buffer(112, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                               &g_f4.ubo[i], &g_f4.ubo_a[i], &g_f4.ubo_map[i], "ubo", true);
                if (ok)
                {
                    memset(g_f4.ubo_map[i], 0, 112);
                    ps5vk_flush_cpu_cache(g_f4.ubo_map[i], 112);
                }
            }
            if (!ok)
            {
                f4_variant_fail("its memory could not be allocated", true);
                return;
            }
            g_f4_load.memory_ns += f4_ns() - m0;
            g_f4.step++;
            return;
        }
        bool ok = true;
        for (int k = 1; k < V.nk - 1 && ok; k++)
            ok = (g_f4.set_mid[k] = f4_set(k, V.k[k].b, V.k[k].nb, 0)) != VK_NULL_HANDLE;
        for (uint32_t i = 0; i < F4_RING && ok; i++)
        {
            g_f4.set_slot[i][0] = f4_set(0, V.k[0].b, V.k[0].nb, i);
            g_f4.set_slot[i][1] = f4_set(V.nk - 1, V.k[V.nk - 1].b, V.k[V.nk - 1].nb, i);
            VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            ai.descriptorPool = g_f4.dpool;
            ai.descriptorSetCount = 1;
            ai.pSetLayouts = &g_f4.dsl[F4_PIPE_EXP];
            VkDescriptorSet sb = VK_NULL_HANDLE;
            if (vkAllocateDescriptorSets(g_f4.dev, &ai, &sb) == VK_SUCCESS)
            {
                VkDescriptorImageInfo ii[2] = {{VK_NULL_HANDLE, g_f4.dview[2], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                               {VK_NULL_HANDLE, g_f4.xview, VK_IMAGE_LAYOUT_GENERAL}};
                VkDescriptorBufferInfo bi = {g_f4.ubo[i], 0, 112};
                VkWriteDescriptorSet w[3] = {};
                for (int j = 0; j < 3; j++)
                {
                    w[j].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                    w[j].dstSet = sb;
                    w[j].dstBinding = (uint32_t)j;
                    w[j].descriptorCount = 1;
                    w[j].descriptorType = j == 0   ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE
                                          : j == 1 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                                                   : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                    if (j < 2)
                        w[j].pImageInfo = &ii[j];
                    else
                        w[j].pBufferInfo = &bi;
                }
                vkUpdateDescriptorSets(g_f4.dev, 3, w, 0, nullptr);
            }
            g_f4.set_slot[i][2] = sb;
            ok = g_f4.set_slot[i][0] && g_f4.set_slot[i][1] && sb;
        }
        for (uint32_t i = 0; i < F4_RING && ok && g_f4.rcas_ok; i++)
            if ((g_f4.set_slot[i][3] = f4_set(F4_PIPE_RCAS, k_f4_rcas_b, 4, i)) == VK_NULL_HANDLE)
            {
                g_f4.rcas_ok = false;
                F4L("F4l: the RCAS sets could not be made - Sharpness and Color do nothing this session, FSR4 runs\n");
            }
        g_f4.set_hist = ok && g_f4.hist_ok ? f4_set(F4_PIPE_HIST, k_f4_hist_b, 2, 0) : VK_NULL_HANDLE;
        if (ok && g_f4.hist_ok && g_f4.set_hist == VK_NULL_HANDLE)
            F4L("2b: the history's rescale set could not be made - this chain's history keeps its exposure\n");
        if (!ok)
        {
            f4_variant_fail("descriptor sets");
            return;
        }
    }
    /* the render thread inserts nothing now (g_f4_live_var < 0, for a while): start the blocks where it stands */
    for (uint32_t i = 0; i < F4_RING; i++)
        __atomic_store_n(&g_f4_slots[i].state, F4S_NONE, __ATOMIC_RELEASE);
    __atomic_store_n(&g_f4_built, __atomic_load_n(&g_f4_use, __ATOMIC_ACQUIRE) - 1u, __ATOMIC_RELEASE);
    g_f4.build_id++;
    g_f4.next_call = 0;
    g_f4.said_first = false;
    g_f4.phase = F4P_READY;
    {
        const size_t reclaimed = lsfg_heap_reclaim();
        if (reclaimed)
            F4L("heap: reclaimed %.1f MiB after %s build\n", (double)reclaimed / 1048576.0, V.name);
    }
    g_f4_mark_at = __atomic_load_n(&g_f4c.inserted, __ATOMIC_ACQUIRE);
    __atomic_store_n(&g_f4_load.state, F4L_READY, __ATOMIC_RELEASE);
    g_f4c.rebuilds++;
    __atomic_store_n(&g_f4_jlog_req, g_f4_jlog_req + 1u, __ATOMIC_RELEASE); /* F4e: the jitter's phase, 12 calls */
    __atomic_store_n(&g_f4_cen_req, g_f4_cen_req + 1u, __ATOMIC_RELEASE);   /* F4f: the TAA's census, 8 frames */
    F4L("chain %s (%s): READY, build %u - %.1f MiB of its own (history, reprojected, recurrent, scratch, weights, %u "
        "UBOs); the output goes straight into the game's TAA image%s\n",
        V.name, V.what, g_f4.build_id, (double)g_f4.bytes / 1048576.0, F4_RING,
        !f4_untrained(V) ? ""
        : f4_native(V)   ? "; NOTE: 1.0x (native AA) is OUTSIDE the student's trained range (1.333x-2.0x)"
                         : "; NOTE: 3.0x is OUTSIDE the student's trained range (1.333x-2.0x) - expect a weaker picture "
                           "than at 2.0x; FSR4 FULL has this ratio as its own Ultra Performance");
    if (f4_untrained(V))
        flog("/data/ps5-framegen-logs/ps5-worker.txt",
             "fsr4 F4g: chain %s (%s) runs OUTSIDE the student's trained range (1.333x-2.0x)\n", V.name, V.what);
    f4_mem_report("after a chain became READY", 0, false); /* F4c: what the game itself holds at this size */
}

/* one tick of a build: steps until 4 ms are spent. The worker waits 20 ms between ticks while no frame is generated:
 * at one step a tick a chain with its shaders cached spent most of its load waiting. A step is never cut: a tick
 * still ends with at most one compile more than before its 4 ms were over. */
#define F4_BUILD_NS 4000000ull
#define F4_BUILD_IDLE_NS 16000000ull /* while the worker shows no frames (g_stopped) nothing waits for it */
/* a load's memory, looked at after each step: what the kernel had free at the least. Not the instant inside a step */
static struct
{
    uint64_t k0, kmin;
    lsfg_heap_space_t h0;
    const char *cache;
} g_f4_lm;
static uint64_t f4_load_kfree(void)
{
    uint64_t big = 0, sum = 0;
    f4_kernel_free(&big, &sum);
    return sum;
}
static void f4_load_mem_begin(void)
{
    g_f4_lm.cache = f4sc_select();
    struct stat st = {};
    g_f4_drv_dbg = stat("/data/ps5-fg-driver-dbg", &st) == 0;
    lsfg_heap_mark();
    lsfg_heap_space(&g_f4_lm.h0);
    g_f4_lm.k0 = g_f4_lm.kmin = f4_load_kfree();
}
static void f4_load_mem_step(void)
{
    const uint64_t k = f4_load_kfree();
    if (k < g_f4_lm.kmin)
        g_f4_lm.kmin = k;
}
static void f4_build_tick(void)
{
    const f4_variant &V = f4_var_tab[g_f4.var];
    const uint64_t t0 = f4_ns();
    if (g_f4.step == 0)
    {
        f4_load_mem_begin();
        f4_load_begin(g_f4.var, t0);
        g_f4_cache0 = f4sc_n;
        f4_stream_peak = 0;
        f4sc_mark(true);
    }
    g_f4_load.ticks++;
    for (uint64_t a = t0; g_f4.phase == F4P_BUILDING;)
    {
        f4_build_step();
        const uint64_t b = f4_ns();
        f4_load_mem_step();
        if (b - a > g_f4_load.longest_ns)
            g_f4_load.longest_ns = b - a;
        a = b;
        if (g_f4.phase == F4P_BUILDING)
            f4_load_at(g_f4.step, f4_build_steps(V));
        if (b - t0 >= (g_stopped ? F4_BUILD_IDLE_NS : F4_BUILD_NS))
            break;
    }
    if (g_f4.phase != F4P_READY)
        return;
    const f4sc_counts &n = f4sc_n, &o = g_f4_cache0;
    const auto ms = [](uint64_t ns) { return (double)ns / 1e6; };
    F4L("chain %s: LOAD %.0f ms in %u ticks - %u kernels (%u from the cache, %u compiled, %u cached entries bad, %u not "
        "stored) %.0f ms, of it cache read %.1f ms and write %.1f ms; model read %.1f ms, memory %.1f ms; longest step "
        "%.1f ms; largest part of the model in host memory %zu KiB\n",
        V.name, ms(f4_ns() - g_f4_load.t0), g_f4_load.ticks, g_f4_load.kernels, n.hits - o.hits,
        g_f4_load.kernels - (n.hits - o.hits), n.bad - o.bad, n.store_failed - o.store_failed, ms(g_f4_load.compile_ns),
        ms(n.load_ns - o.load_ns), ms(n.store_ns - o.store_ns), ms(g_f4_load.read_ns), ms(g_f4_load.memory_ns),
        ms(g_f4_load.longest_ns), f4_stream_peak >> 10);
    lsfg_heap_space_t h;
    lsfg_heap_space(&h);
    const auto mib = [](uint64_t b) { return (double)b / 1048576.0; };
    F4L("chain %s: LOADMEM cache %s, driver markers %s; cache files read %.2f MiB, written %.2f MiB | kernel free %.1f MiB "
        "before, %.1f at the least after a step, %.1f now | module heap from the kernel %.1f -> %.1f MiB, live large "
        "blocks %.2f before, %.2f at the most, %.2f now | chain %.1f MiB\n",
        V.name, g_f4_lm.cache ? g_f4_lm.cache : "?", g_f4_drv_dbg ? "all" : "compiles only",
        mib(n.load_bytes - o.load_bytes), mib(n.store_bytes - o.store_bytes), mib(g_f4_lm.k0), mib(g_f4_lm.kmin),
        mib(f4_load_kfree()), mib(g_f4_lm.h0.kernel), mib(h.kernel), mib(g_f4_lm.h0.live), mib(h.peak), mib(h.live),
        mib(g_f4.bytes));
}

/* the descriptors a block may be built for: what F2b measured (formats 71 / 22 / 29 / 71, the render and output
 * sizes), and an output image the chain can store into as it is - uncompressed, laid out as the 1440p one */
static bool f4_key_ok(const f4_key &K, const f4_variant &V)
{
    static const uint32_t want_fmt[4] = {71u, 22u, 29u, 71u};
    bool ok = K.lw == V.lw && K.lh == V.lh && K.ow == V.ow && K.oh == V.oh;
    for (int i = 0; i < 4 && ok; i++)
    {
        const uint32_t *w = K.w[i];
        uint32_t dw = 0, dh = 0;
        if (w[0] == 0u || (w[1] | w[2]) == 0u)
            return false;
        mv_desc_size(w[1], w[2], &dw, &dh);
        ok = ((w[1] >> 20) & 0x1ffu) == want_fmt[i] && dw == (i == 3 ? K.ow : K.lw) && dh == (i == 3 ? K.oh : K.lh);
    }
    /* F4m: at render = output the TAA could write in place - then its output is our colour input too: no block */
    return ok && K.w[3][3] == 0x91b00facu && K.w[3][6] == 0u && K.w[3][7] == 0u &&
           !(K.w[3][0] == K.w[0][0] && (K.w[3][1] & 0xffu) == (K.w[0][1] & 0xffu));
}
/* the descriptors the apply call `target` will most likely bring: the last ones, or - if the game alternates between
 * two sets of images - the ones of two calls before */
static void f4_predict(uint64_t call, uint64_t target, f4_key *out)
{
    const f4_key &k0 = g_f4.hk[call & 3u];
    *out = k0;
    if (call < 3 || g_f4.hk_call[(call - 1u) & 3u] != call - 1u || g_f4.hk_call[(call - 2u) & 3u] != call - 2u)
        return;
    const f4_key &k1 = g_f4.hk[(call - 1u) & 3u], &k2 = g_f4.hk[(call - 2u) & 3u];
    if (memcmp(&k0, &k1, sizeof(k0)) != 0 && memcmp(&k0, &k2, sizeof(k0)) == 0 && ((target - call) & 1u))
        *out = k1;
}
static bool f4_is_barrier(const uint32_t *w)
{
    return w[0] == 0xc0064900u && w[1] == 0x0000c52du && w[2] == 0x20000000u && w[8] == 0xc0079300u &&
           (w[9] | 0x100u) == 0x06000115u && w[10] == w[3] && w[11] == w[4] && w[12] == w[5] && w[13] == 0u &&
           (w[3] || w[4]) && !(w[3] & 3u) && !w[6] && !w[7] && w[14] == UINT32_MAX && w[15] == UINT32_MAX && w[16];
}
/* block `seq` for the images of K: recorded, turned into words, its barriers moved to our own fence */
static bool f4_build_slot(uint64_t seq, const f4_key &K)
{
    const uint32_t i = (uint32_t)(seq % F4_RING);
    f4_slot &s = g_f4_slots[i];
    const f4_variant &V = f4_var_tab[g_f4.var];
    __atomic_store_n(&s.state, F4S_NONE, __ATOMIC_RELEASE);
    ps5vk_ps5_set_raw_view(g_f4.dview[0], K.w[2]);
    ps5vk_ps5_set_raw_view(g_f4.dview[1], K.w[1]);
    ps5vk_ps5_set_raw_view(g_f4.dview[2], K.w[0]);
    ps5vk_ps5_set_raw_view(g_f4.dview[3], K.w[3]);
    VkCommandBuffer const cmd = g_f4.cmd[i];
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    if (vkResetCommandBuffer(cmd, 0) != VK_SUCCESS || vkBeginCommandBuffer(cmd, &bi) != VK_SUCCESS)
        return false;
    bool rcas = false;
    int ndisp = 0;
#if G6_HELIXSR_BYOF
    if (f4_fam_e(V.family))
    {
        ndisp = hx_byof_record_slot(cmd, seq, s);
    }
#if G6_HELIXSR_K_BYOF
    else if (f4_fam_k(V.family))
    {
        ndisp = hxk_f4_record_slot(cmd, seq, s);
    }
#endif
#if G6_PRISM5_FSR31
    else if (f4_fam_p5(V.family))
    {
        ndisp = p5_record_slot(cmd, seq, V, &rcas);
    }
#endif
    else
#endif
    {
        rcas = g_f4.rcas_ok && (f4_sharp_now() != 0 || f4_color_now() != 0);
        const bool hist = g_f4.set_hist != VK_NULL_HANDLE && !__atomic_load_n(&g_f4_hist_off, __ATOMIC_ACQUIRE);
        const int pre_n = hist ? 2 : 1;
        ndisp = V.nk + pre_n + (rcas ? 1 : 0);
        for (int d = 0; d < ndisp; d++)
        {
            if (rcas && d == ndisp - 1)
            {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pipe[F4_PIPE_RCAS]);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pl[F4_PIPE_RCAS], 0, 1,
                                        &g_f4.set_slot[i][3], 0, nullptr);
                vkCmdDispatch(cmd, (K.ow + 7u) / 8u, (K.oh + 7u) / 8u, 1);
                continue;
            }
            if (hist && d == 1)
            {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pipe[F4_PIPE_HIST]);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pl[F4_PIPE_HIST], 0, 1,
                                        &g_f4.set_hist, 0, nullptr);
                vkCmdDispatch(cmd, F4_HIST_GX, F4_HIST_GY, 1);
                continue;
            }
            const int k = d == 0 ? F4_PIPE_EXP : d - pre_n;
            const VkDescriptorSet set = d == 0          ? g_f4.set_slot[i][2]
                                        : k == 0        ? g_f4.set_slot[i][0]
                                        : k == V.nk - 1 ? g_f4.set_slot[i][1]
                                                        : g_f4.set_mid[k];
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pipe[k]);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pl[k], 0, 1, &set, 0, nullptr);
            if (d == 0)
                vkCmdDispatch(cmd, 1, 1, 1);
            else
                vkCmdDispatch(cmd, V.k[k].gx, V.k[k].gy, 1);
        }
    }
    if (vkEndCommandBuffer(cmd) != VK_SUCCESS)
        return false;
    uint32_t head = F4_HEAD;
#if G6_HELIXSR_K_BYOF
    if (f4_fam_k(V.family) && hxk_f4_ro_weights()) /* read-only weights: the scalar cache dropped behind the opening barrier */
    {
        memcpy(s.buf + head, k_hxk_scalar_inv, sizeof(k_hxk_scalar_inv));
        head += 8u;
    }
#endif
#if G6_PRISM5_FSR31
    const uint32_t p5_inv = f4_fam_p5(V.family) ? 8u : 0u; /* the exposure barrier's second half (prism5_fsr31.inc) */
    uint32_t p5_at = 0;
    if (p5_inv)
    {
        memcpy(s.buf + head, p5_scalar_inv, sizeof(p5_scalar_inv)); /* the CPU's write of the constants */
        head += p5_inv;
    }
#else
    const uint32_t p5_inv = 0u;
#endif
    uint32_t *const body = s.buf + head;
    const bool ts = !g_f4_nots;
    const uint32_t mid = (rcas && ts ? 8u : 0u) + p5_inv; /* F4l: room for the timestamp in front of the RCAS dispatch */
    uint32_t n = ps5vk_ps5_build_inline(cmd, body, F4_MAX_WORDS - head - F4_TAIL - mid, nullptr, 0,
                                         (uint32_t *)f4_marker(), (uint32_t)seq);
    if (n == 0)
    {
        if (!g_f4.said_barriers)
            F4L("block %llu: ps5vk could not turn the recording into words (too long for %u, or it needs CPU steps)\n",
                (unsigned long long)seq, F4_MAX_WORDS);
        g_f4.said_barriers = true;
        return false;
    }
    /* every dispatch's barrier: to our fence, with our values (rising in build order, which is the run order) */
    const uint64_t fence = (uint64_t)(uintptr_t)f4_fence();
    const uint32_t v0 = ++g_f4.fence_val;
    uint32_t found = 0, w9 = 0, w16 = 0, q_rcas = 0;
    for (uint32_t p = 0; p + 17u <= n;)
    {
        if (!f4_is_barrier(body + p))
        {
            p++;
            continue;
        }
        uint32_t *const b = body + p;
        if (found == 0)
        {
            w9 = b[9];
            w16 = b[16];
        }
        const uint32_t v = ++g_f4.fence_val;
        b[3] = b[10] = (uint32_t)fence;
        b[4] = b[11] = (uint32_t)(fence >> 32);
        b[5] = b[12] = v;
        found++;
        p += 17u;
#if G6_PRISM5_FSR31
        if (p5_inv && found == 1u)
            p5_at = p; /* right behind the exposure's barrier */
#endif
        if (rcas && found == (uint32_t)ndisp - 1u)
            q_rcas = p; /* F4l: right after the chain's last kernel's barrier - the RCAS dispatch's packets follow */
    }
    if (found != (uint32_t)ndisp)
    {
        /* ps5vk's in-stream barrier is off, or not the packets this code knows: without them the kernels would read
         * each other's unfinished work */
        if (!g_f4.said_barriers)
            F4L("block %llu: %u in-stream barriers found in %u words, %d expected - FSR4 is off for this session\n",
                (unsigned long long)seq, found, n, ndisp);
        g_f4.said_barriers = true;
        g_f4.dead = true;
        return false;
    }
    /* F4l: a timestamp between the chain's last kernel (its barrier waits for it: the stamp is when it is done) and
     * the RCAS dispatch; the block is copied whole into the game's buffer, so a packet between two whole packets is
     * safe (the barriers above hold their fence's address and value, nothing points inside the block) */
    if (rcas && ts && q_rcas > 0 && q_rcas < n)
    {
        memmove(body + q_rcas + 8u, body + q_rcas, (size_t)(n - q_rcas) * 4u);
        const uint64_t at = (uint64_t)(uintptr_t)f4_ts_rcas(i);
        uint32_t *const q = body + q_rcas;
        q[0] = k_f4_ts_packet[0];
        q[1] = k_f4_ts_packet[1];
        q[2] = k_f4_ts_packet[2];
        q[3] = (uint32_t)at;
        q[4] = (uint32_t)(at >> 32);
        q[5] = q[6] = q[7] = 0u;
        n += 8u;
    }
    else
        q_rcas = 0;
#if G6_PRISM5_FSR31
    if (p5_at != 0u && p5_at < n) /* after the stamp's own insertion, which lies behind this point */
    {
        memmove(body + p5_at + 8u, body + p5_at, (size_t)(n - p5_at) * 4u);
        memcpy(body + p5_at, p5_scalar_inv, sizeof(p5_scalar_inv));
        n += 8u;
    }
#endif
    /* in front: a timestamp, then a barrier - all the game recorded before this (its TAA) is done and in memory */
    uint32_t *h = s.buf;
    for (int t = 0; t < 2; t++)
    {
        uint32_t *const q = t == 0 ? h : body + n;
        if (ts)
        {
            const uint64_t at = (uint64_t)(uintptr_t)f4_ts(i, (uint32_t)t);
            q[0] = k_f4_ts_packet[0];
            q[1] = k_f4_ts_packet[1];
            q[2] = k_f4_ts_packet[2];
            q[3] = (uint32_t)at;
            q[4] = (uint32_t)(at >> 32);
            q[5] = q[6] = q[7] = 0u;
        }
        else
            for (int j = 0; j < 8; j++)
                q[j] = F4_NOP1;
    }
    h += 8;
    h[0] = 0xc0064900u;
    h[1] = 0x0000c52du;
    h[2] = 0x20000000u;
    h[3] = h[10] = (uint32_t)fence;
    h[4] = h[11] = (uint32_t)(fence >> 32);
    h[5] = h[12] = v0;
    h[6] = h[7] = 0u;
    h[8] = 0xc0079300u;
    h[9] = w9;
    h[13] = 0u;
    h[14] = h[15] = UINT32_MAX;
    h[16] = w16;
    s.words = head + n + F4_TAIL;
    s.key = K;
    s.var = g_f4.var;
    s.build = g_f4.build_id;
    s.ubo = g_f4.ubo_map[i];
    s.seq = seq;
    s.rcas = rcas;
    __atomic_store_n(&s.state, F4S_READY, __ATOMIC_RELEASE);
    if (rcas && !g_f4.said_rcas)
    {
        g_f4.said_rcas = true;
        F4L("block %llu: %u words (%d dispatches, %u barriers), RCAS yes: %u x %u groups, reads the history %ux%u, "
            "timestamp %s (sharpness %s, color %s)\n",
            (unsigned long long)seq, s.words, ndisp, found + 1u, (K.ow + 7u) / 8u, (K.oh + 7u) / 8u, K.ow, K.oh,
            q_rcas ? "in front of it" : "off", k_f4_sharp_name[f4_sharp_now()], k_f4_color_name[f4_color_now()]);
    }
    if (!g_f4.said_first)
    {
        g_f4.said_first = true;
        F4L("block %llu: %u words (%d dispatches, %u barriers on our fence %p from value %u, wait word %08x poll %u, "
            "timestamps %s)\n",
            (unsigned long long)seq, s.words, ndisp, found + 1u, (void *)f4_fence(), v0, w9, w16, ts ? "on" : "off");
    }
    return true;
}
/* keep up to 2 blocks ahead of the game */
static void f4_fill(uint64_t call, const f4_key &K0)
{
    for (int n = 0; n < 2 && !g_f4.dead; n++)
    {
        const uint64_t use = __atomic_load_n(&g_f4_use, __ATOMIC_ACQUIRE), built = g_f4_built;
        uint64_t seq = built + 1u;
#if G6_HELIXSR_BYOF
        if (f4_fam_e(f4_var_tab[g_f4.var].family))
        {
            // The initial descriptor set belongs to origin % F4_RING. Publish no
            // successor until the render thread commits that exact block.
            if (use == hx_live.origin && built == use)
            {
                const f4_slot &first = g_f4_slots[use % F4_RING];
                if (__atomic_load_n(&first.state, __ATOMIC_ACQUIRE) != F4S_MISSED)
                    return;
                seq = use;
                g_f4.next_call = 0;
                ++hx_live.initial_retries;
            }
            if (use > hx_live.origin && !hx_live.initial_logged)
            {
                hx_live.initial_logged = true;
                F4L("HelixSR phase 0 inserted: build %u, seq %llu, retries %u\n",
                    g_f4.build_id, (unsigned long long)hx_live.origin, hx_live.initial_retries);
            }
        }
#if G6_HELIXSR_K_BYOF
        else if (f4_fam_k(f4_var_tab[g_f4.var].family))
        {
            if (use == hxk_live.origin && built == use)
            {
                const f4_slot &first = g_f4_slots[use % F4_RING];
                if (__atomic_load_n(&first.state, __ATOMIC_ACQUIRE) != F4S_MISSED)
                    return;
                seq = use;
                g_f4.next_call = 0;
                ++hxk_live.initial_retries;
            }
            if (use > hxk_live.origin && !hxk_live.initial_logged)
            {
                hxk_live.initial_logged = true;
                F4L("HelixSR K phase 0 inserted: build %u, seq %llu, retries %u\n",
                    g_f4.build_id, (unsigned long long)hxk_live.origin, hxk_live.initial_retries);
            }
        }
#endif
#endif
        if (seq >= use + 2u)
            return;
        const uint64_t target = g_f4.next_call > call ? g_f4.next_call : call + 1u;
        f4_key K;
        f4_predict(call, target, &K);
        (void)K0;
        if (!f4_key_ok(K, f4_var_tab[g_f4.var]))
        {
            g_f4c.key_bad++;
            if (!g_f4.said_key)
            {
                g_f4.said_key = true;
                static const char *const nm[4] = {"colour", "depth", "motion", "TAA out"};
                F4L("the game's images are not what the chain %s is made for (render %ux%u output %ux%u) - no block "
                    "(said once):\n",
                    f4_var_tab[g_f4.var].name, K.lw, K.lh, K.ow, K.oh);
                for (int i = 0; i < 4; i++)
                    F4L("    %-7s fmt %u | %08x %08x %08x %08x %08x %08x %08x %08x\n", nm[i], (K.w[i][1] >> 20) & 0x1ffu,
                        K.w[i][0], K.w[i][1], K.w[i][2], K.w[i][3], K.w[i][4], K.w[i][5], K.w[i][6], K.w[i][7]);
            }
            return;
        }
        if (!f4_build_slot(seq, K))
        {
            g_f4c.build_fails++;
#if G6_PRISM5_FSR31
            if (f4_fam_p5(f4_var_tab[g_f4.var].family))
                __atomic_fetch_add(&g_f4c.p5_build_fails, 1ull, __ATOMIC_RELAXED);
#endif
            return;
        }
        g_f4.next_call = target + 1u;
        g_f4c.builds++;
        __atomic_store_n(&g_f4_built, seq, __ATOMIC_RELEASE);
    }
}

/* F4d, for the menu (menu.inc, any thread; the table is constant): is there a chain of `family` (0 FSR4, 1 FSR4 FULL,
 * -1 either) for this size pair */
static bool f4_has_pair(int family, uint32_t lw, uint32_t lh, uint32_t ow, uint32_t oh)
{
    for (int v = 0; v < F4_NVAR; v++)
        if ((family < 0 ? !f4_fam_p5(f4_var_tab[v].family) : f4_var_tab[v].family == family) && f4_var_tab[v].lw == lw && f4_var_tab[v].lh == lh &&
            f4_var_tab[v].ow == ow && f4_var_tab[v].oh == oh && !g_f4.left_out[v])
            return true;
    return false;
}
/* ... and the family's pairs into one output as one help line, from the table: "FSR4: 1080/1116/1188/1260p → 1440p."
 * (the render heights rising). F4g: one output a line - the output running (out_h 2160: 4K, anything else: 1440p) -
 * since all of them no longer fit the help's width, and the line then names only what can run at this output.
 * Written once per family and output; the same bytes whoever writes them. */
/* F4j: a chain's render height the menu can reach at this launch - the launch render, or 1080 / 720 below it where the
 * Render row exists (a 1440p or 1080p launch); every height before the bring-up knows the launch */
static bool f4_pair_reachable(uint32_t lh)
{
    const uint32_t boot = g_ul_boot_rh;
    if (!__atomic_load_n(&g_ul_ready, __ATOMIC_ACQUIRE) || boot == 0u || lh == boot)
        return true;
    return (boot == 1440u || boot == 1080u) && lh < boot && (lh == 1080u || lh == 720u);
}
/* the menu: the running pair's chain is loading, or its load failed (f4_load.h) */
static bool f4_load_note(int family, const uint32_t sz[4], char *l1, size_t c1, const char **l2)
{
    for (int v = 0; v < F4_NVAR; v++)
        if (f4_var_tab[v].family == family && f4_var_tab[v].lw == sz[0] && f4_var_tab[v].lh == sz[1] &&
            f4_var_tab[v].ow == sz[2] && f4_var_tab[v].oh == sz[3])
        {
            if (f4_load_text(v, l1, c1, l2))
                return true;
            if (const char *why = __atomic_load_n(&g_f4.failure[v], __ATOMIC_ACQUIRE))
            {
                if (!strcmp(why, "NOT ENOUGH MEMORY"))
                {
                    snprintf(l1, c1, "%s", why);
                    *l2 = "GAME TAA runs. More free memory triggers a retry.";
                    return true;
                }
                snprintf(l1, c1, "Not loaded: %s.", why);
                *l2 = "GAME TAA shows. To retry: GAME TAA, then this again.";
                return true;
            }
        }
    return false;
}
static const char *f4_pairs_text(int family, uint32_t out_h)
{
#if G6_HELIXSR_BYOF
    if (family == 2)
        return hx_byof_pairs_help(out_h);
#if G6_HX_FAST
    if (family == 5)
        return hx_fast_pairs_help(out_h);
#endif
#if G6_HELIXSR_K_BYOF
    if (family == 4)
    {
        static const char *const help[] = {
            "Needs a K pack for 1440p.", "K HYBRID: 720p to 1440p, then 4K.",
            "K HYBRID: 1080p to 1440p, then 4K.", "K HYBRID: 720/1080p to 1440p, then 4K."
        };
        return help[hxk_input_mask()];
    }
    if (family == 3)
        return hxk_f4_pairs_help(out_h);
#endif
#endif
    static char text[2][2][96];
    static volatile int done[2][2] = {{0, 0}, {0, 0}};
    const int f = family ? 1 : 0, o = out_h == 2160u ? 1 : 0;
    if (__atomic_load_n(&done[f][o], __ATOMIC_ACQUIRE))
        return text[f][o];
    const uint32_t oh = o ? 2160u : 1440u;
    char t[96];
    /* F4m: the native AA pair (render = output) only while the line still fits the help's width (before the bring-up
     * every height is listed: 720/1080/1116/1188/1260/1440*p is 1079 px of the 848) */
    for (int skip_native = 0; skip_native < 2; skip_native++)
    {
        int n = snprintf(t, sizeof(t), "%s:", f ? "FSR4" : "FSR4-SOLIZ"); /* the menu's names (MD_UPS_NAMES) */
        uint32_t last_lh = 0;
        bool star = false;
        for (int k = 0; k < F4_NVAR && n < (int)sizeof(t) - 48; k++)
        {
            uint32_t lh = UINT32_MAX;
            int at = -1;
            for (int v = 0; v < F4_NVAR; v++)
                if (f4_var_tab[v].family == f && f4_var_tab[v].oh == oh && f4_var_tab[v].lh > last_lh &&
                    f4_var_tab[v].lh < lh && (!skip_native || !f4_native(f4_var_tab[v])) &&
                    f4_pair_reachable(f4_var_tab[v].lh)) /* F4j: only what this launch can reach (the text's width) */
                    lh = f4_var_tab[v].lh, at = v;
            if (lh == UINT32_MAX)
                break;
            const bool un = f4_untrained(f4_var_tab[at]); /* "720*" into 4K: above the student's 2.0x; "1440*": 1.0x */
            star = star || un;
            n += snprintf(t + n, sizeof(t) - (size_t)n, "%s%u%s", last_lh ? "/" : " ", lh, un ? "*" : "");
            last_lh = lh;
        }
        if (!last_lh)
            snprintf(t + n, sizeof(t) - (size_t)n, " no chain into %s.", o ? "4K" : "1440p");
        else
            snprintf(t + n, sizeof(t) - (size_t)n, "p → %s.%s", o ? "4K" : "1440p", star ? " *untrained ratio." : "");
        if (md_text_w(MF_HELP, t, 0.f) <= (float)(MD_W - 2 * MD_L))
            break;
    }
    memcpy(text[f][o], t, sizeof(t));
    if (__atomic_load_n(&g_ul_ready, __ATOMIC_ACQUIRE)) /* F4j: kept once the launch is known */
        __atomic_store_n(&done[f][o], 1, __ATOMIC_RELEASE);
    return text[f][o];
}
/* F4d: the render the game runs at = the launch profile it was patched with (native/one/patches.inc gp_res_profile),
 * unless the live render switch changed it since */
static void f4_log_profile(const char *when, uint32_t lw, uint32_t lh, uint32_t ow, uint32_t oh)
{
    const char *const prof = lw == 2560u && lh == 1440u   ? "QUALITY 1440P (the game's own)"
                             : lw == 2240u && lh == 1260u ? "BALANCED 1260P"
                             : lw == 2112u && lh == 1188u ? "FAST 1188P"
                             : lw == 1984u && lh == 1116u ? "PERF 1116P"
                             : lw == 1920u && lh == 1080u ? "PERF 1080P (or the live Render row)"
                             : lw == 1280u && lh == 720u  ? "PERF 720P (or the live Render row)"
                                                          : "none of the launch profiles";
    /* F4g: a launch profile without the launch upscale lowers the post chain with the render (patches.inc): the
     * game's upscaler then has the same size in and out, and there is no upscale step for FSR4 to replace */
    const char *const hint =
        !(lw == ow && lh == oh) ? ""
        : lw == 2560u ? " (render = output: FSR4 / FSR4 FULL run as native AA (F4m); GAME TAA is the game's plain "
                        "TAA)"
                      : " (render = output at launch: pick GAME TAA / FSR4 - the Output row raises the post chain to "
                        "1440p or 4K through the game's reset (F4j), or Game patches: Launch upscale TO 1440P for no "
                        "reset)";
    char s[640];
    snprintf(s, sizeof(s),
             "launch profile (%s): the game renders %ux%u, its upscaler's output is %ux%u - %s; launched at a render "
             "height of %u; chains for this pair: FSR4 %s, FSR4 FULL %s%s",
             when, lw, lh, ow, oh, prof, g_ul_boot_rh, f4_has_pair(0, lw, lh, ow, oh) ? "yes" : "NO",
             f4_has_pair(1, lw, lh, ow, oh) ? "yes" : "NO",
             hint);
    F4L("%s\n", s);
    flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 F4d: %s\n", s);
}

/* the Upscaler row's pick, from its switches: what Frame gen's memory is sized for */
static int f4_picked_mode()
{
    if (!sw_on(UL_FLAG_TAA)) return 0;
#if G6_HELIXSR_K_BYOF
    if (sw_on(HXK_HYBRID_FLAG)) return 5;
    if (sw_on(HXK_BYOF_FLAG)) return 4;
#endif
#if G6_HX_FAST
    if (sw_on(HX_FAST_FLAG)) return 6;
#endif
#if G6_HELIXSR_BYOF
    if (sw_on(HX_BYOF_FLAG)) return 3;
#endif
#if G6_PRISM5_FSR31
    /* the last in line: any other upscaler's switch wins, and a comparison capture's GAME TAA shot stays the game's */
    if (!sw_on(F4_FLAG_FULL) && !sw_on(F4_FLAG) && sw_on(P5_FSR31_FLAG) && !f4k_busy())
        return P5_MODE;
#endif
    return sw_on(F4_FLAG_FULL) ? 2 : sw_on(F4_FLAG) ? 1 : 0;
}
/* ... and what shows: none (0) while the menu's R1 compares with ROCKSTAR NATIVE - the game's TAA warms up beside the
 * chain first, then upscale_live.inc asks for the reset */
static int f4_selected_mode()
{
    return ab_compare_on(g_ab) ? 0 : f4_picked_mode();
}
/* F4m: FSR4's reservation with its 1440p-output pairs only (f4_defer) - what it keeps beside a frame generator */
static uint64_t g_f4m_need_1440 = 0;
#if G6_FSR4_FG
/* F4s (fsr4_f4s.inc, included after this file): FSR3 beside FSR4, dry, and the FG block's timestamps */
static void f4s_start(void);   /* module start, after Frame gen READY: the switches and the crash guard */
static void f4s_live_teardown(void); /* live FG OFF teardown */
static void f4s_poll(void);    /* twice a second on the worker: FSR3's build when its rules let it */
static bool f4s_holds_4k(void); /* Output 4K waits while FSR3 is still to be built at the session's start */
static const char *f4s_fz_ask(void); /* fsr4_f4k.inc's frame gen set on the diet store: the freeze capture (step 4) */
/* step 4: the generator of the frames shown (the worker, each block with a generated frame asked): 0 MOTION, 1 FSR3 -
 * the status line's eng= */
static volatile int g_f4s_eng = 0;
#if G6_FSR4_LSFG
/* F4t (fsr4_f4t.inc, G6_FSR4_LSFG=1): LSFG 3.1 beside FSR4 - g_f4s_eng 2 when its frames are shown */
static void f4t_start(void);    /* module start, after f4s_start: the switches and the crash guards */
static void f4t_live_teardown(void); /* live FG OFF teardown */
static void f4t_poll(void);     /* twice a second on the worker, before f4s_poll: LSFG's build */
static bool f4t_holds_4k(void); /* Output 4K waits while LSFG is still to be built at the session's start */
#endif
/* ================================================================ F4i: MOTION frame generation x2 beside FSR4 */
/* The menu's Frame gen row (menu.inc, flag "f4-fg") asks for it at the next launch. Then, at module start:
 *  - FSR4's reservation leaves out the 4K-output pairs, and the Output row stays at 1440P: that memory goes to MOTION;
 *  - f4fg_build sizes one VMA pool exactly - the frame ring (3 x 32 MiB), two output images (2 x 32 MiB) and MOTION's
 *    buffers and images at its 1920x1080 ring (mvfg_spv_f4i.h, ~128 MiB), each as the driver sizes it, placed in the
 *    order they are made - and makes it only if the kernel has it with F4FG_HEADROOM left for the game (Fable's F4i
 *    design: 552 MiB free at a PERF 1080P launch, ~456 MiB for FSR4 + MOTION, ~96 MiB left);
 *  - the LSFG backend as a store only (patch_lsfg_store.py), then MOTION's pipelines and its resources on the frame
 *    worker, every allocation into that pool; then g_f4fg_on: one generated frame a real frame at the most
 *    (loop_label_inline.inc), none in 40 -> 120.
 * Anything short of that: real frames only, as F4h, and the F4 log says why. */
#define F4FG_FLAG "/data/ps5-fg-f4-fg"
#define F4FG_HEADROOM (80ull << 20) /* left free for the game after both pools (the kernel's free blocks, summed) */
#define F4FG_MARGIN (4ull << 20)    /* on top of the placed sizes */
static bool worker_run(void (*fn)(void *), void *arg, uint32_t timeout_ms); /* loop_label_inline.inc (below) */
static bool g_f4fg_asked = false; /* Frame gen ON at launch */
static VmaPool g_f4fg_pool = VK_NULL_HANDLE;
static VmaPool g_f4t_pool = VK_NULL_HANDLE; /* F4t chain, independent of the store */
static uint64_t g_f4fg_pool_bytes = 0;
static uint64_t g_f4fg_need = 0; /* F4m: the pool f4fg_build sized (kept even when it then refused) */
static uint64_t g_f4fg_store_bytes = 0; /* F4n: the store's share of it (the frame ring + the output images, placed first) */
static bool g_f4fg_pool_kept = false;   /* F4n: MOTION failed and left resources in its pool (not given back) */

#define F4N_NO_YIELD_FLAG "/data/ps5-fg-f4n-no-yield" /* F4n off: Frame gen keeps the 4K pairs out, as F4m */

/* the room for this module's own Vulkan memory, which every FSR4 / Frame gen / capture check sizes against: the kernel's
 * free memory on a base PS5 (f4_kernel_free), the device-memory pool's room where the driver has one (a Pro,
 * f4_pool_room - one bump run, so the largest block is the room itself). The rules on top (F4FG_HEADROOM's 80 MiB
 * kept, f5_pick.h's tiers) are unchanged; on a Pro the 80 MiB stay in the pool for the driver's later blocks. */
static void f4fg_free(uint64_t *big, uint64_t *sum)
{
    f4_device_free(big, sum);
}
static uint64_t f4fg_align(uint64_t v, uint64_t a)
{
    return a > 1u ? (v + a - 1u) / a * a : v;
}
/* one image as the driver sizes it (a throw-away image of the same create info, no memory bound), and one buffer */
static bool f4fg_req_image(VkDevice device, uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, uint32_t mips,
                           VkMemoryRequirements *r, VkResult *rc_out = nullptr)
{
    VkImageCreateInfo ici = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = fmt;
    ici.extent = {w, h, 1};
    ici.mipLevels = mips ? mips : 1u;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = usage;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkImage img = VK_NULL_HANDLE;
    const VkResult rc = vkCreateImage(device, &ici, nullptr, &img);
    if (rc_out)
        *rc_out = rc;
    if (rc != VK_SUCCESS || img == VK_NULL_HANDLE)
        return false;
    *r = {};
    vkGetImageMemoryRequirements(device, img, r);
    vkDestroyImage(device, img, nullptr);
    return true;
}
static bool f4fg_req_buffer(VkDevice device, uint64_t bytes, VkMemoryRequirements *r)
{
    VkBufferCreateInfo bci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = bytes;
    bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT; /* mvfg.inc fg_buffer */
    VkBuffer b = VK_NULL_HANDLE;
    if (vkCreateBuffer(device, &bci, nullptr, &b) != VK_SUCCESS || b == VK_NULL_HANDLE)
        return false;
    *r = {};
    vkGetBufferMemoryRequirements(device, b, r);
    vkDestroyBuffer(device, b, nullptr);
    return true;
}
/* placed at the next free byte past *at that its alignment and the buffer-image granularity allow; F4m: align_max,
 * when given, keeps the largest alignment the driver asked for */
static void f4fg_place_req(const VkMemoryRequirements &r, uint64_t gran, uint64_t *at, uint64_t *align_max)
{
    *at = f4fg_align(*at, r.alignment > gran ? r.alignment : gran) + r.size;
    if (align_max && r.alignment > *align_max)
        *align_max = r.alignment;
}
static void f4fg_refuse(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void f4fg_refuse(const char *fmt, ...)
{
    char s[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s, sizeof(s), fmt, ap);
    va_end(ap);
    F4L("F4i: Frame gen NOT built: %s - real frames until retry\n", s);
    flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 F4i: Frame gen NOT built: %s\n", s);
}
/* the Frame gen pool as the driver sizes it, everything in the order the store and mvfg_init make it: F4i's store (frame
 * ring 3 + outputs 2) and MOTION with two pyramids, or F4q's diet store (P - a storage image too - + one output) and one
 * pyramid, or F5's x3 store (diet with x3: P + two outputs by generation, two pyramids), or F5d's x4 store (P + three
 * outputs, f5_fg_layout's pyramids). outs / pyramids / share_l0: f5_pick.h f5_layout (f5_fg_layout gives the session's;
 * the placing is f5_fg_pool, host-tested). 0 when the driver refused a throw-away image or buffer.
 * F5d S0: the driver's own size of a pyramid's level 0 (the [CHUA DO] of THIET-KE-F5D-X4.md 4 - option B's exact MiB)
 * and of its levels 1..9, kept for f4fg_build's F5d line */
static VkMemoryRequirements g_f5d_l0 = {}; /* level 0 of a pyramid, as the last f4fg_size had it */
static uint64_t g_f5d_l19 = 0;             /* levels 1..9 of a pyramid, placed one after another */
static f5_fg_reqs g_f4w_q = {};            /* F4W S0: every part, as the last f4fg_size had them (frame: its `diet`) */
static uint64_t g_f4w_gran = 1;            /* and the buffer-image granularity */
static_assert(FG_LEVELS + 1 <= F5_FG_LEVELS_MAX, "f5_pick.h f5_fg_reqs holds every level of a pyramid");
static uint64_t f4fg_size(VkDevice device, VmaAllocator allocator, bool diet, uint32_t outs, uint32_t pyramids,
                          bool share_l0, uint64_t *store_out, uint64_t *motion_out, uint32_t parts = F5_PARTS_MOTION)
{
    VmaAllocatorInfo vai = {};
    vmaGetAllocatorInfo(allocator, &vai);
    VkPhysicalDeviceProperties pp = {};
    vkGetPhysicalDeviceProperties(vai.physicalDevice, &pp);
    const uint64_t gran = pp.limits.bufferImageGranularity ? pp.limits.bufferImageGranularity : 1u;
    const VkImageUsageFlags ring_use = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                       VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                                       (diet ? VK_IMAGE_USAGE_STORAGE_BIT : 0u); /* patch_lsfg_store.py */
    const VkImageUsageFlags out_use = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    const VkImageUsageFlags fg_use = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT; /* mvfg.inc fg_image */
    VkMemoryRequirements r = {};
    f5_fg_reqs q = {};
    auto take = [&](bool got, f5_req *to) {
        if (got)
            *to = f5_req{r.size, r.alignment};
        return got;
    };
    const uint64_t rn = (uint64_t)FG_RW * FG_RH;
    bool ok = take(f4fg_req_image(device, LSFG_W, LSFG_H, LSFG_FORMAT, ring_use, 1u, &r), &q.frame) &&
              take(f4fg_req_image(device, LSFG_W, LSFG_H, VK_FORMAT_R8G8B8A8_UNORM, out_use, 1u, &r), &q.out) &&
              take(f4fg_req_buffer(device, rn * 8u * 3u, &r), &q.snap) &&
              take(f4fg_req_buffer(device, rn * 4u * 2u, &r), &q.keys) &&
              take(f4fg_req_buffer(device, FG_TAGS_BYTES, &r), &q.tags) &&
              take(f4fg_req_buffer(device, FG_MASK_BYTES, &r), &q.masks) &&
              take(f4fg_req_image(device, FG_RW, FG_RH, VK_FORMAT_R16G16B16A16_SFLOAT, fg_use, 1u, &r), &q.dil);
    {
        uint32_t lw = FG_RW, lh = FG_RH;
        for (int l = 0; l <= FG_LEVELS && ok; l++)
        {
            if (l > 0)
                lw = (lw + 1u) / 2u, lh = (lh + 1u) / 2u;
            ok = take(f4fg_req_image(device, lw, lh, VK_FORMAT_R16G16B16A16_SFLOAT, fg_use, 1u, &r), &q.lvl[l]);
            if (ok && l == 0)
                g_f5d_l0 = r;
        }
        q.nlvl = FG_LEVELS + 1;
    }
    if (!ok)
        return 0;
    /* F4W S0: FSR3's share of the keys (the dry line's lean pools); refused, it stays 0 there and nothing else moves */
    if (take(f4fg_req_buffer(device, rn * 2u, &r), &q.keys23))
        (void)take(f4fg_req_buffer(device, rn * 3u, &r), &q.keys4);
    uint64_t at = 0;
    for (int l = 1; l <= FG_LEVELS; l++)
        f5_place(q.lvl[l], gran, &at);
    g_f5d_l19 = at;
    g_f4w_q = q; /* F4W S0: the parts as the driver sized them, for the F4i line and the dry layouts */
    g_f4w_gran = gran;
    const f5_layout lay = {diet ? 1u : 3u, outs, pyramids, share_l0};
    /* F4W S3: the parts placed - MOTION's whole block (f5_fg_pool, every session but an LSFG one), or LSFG's store
     * alone (F5_PARTS_LSFG: mvfg's tags only, mvfg.inc mvfg_init_store) */
    return f5_fg_pool_parts(&q, gran, lay, parts, F4FG_MARGIN, store_out, motion_out);
}
static uint64_t f4fg_size(VkDevice device, VmaAllocator allocator, const f5_layout &lay, uint64_t *store_out,
                          uint64_t *motion_out, uint32_t parts = F5_PARTS_MOTION)
{
    return f4fg_size(device, allocator, lay.frames == 1u, lay.outs, lay.pyramids, lay.share_l0, store_out, motion_out,
                     parts);
}

/* F4q 2 (THIET-KE-F4Q 2): at module start, before FSR4's reservation - does the diet store fit beside FSR4 with its 4K
 * pairs (all = that reservation)? The kernel's free sum K0 - all - pool >= F4FG_HEADROOM, and the largest block holds
 * each; 8 MiB short is taken from FSR4's 16 MiB margin (rung 2: its largest chain still has 8 left). True: *take is
 * FSR4's reservation. False (short, refused, or /data/ps5-fg-f4q-ring3): F4n's layout (168 + 296, the store given for 4K) */
#define F4Q_RING3_FLAG "/data/ps5-fg-f4q-ring3"
/* F5 (THIET-KE-F5-X3-FSR3.md S2): the menu's Frame gen row at ON X3 - the x3 layout, if the kernel has it: FSR4 with its
 * 1440p pairs only (n1440) + the diet store with two outputs and both pyramids, 80 MiB left for the game. Then Mode
 * 40 -> 120 carries two generated frames a real one (FSR3) and Output stays 1440P. Short: the layout this launch would
 * have had without the switch (the F4q line below says which). The rule itself is f5_pick.h's f5_tier (host-tested) */
#define F5_X3_FLAG "/data/ps5-fg-f4-x3"
/* F5d (THIET-KE-F5D-X4.md S2): the menu's Frame gen row at ON X4 - the x4 layout, if the kernel has it: FSR4 with its
 * 1440p pairs only + the diet store with three outputs (f5_fg_layout's pyramids), 80 MiB left for the game; Output
 * stays 1440P (Output 4K is x2 only). Short: the x3 layout, then the layout this launch would have had without either
 * switch. The x4 layout is the x3 layout and more: g_f5_x3 is set with it, so everything x3 does (the 1440p pairs
 * only, Output held, Mode 40->120 with two) holds there too; g_f5_x4 adds the third output */
#define F5_X4_FLAG "/data/ps5-fg-f4-x4"
#if G6_FSR4_LSFG
#include "f4t_pick.h"
// Latched at launch or live preflight, before charging the store.
static int f4t_v2 = -1;
static f5_lsfg_budget f4fg_lsfg_budget()
{
    int chunks = 0;
    const size_t room = lsfg_heap_room(nullptr, &chunks);
    const float flow = sw_on(F4T_FLAG_FLOW38) ? F4T_FLOW_SMALL : F4T_FLOW_DEFAULT;
    return {f4t_v2 >= 0 ? f5_lsfg4_pool(f4t_v2) : f4t_pool_bytes(LSFG_W, LSFG_H, flow), f4t_prime_cost(room, chunks), F4T_KFREE_NEED};
}
#else
static f5_lsfg_budget f4fg_lsfg_budget() { return {}; }
#endif
static_assert(F5_HEADROOM == F4FG_HEADROOM, "f5_pick.h keeps the game's headroom of f4fg_build");
/* F4o (f5_pick.h f5_tier_one, f4o_pick.h): the Generator row's pick at launch - F5_ONE_* (fsr4_f4s.inc) */
static int f4o_launch_gen(void);
static const char *f4o_live_why(void); /* F4W S2: the legacy layout's switch at module start, or nullptr */
/* F4W S3: LSFG picked, its 4K layout asked - F8: unless /data/ps5-fg-f4t-no4k (fsr4_f4t.inc; false without LSFG) */
static bool f4t_4k_asked(void);
/* F4W S3: an LSFG session's tier - FSR4's 4K pairs kept beside LSFG's store (F5_TIER_LSFG_4K: the Output row open;
 * g_f4o_lsfg stays false, the diet store's BOTH paths as MOTION's), or no layout fits the pick (F5_TIER_NONE: no frame
 * gen this session, never another generator's layout - f4fg_build refuses, f4n_after_fg (b) gives FSR4 its 4K pairs) */
static bool g_f4o_lsfg4k = false;
static bool g_f4o_nogen = false;
/* the menu's memory (menu.inc, just before f4_defer): a block of its own, unless this launch may build FSR3 or LSFG -
 * their images go into the unused part of the allocator's blocks (f4s_place_before, f4t_place_before), which the
 * menu's 64 MiB block leaves them */
static bool f4_menu_own_block(void)
{
#if G6_HELIXSR_BYOF_ONLY
    const bool asked = hx_reserve_fg();
#else
    const bool asked = sw_on(F4FG_FLAG);
#endif
    return !asked || (f4o_launch_gen() == F5_ONE_MOTION && !f4o_live_why());
}
static void f4o_row_poll(void); /* f4_poll: when the Generator row last changed */
static const char *const F4O_GEN_NAME[4] = {"MOTION", "FSR3", "LSFG 3.1", "LSFG 4.0"};
static inline const char *f4o_gen_name(int gen)
{
    return (unsigned)gen < 4u ? F4O_GEN_NAME[gen] : "OTHER";
}
/* F4W S0 (THIET-KE-F4W-ONE-GEN.md 1.3, 6.2): what one generator a session would leave the game, from this launch's own
 * sizes (the parts f4fg_size had the driver size, the kernel now): MOTION x2 beside FSR4's 4K pairs; FSR3 lean (no dilated
 * image, no level 0, its share of the keys) at x2 beside the 4K pairs, at x3 / x4 beside the 1440p pairs only / the 4K
 * pairs; LSFG's store alone beside the 1440p pairs only / the 4K pairs. A log line: nothing is decided by it */
static void f4w_dry_line(uint64_t sum, uint64_t all, uint64_t n1440)
{
    const f5_fg_reqs &q = g_f4w_q;
    if (q.frame.size == 0 || q.out.size == 0)
    {
        F4L("F4o: one generator a session, dry: no sizes (the driver refused a throw-away image or buffer)\n");
        return;
    }
    uint64_t s = 0, m = 0;
    const uint64_t g = g_f4w_gran;
    const uint64_t pm = f5_fg_pool_parts(&q, g, f5_fg_layout(true, false, false), F5_PARTS_MOTION, F4FG_MARGIN, &s, &m);
    const uint32_t pf = q.keys23.size && q.keys4.size ? (uint32_t)F5_PARTS_FSR3
                                                      : (uint32_t)((F5_PARTS_FSR3 & ~F5_P_KEYS_FSR3) | F5_P_KEYS);
    const uint64_t p2 = f5_fg_pool_parts(&q, g, f5_fg_layout(true, false, false), pf, F4FG_MARGIN, &s, &m);
    const uint64_t p3 = f5_fg_pool_parts(&q, g, f5_fg_layout(true, true, false), pf, F4FG_MARGIN, &s, &m);
    const uint64_t p4 = f5_fg_pool_parts(&q, g, f5_fg_layout(true, true, true), pf, F4FG_MARGIN, &s, &m);
    const uint64_t pl = f4fg_lsfg_budget().extra() + f5_fg_pool_parts(&q, g, f5_fg_layout(true, false, false), F5_PARTS_LSFG, F4FG_MARGIN, &s, &m);
    const auto kept = [&](uint64_t fsr4, uint64_t pool) {
        return (double)((int64_t)sum - (int64_t)fsr4 - (int64_t)pool) / 1048576.0;
    };
    char c3[24] = "n/a", c4[24] = "n/a", cl[24] = "n/a"; /* no 1440p-output pair in this build's table */
    if (n1440)
    {
        snprintf(c3, sizeof(c3), "%.1f", kept(n1440, p3));
        snprintf(c4, sizeof(c4), "%.1f", kept(n1440, p4));
        snprintf(cl, sizeof(cl), "%.1f", kept(n1440, pl));
    }
    F4L("F4o: one generator a session, dry: MOTION x2 %.1f | FSR3 x2 %.1f, x3 %s / %.1f, x4 %s / %.1f | LSFG %s / %.1f MiB "
        "kept (%.0f wanted) - pools MOTION %.1f, FSR3 lean x2 %.1f, x3 %.1f, x4 %.1f%s, LSFG %.1f; FSR4 %.1f with its 4K "
        "pairs, %.1f with its 1440p pairs only; the kernel's %.1f (x / y: 1440p pairs only / 4K pairs)\n",
        kept(all, pm), kept(all, p2), c3, kept(all, p3), c4, kept(all, p4), cl, kept(all, pl),
        (double)F4FG_HEADROOM / 1048576.0, (double)pm / 1048576.0, (double)p2 / 1048576.0, (double)p3 / 1048576.0,
        (double)p4 / 1048576.0, q.keys4.size ? "" : " (keys not cut: their share was refused)", (double)pl / 1048576.0,
        (double)all / 1048576.0, (double)n1440 / 1048576.0, (double)sum / 1048576.0);
}
static bool f4q_diet_decide(VkDevice device, VmaAllocator allocator, uint64_t all, uint64_t n1440, uint64_t *take)
{
    uint64_t store = 0, motion = 0;
    const uint64_t pool = f4fg_size(device, allocator, f5_fg_layout(true, false, false), &store, &motion);
    uint64_t big = 0, sum = 0;
    f4fg_free(&big, &sum);
    const bool off = sw_on(F4Q_RING3_FLAG);
    /* F4o: one generator at a time - the layout for the Generator row's pick only: x3 / x4 are FSR3's */
    const int gen = f4o_launch_gen();
    /* F4W S2: one generator a session - that pick is this session's generator; the legacy layout (F4o's live row) only
     * with its switch or a measure that needs two generators built */
    const char *const live_why = f4o_live_why();
    g_f4o_live = live_why != nullptr;
    g_f4o_gen = gen;
    // Only FSR3 has a second generated output in this fork. Never claim x3 on LSFG.
    const bool x3_mode = gen == F5_ONE_FSR3 &&
        f5_mode_asks_x3(sw_on("/data/ps5-fg-patch-120hz"), sw_on("/data/ps5-fg-gens0"),
                        sw_on("/data/ps5-fg-gens1"), sw_on("/data/ps5-fg-patch-fps-unlock"),
                        sw_on("/data/ps5-fg-patch-fps-40"), sw_on("/data/ps5-fg-patch-fps-full"),
                        gen, sw_on(UL_FLAG_OUT4K));
    const bool x4_flag = !off && sw_on(F5_X4_FLAG), x3_flag = !off && (x3_mode || sw_on(F5_X3_FLAG));
    const bool x4_asked = x4_flag && gen == F5_ONE_FSR3;
    const bool x3_asked = x3_flag && gen == F5_ONE_FSR3;
    const bool x3_try = x3_asked || x4_asked; /* ON X4 short falls to x3 */
    uint64_t store3 = 0, motion3 = 0, store4 = 0, motion4 = 0;
    const uint64_t pool3 = x3_try ? f4fg_size(device, allocator, f5_fg_layout(true, true, false), &store3, &motion3) : 0;
    const f5_layout lay4 = f5_fg_layout(true, true, true);
    const uint64_t pool4 = x4_asked ? f4fg_size(device, allocator, lay4, &store4, &motion4) : 0;
    /* the tier: x4 if asked and it fits, then x3 if asked (or x4 was) and it fits, else F4q's rule as it always was
     * (off: no diet pool to try) */
    bool passed = false;
    /* F4W S3: one generator a session - an LSFG pick sizes the pool for LSFG's store alone (no mvfg block: f5_pick.h
     * F5_PARTS_LSFG, the parts the driver sized above) and f5_tier_w tries FSR4's 4K pairs first with
     * /data/ps5-fg-f4t-4k, then its 1440p pairs; neither fits: no frame gen this session, never MOTION's layout.
     * MOTION and FSR3 picks, and the legacy layout: f5_tier_one, to the byte (FSR3's lean pools are S4) */
    const bool lean = !g_f4o_live && f5_is_lsfg(gen);
    uint64_t store_l = 0, tags_l = 0;
    const uint64_t pool_l = lean && !off && pool ? f5_fg_pool_parts(&g_f4w_q, g_f4w_gran, f5_fg_layout(true, false, false),
                                                                   F5_PARTS_LSFG, F4FG_MARGIN, &store_l, &tags_l)
                                                 : 0;
    const auto lsfg = lean ? f4fg_lsfg_budget() : f5_lsfg_budget{};
    const bool l4k_asked = lean && f4t_4k_asked();
    int tier = F5_TIER_F4N;
    if (lean)
    {
        const f5_pools pp = {off ? 0 : pool, pool3, pool4, pool_l};
        const f5_asks aa = {x3_flag, x4_flag, l4k_asked};
        tier = f5_tier_w(lsfg.fits(sum, big) ? sum - lsfg.extra() : 0, big, all, n1440, pp, aa, gen, &passed, take);
    }
    else
        tier = f5_tier_one(sum, big, all, n1440, off ? 0 : pool, pool3, pool4, x3_flag, x4_flag, gen, &passed, take);
    g_f5_x4 = tier == F5_TIER_X4;
    g_f5_x3 = tier == F5_TIER_X3 || g_f5_x4;
    g_f4o_lsfg = tier == F5_TIER_LSFG;
    g_f4o_lsfg4k = tier == F5_TIER_LSFG_4K;
    g_f4o_nogen = lean && tier == F5_TIER_NONE;
    g_fg_nomotion = lean && (g_f4o_lsfg || g_f4o_lsfg4k); /* mvfg.inc: mvfg_init makes LSFG's parts only */
    g_f5_x4_asked = x4_asked; /* F5d S7: the menu's ON X4 help (asked and short) */
    if (g_f4o_live)
    {
        F4L("F4o: one generator at a time - the Generator row at launch: %s; the layout is sized for it alone (MOTION: x2; "
            "FSR3: x2 / x3 / x4 as asked; LSFG: FSR4's 1440p pairs + the x2 store). FSR3 and LSFG are built only while the "
            "row picks them, each freed when the row leaves it - F4W's legacy layout (%s): the row switches live\n",
            f4o_gen_name(gen), live_why);
        flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 F4o: legacy layout (%s): the Generator row switches live\n",
             live_why);
    }
    else
    {
        F4L("F4o: one active generator - built for %s (the row at launch); a generator change drains the current layout before rebuilding\n",
            f4o_gen_name(gen));
        flog("/data/ps5-framegen-logs/ps5-worker.txt",
             "fsr4 F4o: one active generator - built for %s (the row at launch); generator changes drain before rebuilding\n",
             f4o_gen_name(gen));
    }
    f4w_dry_line(sum, all, n1440); /* F4W S0: the layouts one generator a session would have (a log line) */
    if (passed)
    {
        F4L("F4o: %s%s%s passed over: x3 / x4 are FSR3's (two / three generated frames a real one), the row is %s (one a "
            "block) - the x2 store (pool %.1f MiB) and the rule below\n",
            x3_flag ? F5_X3_FLAG : "", x3_flag && x4_flag ? " and " : "", x4_flag ? F5_X4_FLAG : "", f4o_gen_name(gen),
            (double)pool / 1048576.0);
        flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 F4o: x3 / x4 asked, the Generator is %s at launch: x2 layout\n",
             f4o_gen_name(gen));
    }
    if (lean)
    {
        /* F4W S3: the LSFG pick's layout (THIET-KE-F4W-ONE-GEN.md 2.1): FSR4 with its 4K pairs (LSFG_4K, asked) or its
         * 1440p pairs only + the store alone - or no frame gen this session */
        const bool k4 = tier == F5_TIER_LSFG_4K;
        const uint64_t fsr4 = k4 ? all : n1440;
        const int64_t keptl = (int64_t)sum - (int64_t)fsr4 - (int64_t)pool_l - (int64_t)lsfg.extra();
        const int64_t kept4 = (int64_t)sum - (int64_t)all - (int64_t)pool_l - (int64_t)lsfg.extra();
        if (g_f4o_nogen)
        {
            const int64_t short1 = (int64_t)F4FG_HEADROOM - keptl;
            F4L("F4o: LSFG at launch: no layout fits - FSR4 with its 1440p pairs only %.1f + pool %.1f (store %.1f, no mvfg "
                "block) of the kernel's %.1f (largest block %.1f): the game would keep %.1f (%.0f wanted; %s) - no frame gen "
                "this session: real frames only, FSR4 and Output 4K as without frame gen (one generator a session: never "
                "MOTION's layout in its place)\n",
                (double)n1440 / 1048576.0, (double)pool_l / 1048576.0, (double)store_l / 1048576.0,
                (double)sum / 1048576.0, (double)big / 1048576.0, keptl > 0 ? (double)keptl / 1048576.0 : 0.0,
                (double)F4FG_HEADROOM / 1048576.0,
                off      ? "OFF by " F4Q_RING3_FLAG ": no diet store"
                : !pool_l ? "the driver refused a throw-away image while sizing the store"
                : !n1440  ? "this build's table has no 1440p-output pair"
                : short1 > 0 ? "short of the game's 80"
                             : "the largest block");
            flog("/data/ps5-framegen-logs/ps5-worker.txt",
                 "fsr4 F4o: LSFG at launch: no layout fits - no frame gen this session (real frames only)\n");
            return false; /* f4fg_build refuses (g_f4o_nogen); FSR4 takes its 4K pairs back (f4n_after_fg (b)) */
        }
        char why[160];
        if (k4)
            snprintf(why, sizeof(why), "LSFG: Output 4K open");
        else if (l4k_asked)
            snprintf(why, sizeof(why), "LSFG: Output held at 1440P (with the 4K pairs the game would keep %.1f)",
                     kept4 > 0 ? (double)kept4 / 1048576.0 : 0.0);
        else
            snprintf(why, sizeof(why), "LSFG: Output held at 1440P (/data/ps5-fg-f4t-no4k), FSR4's 4K pairs (%.1f MiB) left "
                                       "free for LSFG's build and the game",
                     all > n1440 ? (double)(all - n1440) / 1048576.0 : 0.0);
        F4L("F4o: LSFG at launch: FSR4 %.1f + pool %.1f (store %.1f, no mvfg block: tags %.2f) of the kernel's %.1f "
            "(largest block %.1f): the game keeps %.1f (%.0f wanted) - %s\n",
            (double)fsr4 / 1048576.0, (double)pool_l / 1048576.0, (double)store_l / 1048576.0,
            (double)tags_l / 1048576.0, (double)sum / 1048576.0, (double)big / 1048576.0,
            keptl > 0 ? (double)keptl / 1048576.0 : 0.0, (double)F4FG_HEADROOM / 1048576.0, why);
        flog("/data/ps5-framegen-logs/ps5-worker.txt",
             "fsr4 F4o: LSFG at launch: FSR4 %.1f + pool %.1f (store %.1f, no mvfg block): the game keeps %.1f - %s\n",
             (double)fsr4 / 1048576.0, (double)pool_l / 1048576.0, (double)store_l / 1048576.0,
             keptl > 0 ? (double)keptl / 1048576.0 : 0.0, k4 ? "Output 4K open" : "Output held at 1440P");
        return true; /* the diet store's paths: P and one output, LSFG's store alone */
    }
    if (g_f4o_lsfg)
    {
        const int64_t keptl = (int64_t)sum - (int64_t)n1440 - (int64_t)pool;
        F4L("F4o: LSFG at launch: FSR4 with its 1440p pairs only %.1f + pool %.1f (store %.1f - previous frame 1 x %ux%u + "
            "output 1 x %ux%u; MOTION %.1f, one pyramid) of the kernel's %.1f (largest block %.1f): the game keeps %.1f "
            "(%.0f wanted) - LSFG: Output held at 1440P (LSFG runs there), FSR4's 4K pairs (%.1f MiB) left free for LSFG's "
            "build and the game\n",
            (double)n1440 / 1048576.0, (double)pool / 1048576.0, (double)store / 1048576.0, LSFG_W, LSFG_H, LSFG_W, LSFG_H,
            (double)motion / 1048576.0, (double)sum / 1048576.0, (double)big / 1048576.0,
            keptl > 0 ? (double)keptl / 1048576.0 : 0.0, (double)F4FG_HEADROOM / 1048576.0,
            all > n1440 ? (double)(all - n1440) / 1048576.0 : 0.0);
        flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 F4o: LSFG layout (FSR4 1440p pairs + the x2 store)\n");
        return true; /* the diet store's paths, one output and one pyramid */
    }
    if (f5_is_lsfg(gen))
        F4L("F4o: LSFG at launch: FSR4's 1440p pairs + the x2 store do not fit (%s) - the x2 rule below, as MOTION\n",
            !pool ? "the diet store was refused or switched off" : !n1440 ? "no 1440p-output pair" : "the game's 80 MiB");
    if (x4_asked)
    {
        const int64_t kept4 = (int64_t)sum - (int64_t)n1440 - (int64_t)pool4;
        /* how much was missing: the game's 80 MiB, or the largest block */
        const int64_t short_sum = (int64_t)F4FG_HEADROOM - kept4;
        const int64_t short_big = (int64_t)(n1440 > pool4 ? n1440 : pool4) - (int64_t)big;
        const int64_t short4 = short_sum > short_big ? short_sum : short_big;
        char why[200];
        if (g_f5_x4)
            snprintf(why, sizeof(why), "X4: up to three generated frames a real one (FSR3), Output held at 1440P");
        else if (!pool4)
            snprintf(why, sizeof(why), "SHORT: the driver refused a throw-away image while sizing the x4 store - x3 next");
        else if (!n1440)
            snprintf(why, sizeof(why), "SHORT: this build's table has no 1440p-output pair - x3 next");
        else
            snprintf(why, sizeof(why), "SHORT by %.1f MiB (%s) - x3 next", short4 > 0 ? (double)short4 / 1048576.0 : 0.0,
                     short_sum >= short_big ? "the game's 80" : "the largest block");
        F4L("F5: x4 asked (" F5_X4_FLAG "): FSR4 with its 1440p pairs only %.1f + pool %.1f (store %.1f - previous frame "
            "1 x %ux%u + outputs %u x %ux%u; MOTION %.1f, %u pyramids%s) of the kernel's %.1f (largest block %.1f): the "
            "game would keep %.1f (%.0f wanted) - %s\n",
            (double)n1440 / 1048576.0, (double)pool4 / 1048576.0, (double)store4 / 1048576.0, LSFG_W, LSFG_H, lay4.outs,
            LSFG_W, LSFG_H, (double)motion4 / 1048576.0, lay4.pyramids, lay4.share_l0 ? ", level 0 shared" : "",
            (double)sum / 1048576.0, (double)big / 1048576.0, kept4 > 0 ? (double)kept4 / 1048576.0 : 0.0,
            (double)F4FG_HEADROOM / 1048576.0, why);
        flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 F5: x4 asked - %s\n",
             g_f5_x4 ? "X4 layout (FSR4 1440p pairs + the x4 store)" : "SHORT: x3 tried next");
        if (g_f5_x4)
            return true; /* the diet store's paths, with the second and third outputs and pyramids (level 0 shared) */
    }
    if (x3_try)
    {
        const int64_t kept3 = (int64_t)sum - (int64_t)n1440 - (int64_t)pool3;
        F4L("F5: %s: FSR4 with its 1440p pairs only %.1f + pool %.1f (store %.1f - previous frame "
            "1 x %ux%u + outputs 2 x %ux%u; MOTION %.1f, two pyramids) of the kernel's %.1f (largest block %.1f): the game "
            "would keep %.1f (%.0f wanted) - %s\n",
            x3_asked ? "x3 asked (" F5_X3_FLAG ")" : "x3 tried (x4 asked and short)", (double)n1440 / 1048576.0,
            (double)pool3 / 1048576.0, (double)store3 / 1048576.0, LSFG_W, LSFG_H, LSFG_W,
            LSFG_H, (double)motion3 / 1048576.0, (double)sum / 1048576.0, (double)big / 1048576.0,
            kept3 > 0 ? (double)kept3 / 1048576.0 : 0.0, (double)F4FG_HEADROOM / 1048576.0,
            g_f5_x3  ? "X3: two generated frames a real one in Mode 40->120 (FSR3), Output held at 1440P"
            : !pool3 ? "SHORT: the driver refused a throw-away image while sizing the x3 store - the layout below"
            : !n1440 ? "SHORT: this build's table has no 1440p-output pair - the layout below"
                     : "SHORT: the layout below (x2), as without the switch");
        flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 F5: x3 %s - %s\n", x3_asked ? "asked" : "tried",
             g_f5_x3 ? "X3 layout (FSR4 1440p pairs + the x3 store)" : "SHORT: this launch's x2 layout");
        if (g_f5_x3)
            return true; /* the diet store's paths, with the second output and pyramid */
    }
    const char *v = "SHORT: Frame gen gives its store for 4K (F4n)";
    const bool ok = tier == F5_TIER_BOTH || tier == F5_TIER_BOTH_M8;
    if (off)
        v = "OFF by " F4Q_RING3_FLAG ": Frame gen gives its store for 4K (F4n)";
    else if (!pool)
        v = "SHORT: the driver refused a throw-away image while sizing the diet store - F4n's layout";
    else if (tier == F5_TIER_BOTH)
        v = "BOTH: Output 4K and Frame gen together";
    else if (tier == F5_TIER_BOTH_M8)
        v = "BOTH (margin 8): FSR4's margin 16 -> 8 MiB, Output 4K and Frame gen together";
    const int64_t kept = (int64_t)sum - (int64_t)*take - (int64_t)pool;
    F4L("F4q: 4K with Frame gen: FSR4 %.1f + pool %.1f (store %.1f - previous frame 1 x %ux%u + output 1 x %ux%u; MOTION "
        "%.1f, one pyramid) of the kernel's %.1f (largest block %.1f): the game keeps %.1f (%.0f wanted) - %s\n",
        (double)*take / 1048576.0, (double)pool / 1048576.0, (double)store / 1048576.0, LSFG_W, LSFG_H, LSFG_W, LSFG_H,
        (double)motion / 1048576.0, (double)sum / 1048576.0, (double)big / 1048576.0,
        kept > 0 ? (double)kept / 1048576.0 : 0.0, (double)F4FG_HEADROOM / 1048576.0, v);
    return ok;
}

static uint64_t f4_selected_bytes(unsigned render, unsigned output)
{
    const int family = f4_picked_mode() - 1;
    for (int v = 0; v < F4_NVAR; ++v)
    {
        const f4_variant &V = f4_var_tab[v];
        if ((int)V.family != family || V.lh != render || V.oh != output) continue;
#if G6_F4_EXTERNAL
        if (family < 2 && !f4_ext_available(family)) return 0;
#endif
        if (family >= 2 && !V.scratch) return 0;
        return f4_variant_pool_bytes(v);
    }
    return 0; // GAME TAA or unavailable pair
}

/* module start (or live toggle on frame worker): the FG pool, the store and MOTION - or nothing */
static f4_retry fg_retry;
static uint64_t fg_retry_block, fg_retry_need;
static void f4fg_build(VkDevice device, VmaAllocator allocator, bool on_worker = false)
{
    if (g_f4fg_pool_kept || g_f4fg_pool)
    {
        f4fg_refuse("previous pool still holds allocations");
        return;
    }
    if (g_f4o_nogen)
    {
        /* F4W S3: LSFG picked at launch and no layout fits it (f4q_diet_decide's F4o line): one generator a session -
         * no MOTION in its place */
        f4fg_refuse("LSFG was picked at launch and no layout fits it (the F4o line above) - one generator a session: no "
                    "MOTION in its place");
        return;
    }
    /* Launch and output checks precede allocation. A live 16:9 source above the ring
     * uses PASS 0 reduction. Snapshot-only modes still check their own render at record time. */
    uint32_t z[4] = {0u, 0u, 0u, 0u};
    if (mv_plausible(MV_OBJ_FALLBACK))
        for (int i = 0; i < 4; i++)
            z[i] = ul_ld32(MV_OBJ_FALLBACK, 0x44 + 4 * i);
    const bool sized = z[0] >= 256u && z[1] >= 144u && z[2] >= 180u && z[3] >= 180u &&
                       z[0] <= 7680u && z[1] <= 7680u && z[2] <= 7680u && z[3] <= 7680u;
    if (!sized)
    {
        f4fg_refuse("the game's upscaler holds no plausible sizes at module start (%u x %u -> %u x %u)", z[0], z[1], z[2],
                    z[3]);
        return;
    }
    const bool fits = z[0] <= FG_RW && z[1] <= FG_RH;
    const bool reducible = z[0] <= 2560u && z[1] <= 1440u && z[0] * 9u == z[1] * 16u;
    if (!fits && !reducible)
    {
        f4fg_refuse("this launch renders %u x %u, above MOTION's %u x %u ring beside FSR4 - Launch resolution PERF 1080P or "
                    "PERF 720P, or QUALITY 1440P for live MOTION, FSR3 or LSFG",
                    z[0], z[1], FG_RW, FG_RH);
        return;
    }
    const bool diet = g_f4q_diet; /* F4q: the diet store (f4_defer decided it before FSR4's reservation) */
    const bool x3 = g_f5_x3;      /* F5: with two outputs and both pyramids; FSR4 holds no 4K pair then */
    if (!((z[2] == 2560u && z[3] == 1440u) || (diet && !x3 && z[2] == 3840u && z[3] == 2160u)))
    {
        f4fg_refuse("the game's upscaler outputs %u x %u, not the 1440p FSR4 runs at beside Frame gen%s", z[2], z[3],
                    x3 ? " x3 (F5: FSR4 keeps its 1440p pairs only)" : diet ? " (or 4K with the diet store)" : "");
        return;
    }
    /* 2. the pool's size: everything the store and mvfg_init make, as the driver sizes it, in that order */
    VmaAllocatorInfo vai = {};
    vmaGetAllocatorInfo(allocator, &vai);
    uint64_t store_bytes = 0, motion_bytes = 0;
    const bool x4 = g_f5_x4; /* F5d: and a third output (g_f5_x3 is true with it) */
    const f5_layout lay = f5_fg_layout(diet, x3, x4);
    const bool lean = g_fg_nomotion; /* F4W S3: an LSFG session - LSFG's store alone, mvfg's tags (mvfg_init_store) */
    const uint64_t need =
        f4fg_size(device, allocator, lay, &store_bytes, &motion_bytes, lean ? (uint32_t)F5_PARTS_LSFG : F5_PARTS_MOTION);
    if (!need)
    {
        f4fg_refuse("the driver refused a throw-away image or buffer while sizing the pool");
        return;
    }
    g_f4fg_store_bytes = store_bytes; /* F4n */
    g_f4fg_need = need;
    /* 3. the kernel must have it in one block, and the game keep F4FG_HEADROOM after it */
    uint64_t big = 0, sum = 0;
    f4fg_free(&big, &sum);
    char pyr[80];
    if (lean)
        snprintf(pyr, sizeof(pyr), ", tags only: no MOTION this session (F4W, LSFG picked at launch)");
    else if (x4)
        snprintf(pyr, sizeof(pyr), ", %u pyramids%s (F5d x4 on the diet store)", lay.pyramids,
                 lay.share_l0 ? ", level 0 shared" : "");
    else
        snprintf(pyr, sizeof(pyr), "%s",
                 x3 ? ", two pyramids (F5 x3 on the diet store)" : diet ? ", one pyramid (F4q diet)" : "");
    F4L("F4i: Frame gen pool: %.1f MiB (the store %.1f - %s %ux%u + outputs %d x %ux%u; MOTION %.1f at its %ux%u "
        "ring%s; + %.0f margin); the kernel has %.1f MiB in its largest block, %.1f MiB free in all; after the pool the game "
        "would keep %.1f MiB (at least %.0f wanted) | mvfg parts: snapshot %.2f, keys %.2f, masks %.2f, dilated %.2f, "
        "level 0 %.2f, levels 1..%d %.2f MiB\n",
        (double)need / 1048576.0, (double)store_bytes / 1048576.0, diet ? "previous frame 1 x" : "frame ring 3 x", LSFG_W,
        LSFG_H, (int)lay.outs, LSFG_W, LSFG_H, (double)motion_bytes / 1048576.0, FG_RW, FG_RH, pyr,
        (double)F4FG_MARGIN / 1048576.0, (double)big / 1048576.0,
        (double)sum / 1048576.0, sum > need ? (double)(sum - need) / 1048576.0 : 0.0, (double)F4FG_HEADROOM / 1048576.0,
        (double)g_f4w_q.snap.size / 1048576.0, (double)g_f4w_q.keys.size / 1048576.0,
        (double)g_f4w_q.masks.size / 1048576.0, (double)g_f4w_q.dil.size / 1048576.0,
        (double)g_f4w_q.lvl[0].size / 1048576.0, FG_LEVELS, (double)g_f5d_l19 / 1048576.0);
    /* F5d S0: a pyramid's level 0 as the driver sizes it - option B's exact MiB (THIET-KE-F5D-X4.md 4, 8) */
    F4L("F5d: MOTION's pyramid as the driver sizes it: level 0 (%ux%u RGBA16F) %.2f MiB, alignment %llu KiB (%.2f MiB "
        "raw); levels 1..%d %.2f MiB placed - a pyramid %.2f MiB, one sharing level 0 (x4, option B) %.2f MiB\n",
        FG_RW, FG_RH, (double)g_f5d_l0.size / 1048576.0, (unsigned long long)(g_f5d_l0.alignment >> 10),
        (double)((uint64_t)FG_RW * FG_RH * 8u) / 1048576.0, FG_LEVELS, (double)g_f5d_l19 / 1048576.0,
        (double)(g_f5d_l0.size + g_f5d_l19) / 1048576.0, (double)g_f5d_l19 / 1048576.0);
    // The selected chain is charged only once. Existing pools already reduce free memory.
    const bool to4k = sw_on(UL_FLAG_OUT4K) && !x3 && !g_f4o_lsfg;
    const unsigned rh = sw_on(UL_FLAG_720) ? 720u : sw_on(UL_FLAG_1080) ||
        (!on_worker && to4k && z[1] > 1080u) ? 1080u : z[1];
    const unsigned oh = to4k ? 2160u : 1440u;
    const uint64_t pair = f4_selected_bytes(rh, oh);
    const uint64_t pending = g_f4.pool_bytes >= pair ? 0 : pair;
    const uint64_t recoverable = pending && !g_drv_pool_bytes ? g_f4.pool_bytes : 0;
    F4L("FG admission: render %u output %u, selected pair %.1f MiB, FG %.1f MiB, free %.1f MiB\n",
        rh, oh, (double)pair / 1048576.0, (double)need / 1048576.0, (double)sum / 1048576.0);
    fg_retry_block = pending > recoverable + need ? pending - recoverable : need;
    const auto lsfg = lean ? f4fg_lsfg_budget() : f5_lsfg_budget{};
    if (lean)
        F4L("FG admission: additional LSFG chain %.1f, compiler chunk %.1f, build reserve %.1f MiB\n",
            (double)lsfg.chain / 1048576., (double)lsfg.prime / 1048576., (double)lsfg.scratch / 1048576.);
    fg_retry_need = need + pending - recoverable + lsfg.extra();
    if (big < need || big + recoverable < pending || sum + recoverable < need + pending ||
        !lsfg.fits(sum + recoverable - need - pending, big))
    {
        __atomic_store_n(&g_f4fg_low_memory, true, __ATOMIC_RELEASE);
        f4fg_refuse("not enough memory for the selected pair and FG: the FG pool needs %.1f MiB in one block (the largest is %.1f) and %.0f MiB "
                    "must stay free for the game (%.1f would)",
                    (double)need / 1048576.0, (double)big / 1048576.0, (double)F4FG_HEADROOM / 1048576.0,
                    sum > need ? (double)(sum - need) / 1048576.0 : 0.0);
        return;
    }
    /* 4. the pool: one block, made now, kept for the session (FSR4's way) */
    VmaAllocationCreateInfo aci = {};
    aci.usage = VMA_MEMORY_USAGE_CPU_TO_GPU;
    uint32_t type = 0;
    VkResult r = vmaFindMemoryTypeIndex(allocator, ~0u, &aci, &type);
    VmaPoolCreateInfo pci = {};
    pci.memoryTypeIndex = type;
    pci.blockSize = need;
    pci.minBlockCount = 1;
    pci.maxBlockCount = 1;
    VmaPool pool = VK_NULL_HANDLE;
    if (r == VK_SUCCESS)
        r = vmaCreatePool(allocator, &pci, &pool);
    if (r != VK_SUCCESS || pool == VK_NULL_HANDLE)
    {
        __atomic_store_n(&g_f4fg_low_memory, true, __ATOMIC_RELEASE);
        f4fg_refuse("the pool of %.1f MiB could not be made (%d)", (double)need / 1048576.0, (int)r);
        f4_mem_report("after the failed Frame gen pool", need, true);
        return;
    }
    /* 5. the store, from the pool */
    g_alloc_pool = pool;
    lsfg::Backend *const b = new lsfg::Backend();
    std::string err;
    bool store_ok = b->CreateStore(vai.physicalDevice, device, allocator, LSFG_W, LSFG_H, LSFG_FORMAT, err, lay.frames,
                                   lay.outs); /* F4q: the diet store - P + one output; F5 x3: + gen 1's; F5d x4: + gen 2's */
    if (store_ok && x3 && (!b->OutputView(1, 0) || !b->OutputMapped(1, 0)))
    {
        store_ok = false;
        err = "the x3 store has no second generation's output image";
    }
    if (store_ok && x4 && (!b->OutputView(2, 0) || !b->OutputMapped(2, 0)))
    {
        store_ok = false;
        err = "the x4 store has no third generation's output image";
    }
    if (store_ok)
    {
        /* the copy-out is a plain memcpy into the display buffers only when the output is tiled as they are (ps5vk:
         * 2 MiB alignment, lsfg_test.cpp's output check) - an F4 build made no present image to tile it through */
        VkMemoryRequirements oreq = {};
        vkGetImageMemoryRequirements(device, b->OutputImage(), &oreq);
        if (oreq.alignment < 0x200000u)
        {
            store_ok = false;
            err = "the output image is not tiled (alignment " + std::to_string((unsigned long long)oreq.alignment) + ")";
        }
        if (store_ok && x3)
        {
            /* F5: the second generation's output is copied out the same way */
            vkGetImageMemoryRequirements(device, b->OutputImage(1, 0), &oreq);
            if (oreq.alignment < 0x200000u)
            {
                store_ok = false;
                err = "the second output image is not tiled (alignment " +
                      std::to_string((unsigned long long)oreq.alignment) + ")";
            }
        }
        if (store_ok && x4)
        {
            /* F5d: and the third generation's */
            vkGetImageMemoryRequirements(device, b->OutputImage(2, 0), &oreq);
            if (oreq.alignment < 0x200000u)
            {
                store_ok = false;
                err = "the third output image is not tiled (alignment " +
                      std::to_string((unsigned long long)oreq.alignment) + ")";
            }
        }
    }
    if (store_ok)
    {
        /* 6. MOTION: its pipelines and resources on the frame worker's stack (as lsfg_test.cpp builds it in other
         *    builds), every allocation into the pool */
        g_backend = b;
        struct f4fg_boot
        {
            VkDevice device;
            VmaAllocator allocator;
        } boot = {device, allocator};
        lsfg_heap_scope(1); /* the compiler's small blocks from our own arena, not the game's heap (heap.cpp) */
        if (on_worker)
            mvfg_init(device, allocator);
        else if (!worker_run([](void *p) { mvfg_init(((f4fg_boot *)p)->device, ((f4fg_boot *)p)->allocator); }, &boot, 3000))
        {
            flog("/data/ps5-framegen-logs/ps5-worker.txt",
                 "fsr4 F4i: the frame worker did not take MOTION's start-up job - built on the start-up thread\n");
            mvfg_init(device, allocator);
        }
        lsfg_heap_scope(-1);
    }
    g_alloc_pool = VK_NULL_HANDLE;
    VmaDetailedStatistics st = {};
    vmaCalculatePoolStatistics(allocator, pool, &st);
    /* F4W S3: an LSFG session is up when the store's own path passed its self check (mvfg.inc mvfg_init_store) */
    const bool fg_up = lean ? g_fg_store_ready : g_fg_ready;
    if (store_ok && lean && !fg_up)
    {
        const char *const miss = g_fg_store_missing ? g_fg_store_missing : "a part of the store's path";
        F4L("F4o: %s missing - frame gen off this session\n", miss);
        flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 F4o: %s missing - frame gen off this session\n", miss);
    }
    if (!store_ok || !fg_up)
    {
        /* give back everything: MOTION's partial resources + the store's images + the pool itself */
        lh_forget();
        mvfg_destroy(device, allocator);
        g_backend = nullptr;
        delete b;
        vmaCalculatePoolStatistics(allocator, pool, &st);
        const uint32_t left = st.statistics.allocationCount;
        if (left == 0)
            vmaDestroyPool(allocator, pool);
        if (left) { g_f4fg_pool = pool; g_f4fg_pool_bytes = need; }
        (void)lsfg_heap_reclaim();
        g_f4fg_pool_kept = left != 0; /* F4n: that memory is not back in the kernel */
        f4fg_refuse("%s; the pool %s",
                    !store_ok ? err.c_str()
                    : lean    ? "LSFG's store path is not complete (the F4o line above; ps5-worker.txt: the mvfg: F4W line)"
                              : "MOTION could not be built (ps5-worker.txt: the mvfg: lines)",
                    left == 0 ? "given back" : lean ? "KEPT: the tags are left in it" : "KEPT: MOTION's resources are left in it");
        return;
    }
    g_f4fg_pool = pool;
    g_f4fg_pool_bytes = need;
    __atomic_store_n(&g_f4fg_on, true, __ATOMIC_RELEASE);
    if (lean)
    {
        F4L("F4i: Frame gen READY - LSFG's store beside FSR4 (no MOTION this session): pool %.1f MiB, %.1f MiB of it used "
            "by %u allocations (the store, mvfg's tags); LSFG is built on the worker next, before Output 4K opens - real "
            "frames only until then; one generated frame a real frame (Mode 30->60 / 60->120)%s\n",
            (double)need / 1048576.0, (double)st.statistics.allocationBytes / 1048576.0, st.statistics.allocationCount,
            g_f4o_lsfg4k ? "; FSR4 keeps its 4K pairs" : "; Output held at 1440P");
        flog("/data/ps5-framegen-logs/ps5-worker.txt",
             "fsr4 F4i: Frame gen READY (LSFG's store beside FSR4, no MOTION, pool %.1f MiB)\n", (double)need / 1048576.0);
        f4_mem_report("after F4i's Frame gen pool", 0, true);
        return;
    }
    F4L("F4i: Frame gen READY - MOTION x2 beside FSR4 (render up to %ux%u -> 4K display buffers): pool %.1f MiB, %.1f MiB "
        "of it used by %u allocations; one generated frame a real frame (Mode 30->60 / 60->120; none in 40->120 / "
        "UNLOCKED / OFF)%s\n",
        FG_RW, FG_RH, (double)need / 1048576.0, (double)st.statistics.allocationBytes / 1048576.0,
        st.statistics.allocationCount,
        diet ? "; F4q diet store: the current frame read from the game's display buffer, the previous one in P" : "");
    if (x4)
        F4L("F5: the x4 store is up (three outputs by generation, %u pyramids%s): FSR3 builds its third generated frame "
            "on it (the fsr3: F5 x4 store lines); UNLOCK 120HZ then picks x2, x3 or x4 by the frame rate (FSR3; "
            "/data/ps5-fg-x3cap: x3 at the most, live), Mode 40->120 carries two as on the x3 store; MOTION keeps one, "
            "none in 40->120\n",
            lay.pyramids, lay.share_l0 ? ", level 0 shared" : "");
    else if (x3)
        F4L("F5: the x3 store is up (two outputs by generation, two pyramids): Mode 40->120 carries two generated frames "
            "a real one once FSR3 is built and the Generator row is FSR3 (fsr4_f4s.inc); MOTION keeps one, none in "
            "40->120\n");
    flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 F4i: Frame gen READY (MOTION beside FSR4, pool %.1f MiB%s)\n",
         (double)need / 1048576.0, x4 ? "; F5d x4 store" : x3 ? "; F5 x3 store" : "");
    f4_mem_report("after F4i's Frame gen pool", 0, true);
}

/* ================================================================ F4n: Output 4K with Frame gen asked at launch */
/* the 4K pairs Frame gen held are back (both ways in: the store given, or Frame gen not built) */
static void f4n_pairs_back(void)
{
#if G6_HELIXSR_K_BYOF
    hxk_4k_held = false;
#endif
    for (int v = 0; v < F4_NVAR; v++)
        if (g_f4n_fg_out[v])
            g_f4.left_out[v] = g_f4n_fg_out[v] = false;
}
/* module start, after f4fg_build and the FSR 3.1 dry run (f4_defer) */
static void f4n_reopen(bool both)
{
    f4n_pairs_back();
    __atomic_store_n(&g_f4n_yield, both ? F4N_Y_BOTH : F4N_Y_DONE, __ATOMIC_SEQ_CST);
    __atomic_store_n(&g_ul_out_ok, __atomic_load_n(&g_ul_out_can, __ATOMIC_SEQ_CST), __ATOMIC_SEQ_CST);
}
static void f4n_after_fg()
{
    if (!__atomic_load_n(&g_f4fg_on, __ATOMIC_ACQUIRE))
    {
        f4n_reopen(false);
        F4L("FG unavailable: Output 4K reopened, selected pair checked at allocation\n");
        return;
    }
    if (g_f5_x3 || g_f4o_lsfg)
    {
#if G6_HELIXSR_K_BYOF
        hxk_4k_held = true;
#endif
        for (int v = 0; v < F4_NVAR; ++v)
            if (f4_var_tab[v].oh == 2160u && !g_f4.left_out[v])
                g_f4.left_out[v] = g_f4n_fg_out[v] = true;
        __atomic_store_n(&g_ul_out_ok, false, __ATOMIC_SEQ_CST);
        __atomic_store_n(&g_f4q_4k_go, false, __ATOMIC_RELEASE);
        __atomic_store_n(&g_f4q_gate, F4Q_G_IDLE, __ATOMIC_RELEASE);
        __atomic_store_n(&g_f4q_step_r, -1, __ATOMIC_RELEASE);
        __atomic_store_n(&g_f4n_yield, F4N_Y_NO, __ATOMIC_SEQ_CST);
        F4L("4K unavailable while the %s layout runs\n", g_f4o_lsfg ? "LSFG 1440P" : "x3/x4");
        return;
    }
    if (g_f4q_diet)
    {
        f4n_reopen(true);
        F4L("Output 4K open with x2 FG, memory checked per selected pair\n");
        return;
    }
    // Ring-3 can give way to 4K. The old pre-reserved split-store layout
    // no longer exists. Retire FG through the same CPU/GPU drain as live OFF.
    const bool can = g_f4n_has_4k && !sw_on(F4N_NO_YIELD_FLAG);
    __atomic_store_n(&g_f4n_yield, can ? F4N_Y_CAN : F4N_Y_NO, __ATOMIC_SEQ_CST);
    F4L("Ring-3: 4K %s\n", can ? "available after FG drain" : "disabled");
}
/* ================================================================ F4q: the 4K gate (THIET-KE-F4Q-4K-FG-KIT.md 4.1-4.5)
 * Fixes three faults of the 12-06 run (F4n): (a) the kernel was judged only AFTER MOTION had stopped, so a short kernel
 * cost Frame gen for nothing; (b) FAILED was final - a kernel that later had room never opened 4K; (c) a QUALITY launch
 * (render = post: no upscale step yet) was held to 144 MiB, a rule the 12-06 log refutes for that launch (its first
 * upscale step took 0.7 MiB). Now: Output 4K reaches the game only through g_f4q_4k_go (upscale_live.inc
 * ul_switch_mode), closed until the gate passes; the kernel is looked at before MOTION is touched; a short kernel waits
 * (WAITK, looked at again every poll); a launch with no upscale step goes in three steps - Render 1080P (the game's
 * first upscale step, Frame gen keeps running), Output 4K, then the render back to the launch's, each behind the gate. */
#define F4Q_RESET_NEED (64ull << 20)   /* kernel wanted before asking the game for a reset to / at 4K (a reset measured
                                        * 0.0-0.7 MiB; the kernel stands at 81-84 with Frame gen on, so 80 at the press
                                        * would miss by 1-2 MiB of drift; the load-time 80 stays) */
#define F4Q_DIRECT_NEED (128ull << 20) /* no upscale step yet: straight to 4K only with this much (Fable 12: one reset) */
#define F4Q_STEP_NS 40000000000ull     /* the render step must come within 40 s */
static bool g_f4q_up_seen = false;     /* the game has had an upscale step this session (sticky; the frame worker's) */

static uint64_t f4q_kfree(void)
{
    uint64_t big = 0, sum = 0;
    f4fg_free(&big, &sum);
    /* v1.3.4: gate 4K resets on largest contiguous extent (big) so fragmented holes never open the gate prematurely */
    __atomic_store_n(&g_f4q_kfree_mib, (uint32_t)(big >> 20), __ATOMIC_RELEASE);
    return big;
}

/* F4q 6.4-6.5, the worker's half: the shape changes the render thread noted, in the log; and the Frame gen hold while
 * the shape is odd - generated frames stand on MOTION's snapshots of the same images the block could not trust (no run
 * with Focus and Frame gen on yet: /data/ps5-fg-f4q-focus-fg leaves Frame gen running, to find out) */
static void f4q_shape_poll(void)
{
    static uint64_t s_ev_r = 0, s_back_seq = 0;
    const uint64_t ew = __atomic_load_n(&g_f4q_sh.ev_w, __ATOMIC_ACQUIRE);
    if (ew - s_ev_r > F4Q_SH_EV)
        s_ev_r = ew - F4Q_SH_EV;
    const bool ins_any = __atomic_load_n(&g_f4q_focus_insert, __ATOMIC_ACQUIRE);
    const bool fg_keep = __atomic_load_n(&g_f4q_focus_fg, __ATOMIC_ACQUIRE);
    const bool skip = __atomic_load_n(&g_f4_skiptaa, __ATOMIC_ACQUIRE) != 0;
    const bool fg_on = __atomic_load_n(&g_f4fg_on, __ATOMIC_ACQUIRE);
    for (; s_ev_r < ew; s_ev_r++)
    {
        const f4q_sh_ev e = g_f4q_sh.ev[s_ev_r % F4Q_SH_EV];
        char ds[112] = "";
        size_t dl = 0;
        for (uint32_t d = 0; d < 3u && d < e.nd && dl < sizeof(ds); d++)
        {
            const int k = snprintf(ds + dl, sizeof(ds) - dl, "%s%ux%u i%04x", d ? ", " : "", e.d[d][0], e.d[d][1],
                                   e.d[d][2] & 0xffffu);
            dl += k > 0 ? (size_t)k : 0u;
        }
        const char *blk = e.ok    ? "inserted"
                          : e.mid ? "inserted before the extra pass (focus-mid)"
                          : ins_any ? "inserted anyway (focus-insert)"
                                    : "held (GAME TAA shows)";
        const char *sk = !skip                              ? "off (RUN)"
                         : e.ok && e.verdict == (uint32_t)F4W_OK ? "patches this shape"
                                                              : "not patched (only the known shape)";
        const char *fg = !fg_on  ? "off"
                         : e.ok  ? "runs again after 30 frames of the known shape"
                         : fg_keep ? "keeps running (focus-fg)"
                                   : "held: real frames only";
        F4L("F4q: upscaler shape changed at apply %llu: %u dispatches [%s%s], %u words (was %u dispatches, %u words) - "
            "FSR4 block %s, SKIP %s, Frame gen %s\n",
            (unsigned long long)e.call, e.nd, ds, e.nd > 3u ? ", ..." : "", e.words, e.pnd, e.pwords, blk, sk, fg);
        flog("/data/ps5-framegen-logs/ps5-worker.txt",
             "fsr4 F4q: upscaler shape at apply %llu: %u dispatches, %u words - FSR4 block %s\n",
             (unsigned long long)e.call, e.nd, e.words, blk);
    }
    {
        /* 6.7: the user data at the first focus-mid frame of the run */
        static uint64_t s_udn = 0;
        const uint64_t q = __atomic_load_n(&g_f4q_udn.seq, __ATOMIC_ACQUIRE);
        if ((q & 1u) == 0u && q != s_udn)
        {
            const uint64_t call = g_f4q_udn.call;
            const uint32_t oo = g_f4q_udn.ours_ok, go = g_f4q_udn.game_ok, ours = g_f4q_udn.ours,
                           kn = g_f4q_udn.known, u0 = g_f4q_udn.ud0, u1 = g_f4q_udn.ud1;
            const int rst = g_f4q_udn.rst;
            if (__atomic_load_n(&g_f4q_udn.seq, __ATOMIC_ACQUIRE) == q)
            {
                s_udn = q;
                F4L("F4q 6.7: the user data at the block's place (apply %llu): our block writes USER_DATA mask %04x "
                    "(%s); the game's words leave %s - mask %04x known, USER_DATA_0/1 = %08x %08x - %s\n",
                    (unsigned long long)call, ours, oo ? "walked" : "its words did not walk",
                    go ? "found" : "NOT found (no SET_SH_REG of 0x240 that walks to the place)", kn, u0, u1,
                    rst >= 0 ? "put back behind the block" : "the block is held (the game's TAA picture)");
                if (rst >= 0)
                    F4L("F4q 6.7: %d words put back behind the block\n", rst);
            }
        }
    }
    const bool odd = f4q_shape_odd_now();
    const uint32_t hold = __atomic_load_n(&g_f4q_fg_hold, __ATOMIC_ACQUIRE);
    if (odd && !fg_keep)
    {
        s_back_seq = 0;
        if (!(hold & 8u))
        {
            __atomic_or_fetch(&g_f4q_fg_hold, 8u, __ATOMIC_ACQ_REL);
            if (fg_on)
                F4L("F4q: Frame gen held while the upscaler's shape is odd (real frames only)\n");
        }
    }
    else if (hold & 8u)
    {
        const uint64_t seq = __atomic_load_n(&g_flip_seq, __ATOMIC_ACQUIRE);
        if (s_back_seq == 0)
            s_back_seq = seq ? seq : 1u;
        else if (seq - s_back_seq >= 30u)
        {
            __atomic_and_fetch(&g_f4q_fg_hold, ~8u, __ATOMIC_ACQ_REL);
            s_back_seq = 0;
            if (fg_on)
                F4L("F4q: Frame gen back after 30 frames of the known shape (its history starts over)\n");
        }
    }
}

/* F4q 4.3: Frame gen held through the game's resets (bit 1 of g_f4q_fg_hold) - from the poll that sees one wanted or run
 * until 30 real frames after completion. Only an unposted mode intent expires at 15 s. The frames in between go out real (direct_frame); generated frames come back
 * through the worker's restart (MOTION's history over, loop_label_inline.inc) and mvfg_poll looks for the UI layer again */
static void f4fg_resume_es();
static void f4q_reset_hold(void)
{
    static uint32_t generation, seen, applied, requested;
    static uint64_t since, stable;
    static bool expired, posted;
    const bool busy = f4_apply_reset_busy();
    const uint32_t rs = __atomic_load_n(&g_ul_resets_done, __ATOMIC_ACQUIRE);
    const uint32_t now = __atomic_load_n(&g_ul_applied, __ATOMIC_ACQUIRE);
    const uint32_t mode = __atomic_load_n(&g_ul_mode, __ATOMIC_ACQUIRE);
    const bool wanted = g_ul_ready && g_ul_on && mode != now;
    const uint64_t seq = __atomic_load_n(&g_flip_seq, __ATOMIC_ACQUIRE);
    const uint32_t resets = __atomic_load_n(&g_ul_resets_seen, __ATOMIC_ACQUIRE);
    const bool changed = rs != generation || seen != resets || applied != now || (posted && !busy);
    seen = resets;
    posted = busy;
    if (!since || changed || mode != requested || !wanted) { since = tsc(); expired = false; }
    generation = rs;
    applied = now;
    requested = mode;
    if (!busy && !g_fg_admitting && wanted && !expired && TSC_NS(since, tsc()) >= 15000000000ull)
    {
        expired = true;
        F4L("FG reset request expired after 15 s, waiting for 30 stable frames\n");
    }
    if (busy || changed || (wanted && !expired) ||
        (g_fg_admitting && (__atomic_load_n(&g_f4q_fg_hold, __ATOMIC_ACQUIRE) & F4Q_HOLD_RESET_PRE)))
    {
        stable = seq;
        __atomic_or_fetch(&g_f4q_fg_hold, 1u, __ATOMIC_ACQ_REL);
    }
    else if (seq - stable >= 30u)
    {
        const uint32_t held = __atomic_fetch_and(&g_f4q_fg_hold, ~F4Q_RESET_BITS, __ATOMIC_ACQ_REL);
        if (held & F4Q_HOLD_RESET_PRE) f4fg_resume_es();
    }
}

/* Live Frame Gen ON/OFF state machine (runs on the frame worker from f4q_poll):
 * - OFF at boot costs 0 MiB (no g_f4fg_pool, no g_backend, no mvfg).
 * - Toggling F4FG_FLAG ON builds the compact diet store + MOTION live (~178 MiB) without reboot.
 * - OFF stops admission. Retain allocations until present, GPU and ES completion are confirmed. */
#include "f4fg_live.h"
#if G6_FSR4_LSFG
static f4fg_selection fg_selection;
static bool f4t_preflight(int target);
static int f4t_v2_flow();
static bool f4t_failed_live();
static bool f4t_views_returned();
static uint64_t f4fg_last_recorded();
static uint64_t f4o_settled_ms();
static bool f4fg_measuring();
static int f4fg_request()
{
    mpad_lock();
    const int row = g_menu_values != __atomic_load_n(&g_menu_values_applied, __ATOMIC_ACQUIRE)
                        ? g_menu_snapshot.values[IT_GEN] : g_ival[IT_GEN];
    mpad_unlock();
    if (row == GEN_LSFG4) return F5_ONE_LSFG4;
    return row == GEN_LSFG ? F5_ONE_LSFG : row == GEN_FSR3 ? F5_ONE_FSR3 : F5_ONE_MOTION;
}
#endif
static volatile int g_f4fg_live_state = F4FG_LIVE_OFF;
static bool f4fg_tearing_down()
{
    return f4fg_draining(g_f4fg_live_state);
}
static void f4fg_resume_es()
{
    if (g_f4fg_on && g_f4fg_live_state == F4FG_LIVE_ON)
        es_live_resume();
}
static uint64_t fg_stop_seq();
static bool marker_reached(uint64_t seq);
static uint64_t fg_stop_marker, fg_stop_target;
static uint64_t g_f4fg_stop_t0 = 0, g_f4fg_stop_seq0 = 0, g_f4fg_stop_last_seq = 0;
static uint32_t f4fg_failed_size;
static int f4fg_failed_mode;
static uint64_t f4fg_sizes()
{
    uint64_t key = 0;
    if (mv_plausible(MV_OBJ_FALLBACK))
        for (int i = 0; i < 4; ++i)
            key = (key << 16) | (ul_ld32(MV_OBJ_FALLBACK, 0x44 + 4*i) & 0xffffu);
    return key;
}
static uint64_t f4fg_failed_sizes;
static void f4fg_failure_snapshot()
{
    f4fg_failed_size = g_ul_applied;
    f4fg_failed_mode = f4_picked_mode();
    f4fg_failed_sizes = f4fg_sizes();
    fg_retry.at = tsc();
    fg_retry.memory = __atomic_load_n(&g_f4fg_low_memory, __ATOMIC_ACQUIRE);
    if (fg_retry.memory) f4fg_free(&fg_retry.big, &fg_retry.sum);
    __atomic_store_n(&g_f4fg_live_fail, fg_retry.memory, __ATOMIC_RELEASE);
    __atomic_store_n(&g_f4fg_retrying, !fg_retry.memory, __ATOMIC_RELEASE);
}

static void f4fg_live_poll(void)
{
    if (!g_f4.deferred || !g_f4.dev || !g_f4.va)
        return;
    const int y = __atomic_load_n(&g_f4n_yield, __ATOMIC_SEQ_CST);
    if (y == F4N_Y_STOPPING || y == F4N_Y_WAITK)
        return; /* do not race F4n's 4K store yield */
    const bool asked = sw_on(F4FG_FLAG);
    if (!asked) __atomic_store_n(&g_f4n_gave, false, __ATOMIC_RELEASE);
    const bool want = asked && !__atomic_load_n(&g_f4n_gave, __ATOMIC_ACQUIRE);
    const int st = g_f4fg_live_state;
#if G6_FSR4_LSFG
    const bool managed = !f4fg_measuring();
    const int request = f4fg_request();
    if (!asked) fg_selection.reset();
    int target = fg_selection.target(request);
#endif
    if (st == F4FG_LIVE_OFF)
    {
        if (!want)
        {
            __atomic_store_n(&g_f4fg_live_fail, false, __ATOMIC_RELEASE);
            __atomic_store_n(&g_f4fg_retrying, false, __ATOMIC_RELEASE);
            return;
        }
        if (f4_apply_reset_busy() || g_f4_reset_pending || g_f4.phase == F4P_BUILDING || g_f4.phase == F4P_DRAINING || f4v_staged())
            return; /* wait until any active upscaler transition settles */
        const bool retry = __atomic_load_n(&g_f4fg_live_fail, __ATOMIC_ACQUIRE) ||
                           __atomic_load_n(&g_f4fg_retrying, __ATOMIC_ACQUIRE);
        const bool same = retry && g_ul_applied == f4fg_failed_size &&
                          f4fg_sizes() == f4fg_failed_sizes && f4_picked_mode() == f4fg_failed_mode;
        if (same && !fg_retry.due()) return;
        uint64_t big0 = 0, sum0 = 0;
        f4fg_free(&big0, &sum0);
        if (same && fg_retry.memory && !fg_retry.enough(big0, sum0, fg_retry_block, fg_retry_need))
        {
            fg_retry.at = tsc();
            return;
        }
        __atomic_store_n(&g_f4fg_retrying, false, __ATOMIC_RELEASE);
        __atomic_store_n(&g_f4fg_live_fail, false, __ATOMIC_RELEASE);
        __atomic_store_n(&g_f4fg_low_memory, false, __ATOMIC_RELEASE);
        F4L("F4i live: Frame gen ON requested live (kernel free %.1f MiB, largest %.1f MiB) - building diet store\n",
            (double)sum0 / 1048576.0, (double)big0 / 1048576.0);
        flog("/data/ps5-framegen-logs/ps5-worker.txt",
             "fsr4 F4i live: Frame gen ON requested live (kernel free %.1f MiB) - building\n", (double)sum0 / 1048576.0);
        g_f4q_diet = true;
        g_f5_x3 = false;
        g_f5_x4 = false;
        g_fg_nomotion = false;
        g_f4o_nogen = false;
#if G6_FSR4_LSFG
        if (managed)
        {
            if (f5_is_lsfg(target) && !f4t_preflight(target))
            {
                const int fallback = fg_selection.fallback;
                fg_selection.reject(request, f5_is_lsfg(fallback) && !f4t_preflight(fallback) ? F5_ONE_MOTION : fallback);
                target = fg_selection.target(request);
            }
            // No old backend remains. Size the new store against current free
            // memory and the selected neural pair, including the game reserve.
            g_f4o_live = false;
            __atomic_store_n(&g_f4o_gen, target, __ATOMIC_RELEASE);
            f4t_v2 = target == F5_ONE_LSFG4 ? f4t_v2_flow() : -1;
            g_fg_nomotion = f5_is_lsfg(target);
            g_f4o_lsfg = g_fg_nomotion && !f4t_4k_asked();
            g_f4o_lsfg4k = g_fg_nomotion && !g_f4o_lsfg;
        }
#endif
        g_f4fg_asked = true;
        f4fg_build(g_f4.dev, g_f4.va, true);
        const size_t reclaimed = lsfg_heap_reclaim();
        if (__atomic_load_n(&g_f4fg_on, __ATOMIC_ACQUIRE))
        {
            /* Ensure a stale /data/ps5-fg-gens0 from FG-OFF / UNLOCK 60HZ does not silently zero generated frames */
            if (sw_on("/data/ps5-fg-gens0"))
                sw_set("/data/ps5-fg-gens0", false);
            f4s_start();
#if G6_FSR4_LSFG
            f4t_start();
#endif
            if (!(__atomic_load_n(&g_f4q_fg_hold, __ATOMIC_ACQUIRE) & F4Q_HOLD_RESET_PRE))
                es_live_resume();
            f4n_after_fg();
            g_f4fg_live_state = F4FG_LIVE_ON;
            uint64_t big1 = 0, sum1 = 0;
            f4fg_free(&big1, &sum1);
            F4L("F4i live: Frame gen READY live (pool %.1f MiB; kernel free %.1f -> %.1f MiB; heap reclaimed %.1f MiB)\n",
                (double)g_f4fg_pool_bytes / 1048576.0, (double)sum0 / 1048576.0, (double)sum1 / 1048576.0,
                (double)reclaimed / 1048576.0);
            flog("/data/ps5-framegen-logs/ps5-worker.txt",
                 "fsr4 F4i live: Frame gen READY live (pool %.1f MiB; kernel %.1f -> %.1f MiB)\n",
                 (double)g_f4fg_pool_bytes / 1048576.0, (double)sum0 / 1048576.0, (double)sum1 / 1048576.0);
        }
        else
        {
#if G6_FSR4_LSFG
            if (managed && f5_is_lsfg(target))
            {
                fg_selection.reject(request, fg_selection.fallback);
                if (g_menu_pick_t != 0) __atomic_store_n(&g_f4fg_switch_note, 2, __ATOMIC_RELEASE);
                F4L("F4i: LSFG store refused, falling back on the next worker poll\n");
                f4n_reopen(false);
                return;
            }
#endif
            f4fg_failure_snapshot();
            f4n_reopen(false);
            F4L("F4i live: Frame gen refused, waiting for retry\n");
        }
        return;
    }
    if (st == F4FG_LIVE_ON)
    {
        int next = want ? F4FG_LIVE_ON : F4FG_LIVE_STOPPING;
#if G6_FSR4_LSFG
        if (want && managed)
        {
            const int active = g_f4o_gen;
            if (f5_is_lsfg(active) && target == active && f4t_failed_live())
            {
                fg_selection.reject(request, fg_selection.fallback);
                target = fg_selection.target(request);
                if (g_menu_pick_t != 0) __atomic_store_n(&g_f4fg_switch_note, 2, __ATOMIC_RELEASE);
                F4L("F4i: LSFG unavailable, retiring the store before fallback\n");
            }
            const bool settled = !f4_apply_reset_busy() && !g_f4_reset_pending && f4o_settled_ms() >= 250 && !f4v_staged() &&
                g_f4.phase != F4P_BUILDING && g_f4.phase != F4P_DRAINING &&
                !__atomic_load_n(&g_f4q_fg_hold, __ATOMIC_ACQUIRE);
            next = f4fg_next_state(true, active, target, settled);
            if (next == F4FG_LIVE_SWITCHING && f5_is_lsfg(target))
            {
                if (!f4t_preflight(target))
                {
                    fg_selection.reject(request, active);
                    if (g_menu_pick_t != 0) __atomic_store_n(&g_f4fg_switch_note, 2, __ATOMIC_RELEASE);
                    F4L("F4i: LSFG pack unavailable, keeping the current generator\n");
                    return;
                }
                // After retirement the previous LSFG pack can also disappear.
                // Keep a pack-independent fallback for a failed attach.
                fg_selection.fallback = active == F5_ONE_FSR3 ? F5_ONE_FSR3 : F5_ONE_MOTION;
            }
            if (next == F4FG_LIVE_SWITCHING)
                F4L("F4i: switching generator %d -> %d after F4e retirement\n", active, target);
        }
#endif
        if (next == F4FG_LIVE_ON) return;
        __atomic_store_n(&g_f4fg_on, false, __ATOMIC_SEQ_CST);
        es_live_stop(); /* v1.3.1: halt ES admission & cancel pending ES_READY slots before draining */
        g_f4fg_stop_t0 = tsc();
        g_f4fg_stop_seq0 = __atomic_load_n(&g_flip_seq, __ATOMIC_ACQUIRE);
        g_f4fg_stop_last_seq = fg_stop_seq();
        fg_stop_marker = fg_stop_target = 0;
#if G6_FSR4_LSFG
        // A previously called block may already have rotated out of g_slots.
        // A recorded but unsubmitted block retires only via the later label.
        fg_stop_marker = f4fg_last_recorded();
#endif
        for (auto &slot : g_slots)
        {
            int state = SLOT_READY;
            if (!__atomic_compare_exchange_n(&slot.state, &state, SLOT_MISSED, false,
                                              __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE) &&
                state == SLOT_CALLED && slot.seq > fg_stop_marker)
                fg_stop_marker = slot.seq;
        }
        g_f4fg_live_state = next;
#if G6_FSR4_LSFG
        if (next == F4FG_LIVE_SWITCHING && g_menu_pick_t != 0 && request != fg_selection.rejected)
            __atomic_store_n(&g_f4fg_switch_note, 1, __ATOMIC_RELEASE);
#endif
        F4L("F4i live: Frame gen OFF requested live - drain CPU through seq %llu and wait for chain/ES markers\n",
            (unsigned long long)g_f4fg_stop_last_seq);
        flog("/data/ps5-framegen-logs/ps5-worker.txt",
             "fsr4 F4i live: Frame gen OFF - F4e drain to seq %llu before teardown\n",
             (unsigned long long)g_f4fg_stop_last_seq);
        return;
    }
    if (f4fg_draining(st))
    {
        const uint64_t frames = __atomic_load_n(&g_flip_seq, __ATOMIC_ACQUIRE) - g_f4fg_stop_seq0;
        /* Present owns CPU buffers. CALLED slots and ES snapshots have separate GPU markers. */
        const uint64_t ns = TSC_NS(g_f4fg_stop_t0, tsc());
        const uint64_t pdone = __atomic_load_n(&g_present_done, __ATOMIC_ACQUIRE);
        const bool presented = !g_f4fg_stop_last_seq || (int64_t)(pdone - g_f4fg_stop_last_seq) >= 0;
        bool views_returned = true;
#if G6_FSR4_LSFG
        views_returned = f4t_views_returned();
#endif
        const bool cpu_done = f4fg_cpu_idle(presented, __atomic_load_n(&g_f4s_write_req, __ATOMIC_ACQUIRE),
            __atomic_load_n(&g_f4_inflight, __ATOMIC_SEQ_CST), es_live_idle(), views_returned);
        // Never sample a replacement label while an inserter or snapshot is in flight.
        if (!cpu_done) fg_stop_target = 0;
        const bool later = cpu_done && f4_later_label(fg_stop_target, ns, frames);
        const bool gpu_done = cpu_done && f4fg_gpu_idle(!fg_stop_marker || (g_chain_marker && marker_reached(fg_stop_marker)),
                                            es_live_gpu_done(), later);
        static bool warned;
        if (ns < 250000000ull || !f4_retired(cpu_done, gpu_done, ns, warned, "FG")) return;
        uint64_t big0 = 0, sum0 = 0;
        f4fg_free(&big0, &sum0);
        lh_forget();
        f4s_live_teardown();
#if G6_FSR4_LSFG
        f4t_live_teardown();
#endif
        mvfg_destroy(g_f4.dev, g_f4.va);
        lsfg::Backend *const b = g_backend;
        g_backend = nullptr;
        delete b;
        bool pool_freed = false;
        uint32_t left = 0;
        const uint64_t was_bytes = g_f4fg_pool_bytes;
        if (g_f4fg_pool != VK_NULL_HANDLE)
        {
            VmaDetailedStatistics vst = {};
            vmaCalculatePoolStatistics(g_f4.va, g_f4fg_pool, &vst);
            left = vst.statistics.allocationCount;
            if (left == 0)
            {
                vmaDestroyPool(g_f4.va, g_f4fg_pool);
                g_f4fg_pool = VK_NULL_HANDLE;
                g_f4fg_pool_bytes = 0;
                pool_freed = true;
            }
        }
        const size_t reclaimed = lsfg_heap_reclaim();
        uint64_t big1 = 0, sum1 = 0;
        f4fg_free(&big1, &sum1);
        g_f4fg_live_state = F4FG_LIVE_OFF;
        f4n_reopen(false);
        __atomic_store_n(&g_f4fg_live_fail, false, __ATOMIC_RELEASE);
        F4L("F4i live: Frame gen OFF teardown complete (%llu frames, %.0f ms): pool %.1f MiB %s (left=%u); kernel free "
            "%.1f -> %.1f MiB (heap reclaimed %.1f MiB)\n",
            (unsigned long long)frames, (double)ns / 1e6, (double)was_bytes / 1048576.0,
            pool_freed ? "DESTROYED" : "kept", left, (double)sum0 / 1048576.0, (double)sum1 / 1048576.0,
            (double)reclaimed / 1048576.0);
        flog("/data/ps5-framegen-logs/ps5-worker.txt",
             "fsr4 F4i live: Frame gen OFF teardown complete: pool %.1f MiB %s (left=%u); kernel %.1f -> %.1f MiB\n",
             (double)was_bytes / 1048576.0, pool_freed ? "DESTROYED" : "kept", left, (double)sum0 / 1048576.0,
             (double)sum1 / 1048576.0);
    }
}

/* v1.3.4: Output 4K is picked/saved, but the game's images are not 4K yet: do not build (or keep) a 1440p neural chain
 * meanwhile. Its pool would sit in front of the game's new 4K images and, once freed, split free memory (194 + 246 MiB)
 * so the 320 MiB 4K chain is refused for the whole session. Bounded to 60 s and never holds while waiting for memory. */
static bool f4q_4k_hold(void)
{
    static uint64_t s_t0 = 0;
    const uint32_t applied = __atomic_load_n(&g_ul_applied, __ATOMIC_ACQUIRE);
    const bool busy = g_ul_req_open || *(volatile uint8_t *)(uintptr_t)UL_RESET_PENDING ||
                      *(volatile uint8_t *)(uintptr_t)UL_IN_RESET;
    const bool pending = __atomic_load_n(&g_ul_ready, __ATOMIC_ACQUIRE) &&
                         (g_ul_out_ok || __atomic_load_n(&g_f4n_yield, __ATOMIC_SEQ_CST) == F4N_Y_CAN) &&
                         __atomic_load_n(&g_ul_out_can, __ATOMIC_SEQ_CST) && sw_on(UL_FLAG_OUT4K) &&
                         ul_taa_wanted() && ((applied & UL_OUT4K) == 0 || busy) &&
                         !__atomic_load_n(&g_f4q_step_fail, __ATOMIC_ACQUIRE) &&
                         __atomic_load_n(&g_f4q_gate, __ATOMIC_ACQUIRE) != F4Q_G_WAITK;
    if (!pending)
    {
        s_t0 = 0;
        return false;
    }
    if (s_t0 == 0)
    {
        s_t0 = tsc();
        F4L("F4q: Output 4K is on its way - holding 1440p chain build until the 4K reset finishes (60 s max)\n");
    }
    return TSC_NS(s_t0, tsc()) < 60000000000ull;
}

/* twice a second (f4_poll, the frame worker: the same thread that records MOTION's frames) */
static bool f4fg_build_window()
{
    /* Startup can poll between store creation and the two start routines.
     * Once deferred, OFF retains the selection but has no builder to wait on. */
    return g_f4.deferred ? (g_f4fg_on && g_f4fg_live_state == F4FG_LIVE_ON) : g_f4fg_asked;
}
static void f4q_poll(void)
{
    static int s_want = 0;
    static uint64_t s_step_t0 = 0, s_step_k0 = 0;
    static uint32_t s_step_resets = 0, s_step3_said = ~0u;
    f4fg_live_poll();
    f4q_shape_poll();
    f4q_reset_hold();
    int y = __atomic_load_n(&g_f4n_yield, __ATOMIC_SEQ_CST);
    if (y == F4N_Y_DONE || y == F4N_Y_BOTH)
    {
        /* ul_install may have come after (it reads g_f4n_yield too); a cheap repeat either way */
        if (__atomic_load_n(&g_ul_out_can, __ATOMIC_SEQ_CST) && !__atomic_load_n(&g_ul_out_ok, __ATOMIC_SEQ_CST))
            __atomic_store_n(&g_ul_out_ok, true, __ATOMIC_SEQ_CST);
    }
    if (f4fg_draining(g_f4fg_live_state)) return;
    if (!__atomic_load_n(&g_ul_ready, __ATOMIC_ACQUIRE))
        return; /* no live upscaler this launch: no Output row */
    const uint32_t applied = g_ul_applied;
    if (!g_f4q_up_seen && (g_ul_boot_s90 != g_ul_boot_s94 || applied != UL_KEEP))
    {
        g_f4q_up_seen = true;
        if (g_f4q_gate != F4Q_G_STEP1) /* the staged route logs its own, with the kernel before */
            F4L("F4q: first upscale step (%s): the kernel has %.1f MiB free\n",
                g_ul_boot_s90 != g_ul_boot_s94 ? "the launch's own" : ul_name(applied), (double)f4q_kfree() / 1048576.0);
    }
    const int g = g_f4q_gate;
    /* R1's comparison (menu.inc): once the game is at ROCKSTAR NATIVE the gate closes, as for a pick of it, so the way
     * back looks at the kernel again. While the images are still 4K it stays open: R1 again finds the same mode */
    static bool s_cmp = false; /* 4K is only coming back from a comparison: the gate had let it through before */
    const bool sw4k = (g_ul_out_ok || y == F4N_Y_CAN) && sw_on(UL_FLAG_OUT4K) && sw_on(UL_FLAG_TAA), cmp = ab_compare_on(g_ab);
    if (!sw4k || (!cmp && g != F4Q_G_IDLE))
        s_cmp = false;
    else if (cmp && g != F4Q_G_IDLE)
        s_cmp = true;
    const bool want4k = sw4k && !(cmp && (applied & UL_OUT4K) == 0);
    s_want = !want4k ? 0 : s_cmp && s_want < 2 ? 2 : s_want + 1; /* coming back: no second to press back */
    if (!want4k)
    {
        /* back to 1440P (or GAME TAA off): the next 4K pick goes through the gate again; a store already given goes on
         * being given above (f4q_yield_step) */
        (void)f4q_4k_hold(); /* clear its timer even when no 1440p chain was eligible */
        g_ul_one_reset.run = false;
        __atomic_store_n(&g_f4q_4k_go, false, __ATOMIC_RELEASE);
        if (__atomic_load_n(&g_f4q_step_r, __ATOMIC_ACQUIRE) >= 0)
        {
            __atomic_store_n(&g_f4q_step_r, -1, __ATOMIC_RELEASE);
            F4L("F4q: Output 1440P picked - the staged route's render step is dropped (the Render row's own again)\n");
        }
        if (g != F4Q_G_IDLE)
            __atomic_store_n(&g_f4q_gate, F4Q_G_IDLE, __ATOMIC_RELEASE);
        return;
    }
    /* F4s (design 4.4): with /data/ps5-fg-f4s-ms at launch FSR3 is built first (the kernel still has 84 MiB, 8.6 after
     * the reset to 4K) - the gate waits for that build, 60 s at the most (fsr4_f4s.inc) */
    if (f4fg_build_window() && f4s_holds_4k())
        return;
#if G6_FSR4_LSFG
    if (f4fg_build_window() && f4t_holds_4k()) /* F4t: LSFG first (/data/ps5-fg-f4t-ms, or its row at launch) */
        return;
#endif
    if (s_want >= 2 && __atomic_load_n(&g_f4q_step_fail, __ATOMIC_ACQUIRE))
        __atomic_store_n(&g_f4q_step_fail, false, __ATOMIC_RELEASE); /* picked again: the old failure's help goes */
    const int step_target = sw_on(UL_FLAG_720) ? UL_720 : UL_1080;
    int ng = g;
    if (g == F4Q_G_IDLE && s_want >= 2) /* two polls in a row: a second to press back */
    {
        // One-time default for both routes. Later explicit Render changes remain authoritative, also after a comparison.
        if (!s_cmp && g_f4fg_on && g_ul_boot_s90 > UL_RENDER_BITS[UL_1080] && !sw_on(UL_FLAG_720))
        {
            sw_set(UL_FLAG_1080, true);
            mpad_lock();
            if (g_menu_values == __atomic_load_n(&g_menu_values_applied, __ATOMIC_ACQUIRE))
                g_render_size = 1;
            mpad_unlock();
        }
        const uint64_t k = f4q_kfree();
        if (g_ul_boot_s90 <= UL_RENDER_BITS[UL_1080]) g_f4q_up_seen = true;
        if (g_f4q_up_seen && k >= F4Q_RESET_NEED)
            ng = F4Q_G_OPEN;
        else if (g_f4q_up_seen)
        {
            ng = F4Q_G_WAITK;
            F4L("F4q: Output 4K picked; the kernel has %.1f MiB free, %.0f wanted before anything stops - 4K waits (Frame "
                "gen keeps running), looked at again every poll\n",
                (double)k / 1048576.0, (double)F4Q_RESET_NEED / 1048576.0);
            flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 F4q: 4K waits: the kernel has %.1f MiB free (%.0f)\n",
                 (double)k / 1048576.0, (double)F4Q_RESET_NEED / 1048576.0);
        }
        else if (k >= F4Q_DIRECT_NEED)
        {
            ng = F4Q_G_OPEN;
            F4L("F4q: Output 4K picked at render = output (QUALITY): the kernel has %.1f MiB free - straight to 4K, one "
                "reset (%.0f wanted for that)\n",
                (double)k / 1048576.0, (double)F4Q_DIRECT_NEED / 1048576.0);
        }
        else
        {
            ng = F4Q_G_STEP1;
            s_step_t0 = tsc();
            s_step_k0 = k;
            s_step_resets = __atomic_load_n(&g_ul_resets_done, __ATOMIC_ACQUIRE);
            __atomic_store_n(&g_f4q_step_r, step_target, __ATOMIC_RELEASE);
            F4L("F4q: Output 4K picked at render = output (QUALITY): the kernel has %.1f MiB free - 3 steps (%.0f wanted "
                "for the direct way): lower render, Output 4K, the render back\n",
                (double)k / 1048576.0, (double)F4Q_DIRECT_NEED / 1048576.0);
            F4L("F4q: 4K step 1/3 (lower render): asked; the kernel has %.1f MiB free (%.0f wanted) - Frame gen keeps "
                "running\n",
                (double)k / 1048576.0, (double)F4Q_RESET_NEED / 1048576.0);
            flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 F4q: 4K in 3 steps: lower render first (kernel %.1f MiB)\n",
                 (double)k / 1048576.0);
        }
    }
    else if (g == F4Q_G_STEP1)
    {
        const uint32_t completed = __atomic_load_n(&g_ul_resets_done, __ATOMIC_ACQUIRE);
        if (step_target != __atomic_load_n(&g_f4q_step_r, __ATOMIC_ACQUIRE))
        {
            __atomic_store_n(&g_f4q_step_r, step_target, __ATOMIC_RELEASE);
            s_step_t0 = tsc();
            s_step_k0 = f4q_kfree();
            if ((applied & 0xfu) != (unsigned)step_target) s_step_resets = completed;
        }
        const uint64_t dims = __atomic_load_n(&g_ul_frame_size, __ATOMIC_ACQUIRE);
        const unsigned rw = step_target == UL_720 ? 1280u : 1920u;
        const bool came = !ul_reset_open() && (applied & 0xfu) == (unsigned)step_target && !(applied & UL_OUT4K) &&
                          __atomic_load_n(&g_ul_mode, __ATOMIC_ACQUIRE) == applied && completed != s_step_resets &&
                          (dims >> 48) == rw && ((dims >> 32) & 65535u) == rw * 9 / 16 &&
                          (uint32_t)dims == ((2560u << 16) | 1440u);
        if (came)
        {
            const uint64_t k = f4q_kfree();
            g_f4q_up_seen = true;
            F4L("F4q: 4K step 1/3 (lower render): done in %.1f s; the kernel %.1f -> %.1f MiB - %s\n",
                (double)TSC_NS(s_step_t0, tsc()) / 1e9, (double)s_step_k0 / 1048576.0, (double)k / 1048576.0,
                k >= F4Q_RESET_NEED ? "step 2 next" : "4K waits for the kernel");
            F4L("F4q: first upscale step this session: the kernel %.1f -> %.1f MiB\n", (double)s_step_k0 / 1048576.0,
                (double)k / 1048576.0);
            flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 F4q: first upscale step: kernel %.1f -> %.1f MiB\n",
                 (double)s_step_k0 / 1048576.0, (double)k / 1048576.0);
            ng = k >= F4Q_RESET_NEED ? F4Q_G_OPEN : F4Q_G_WAITK;
        }
        else if (TSC_NS(s_step_t0, tsc()) >= F4Q_STEP_NS)
        {
            __atomic_store_n(&g_f4q_step_r, -1, __ATOMIC_RELEASE);
            sw_set(UL_FLAG_OUT4K, false);
            menu_output_failed();
            F4L("F4q: 4K step 1/3 (lower render) NOT done: no reset in %.0f s (images made with %s, wanted %s) - Output "
                "back to 1440P, the Render row's own again\n",
                (double)F4Q_STEP_NS / 1e9, ul_name(applied), ul_name(__atomic_load_n(&g_ul_mode, __ATOMIC_ACQUIRE)));
            flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 F4q: the render step for 4K did not come: Output 1440P\n");
            ng = F4Q_G_IDLE;
        }
    }
    else if (g == F4Q_G_WAITK)
    {
        const uint64_t k = f4q_kfree();
        if (k >= F4Q_RESET_NEED)
        {
            F4L("F4q: the kernel has %.1f MiB free now - 4K goes on\n", (double)k / 1048576.0);
            ng = F4Q_G_OPEN;
        }
    }
    if (ng != g)
        __atomic_store_n(&g_f4q_gate, ng, __ATOMIC_RELEASE);
    if (ng != F4Q_G_OPEN)
        return;
    /* OPEN: F4n's layout gives MOTION's store first - the kernel was judged above, before MOTION stops (fix (a)) */
    if (y == F4N_Y_CAN && __atomic_load_n(&g_ul_out_can, __ATOMIC_SEQ_CST))
    {
        __atomic_store_n(&g_f4n_gave, true, __ATOMIC_RELEASE);
        f4fg_live_poll();
        return;
    }
    if (y == F4N_Y_STOPPING || y == F4N_Y_WAITK)
        return; /* the store is on its way (above) */
    if (!__atomic_load_n(&g_f4q_4k_go, __ATOMIC_ACQUIRE))
    {
        if ((g_f4.phase != F4P_NONE || g_f4.pool) && f4q_4k_hold())
            return; /* v1.3.4: drain and release any 1440p chain pool BEFORE the game allocates its 4K images */
        __atomic_store_n(&g_f4q_4k_go, true, __ATOMIC_RELEASE); /* ul_poll asks the game for the reset */
        if (__atomic_load_n(&g_f4q_step_r, __ATOMIC_ACQUIRE) >= 0)
            F4L("F4q: 4K step 2/3 (Output 4K): asked; the kernel has %u MiB free (%.0f wanted) - lower render into 4K\n",
                __atomic_load_n(&g_f4q_kfree_mib, __ATOMIC_ACQUIRE), (double)F4Q_RESET_NEED / 1048576.0);
        else
            F4L("F4q: 4K gate open (the kernel has %u MiB free): the game's reset to 3840x2160 is asked\n",
                __atomic_load_n(&g_f4q_kfree_mib, __ATOMIC_ACQUIRE));
    }
    /* step 3: 4K is latched with the staged render - the render back to the Render row's choice, one more reset, behind
     * the same gate; short, 1080p -> 4K stays and the log says why */
    if ((applied & UL_OUT4K) != 0 && __atomic_load_n(&g_f4q_step_r, __ATOMIC_ACQUIRE) >= 0)
    {
        if (g_f4fg_on)
        {
            __atomic_store_n(&g_f4q_step_r, -1, __ATOMIC_RELEASE);
            return;
        }
        const uint64_t k = f4q_kfree();
        if (k >= F4Q_RESET_NEED)
        {
            __atomic_store_n(&g_f4q_step_r, -1, __ATOMIC_RELEASE);
            F4L("F4q: 4K step 2/3 (Output 4K): done (%s)\n", ul_name(applied));
            F4L("F4q: 4K step 3/3 (render back): asked; the kernel has %.1f MiB free (%.0f wanted)\n", (double)k / 1048576.0,
                (double)F4Q_RESET_NEED / 1048576.0);
            flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 F4q: step 3: the render back at 4K (kernel %.1f MiB)\n",
                 (double)k / 1048576.0);
        }
        else if (s_step3_said != (uint32_t)(k >> 20))
        {
            s_step3_said = (uint32_t)(k >> 20);
            F4L("F4q: 4K step 3/3 (render back) waits: the kernel has %.1f MiB free, %.0f wanted - 1080p -> 4K stays\n",
                (double)k / 1048576.0, (double)F4Q_RESET_NEED / 1048576.0);
        }
    }
}

/* ================================================================ F4m part B: FSR 3.1 frame gen beside FSR4, dry run */
/* THIET-KE-F4M-NATIVE-AA-FSR3.md 10.2-10.5. A frame generator built as UE 4.27 / 5.8 build FSR 3.1's: one context that
 * owns everything (no MOTION resources borrowed), its vector field at the launch render (maxRenderSize), interpolating
 * the store's 4K frames. fsr3fg_list names every resource in the order it would be made - the one list F4n builds from,
 * so what is measured here and what is built later cannot drift apart. This build only asks the driver for the sizes
 * (throw-away images and buffers, nothing bound, nothing kept), prints the pools and whether the game would keep
 * F4FG_HEADROOM beside FSR4 with its 1440p pairs: at module start, after each game reset, and once after 120 s in game.
 * It runs when Frame gen is ON at launch, or with the switch F4M_DRY_FLAG; it makes no pipeline and changes nothing. */
#define F4M_DRY_FLAG "/data/ps5-fg-f4m-fsr3-dry"
/* fsr3.inc's sizes (FSR3_LW / LH / LEVELS / MW / MH; that file is not in every F4 build, and is not changed here) */
#define F3_LITE_LW 480u
#define F3_LITE_LH 270u
#define F3_LITE_LEVELS 3
#define F3_PS5_MW 1280u
#define F3_PS5_MH 720u
enum
{
    F3G_SHARED,  /* dilated depth, dilated MVs, reconstructed previous depth - two sets (UE's shared resources) */
    F3G_RENDER,  /* interpolation at the render size */
    F3G_DISPLAY, /* interpolation at the display size: the inpainting pyramid, the inpainting mask */
    F3G_OF,      /* optical flow */
    F3G_UI,      /* PS5's own: the UI masks and the tags */
    F3G_STORE,   /* the frame ring and the outputs (present, as F4i) */
    F3G_N
};
enum
{
    F3OF_UE = 0,   /* optical flow as UE sizes it: luma at the display size, 7 levels */
    F3OF_LITE = 1, /* optical flow as fsr3.inc runs it today: luma 480x270, 3 levels */
    F3OF_PS5 = 2   /* the whole list at today's fsr3.inc sizes, self-owned (its vector field 1280x720) */
};
struct f3_res
{
    bool image;
    uint32_t w, h, mips;
    VkFormat fmt;
    VkImageUsageFlags usage;
    uint64_t bytes; /* buffers */
    uint32_t count;
    int group;
    const char *name;
};
typedef bool (*f3_emit_fn)(void *ctx, const f3_res &r);
static const VkImageUsageFlags F3_USE = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT; /* fsr3.inc fsr3_image */
static uint32_t f3_mips_full(uint32_t w, uint32_t h)
{
    uint32_t m = 1u, z = w > h ? w : h;
    while (z > 1u)
        z >>= 1, m++;
    return m;
}
static bool f3_img(f3_emit_fn emit, void *ctx, int g, const char *name, uint32_t w, uint32_t h, VkFormat fmt, uint32_t count,
                   uint32_t mips = 1u)
{
    const f3_res r = {true, w, h, mips, fmt, F3_USE, 0u, count, g, name};
    return emit(ctx, r);
}
static bool f3_buf(f3_emit_fn emit, void *ctx, int g, const char *name, uint64_t bytes)
{
    const f3_res r = {false, 0u, 0u, 0u, VK_FORMAT_UNDEFINED, 0u, bytes, 1u, g, name};
    return emit(ctx, r);
}
/* fsr3.inc's optical flow at 480x270, 3 levels, one direction (its own images and buffers, fsr3_init) */
static bool f3_list_of_lite(f3_emit_fn emit, void *ctx)
{
    uint32_t lw = F3_LITE_LW, lh = F3_LITE_LH, fw0 = 0, fh0 = 0;
    for (int l = 0; l < F3_LITE_LEVELS; l++)
    {
        if (l > 0)
            lw = (lw + 1u) / 2u, lh = (lh + 1u) / 2u;
        const uint32_t fw = (lw + 7u) / 8u, fh = (lh + 7u) / 8u;
        if (l == 0)
            fw0 = fw, fh0 = fh;
        if (!f3_img(emit, ctx, F3G_OF, "OF luma", lw, lh, VK_FORMAT_R8_UINT, 2u) ||
            !f3_img(emit, ctx, F3G_OF, "OF vectors raw / filtered / predicted", fw, fh, VK_FORMAT_R16G16_SFLOAT, 3u))
            return false;
    }
    return f3_img(emit, ctx, F3G_OF, "OF fields B->A, A->B x2", fw0, fh0, VK_FORMAT_R16G16_SFLOAT, 3u) &&
           f3_buf(emit, ctx, F3G_OF, "OF histogram", 9u * 64u * 4u) && f3_buf(emit, ctx, F3G_OF, "OF scene change", 64u) &&
           f3_buf(emit, ctx, F3G_OF, "OF keys", (uint64_t)fw0 * fh0 * 4u * 2u);
}
/* every resource of the frame generator, in the order it would be made (design 10.3). mrw x mrh: the largest render
 * it takes (the launch render); dw x dh: the display buffers it interpolates (the store's) */
static bool fsr3fg_list(uint32_t mrw, uint32_t mrh, uint32_t dw, uint32_t dh, int of_mode, f3_emit_fn emit, void *ctx)
{
    if (of_mode == F3OF_PS5)
    {
        /* today's fsr3.inc sizes, but owning what it borrows from MOTION today: levels 1..9 of a 2560x1440 ring (from
         * 1280x720, two sets), the scatter keys at 1280x720, the UI masks and tags */
        if (!f3_list_of_lite(emit, ctx) ||
            !f3_img(emit, ctx, F3G_SHARED, "dual depth + MV history", F3_PS5_MW, F3_PS5_MH, VK_FORMAT_R16G16B16A16_SFLOAT, 3u))
            return false;
        uint32_t lw = F3_PS5_MW, lh = F3_PS5_MH;
        for (int l = 1; l <= FG_LEVELS; l++)
        {
            if (l > 1)
                lw = (lw + 1u) / 2u, lh = (lh + 1u) / 2u;
            if (!f3_img(emit, ctx, F3G_DISPLAY, "pyramid level", lw, lh, VK_FORMAT_R16G16B16A16_SFLOAT, 2u))
                return false;
        }
        return f3_buf(emit, ctx, F3G_RENDER, "scatter keys", (uint64_t)F3_PS5_MW * F3_PS5_MH * 8u) &&
               f3_buf(emit, ctx, F3G_UI, "tags", FG_TAGS_BYTES) && f3_buf(emit, ctx, F3G_UI, "UI masks", FG_MASK_BYTES);
    }
    /* shared, two sets (U3): the previous frame's are needed for disocclusion */
    if (!f3_img(emit, ctx, F3G_SHARED, "dilated depth", mrw, mrh, VK_FORMAT_R32_SFLOAT, 2u) ||
        !f3_img(emit, ctx, F3G_SHARED, "dilated MVs", mrw, mrh, VK_FORMAT_R16G16_SFLOAT, 2u) ||
        !f3_img(emit, ctx, F3G_SHARED, "reconstructed previous depth", mrw, mrh, VK_FORMAT_R32_UINT, 2u))
        return false;
    /* interpolation at the render size (U6) */
    if (!f3_img(emit, ctx, F3G_RENDER, "reconstructed depth (interpolated)", mrw, mrh, VK_FORMAT_R32_UINT, 1u) ||
        !f3_img(emit, ctx, F3G_RENDER, "game MV field X / Y", mrw, mrh, VK_FORMAT_R32_UINT, 2u) ||
        !f3_img(emit, ctx, F3G_RENDER, "optical flow MV field X / Y", mrw, mrh, VK_FORMAT_R32_UINT, 2u) ||
        !f3_img(emit, ctx, F3G_RENDER, "disocclusion mask", mrw, mrh, VK_FORMAT_R8G8_UNORM, 1u))
        return false;
    /* interpolation at the display size (U6); no previous-interpolation-source image: the ring's previous frame is it */
    const uint32_t pw = (dw + 1u) / 2u, ph = (dh + 1u) / 2u;
    if (!f3_img(emit, ctx, F3G_DISPLAY, "inpainting pyramid", pw, ph, VK_FORMAT_R16G16B16A16_SFLOAT, 1u, f3_mips_full(pw, ph)) ||
        !f3_img(emit, ctx, F3G_DISPLAY, "inpainting mask", dw, dh, VK_FORMAT_R8_UNORM, 1u))
        return false;
    /* optical flow (U5) */
    if (of_mode == F3OF_UE)
    {
        const uint32_t vw = (dw + 7u) / 8u, vh = (dh + 7u) / 8u;
        if (!f3_img(emit, ctx, F3G_OF, "OF luma, 7 levels", dw, dh, VK_FORMAT_R8_UINT, 2u, 7u) ||
            !f3_img(emit, ctx, F3G_OF, "OF vectors, 7 levels", vw, vh, VK_FORMAT_R16G16_SINT, 2u, 7u) ||
            !f3_img(emit, ctx, F3G_OF, "OF vectors out", vw, vh, VK_FORMAT_R16G16_SINT, 1u) ||
            !f3_buf(emit, ctx, F3G_OF, "OF histogram", 9u * 64u * 4u) || !f3_buf(emit, ctx, F3G_OF, "OF scene change", 64u))
            return false;
    }
    else if (!f3_list_of_lite(emit, ctx))
        return false;
    /* PS5's own: the UI masks and the tags (as MOTION's) */
    return f3_buf(emit, ctx, F3G_UI, "tags", FG_TAGS_BYTES) && f3_buf(emit, ctx, F3G_UI, "UI masks", FG_MASK_BYTES);
}
/* the store, as f4fg_build places it: the frame ring 3 x LSFG and `outputs` x RGBA8 output images */
static bool f3_list_store(uint32_t outputs, f3_emit_fn emit, void *ctx)
{
    const VkImageUsageFlags ring_use = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                       VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    const VkImageUsageFlags out_use = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    const f3_res ring = {true, LSFG_W, LSFG_H, 1u, LSFG_FORMAT, ring_use, 0u, 3u, F3G_STORE, "frame ring"};
    const f3_res out = {true, LSFG_W, LSFG_H, 1u, VK_FORMAT_R8G8B8A8_UNORM, out_use, 0u, outputs, F3G_STORE, "output"};
    return emit(ctx, ring) && emit(ctx, out);
}
/* the dry run's emitter: the driver asked once for each distinct resource, every copy placed as f4fg_build places */
struct f3_dry
{
    VkDevice device;
    uint64_t gran;
    struct
    {
        bool image;
        uint32_t w, h, mips;
        VkFormat fmt, used; /* used: fmt, or the stand-in the driver took in its place (F4m-2) */
        VkImageUsageFlags usage;
        uint64_t bytes;
        VkMemoryRequirements req;
    } cache[64];
    VkPhysicalDevice phys;
    char subs[320]; /* F4m-2: "name fmt->stand-in (rc, features)", one per refused format */
    int ncache;
    uint32_t queries;
    /* this run */
    uint64_t at, raw, align_max, grp[F3G_N];
    uint32_t images, buffers;
    char refused[200];
};
static f3_dry g_f3d; /* module start only (f4_defer), then read by nothing: no lock */
static uint32_t f3_bpp(VkFormat f)
{
    switch (f)
    {
    case VK_FORMAT_R8_UINT:
    case VK_FORMAT_R8_UNORM:
        return 1u;
    case VK_FORMAT_R8G8_UNORM:
    case VK_FORMAT_R16_UINT:
    case VK_FORMAT_R16_SFLOAT:
        return 2u;
    case VK_FORMAT_R16G16B16A16_SFLOAT:
        return 8u;
    default:
        return 4u; /* R32 / RG16 / RGBA8 / A2B10G10R10 */
    }
}
/* F4m-2: formats to size an image with when the driver refuses the FSR3 one as a storage image - the same size first,
 * then larger (a real port would need the same stand-in, so the pool is honest); 0 ends the list */
static VkFormat f3_standin(VkFormat f, int i)
{
    static const VkFormat rg8[] = {VK_FORMAT_R16_UINT, VK_FORMAT_R32_UINT, VK_FORMAT_UNDEFINED};
    static const VkFormat r8u[] = {VK_FORMAT_R8_UINT, VK_FORMAT_R16_UINT, VK_FORMAT_R32_UINT, VK_FORMAT_UNDEFINED};
    static const VkFormat r8i[] = {VK_FORMAT_R8_UNORM, VK_FORMAT_R16_UINT, VK_FORMAT_R32_UINT, VK_FORMAT_UNDEFINED};
    const VkFormat *l = f == VK_FORMAT_R8G8_UNORM ? rg8 : f == VK_FORMAT_R8_UNORM ? r8u : f == VK_FORMAT_R8_UINT ? r8i : nullptr;
    return l ? l[i] : VK_FORMAT_UNDEFINED;
}
static bool f3_dry_emit(void *p, const f3_res &r)
{
    f3_dry &d = *(f3_dry *)p;
    int k = 0;
    for (; k < d.ncache; k++)
    {
        const auto &e = d.cache[k];
        if (e.image == r.image && (r.image ? e.w == r.w && e.h == r.h && e.mips == r.mips && e.fmt == r.fmt && e.usage == r.usage
                                           : e.bytes == r.bytes))
            break;
    }
    VkMemoryRequirements req;
    VkFormat used = r.fmt;
    if (k < d.ncache)
        req = d.cache[k].req, used = d.cache[k].used;
    else
    {
        d.queries++;
        VkResult rc = VK_SUCCESS;
        bool ok = r.image ? f4fg_req_image(d.device, r.w, r.h, r.fmt, r.usage, r.mips, &req, &rc)
                          : f4fg_req_buffer(d.device, r.bytes, &req);
        if (!ok && r.image)
        {
            /* F4m-2: say what the driver offers for the format, then size it with a stand-in it takes */
            VkFormatProperties fp = {};
            if (d.phys)
                vkGetPhysicalDeviceFormatProperties(d.phys, r.fmt, &fp);
            VkFormat sub = VK_FORMAT_UNDEFINED;
            for (int i = 0; (sub = f3_standin(r.fmt, i)) != VK_FORMAT_UNDEFINED; i++)
                if (f4fg_req_image(d.device, r.w, r.h, sub, r.usage, r.mips, &req))
                    break;
            const size_t n = strlen(d.subs);
            if (n + 2 < sizeof(d.subs))
                snprintf(d.subs + n, sizeof(d.subs) - n, "%s%s format %d -> %d (rc %d, optimal features %#x)", n ? "; " : "",
                         r.name, (int)r.fmt, (int)sub, (int)rc, (unsigned)fp.optimalTilingFeatures);
            if (sub != VK_FORMAT_UNDEFINED)
                ok = true, used = sub;
        }
        if (!ok)
        {
            if (r.image)
                snprintf(d.refused, sizeof(d.refused), "%s, %ux%u, format %d, %u mip(s), no stand-in taken either", r.name,
                         r.w, r.h, (int)r.fmt, r.mips);
            else
                snprintf(d.refused, sizeof(d.refused), "%s, %llu bytes", r.name, (unsigned long long)r.bytes);
            return false;
        }
        if (d.ncache < (int)(sizeof(d.cache) / sizeof(d.cache[0])))
        {
            auto &e = d.cache[d.ncache++];
            e.image = r.image, e.w = r.w, e.h = r.h, e.mips = r.mips, e.fmt = r.fmt, e.usage = r.usage, e.bytes = r.bytes;
            e.req = req, e.used = used;
        }
    }
    uint64_t raw = r.bytes;
    if (r.image)
    {
        raw = 0;
        for (uint32_t m = 0; m < (r.mips ? r.mips : 1u); m++)
        {
            const uint32_t mw = r.w >> m ? r.w >> m : 1u, mh = r.h >> m ? r.h >> m : 1u;
            raw += (uint64_t)mw * mh * f3_bpp(used);
        }
    }
    for (uint32_t i = 0; i < r.count; i++)
    {
        const uint64_t before = d.at;
        f4fg_place_req(req, d.gran, &d.at, &d.align_max);
        d.grp[r.group] += d.at - before;
        d.raw += raw;
        if (r.image)
            d.images++;
        else
            d.buffers++;
    }
    return true;
}
static void f3_dry_begin(uint64_t start)
{
    g_f3d.at = start;
    g_f3d.raw = g_f3d.align_max = 0;
    for (int g = 0; g < F3G_N; g++)
        g_f3d.grp[g] = 0;
    g_f3d.images = g_f3d.buffers = 0;
}
/* the pools the dry run measured (+ F4FG_MARGIN, 2 MiB rounded, as f4fg_build): UE, UE with a 4-image store, UE at
 * 1280x720, LITE-OF, PS5-LITE; 0 = not measured */
enum
{
    F3P_UE,
    F3P_UE4,
    F3P_UE720,
    F3P_LITE,
    F3P_PS5,
    F3P_N
};
static uint64_t g_f4m_pool[F3P_N] = {};
static bool g_f4m_dry_ok = false;
static double f3_mib(uint64_t v)
{
    return (double)v / 1048576.0;
}
/* F5d S0: vkloader/vk_mem_alloc.cpp - the allocator's own blocks one by one (size, unused, largest unused range) */
extern "C" uint32_t ps5vma_default_blocks(VmaAllocator a, uint32_t max, uint32_t *type, VkDeviceSize *size,
                                          VkDeviceSize *unused, VkDeviceSize *range_max);
static void f4m_fsr3_verdict(const char *when)
{
    if (!g_f4m_dry_ok)
        return;
    uint64_t big = 0, sum = 0;
    f4fg_free(&big, &sum);
    /* the allocator's own blocks, unused: what VMA holds beyond its allocations, less the free part of the two pools
     * (printed only, not decided on) */
    uint64_t slack = 0;
    {
        VmaBudget bud[VK_MAX_MEMORY_HEAPS] = {};
        vmaGetHeapBudgets(g_f4.va, bud);
        uint64_t blk = 0, used = 0;
        for (uint32_t i = 0; i < VK_MAX_MEMORY_HEAPS; i++)
            blk += bud[i].statistics.blockBytes, used += bud[i].statistics.allocationBytes;
        uint64_t pool_free = 0;
        const VmaPool pools[] = {g_f4.pool, g_f4fg_pool, g_f4t_pool};
        for (int i = 0; i < 3; i++)
            if (pools[i] != VK_NULL_HANDLE)
            {
                VmaDetailedStatistics st = {};
                vmaCalculatePoolStatistics(g_f4.va, pools[i], &st);
                pool_free += st.statistics.blockBytes - st.statistics.allocationBytes;
            }
        const uint64_t unused = blk > used ? blk - used : 0;
        slack = unused > pool_free ? unused - pool_free : 0;
    }
    /* F5d S0 (THIET-KE-F5D-X4.md 3): those blocks one by one - their size, unused bytes and largest unused range (one
     * image needs one range of its size in one block: option C's question). Printed only */
    char blocks[300];
    {
        enum
        {
            SHOW = 6
        };
        uint32_t bt[SHOW] = {};
        VkDeviceSize bs[SHOW] = {}, bu[SHOW] = {}, br[SHOW] = {};
        const uint32_t nb = ps5vma_default_blocks(g_f4.va, SHOW, bt, bs, bu, br);
        int at = snprintf(blocks, sizeof(blocks), " (%u block%s, MiB size / unused / largest unused range:", nb,
                          nb == 1u ? "" : "s");
        for (uint32_t i = 0; i < nb && i < (uint32_t)SHOW && at > 0 && at < (int)sizeof(blocks); i++)
            at += snprintf(blocks + at, sizeof(blocks) - (size_t)at, "%s type %u %.1f / %.1f / %.1f", i ? "," : "", bt[i],
                           f3_mib(bs[i]), f3_mib(bu[i]), f3_mib(br[i]));
        if (at > 0 && at < (int)sizeof(blocks))
            snprintf(blocks + at, sizeof(blocks) - (size_t)at, "%s)", nb > (uint32_t)SHOW ? ", ..." : nb ? "" : " none");
    }
    const int64_t avail = (int64_t)sum + (int64_t)g_f4.pool_bytes + (int64_t)g_f4fg_pool_bytes;
    double keep[F3P_N];
    const char *v[F3P_N];
    for (int i = 0; i < F3P_N; i++)
    {
        const int64_t k = avail - (int64_t)g_f4m_need_1440 - (int64_t)g_f4m_pool[i];
        keep[i] = (double)k / 1048576.0;
        v[i] = k >= (int64_t)F4FG_HEADROOM ? "FITS" : "SHORT";
    }
    char s[1000]; /* flog keeps 1023 bytes */
    snprintf(s, sizeof(s),
             "F4m: FSR3 FG beside FSR4 (%s): kernel free %.1f MiB in all, largest block %.1f | held now: FSR4 %.1f, MOTION's "
             "pool %.1f | FSR4 with its 1440p pairs only: %.1f | the allocator's own blocks: %.1f MiB unused%s | the game "
             "would keep: UE %.1f, UE 4-image %.1f, UE@720 %.1f, LITE-OF %.1f, PS5-LITE %.1f MiB (%.0f wanted) -> UE %s, UE "
             "4-image %s, UE@720 %s, LITE-OF %s, PS5-LITE %s",
             when, f3_mib(sum), f3_mib(big), f3_mib(g_f4.pool_bytes), f3_mib(g_f4fg_pool_bytes), f3_mib(g_f4m_need_1440),
             f3_mib(slack), blocks, keep[F3P_UE], keep[F3P_UE4], keep[F3P_UE720], keep[F3P_LITE], keep[F3P_PS5],
             f3_mib(F4FG_HEADROOM), v[F3P_UE], v[F3P_UE4], v[F3P_UE720], v[F3P_LITE], v[F3P_PS5]);
    F4L("%s\n", s);
    flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 %s\n", s);
}
/* module start, after f4fg_build (f4_defer): the sizes, the pools, the first verdict */
static void f4m_fsr3_dry(VkDevice device, VmaAllocator allocator)
{
    uint32_t z[4] = {0u, 0u, 0u, 0u};
    if (mv_plausible(MV_OBJ_FALLBACK))
        for (int i = 0; i < 4; i++)
            z[i] = ul_ld32(MV_OBJ_FALLBACK, 0x44 + 4 * i);
    if (z[0] < 180u || z[0] > 7680u || z[1] < 180u || z[1] > 7680u)
    {
        F4L("F4m: FSR3 FG dry run stopped: the game's upscaler holds no plausible render size at module start (%u x %u)\n",
            z[0], z[1]);
        return;
    }
    const uint32_t mrw = z[0], mrh = z[1], dw = LSFG_W, dh = LSFG_H;
    VmaAllocatorInfo vai = {};
    vmaGetAllocatorInfo(allocator, &vai);
    VkPhysicalDeviceProperties pp = {};
    vkGetPhysicalDeviceProperties(vai.physicalDevice, &pp);
    g_f3d.device = device;
    g_f3d.phys = vai.physicalDevice;
    g_f3d.gran = pp.limits.bufferImageGranularity ? pp.limits.bufferImageGranularity : 1u;
    g_f3d.ncache = 0;
    g_f3d.queries = 0;
    g_f3d.refused[0] = 0;
    g_f3d.subs[0] = 0;
    const uint64_t t0 = tsc();
    auto pool = [](uint64_t at) { return f4fg_align(at + F4FG_MARGIN, 2ull << 20); };
    bool ok = true;
    /* the store: 5 images (as F4i) and 4 (one output) */
    f3_dry_begin(0);
    ok = f3_list_store(2u, f3_dry_emit, &g_f3d);
    const uint64_t store5 = g_f3d.at;
    f3_dry_begin(0);
    ok = ok && f3_list_store(1u, f3_dry_emit, &g_f3d);
    const uint64_t store4 = g_f3d.at;
    /* UE at the launch render, placed after the 5-image store: the first line's numbers */
    uint64_t grp[F3G_N] = {}, raw = 0, amax = 0;
    uint32_t nimg = 0, nbuf = 0;
    if (ok)
    {
        f3_dry_begin(store5);
        ok = fsr3fg_list(mrw, mrh, dw, dh, F3OF_UE, f3_dry_emit, &g_f3d);
        for (int g = 0; g < F3G_N; g++)
            grp[g] = g_f3d.grp[g];
        raw = g_f3d.raw, amax = g_f3d.align_max, nimg = g_f3d.images, nbuf = g_f3d.buffers;
        g_f4m_pool[F3P_UE] = pool(g_f3d.at);
    }
    const uint64_t placed_ue = g_f3d.at - store5;
    if (ok)
    {
        f3_dry_begin(store4);
        ok = fsr3fg_list(mrw, mrh, dw, dh, F3OF_UE, f3_dry_emit, &g_f3d);
        g_f4m_pool[F3P_UE4] = pool(g_f3d.at);
    }
    if (ok)
    {
        f3_dry_begin(store5);
        ok = fsr3fg_list(1280u, 720u, dw, dh, F3OF_UE, f3_dry_emit, &g_f3d);
        g_f4m_pool[F3P_UE720] = pool(g_f3d.at);
    }
    uint64_t of_lite = 0;
    if (ok)
    {
        f3_dry_begin(store5);
        ok = fsr3fg_list(mrw, mrh, dw, dh, F3OF_LITE, f3_dry_emit, &g_f3d);
        of_lite = g_f3d.grp[F3G_OF];
        g_f4m_pool[F3P_LITE] = pool(g_f3d.at);
    }
    if (ok)
    {
        f3_dry_begin(store5);
        ok = fsr3fg_list(mrw, mrh, dw, dh, F3OF_PS5, f3_dry_emit, &g_f3d);
        g_f4m_pool[F3P_PS5] = pool(g_f3d.at);
    }
    if (g_f3d.subs[0])
    {
        F4L("F4m: the driver refuses some FSR3 formats as storage images; sized with a stand-in it takes (the same size "
            "or larger - a real FSR3 port needs the same): %s\n", g_f3d.subs);
        flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 F4m: FSR3 formats refused, stand-ins used: %s\n", g_f3d.subs);
    }
    if (!ok)
    {
        F4L("F4m: FSR3 FG dry run stopped: the driver refused a throw-away image or buffer (%s)\n", g_f3d.refused);
        flog("/data/ps5-framegen-logs/ps5-worker.txt",
             "fsr4 F4m: FSR3 FG dry run stopped: the driver refused a throw-away image or buffer (%s)\n", g_f3d.refused);
        return;
    }
    F4L("F4m: FSR3 FG as UE sizes it (dry run, nothing kept): display %ux%u, max render %ux%u | shared (dilated depth, "
        "dilated MVs, reconstructed depth, x2) %.1f MiB | interpolation at render size %.1f | at display size (inpainting "
        "pyramid %ux%u, mask) %.1f | optical flow UE (luma %ux%u, 7 levels x2) %.1f, LITE (luma %ux%u, 3 levels) %.1f | UI "
        "masks %.1f | no previous-source image (the ring's previous frame) | %u images, %u buffers, largest alignment %llu "
        "KiB, granularity %llu, padding over the raw sizes %.1f MiB\n",
        dw, dh, mrw, mrh, f3_mib(grp[F3G_SHARED]), f3_mib(grp[F3G_RENDER]), (dw + 1u) / 2u, (dh + 1u) / 2u,
        f3_mib(grp[F3G_DISPLAY]), dw, dh, f3_mib(grp[F3G_OF]), F3_LITE_LW, F3_LITE_LH, f3_mib(of_lite), f3_mib(grp[F3G_UI]), nimg,
        nbuf, (unsigned long long)(amax >> 10), (unsigned long long)g_f3d.gran,
        placed_ue > raw ? f3_mib(placed_ue - raw) : 0.0);
    F4L("F4m: FSR3 FG store: ring 3 + outputs 2 x %ux%u = %.1f MiB (with one output %.1f)\n", dw, dh, f3_mib(store5),
        f3_mib(store4));
    char motion[64];
    if (g_f4fg_need)
        snprintf(motion, sizeof(motion), "%.1f", f3_mib(g_f4fg_need));
    else
        snprintf(motion, sizeof(motion), "not sized (Frame gen OFF at launch)");
    F4L("F4m: FSR3 FG pools (+ %.0f MiB margin each): UE @ %ux%u %.1f MiB (4-image store %.1f) | UE @ 1280x720 %.1f | "
        "LITE-OF @ %ux%u %.1f | PS5-LITE (today's fsr3.inc sizes, self-owned) %.1f | MOTION as F4i sizes it %s\n",
        f3_mib(F4FG_MARGIN), mrw, mrh, f3_mib(g_f4m_pool[F3P_UE]), f3_mib(g_f4m_pool[F3P_UE4]),
        f3_mib(g_f4m_pool[F3P_UE720]), mrw, mrh, f3_mib(g_f4m_pool[F3P_LITE]), f3_mib(g_f4m_pool[F3P_PS5]), motion);
    F4L("F4m: FSR3 FG dry run: %u driver queries for %d distinct resources, %llu ms\n", g_f3d.queries, g_f3d.ncache,
        (unsigned long long)(TSC_NS(t0, tsc()) / 1000000ull));
    g_f4m_dry_ok = true;
    f4m_fsr3_verdict("module start");
}
#endif /* G6_FSR4_FG */

/* module_start: the device and the allocator are left here, and (F4b) FSR4's memory is reserved; the rest is made when
 * FSR4 is first picked */
static void *f4_status_thread(void *);
#if G6_EXTRAS
static void gfxset_tick(const char *rkeys, unsigned real_x100); /* gfxset.inc (F4z): the game's graphics settings */
static void gs_up_start(uint64_t k0); /* gfxset.inc (F4z3): the gfx-up fuse's memory check at module start */
#else
static inline void gfxset_tick(const char *, unsigned) {}
static inline void gs_up_start(uint64_t) {}
#endif
static void rstat_start(void);                 /* fsr4_rstat.inc: the overlay's DRAWS / GPU TIME */
static void rstat_tick(char *out, size_t cap); /* ... their keys, once a second */
static int rstat_busy_pct(void);              /* F5f: ... and the GPU busy share for the stats bar (-1: not known) */
alignas(0x4000) static uint8_t g_f4_status_stack[256u * 1024u];
static void f4_defer(VkPhysicalDevice pd, VkDevice device, VmaAllocator allocator, uint32_t qf)
{
    g_f4.dev = device;
    g_f4.va = allocator;
    g_f4.qf = qf;
    g_f4.var = -1;
    g_f4.max_extent_2d = 4096u;
    if (pd)
    {
        VkPhysicalDeviceProperties props = {};
        vkGetPhysicalDeviceProperties(pd, &props);
        g_f4.max_extent_2d = props.limits.maxImageDimension2D;
    }
    {
        const int fd = open(F4_LOG, O_WRONLY | O_CREAT | O_TRUNC, 0777); /* a new log each session */
        if (fd >= 0)
            close(fd);
    }
    F4L("F4b (FSR4 fork) F4i F4j F4k F4l F4m F4u F4v F4w F4x F5: module start; student weights: %s; teacher: %s\n", F4_WEIGHTS, F4_TEACHER);
#if G6_FSR4_FG
    /* F4i: Frame gen asked at launch - FSR4 keeps its 1440p-output pairs only and the Output row stays at 1440P, so
     * that memory goes to MOTION (f4fg_build, after the reservation) */
#if G6_HELIXSR_BYOF_ONLY
    // Reserve the store once. The menu gates generation independently of store lifetime.
    g_f4fg_asked = hx_reserve_fg();
    F4L("BYOF: reserve FG %s, initial request %s\n", g_f4fg_asked ? "yes" : "no", sw_on(F4FG_FLAG) ? "ON" : "OFF");
#else
    g_f4fg_asked = sw_on(F4FG_FLAG);
#endif
    if (g_f4fg_asked)
    {
        __atomic_store_n(&g_ul_out_ok, false, __ATOMIC_RELEASE);
        F4L("F4i: Frame gen ON at launch (" F4FG_FLAG "): with the diet store beside FSR4's 4K pairs if the kernel has "
            "both (F4q, the line below); else FSR4's 4K-output pairs are left out of its reservation and the Output row "
            "starts at 1440P - picking 4K stops MOTION for this session and gives its store to those pairs (F4n)\n");
    }
    else
        F4L("F4i: Frame gen OFF at launch (the menu's Frame gen row, then restart the game): real frames only\n");
#endif
    f4_mem_report("module start, before FSR4's reservation", 0, true);
#if G6_FSR4_FG
    {
        uint64_t big = 0, sum = 0; /* F4z3 (THIET-KE-F4Z3 4.3): K0 for the gfx-up fuse - the kernel's, never f4q_kfree */
        f4_kernel_free(&big, &sum); /* the game's memory, also on a Pro with a pool (f4fg_free reads the pool there) */
        gs_up_start(sum); /* without Frame gen in the build: no baseline, the fuse stays off */
    }
#endif
    // Inventory is diagnostic. Each actual pool is admitted against current free memory.
    {
#if G6_HELIXSR_BYOF
        hx_byof_init_variants();
#endif
        uint64_t one[F4_NVAR], need = 0;
        uint64_t need_1440 = 0;                        /* F4m: the block with the 1440p-output pairs only */
#if G6_FSR4_FG
        uint64_t diet_take = 0;
        if (g_f4fg_asked)
        {
            // Dynamic pools charge only the selected family and render size. A missing
            // pair falls back to GAME TAA, which has no neural pool.
            const bool out4k = sw_on(UL_FLAG_OUT4K);
            const unsigned launch = g_ul_boot_rh ? g_ul_boot_rh :
                mv_plausible(MV_OBJ_FALLBACK) ? ul_ld32(MV_OBJ_FALLBACK, 0x48) : 0u;
            const unsigned render = sw_on(UL_FLAG_720) ? 720u :
                sw_on(UL_FLAG_1080) || (out4k && launch > 1080) ? 1080u : launch;
            // Zero denotes an unavailable layout in f5_tier, so GAME TAA uses a one-byte sentinel.
            const auto decide = [&] {
                const uint64_t a = f4_selected_bytes(render, out4k ? 2160u : 1440u);
                const uint64_t b = f4_selected_bytes(render, 1440u);
                const uint64_t all = a ? a : 1, n1440 = b ? b : 1;
                g_f4q_diet = f4q_diet_decide(device, allocator, all, n1440, &diet_take);
            };
            decide();
#if G6_HELIXSR_K_BYOF
            /* Frame gen beside Hybrid does not fit with LS1's 42 MiB: once more with EASU */
            if (out4k && (!g_f4q_diet || g_f4o_lsfg) && f4_picked_mode() == 5 && hxk_ls1_drop("Frame gen needs its memory"))
                decide();
#endif
#if G6_HX_FAST
            /* the same for E FAST, with Catmull-Rom */
            if (out4k && (!g_f4q_diet || g_f4o_lsfg) && f4_picked_mode() == 6 && hx_fast_ls1_drop("Frame gen needs its memory"))
                decide();
#endif
        }
        const bool fg_holds_4k = g_f4fg_asked && (!g_f4q_diet || g_f5_x3 || g_f4o_lsfg);
#if G6_HELIXSR_K_BYOF
        hxk_4k_held = fg_holds_4k;
#endif
#endif
        for (int v = 0; v < F4_NVAR; v++)
        {
            const f4_variant &V = f4_var_tab[v];
#if G6_HELIXSR_BYOF
            bool hx_missing = V.family == 2 && !g_hx_pairs[f4_e_pair(v)].present;
#if G6_HELIXSR_K_BYOF
            if (V.family >= 3) hx_missing = !V.scratch; /* K, K Hybrid, E FAST */
#endif
#if G6_F4_EXTERNAL
            if (V.family < 2) hx_missing = !f4_ext_available(V.family);
#endif
#else
            const bool hx_missing = false;
#endif
            one[v] = hx_missing ? 0 : f4_variant_pool_bytes(v);
#if G6_FSR4_FG
            const bool fg_out = !hx_missing && fg_holds_4k && V.oh == 2160u;
#else
            const bool fg_out = false;
#endif
            g_f4.left_out[v] = hx_missing || fg_out;
            g_f4n_fg_out[v] = !hx_missing && fg_out;
            /* Prism5's rows count only while its switch is on: off, the inventory is what it was */
            const bool idle = f4_fam_p5(V.family) && f4_picked_mode() != V.family + 1;
            if (!hx_missing && !idle && V.oh == 2160u) g_f4n_has_4k = true;
            F4L("  chain %-8s (%s, %s): %d kernels, needs %.1f MiB%s%s%s\n", V.name,
                f4_fam_p5(V.family) ? "PRISM5" : V.family == 5 ? "E FAST" : V.family == 4 ? "K HYBRID" : V.family == 3 ? "HELIXSR K" : V.family == 2 ? "HELIXSR E" : V.family ? "FSR4 FULL" : "FSR4", V.what,
                V.nk, (double)one[v] / 1048576.0,
                hx_missing ? " - MISSING model pack in " HX_BYOF_DIR
                : fg_out   ? (g_f5_x3      ? " - LEFT OUT while Frame gen x3 runs (F5): Output stays 1440P"
                              : g_f4o_lsfg ? " - LEFT OUT: the Generator row is LSFG at launch (F4o): Output stays 1440P"
                                           : " - LEFT OUT while Frame gen runs (F4i); Output 4K brings it back (F4n)")
                           : "",
                f4_untrained(V) ? " - outside the student's trained range (1.333x-2.0x)" : "",
                V.family == 1 && V.oh > 2u * V.lh
                    ? (F4_TEACHER_ULTRA_4U ? " - 3.0x with FSR4's own Ultra Performance model (v07 i8 ultraperf)"
                                           : " - 3.0x with FSR4's QUALITY model (its Ultra Performance model is not embedded)")
                : !(f4_native(V) && V.family == 1) ? ""
                : F4_TEACHER_NATIVE_N              ? " - native AA with FSR4's own Native AA model (v07 i8 native)"
                                                   : " - native AA with FSR4's QUALITY model (its Native AA model is not embedded)");
            if (!g_f4.left_out[v] && !idle)
                need = one[v] > need ? one[v] : need;
            if (!hx_missing && !idle && V.oh != 2160u)
                need_1440 = one[v] > need_1440 ? one[v] : need_1440;
        }
        g_f4m_need_1440 = need_1440;
#if G6_FSR4_FG
        if (g_f4q_diet && !g_f5_x3 && !g_f4o_lsfg && diet_take)
            need = diet_take; /* F4q: all the pairs (rung 2: 8 MiB less margin); F5 x3: the 1440p pairs, as sized here */
#endif
        /* Dynamic right-sized pool: do NOT pre-reserve 320 MiB at boot!
         * Game TAA keeps 0 MiB; each active upscaler chain allocates only its exact right-sized pool
         * (~160-176 MiB for Model E / FSR4 <=1440p, 208/410 MiB for Model K 720p to 1440p/4K with R16F) with an 80 MiB kernel headroom guard,
         * and releases the old pool before allocating a new one. */
        g_f4.pool = VK_NULL_HANDLE;
        g_f4.pool_bytes = 0;
        g_f4.last_want = 0;
        F4L("reservation: dynamic per-chain pool enabled (0.0 MiB at boot; largest admitted %.1f MiB, 1440p %.1f MiB)\n",
            (double)need / 1048576.0, (double)g_f4m_need_1440 / 1048576.0);
        f4_mem_report("after dynamic FSR4 boot (0 MiB reserved)", 0, true);
    }
    /* F4d: which launch profile runs - the sizes the game's upscaler holds now (as the menu reads them); if it is not
     * sized yet, f4_tick says it at the first upscaler call */
    if (mv_plausible(MV_OBJ_FALLBACK))
    {
        const uint32_t z[4] = {ul_ld32(MV_OBJ_FALLBACK, 0x44), ul_ld32(MV_OBJ_FALLBACK, 0x48), ul_ld32(MV_OBJ_FALLBACK, 0x4c),
                               ul_ld32(MV_OBJ_FALLBACK, 0x50)};
        if (z[0] >= 180u && z[0] <= 7680u && z[1] >= 180u && z[1] <= 7680u && z[2] >= 180u && z[2] <= 7680u && z[3] >= 180u &&
            z[3] <= 7680u)
        {
            f4_log_profile("module start", z[0], z[1], z[2], z[3]);
            g_f4.said_profile = true;
        }
    }
#if G6_FSR4_FG
    if (g_f4fg_asked)
        f4fg_build(device, allocator); /* F4i: MOTION beside FSR4, or nothing (the F4 log says why) */
    g_f4fg_live_state = __atomic_load_n(&g_f4fg_on, __ATOMIC_ACQUIRE) ? F4FG_LIVE_ON : F4FG_LIVE_OFF;
    if (g_f4fg_asked || sw_on(F4M_DRY_FLAG))
        f4m_fsr3_dry(device, allocator); /* F4m part B: FSR 3.1 FG's memory as UE sizes it, nothing kept */
    if (g_f4fg_asked)
    {
        f4n_after_fg();
        if (!g_f4fg_on) f4fg_failure_snapshot();
    }
    f4s_start(); /* F4s: /data/ps5-fg-f4s-ms, -off, the unfinished-build marker (FSR3 is built later, on the worker) */
#if G6_FSR4_LSFG
    f4t_start(); /* F4t: /data/ps5-fg-f4t-ms, -on, -off, the crash markers (LSFG is built later, on the worker) */
#endif
#endif
    rstat_start(); /* the overlay's DRAWS / GPU TIME: /data/ps5-fg-norstat */
    {
        const size_t reclaimed = lsfg_heap_reclaim();
        if (reclaimed)
            F4L("heap: reclaimed %.1f MiB of idle compile chunks back to kernel at boot\n", (double)reclaimed / 1048576.0);
    }
    g_f4.deferred = true;
    pthread_attr_t attr;
    pthread_t th = {};
    int rc = -99;
    if (pthread_attr_init(&attr) == 0)
    {
        rc = pthread_attr_setstack(&attr, g_f4_status_stack, sizeof(g_f4_status_stack));
        if (rc == 0)
            rc = pthread_create(&th, &attr, f4_status_thread, nullptr);
        pthread_attr_destroy(&attr);
    }
    flog("/data/ps5-framegen-logs/ps5-worker.txt",
         "fsr4 F4c: Upscaler > FSR4 (%s, the student) / FSR4 FULL (%s, the teacher) build their chain when first "
         "picked; frame generation %s; reserved %.1f MiB; student weights: %s; teacher: %s; status thread %d\n",
         F4_FLAG, F4_FLAG_FULL,
         !__atomic_load_n(&g_f4fg_on, __ATOMIC_ACQUIRE) ? "OFF this session (its resources are not made)"
         : g_fg_nomotion ? "ON (F4W: LSFG's store beside FSR4, no MOTION)"
                         : "ON (F4i: MOTION x2 beside FSR4)",
         (double)g_f4.pool_bytes / 1048576.0, F4_WEIGHTS, F4_TEACHER, rc);
}
/* the worker: the selected mode to the render side. A chain hands the picture back to the game's TAA only once that has
 * run beside it again for more than 8 calls (with SKIP its history is old). True: on its way still, call again */
static bool f4_handoff(int selected)
{
#if G6_HELIXSR_K_BYOF
    bool changing_k = hxk_format_changed(selected);
#if G6_HX_FAST
    changing_k = changing_k || hx_fast_changed(selected);
#endif
#else
    const bool changing_k = false;
#endif
    const bool handing_back = selected != g_f4_flag || changing_k;
    if (!handing_back || !f4_taa_warming())
        __atomic_store_n(&g_f4_flag, selected, __ATOMIC_RELEASE);
    __atomic_store_n(&g_f4_skiptaa, !handing_back && !g_f4_reset_pending && !sw_on(F4_FLAG_RUN_TAA),
                     __ATOMIC_RELEASE);
    return handing_back;
}
/* the worker, after each frame's work: R1 pressed, or the comparison over - handed over in a few frames instead of two
 * polls. No file is looked at (the switch cache) and nothing is waited for. True: poll the switches now - at the press,
 * and once the game's TAA has warmed up (ul_poll asks for the reset only then) */
static bool f4_compare_tick(void)
{
    static bool on = false, busy = false;
    static int phase = F4P_NONE;
    menu_compare_poll();
    const bool now = ab_compare_on(g_ab);
    bool wake = now != on;
    if (wake)
        on = now, busy = true;
    if (busy)
    {
        busy = f4_handoff(f4_selected_mode());
        wake = wake || !busy;
    }
    /* v1.4.3e: the chain has just gone back: ul_poll waits for that before it asks for the reset */
    wake = wake || (now && phase != F4P_NONE && g_f4.phase == F4P_NONE);
    phase = g_f4.phase;
    return wake;
}
#if G6_FSR4_FG
/* a chain kept warm under GAME TAA is in the way: Frame gen is asked and its store or its generator is not there yet
 * (being built, waiting for memory, refused and trying again, switching) */
static bool f4_hold_fg_waits(void)
{
    if (!sw_on(F4FG_FLAG) || __atomic_load_n(&g_f4n_gave, __ATOMIC_ACQUIRE))
        return false; /* not asked, or given up for Output 4K this session */
    if (!__atomic_load_n(&g_f4fg_on, __ATOMIC_ACQUIRE) || g_f4fg_live_state != F4FG_LIVE_ON ||
        __atomic_load_n(&g_f4fg_retrying, __ATOMIC_ACQUIRE) || __atomic_load_n(&g_f4fg_low_memory, __ATOMIC_ACQUIRE))
        return true;
    const int run = f4o_menu_run();
    const int st = md_is_lsfg(run) ? f4t_menu_gen() : run == GEN_FSR3 ? f4s_menu_state() : (int)F4S_MS_LIVE;
    return st == F4S_MS_WAIT || st == F4S_MS_WAIT4K;
}
#endif
/* twice a second, with the other switches */
static void f4_poll(void)
{
    const int selected = f4_selected_mode();
#if G6_HELIXSR_K_BYOF
    hxk_requested_rg16 = sw_on(HXK_RG16_FLAG);
    hxk_requested_tiled = sw_on(HXK_TILED_FLAG);
    hxk_finish_poll();
#endif
#if G6_HX_FAST
    hx_fast_poll();
#endif
#if G6_HX_DF
    hx_df_poll(); /* the Dark-spot fix row: live, the next block (hx_df.inc) */
#endif
    (void)f4_handoff(selected);
    for (int v = 0; v < F4_NVAR; ++v)
    {
        f4_retry &retry = f4_wait[v];
        if (!retry.memory || !g_f4.failed[v] || !retry.due() || f4_var_tab[v].family != selected - 1)
            continue;
        retry.at = tsc();
        uint64_t big, sum;
        f4_device_free(&big, &sum);
        const uint64_t need = f4_variant_pool_bytes(v);
        if (retry.enough(big, sum, need, need))
            retry.memory = g_f4.failed[v] = false;
    }
    const int jm = sw_on(F4_FLAG_JIT_GAME) ? 1 : sw_on(F4_FLAG_JIT_X) ? 2 : sw_on(F4_FLAG_JIT_Y) ? 3 : 0;
    if (jm != g_f4_jitmode) /* F4e: the FSR4 jitter row changed - the jitter's phase once more (this thread and
                             * f4_build_step, both the worker, are the only writers of the request) */
        __atomic_store_n(&g_f4_jlog_req, g_f4_jlog_req + 1u, __ATOMIC_RELEASE);
    __atomic_store_n(&g_f4_jitmode, jm, __ATOMIC_RELEASE);
    __atomic_store_n(&g_f4_expmode,
                     sw_on(F4_FLAG_EXP_STEP)  ? 1
                     : sw_on(F4_FLAG_EXP_F7C) ? 2
                     : sw_on(F4_FLAG_EXP_HOLD) ? 3
                     : sw_on(F4_FLAG_EXP_I6A) ? 4
                                              : 0,
                     __ATOMIC_RELEASE);
    __atomic_store_n(&g_f4_nots, sw_on(F4_FLAG_NOTS) ? 1 : 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_f4_gapreset, sw_on(F4_FLAG_GAP_RESET) ? 1 : 0, __ATOMIC_RELEASE); /* 2d */
    __atomic_store_n(&g_f4_rcashdr_off, sw_on(F4_FLAG_RCAS_HDR_OFF) ? 1 : 0, __ATOMIC_RELEASE); /* 2c */
    __atomic_store_n(&g_f4_rcasdark_off, sw_on(F4_FLAG_RCAS_DARK_OFF) ? 1 : 0, __ATOMIC_RELEASE); /* 2e */
    __atomic_store_n(&g_f4_hist_off, sw_on(F4_FLAG_HIST_OFF) ? 1 : 0, __ATOMIC_RELEASE); /* 2b */
    {
        /* F4r (P3): the motion factor's file (opened only while the switch cache says it is there) */
        const int k = sw_on(F4R_MVK_FILE) ? f4r_read_int(F4R_MVK_FILE, 1000) : 1000;
        static int k_said = 1000;
        __atomic_store_n(&g_f4r_mvk, k, __ATOMIC_RELEASE);
        if (k != k_said)
        {
            k_said = k;
            F4L("F4r: the motion's scale in FSR4's UBO x %.3f (" F4R_MVK_FILE "%s)\n", (double)k / 1000.0,
                k == 1000 ? ": gone or 1000, as before" : ", TEST");
        }
    }
    {
        /* F4q 6.5 / v1.2.1: focus-mid and focus-fg are ON by default; -off switches restore the old behavior. */
        const bool fi = sw_on("/data/ps5-fg-f4q-focus-insert");
        const bool ff = !sw_on("/data/ps5-fg-f4q-focus-fg-off");
        const bool fm = !sw_on("/data/ps5-fg-f4q-focus-mid-off"); /* 6.6, 6.8 */
        const bool fs = sw_on("/data/ps5-fg-fx-fg-safe");         /* v1.3: skip FG on MID frames too */
        static int said = -1;
        const int now = (fi ? 1 : 0) + (ff ? 2 : 0) + (fm ? 4 : 0) + (fs ? 8 : 0);
        __atomic_store_n(&g_f4q_focus_insert, fi, __ATOMIC_RELEASE);
        __atomic_store_n(&g_f4q_focus_fg, ff, __ATOMIC_RELEASE);
        __atomic_store_n(&g_f4q_focus_mid, fm, __ATOMIC_RELEASE);
        __atomic_store_n(&g_f4q_fx_safe, fs, __ATOMIC_RELEASE);
        if (now != said)
        {
            said = now;
            F4L("F4q: the upscaler's shape guard: a range that is not the plain two passes gets %s; Frame gen in it %s\n",
                fm   ? "our block right behind the second pass when it starts with the plain two (focus-mid, the default since 6.8)"
                : fi ? "our block anyway (TEST: focus-insert)"
                     : "no FSR4 block (GAME TAA shows)",
                ff ? "keeps running (focus-fg, default since v1.2.1)" : "is held (real frames only; /data/ps5-fg-f4q-focus-fg-off)");
        }
    }
    {
        /* F4l: the Sharpness row's switches (the same ones the display RCAS of the plain builds reads) */
        const int sh = sw_on("/data/ps5-fg-rcas-high") ? 3 : sw_on("/data/ps5-fg-rcas-med") ? 2
                     : sw_on("/data/ps5-fg-rcas-low")  ? 1 : 0;
        static int sh_said = -1, force_said = -2;
        const int force = __atomic_load_n(&g_f4_sharp_force, __ATOMIC_ACQUIRE);
        __atomic_store_n(&g_f4_sharp, sh, __ATOMIC_RELEASE);
        if (sh != sh_said || force != force_said)
        {
            const int now = f4_sharp_now();
            const bool live = __atomic_load_n(&g_f4_live_var, __ATOMIC_ACQUIRE) >= 0;
            if (sh_said < 0)
                F4L("F4l: Sharpness is FSR4's own RCAS (after the chain's last kernel, before the game's post): OFF / "
                    "LOW / MED / HIGH = s 0 / 0.35 / 0.70 / 0.95, strength exp2(-(2 - 2 s)) = 0 / 0.406 / 0.660 / "
                    "0.933; source: the chain's history image (no memory of its own); now %s\n",
                    k_f4_sharp_name[now]);
            else
                F4L("F4l: Sharpness %s -> %s (s %.2f, strength %.3f)%s - %s\n",
                    k_f4_sharp_name[sh_said < 0 ? 0 : sh_said], k_f4_sharp_name[sh], (double)k_f4_sharp_s[now],
                    (double)k_f4_sharp_con[now],
                    force == 0 ? "; forced OFF by the comparison capture" : "",
                    live ? "in the blocks built from now on"
                         : "no FSR4 chain is live (GAME TAA / OFF): nothing is sharpened in this build");
            sh_said = sh;
            force_said = force;
        }
    }
    {
        /* F4u: the Color & contrast row's switches (the same ones the display grade of the plain builds reads) and
         * the test split (no menu row) */
        const int co = sw_on("/data/ps5-fg-color-cinema") ? 3 : sw_on("/data/ps5-fg-color-vivid") ? 2
                     : sw_on("/data/ps5-fg-color-subtle") ? 1 : 0;
        const int split = sw_on("/data/ps5-fg-color-split") ? 1 : 0;
        static int co_said = -1, cforce_said = -2, split_said = -1;
        const int force = __atomic_load_n(&g_f4_color_force, __ATOMIC_ACQUIRE);
        __atomic_store_n(&g_f4_color, co, __ATOMIC_RELEASE);
        __atomic_store_n(&g_f4_color_split, split, __ATOMIC_RELEASE);
        if (co != co_said || force != cforce_said || split != split_said)
        {
            const int now = f4_color_now();
            const bool live = __atomic_load_n(&g_f4_live_var, __ATOMIC_ACQUIRE) >= 0;
            const uint32_t w = f4_grade_word();
            if (co_said < 0)
                F4L("F4u: Color & contrast is graded in the FSR4 block (its last dispatch, after RCAS, on scene-linear "
                    "colour before the game's post): OFF / SUBTLE / VIVID / CINEMA = contrast 0 / 0.16 / 0.26 / 0.42, "
                    "vibrance 0 / 0.45 / 1.00 / 0.30; pivot: the exposure state's mean luminance; no memory of its own; "
                    "now %s%s\n",
                    k_f4_color_name[now], split ? " (TEST split: left half only)" : "");
            else
            {
                char forced[48] = "";
                if (force >= 0)
                    snprintf(forced, sizeof forced, "; forced %s by the comparison capture", k_f4_color_name[now]);
                F4L("F4u: Color %s -> %s (contrast %.2f, vibrance %.2f, UBO byte 100 = 0x%08x)%s%s - %s\n",
                    k_f4_color_name[co_said < 0 ? 0 : co_said], k_f4_color_name[co], (double)k_f4_color_con[now],
                    (double)k_f4_color_vib[now], w, forced, split ? "; TEST split: left half only" : "",
                    live ? "in the blocks built from now on"
                         : "no FSR4 chain is live (GAME TAA / OFF): nothing is graded in this build");
            }
            co_said = co;
            cforce_said = force;
            split_said = split;
        }
    }
    /* F4j: after each game reset the live path asked for (a new render / output): the kernel's memory and the sizes
     * the game's upscaler holds now - the game's memory at every Output / Render pick, as evidence */
    static uint32_t resets_seen = 0;
    const uint32_t rd = __atomic_load_n(&g_ul_resets_done, __ATOMIC_ACQUIRE);
    if (rd != resets_seen && g_f4.deferred)
    {
        resets_seen = rd;
        g_f4.said_native = false; /* F4m: the native AA key line again at the new sizes */
        f4_mem_report("F4j: after a game reset", 0, true);
        if (mv_plausible(MV_OBJ_FALLBACK))
            f4_log_profile("F4j: after a game reset", ul_ld32(MV_OBJ_FALLBACK, 0x44), ul_ld32(MV_OBJ_FALLBACK, 0x48),
                           ul_ld32(MV_OBJ_FALLBACK, 0x4c), ul_ld32(MV_OBJ_FALLBACK, 0x50));
#if G6_FSR4_FG
        f4m_fsr3_verdict("after a game reset"); /* F4m part B (nothing when the dry run did not run) */
#endif
    }
#if G6_FSR4_FG
    {
        /* F4m part B: the verdict once more after 120 s of the game's upscaler running without a stop (in game, not in
         * a loading screen or the pause menu) - does the game take more memory after start-up? */
        static bool said_120 = false;
        static uint64_t calls_prev = 0, run_t0 = 0;
        const uint64_t c = __atomic_load_n(&g_f4c.calls, __ATOMIC_ACQUIRE);
        if (g_f4m_dry_ok && !said_120)
        {
            if (c == calls_prev)
                run_t0 = 0;
            else if (calls_prev != 0 && run_t0 == 0)
                run_t0 = tsc();
            else if (run_t0 != 0 && TSC_NS(run_t0, tsc()) >= 120000000000ull)
            {
                said_120 = true;
                f4m_fsr3_verdict("120 s in game");
            }
        }
        calls_prev = c;
    }
    f4o_row_poll(); /* F4o: when the Generator row last changed (one generator at a time: settle, free, then build) */
    if (g_f4fg_live_state == F4FG_LIVE_ON)
    {
#if G6_FSR4_LSFG
        f4t_poll();
#endif
        f4s_poll();
    }
    /* Dynamic pool reclaim on GAME TAA (g_f4_flag == 0) while a chain sits warm: drained via F4e, g_f4.pool (160-280 MiB)
     * back to the kernel. v1.4.3b: after 60 s (it was 2 s), so going back to the model at the same sizes needs no load;
     * after 2 s when frame generation waits for memory or the kernel is short (ab_compare.h). Another family or size
     * drains it at once (f4_tick) */
    {
        static ab_hold hold = {};
        const bool taa_idle = __atomic_load_n(&g_f4_flag, __ATOMIC_ACQUIRE) == 0 && g_f4.phase == F4P_READY;
        const bool comparing = ab_compare_on(g_ab);
        uint64_t big = 0, room = 0;
        if (taa_idle && !comparing)
            f4_device_free(&big, &room);
        const int why = ab_hold_step(hold, taa_idle, comparing, taa_idle && f4_hold_fg_waits(), room, tsc(),
                                     NS_TO_TSC(AB_GRACE_NS), NS_TO_TSC(AB_HOLD_NS));
        if (why != AB_HOLD_KEEP && !f4v_staged())
        {
            hold.run = false;
            __atomic_store_n(&g_f4_live_var, -1, __ATOMIC_SEQ_CST);
            g_f4.said_inflight = false;
            for (uint32_t i = 0; i < F4_RING; i++)
            {
                int ready = F4S_READY;
                (void)__atomic_compare_exchange_n(&g_f4_slots[i].state, &ready, F4S_NONE, false, __ATOMIC_ACQ_REL,
                                                  __ATOMIC_ACQUIRE);
            }
            g_f4.drain_label_target = 0;
            g_f4.drain_t0 = tsc();
            g_f4.drain_calls = __atomic_load_n(&g_f4c.calls, __ATOMIC_ACQUIRE);
            g_f4.phase = F4P_DRAINING;
            F4L("pool: GAME TAA: %s - draining warm chain %s to release pool back to kernel (%.1f MiB free)\n",
                why == AB_HOLD_TIME ? "idle for 60 s"
                : why == AB_HOLD_FG ? "frame generation waits for memory"
                                    : "less than 80 MiB free",
                f4_var_tab[g_f4.var].name, (double)room / 1048576.0);
        }
        else if (!taa_idle && g_f4.phase == F4P_NONE && g_f4.pool && !f4v_staged())
            f4_pool_release("idle pool");
    }
    f4q_poll(); /* F4q: the 4K gate; F4n: Output 4K picked while MOTION runs - MOTION gives its store */
#endif
}
/* Dynamic right-sizing of g_f4.pool per active upscaler variant (0 MiB on TAA, ~160-176 MiB on E/FSR4, ~280 MiB on K) */
static uint64_t f4_variant_pool_bytes(int v)
{
    if (v < 0 || v >= F4_NVAR)
        return 0;
    const f4_variant &V = f4_var_tab[v];
#if G6_PRISM5_FSR31
    if (f4_fam_p5(V.family))
        return p5_pool_bytes(V.scratch);
#endif
#if G6_HELIXSR_BYOF
    uint64_t o = f4_fam_e(V.family) ? hx_bundle_need(V.scratch)
               : f4_fam_k(V.family) ? (uint64_t)V.scratch
                               : ((uint64_t)V.ow * V.oh * (8u + 8u + 4u) + V.scratch);
#else
    uint64_t o = (uint64_t)V.ow * V.oh * (8u + 8u + 4u) + V.scratch;
#endif
    for (int i = 0; i < F4_NW; i++)
        if (f4_w_used(V, i))
            o += f4_w_tab[i].bytes + 0x10000u;
    const uint64_t margin = 16ull << 20;
    return (o + margin + 0x1fffffull) & ~0x1fffffull;
}

static void f4_pool_reclaim(uint64_t was, const char *why)
{
#if G6_FSR4_FG
    g_reclaim_bytes = 0; // ordinary releases reclaim all pending chunks too
#endif
    const size_t reclaimed = lsfg_heap_reclaim();
    uint64_t big = 0, sum = 0;
    f4_kernel_free(&big, &sum);
    F4L("pool: released %.1f MiB (%s; heap reclaimed %.1f MiB; kernel free %.1f MiB, largest %.1f MiB)\n",
        (double)was / 1048576.0, why ? why : "done", (double)reclaimed / 1048576.0, (double)sum / 1048576.0,
        (double)big / 1048576.0);
    flog("/data/ps5-framegen-logs/ps5-worker.txt",
         "fsr4 pool: released %.1f MiB (%s; kernel free %.1f MiB)\n", (double)was / 1048576.0, why ? why : "done",
         (double)sum / 1048576.0);
}

#if G6_FSR4_FG
static const char *g_reclaim_reason; /* release callers pass string literals */
static void f4_pool_reclaim_pending()
{
    if (!g_reclaim_bytes) return;
    f4_pool_reclaim(g_reclaim_bytes, g_reclaim_reason);
}
#endif

static void f4_pool_release(const char *why)
{
    if (!g_f4.pool || !g_f4.va)
        return;
    VmaDetailedStatistics st = {};
    vmaCalculatePoolStatistics(g_f4.va, g_f4.pool, &st);
    if (st.statistics.allocationCount != 0)
    {
        F4L("pool: kept %.1f MiB (%u live allocations remain; %s)\n", (double)g_f4.pool_bytes / 1048576.0,
            st.statistics.allocationCount, why ? why : "");
        return;
    }
    const uint64_t was = g_f4.pool_bytes;
    vmaDestroyPool(g_f4.va, g_f4.pool);
    g_f4.pool = VK_NULL_HANDLE;
    g_f4.pool_bytes = 0;
#if G6_FSR4_FG
    if (g_f4_reset_pending && (f4fg_tearing_down() || (g_f4fg_on && !f4fg_reset_quiesced())))
    {
        g_reclaim_reason = g_reclaim_bytes ? "multiple deferred releases" : why;
        g_reclaim_bytes += was;
        return;
    }
#endif
    f4_pool_reclaim(was, why);
}

static bool f4_pool_ensure_need(int v, uint64_t need);
static bool f4_pool_ensure(int v)
{
    return f4_pool_ensure_need(v, f4_variant_pool_bytes(v));
}
#if G6_HX_DF
/* HelixSR E: its pool with the dark-spot fix's room when the pass may run, else (or refused) its own (hx_df.inc) */
static bool f4_pool_ensure_e(int v)
{
    const f4_variant &V = f4_var_tab[v];
    const bool want = f4_fam_e(V.family) && hx_df_ready;
    const HxByofPair *const P = want ? &g_hx_pairs[f4_e_pair(v)] : nullptr; /* the network's sizes, E FAST's 1440p too */
    return hx_df_pool_ensure(want, f4_variant_pool_bytes(v), P ? hx_df_pool_extra(P->lw, P->lh, P->ow, P->oh) : 0u,
                             g_f4.pool != VK_NULL_HANDLE, g_f4.pool_bytes,
                             [v](uint64_t need) { return f4_pool_ensure_need(v, need); });
}
#endif
/* the pool for variant v, `need` bytes (f4_variant_pool_bytes, or HelixSR E's with the dark-spot fix's room) */
static bool f4_pool_ensure_need(int v, uint64_t need)
{
    if (!need || !g_f4.va)
        return false;
    if (g_f4.pool)
    {
        if (g_f4.pool_bytes >= need && (g_drv_pool_bytes || g_f4.pool_bytes <= need + (24ull << 20)))
            return true; /* already right-sized for this tier */
        f4_pool_release("resizing for next upscaler");
        if (g_f4.pool)
            return g_f4.pool_bytes >= need; /* could not destroy; reuse if large enough */
    }
    uint64_t big = 0, sum = 0;
#if G6_FSR4_FG
    f4_device_free(&big, &sum);
    const uint64_t guard = F4FG_HEADROOM;
#else
    f4_device_free(&big, &sum);
    const uint64_t guard = 80ull << 20;
#endif
    if (big < need || sum < need + guard)
    {
        const size_t reclaimed = lsfg_heap_reclaim();
        if (reclaimed > 0)
        {
            f4_device_free(&big, &sum);
            F4L("pool: reclaimed %.1f MiB idle heap before retry (kernel free %.1f MiB, largest %.1f MiB)\n",
                (double)reclaimed / 1048576.0, (double)sum / 1048576.0, (double)big / 1048576.0);
        }
    }
    if (big < need || sum < need + guard)
    {
        F4L("pool: REFUSED %.1f MiB for %s (kernel free %.1f MiB, largest %.1f MiB, %.0f MiB headroom guard)\n",
            (double)need / 1048576.0, f4_var_tab[v].name, (double)sum / 1048576.0, (double)big / 1048576.0,
            (double)guard / 1048576.0);
        flog("/data/ps5-framegen-logs/ps5-worker.txt",
             "fsr4 pool: REFUSED %.1f MiB for %s (kernel free %.1f MiB, largest %.1f MiB, %.0f MiB guard)\n",
             (double)need / 1048576.0, f4_var_tab[v].name, (double)sum / 1048576.0, (double)big / 1048576.0,
             (double)guard / 1048576.0);
        return false;
    }
    VmaAllocationCreateInfo aci = {};
    aci.usage = VMA_MEMORY_USAGE_CPU_TO_GPU;
    uint32_t type = 0;
    VkResult r = vmaFindMemoryTypeIndex(g_f4.va, ~0u, &aci, &type);
    VmaPoolCreateInfo pci = {};
    pci.memoryTypeIndex = type;
    pci.blockSize = need;
    pci.minBlockCount = 1;
    pci.maxBlockCount = 1;
    if (r == VK_SUCCESS)
        r = vmaCreatePool(g_f4.va, &pci, &g_f4.pool);
    if (r != VK_SUCCESS || !g_f4.pool)
    {
        g_f4.pool = VK_NULL_HANDLE;
        g_f4.pool_bytes = 0;
        F4L("pool: %.1f MiB for %s FAILED (%d)\n", (double)need / 1048576.0, f4_var_tab[v].name, (int)r);
        return false;
    }
    g_f4.pool_bytes = need;
    uint64_t big1 = 0, sum1 = 0;
    f4_device_free(&big1, &sum1);
    F4L("pool: allocated %.1f MiB for %s (kernel free %.1f -> %.1f MiB)\n", (double)need / 1048576.0,
        f4_var_tab[v].name, (double)sum / 1048576.0, (double)sum1 / 1048576.0);
    flog("/data/ps5-framegen-logs/ps5-worker.txt",
         "fsr4 pool: allocated %.1f MiB for %s (kernel free %.1f -> %.1f MiB)\n", (double)need / 1048576.0,
         f4_var_tab[v].name, (double)sum / 1048576.0, (double)sum1 / 1048576.0);
    return true;
}

/* every loop of the frame worker: one slow step at the most, then this frame's blocks */
static void f4_tick(void)
{
    if (!g_f4.deferred || g_label == nullptr)
        return;
#if G6_HELIXSR_K_BYOF
    if ((hxk_requested_rg16 != hxk_rg16 || hxk_requested_tiled != hxk_tiled ||
         hxk_requested_ls1 != hxk_ls1) && g_f4.phase == F4P_NONE)
    {
        hxk_rg16 = hxk_requested_rg16;
        hxk_tiled = hxk_requested_tiled;
        hxk_ls1 = hxk_requested_ls1;
        hxk_f4_probe(g_f4.max_extent_2d);
        for (int i = 0; i < HXK_BYOF_PAIRS + 2; ++i) /* both Hybrid inputs */
        {
            const int v = F4_FSR4_NVAR + HX_BYOF_PAIRS + i;
            f4_var_tab[v].scratch = i < HXK_BYOF_PAIRS ? g_hxk_pairs[i].vram_bytes : hxk_hybrid_bytes[i - HXK_BYOF_PAIRS];
            const bool missing = !f4_var_tab[v].scratch;
            g_f4n_fg_out[v] = !missing && hxk_4k_held && f4_var_tab[v].oh == 2160u;
            g_f4.left_out[v] = missing || g_f4n_fg_out[v];
            f4_wait[v].memory = g_f4.failed[v] = false;
            // The previous format's failed allocation can outlive the chain in both menu sources.
            __atomic_store_n(&g_f4.failure[v], (const char *)nullptr, __ATOMIC_RELEASE);
            if (__atomic_load_n(&g_f4_load.var, __ATOMIC_RELAXED) == v)
                __atomic_store_n(&g_f4_load.state, F4L_NONE, __ATOMIC_RELEASE);
        }
        F4L("K history format: %s, images 82-86 %s\n", hxk_rg16 ? "RG16F" : "R16F", hxk_tiled ? "tiled" : "linear");
    }
#endif
#if G6_HX_FAST
    if (hx_fast_requested_ls1 != hx_fast_ls1 && g_f4.phase == F4P_NONE) /* E FAST's LS1: the 4K rows' memory */
    {
        hx_fast_rows();
        for (int v = F4_FAST_AT + 3; v < F4_FAST_AT + HX_FAST_NVAR; ++v)
        {
            const bool missing = !f4_var_tab[v].scratch;
            g_f4n_fg_out[v] = !missing && hxk_4k_held;
            g_f4.left_out[v] = missing || g_f4n_fg_out[v];
            f4_wait[v].memory = g_f4.failed[v] = false;
            __atomic_store_n(&g_f4.failure[v], (const char *)nullptr, __ATOMIC_RELEASE);
            if (__atomic_load_n(&g_f4_load.var, __ATOMIC_RELAXED) == v)
                __atomic_store_n(&g_f4_load.state, F4L_NONE, __ATOMIC_RELEASE);
        }
    }
#endif
    const int mode = __atomic_load_n(&g_f4_flag, __ATOMIC_ACQUIRE); /* 0 off, 1 FSR4, 2 FSR4 FULL */
    const bool flag = mode != 0;
    /* F4b: FSR4 picked again (off -> on, or the other of FSR4 / FSR4 FULL): a chain that failed may be tried once
     * more. Also allow one recovery per pick after another size actually runs. */
    if (flag && mode != g_f4.mode_prev)
        for (int v = 0; v < F4_NVAR; v++)
        {
            g_f4.retried[v] = false;
            if (g_f4.failed[v] && !f4_wait[v].memory)
            {
                g_f4.failed[v] = false;
                F4L("chain %s: FSR4 picked again - one more try\n", f4_var_tab[v].name);
            }
        }
    g_f4.mode_prev = mode;
    f4_key K;
    uint64_t call = 0, t = 0;
    const bool have = f4_pub_read(&K, &call, &t) && TSC_NS(t, tsc()) < 1000000000ull;
    if (have && !g_f4.said_profile)
    {
        g_f4.said_profile = true;
        f4_log_profile("the first upscaler call", K.lw, K.lh, K.ow, K.oh);
    }
    if (have && K.lw == K.ow && K.lh == K.oh && __atomic_load_n(&g_ul_on, __ATOMIC_ACQUIRE) && !g_f4.said_native)
    {
        /* F4m: what the game's plain TAA brings at render = output - the shape FSR4 needs, on the first run */
        g_f4.said_native = true;
        uint32_t sz[4][2] = {};
        for (int i = 0; i < 4; i++)
            if (K.w[i][0] != 0u && (K.w[i][1] | K.w[i][2]) != 0u)
                mv_desc_size(K.w[i][1], K.w[i][2], &sz[i][0], &sz[i][1]);
        float jx = 0.0f, jy = 0.0f;
        uint32_t jmod = 0;
        if (mv_plausible(MV_OBJ_FALLBACK))
        {
            const uint32_t jb[2] = {ul_ld32(MV_OBJ_FALLBACK, 0xf8), ul_ld32(MV_OBJ_FALLBACK, 0xfc)};
            memcpy(&jx, &jb[0], 4);
            memcpy(&jy, &jb[1], 4);
            jmod = ul_ld32(MV_OBJ_FALLBACK, 0x1c0);
        }
        int nv = -1;
        for (int v = 0; v < F4_NVAR && nv < 0; v++)
            if (f4_native(f4_var_tab[v]) && f4_var_tab[v].lw == K.lw && f4_var_tab[v].lh == K.lh)
                nv = v;
        const bool same = K.w[3][0] == K.w[0][0] && (K.w[3][1] & 0xffu) == (K.w[0][1] & 0xffu);
        char s[512];
        snprintf(s, sizeof(s),
                 "F4m: native AA key (render = output %ux%u): colour fmt %u %ux%u | depth fmt %u %ux%u | motion fmt %u "
                 "%ux%u | TAA out fmt %u %ux%u, word 3 %08x, words 6/7 %08x %08x, %s | jitter %+.5f %+.5f, phase mod %u | "
                 "chains: FSR4 %s, FSR4 FULL %s -> key %s",
                 K.lw, K.lh, (K.w[0][1] >> 20) & 0x1ffu, sz[0][0], sz[0][1], (K.w[1][1] >> 20) & 0x1ffu, sz[1][0],
                 sz[1][1], (K.w[2][1] >> 20) & 0x1ffu, sz[2][0], sz[2][1], (K.w[3][1] >> 20) & 0x1ffu, sz[3][0],
                 sz[3][1], K.w[3][3], K.w[3][6], K.w[3][7], same ? "THE SAME image as colour" : "another image than colour",
                 (double)jx, (double)jy, jmod, f4_has_pair(0, K.lw, K.lh, K.ow, K.oh) ? "yes" : "NO",
                 f4_has_pair(1, K.lw, K.lh, K.ow, K.oh) ? "yes" : "NO",
                 nv < 0 ? "- (no 1:1 chain)" : f4_key_ok(K, f4_var_tab[nv]) ? "OK" : "REFUSED");
        F4L("%s\n", s);
        flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4 %s\n", s);
    }
    if (have && g_f4.hk_call[call & 3u] != call)
    {
        g_f4.hk[call & 3u] = K;
        g_f4.hk_call[call & 3u] = call;
    }
    if (!g_f4.dead && __atomic_load_n(&g_f4_layout, __ATOMIC_ACQUIRE) < 0)
    {
        g_f4.dead = true;
        F4L("F4: the game's command buffer is not laid out as this code expects (the upscaler's words did not land in "
            "the render thread's buffer, or sceAgcCbNop moved its pointer by another amount) - FSR4 is off for this "
            "session, GAME TAA shows\n");
    }
    /* the chain this moment asks for: the upscaler live, a size pair we have a chain for; built when FSR4 is first
     * picked there, then kept while the pair stays (GAME TAA <-> FSR4 is then instant) */
    int want = -1;
    if (!g_f4.dead && !have)
        want = g_f4.var; /* no upscaler call for a second (a pause, a loading screen, a reset): keep what is there */
    else if (!g_f4.dead && __atomic_load_n(&g_ul_on, __ATOMIC_ACQUIRE))
        for (int v = 0; v < F4_NVAR; v++)
            if (K.lw == f4_var_tab[v].lw && K.lh == f4_var_tab[v].lh && K.ow == f4_var_tab[v].ow &&
                K.oh == f4_var_tab[v].oh && !g_f4.failed[v] && !g_f4.left_out[v] &&
                (flag ? f4_var_tab[v].family == mode - 1 : g_f4.var == v))
                want = v;
    if (want >= 0 && f4_var_tab[want].oh < 2160u && f4q_4k_hold())
        want = -1; /* v1.3.4: hold throwaway 1440p chain while saved/live 4K reset is pending */
#if G6_HELIXSR_K_BYOF
    if (hxk_format_changed(mode) && !f4_taa_warming()) want = -1;
#endif
#if G6_HX_FAST
    if (hx_fast_changed(mode) && !f4_taa_warming()) want = -1;
#endif
    /* Retire the old images before a render, output, comparison or same-size reset. */
    if (!g_f4_reset_pending)
        g_f4_rdrain_t0 = 0;
    else if (!f4_taa_warming())
        want = -1;
    switch (g_f4.phase)
    {
    case F4P_NONE:
        if (want < 0 || !have || ul_reset_open() || g_f4_reset_pending)
        {
            if (!flag || g_f4.dead || have) f4sc_mark(false);
            break;
        }
        if (f4v_staged())
            break; /* F4v: a screenshot's staging sits in this reservation for about a second (it is taken only while
                    * a chain is READY, so a switch drains the old chain as always); the new chain is built after it */
        if (g_f4.base == 0)
        {
            f4_cache_start_once();
            f4sc_mark(true);
            f4_base_step();
            if (g_f4.dead) f4sc_mark(false);
            break;
        }
        __atomic_store_n(&g_f4.failure[want], (const char *)nullptr, __ATOMIC_RELEASE);
        g_f4.var = want;
        g_f4.step = 0;
        g_f4.bytes = 0;
        g_f4.last_want = 0;
        g_f4.phase = F4P_BUILDING;
        break;
    case F4P_BUILDING:
        if (g_f4_reset_pending || !f4_build_wanted(mode, f4_var_tab[g_f4.var].family,
                             __atomic_load_n(&g_ul_on, __ATOMIC_ACQUIRE), want, g_f4.var))
        {
            F4L("chain %s: cancelled during load (mode, size or availability changed)\n", f4_var_tab[g_f4.var].name);
            f4_variant_destroy(); /* no block of it was ever built */
        }
        else
            f4_build_tick();
        break;
    case F4P_READY:
        // External F8 tables point to pack offsets. HX profiles require a full reload.
        if (want >= 0 && want != g_f4.var && f4_var_tab[want].family < 2 &&
            f4_var_tab[want].ow == f4_var_tab[g_f4.var].ow &&
            f4_var_tab[want].oh == f4_var_tab[g_f4.var].oh && f4_var_tab[want].scratch == f4_var_tab[g_f4.var].scratch &&
            f4_var_tab[want].family == f4_var_tab[g_f4.var].family && f4_var_tab[want].nk == f4_var_tab[g_f4.var].nk &&
            f4_var_tab[want].k[0].spv == f4_var_tab[g_f4.var].k[0].spv &&
            f4_var_tab[want].k[f4_var_tab[want].nk - 1].spv == f4_var_tab[g_f4.var].k[f4_var_tab[want].nk - 1].spv)
        {
            /* the other 4K chain: the same kernels, images and scratch - only the render size differs, and that is in
             * each block's key and UBO. Blocks built for the old pair are dropped by their key. */
            F4L("chain %s -> %s: the same kernels and output-size memory, kept\n", f4_var_tab[g_f4.var].name,
                f4_var_tab[want].name);
            __atomic_store_n(&g_f4_live_var, -1, __ATOMIC_RELEASE);
            g_f4.var = want;
            break;
        }
        if (want != g_f4.var)
        {
            /* no new insertions; its memory goes back once the GPU ran the last block that was inserted */
            __atomic_store_n(&g_f4_live_var, -1, __ATOMIC_SEQ_CST); /* F4e: before g_f4_inflight is read (DRAINING) */
            g_f4.said_inflight = false;
            for (uint32_t i = 0; i < F4_RING; i++)
            {
                int ready = F4S_READY;
                (void)__atomic_compare_exchange_n(&g_f4_slots[i].state, &ready, F4S_NONE, false, __ATOMIC_ACQ_REL,
                                                  __ATOMIC_ACQUIRE);
            }
            g_f4.drain_label_target = 0;
            g_f4.drain_t0 = tsc();
            g_f4.drain_calls = __atomic_load_n(&g_f4c.calls, __ATOMIC_ACQUIRE);
            g_f4.phase = F4P_DRAINING;
            break;
        }
        {
            const bool active = mode == f4_var_tab[g_f4.var].family + 1 && __atomic_load_n(&g_ul_on, __ATOMIC_ACQUIRE)
#if G6_HELIXSR_K_BYOF
                                && !(f4_fam_k(f4_var_tab[g_f4.var].family) && hxk_f4_dump_hold())
#endif
                ;
            if (active && have)
                for (int v = 0; v < F4_NVAR; ++v)
                    if (g_f4.failed[v] && !f4_wait[v].memory && !g_f4.retried[v] &&
                        f4_var_tab[v].family == mode - 1)
                    {
                        g_f4.failed[v] = false;
                        g_f4.retried[v] = true;
                    }
            // GAME TAA keeps a warm chain. Re-arm before publishing it again.
            const bool proven = __atomic_load_n(&g_f4c.inserted, __ATOMIC_ACQUIRE) - g_f4_mark_at >= F4_MARK_BLOCKS;
            if (active && !proven && !f4sc_marked)
                f4sc_mark(true);
            __atomic_store_n(&g_f4_live_var, active ? g_f4.var : -1, __ATOMIC_SEQ_CST);
            if (f4sc_marked && proven)
                f4sc_mark(false);
            else if (f4sc_marked && !flag && !__atomic_load_n(&g_f4_inflight, __ATOMIC_SEQ_CST))
            {
                const uint64_t last = __atomic_load_n(&g_f4c.last_seq, __ATOMIC_ACQUIRE);
                ps5vk_flush_cpu_cache((const void *)f4_marker(), 4);
                if (!last || (int32_t)(*f4_marker() - (uint32_t)last) >= 0)
                    f4sc_mark(false);
            }
        }
        if (flag && have)
            f4_fill(call, K);
        break;
    case F4P_DRAINING:
    {
        const uint64_t ns = TSC_NS(g_f4.drain_t0, tsc());
        /* F4e: no render thread inside f4_apply_after's insertion - read FIRST: g_f4_live_var is -1 since the drain
         * began, so once this reads 0 no block can be taken any more and last_seq below is final. Not 0: nothing is
         * freed this tick (the worker does not wait either; it looks again at its next loop) */
        const int busy = __atomic_load_n(&g_f4_inflight, __ATOMIC_SEQ_CST);
        if (g_label) ps5vk_flush_cpu_cache((const void *)f4_marker(), 4);
        const uint64_t last = __atomic_load_n(&g_f4c.last_seq, __ATOMIC_ACQUIRE);
        const bool ran = last == 0 || (g_label && (int32_t)(*f4_marker() - (uint32_t)last) >= 0);
        if (busy != 0)
        {
            g_f4.drain_label_target = 0;
            if (ns > 2000000000ull && !g_f4.said_inflight)
            {
                g_f4.said_inflight = true;
                F4L("chain %s: %d render thread(s) still inside the insertion %llu ms after the drain began - not "
                    "freed until they are out\n",
                    f4_var_tab[g_f4.var].name, busy, (unsigned long long)(ns / 1000000ull));
            }
            break;
        }
        static bool warned;
        const uint64_t calls = __atomic_load_n(&g_f4c.calls, __ATOMIC_ACQUIRE) - g_f4.drain_calls;
        const bool later = f4_later_label(g_f4.drain_label_target, ns, calls, true);
        const bool complete = ran || later;
        if (!last || (ns > 200000000ull && f4_retired(!busy, complete, ns, warned, "neural chain")))
            f4_variant_destroy();
        break;
    }
    default:
        break;
    }
}

/* ================================================================ the status file and the counters */
/* F4f: text appended to a line being put together; never past cap, always ended */
static void f4_cat(char *buf, size_t cap, size_t *len, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static void f4_cat(char *buf, size_t cap, size_t *len, const char *fmt, ...)
{
    if (*len + 1u >= cap)
        return;
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(buf + *len, cap - *len, fmt, ap);
    va_end(ap);
    if (n > 0)
        *len = *len + (size_t)n < cap ? *len + (size_t)n : cap - 1u;
}
static void *f4_status_thread(void *)
{
    uint64_t seq = 0, last_calls = 0, last_ins = 0, last_tsc = tsc(), ticks = 0;
    uint64_t c0[7] = {0, 0, 0, 0, 0, 0, 0};
    uint64_t w_tsc = last_tsc, w_calls = 0, w_flips = 0; /* F4d: the 15 s window's start, for the real frame rate */
    uint64_t w_gpu_resets = 0;                           /* F4e: ... and for the resets the GPU raised */
    uint64_t w_exp[3] = {0, 0, 0};                       /* i6b: ... and the exposure kernel's frames read back */
    uint64_t j_read = 0;                                 /* F4e: the jitter-phase notes written so far */
    uint64_t w_taa_ts = 0;                               /* F4f: the TAA timestamps at the window's start */
    uint64_t c_read = 0;                                 /* F4f: the census records written so far */
    uint64_t w_skip[3] = {0, 0, 0};                      /* F4f: SKIP's counters at the window's start */
    bool said_skip = false, said_skip_why = false;
    uint32_t dump_seen = 0; /* F4h: g_f4_dump.seq written out */
    /* F4s: the present thread's real flips and shown generated frames at the last line (the banner's counters, read
     * here for the overlay's REAL / FRAME) */
    uint64_t m_real = __atomic_load_n(&g_real_flips, __ATOMIC_RELAXED);
    uint64_t m_gen = __atomic_load_n(&g_submit_ok, __ATOMIC_RELAXED);
    for (;;)
    {
        usleep(1000000);
        const uint64_t now = tsc();
        const uint64_t calls = __atomic_load_n(&g_f4c.calls, __ATOMIC_ACQUIRE);
        const uint64_t ins = __atomic_load_n(&g_f4c.inserted, __ATOMIC_ACQUIRE);
        const double s = (double)TSC_NS(last_tsc, now) / 1e9;
        const uint64_t dc = calls - last_calls, di = ins - last_ins;
        const double fps = s > 0.0 ? (double)dc / s : 0.0;
        last_calls = calls;
        last_ins = ins;
        last_tsc = now;
        f4_key K = {};
        uint64_t call = 0, t = 0;
        /* v1.4.3e: older than a second is not what the game renders now (as f4_tick) */
        const bool have = f4_pub_read(&K, &call, &t) && TSC_NS(t, tsc()) < 1000000000ull;
        const bool fsr4 = di != 0 && di * 2u >= dc;
        const int lv = __atomic_load_n(&g_f4_live_var, __ATOMIC_ACQUIRE);
        const bool helix_k = lv >= 0 && lv < F4_NVAR && f4_fam_k(f4_var_tab[lv].family);
        const bool hybrid = helix_k && f4_var_tab[lv].family == 4;
        const bool helix = lv >= 0 && lv < F4_NVAR && f4_var_tab[lv].family == 2;
        const bool fast = lv >= 0 && lv < F4_NVAR && f4_var_tab[lv].family == 5;
        const bool full = lv >= 0 && lv < F4_NVAR && f4_var_tab[lv].family == 1;
        const bool prism5 = lv >= 0 && lv < F4_NVAR && f4_fam_p5(f4_var_tab[lv].family);
        const unsigned c100 = (unsigned)(fps * 100.0 + 0.5);
        /* F4i: MOTION beside FSR4 - the generated frames a real frame now (the worker's count, held at 1), the output
         * rate from it, and the display's refresh */
        const bool fgon = __atomic_load_n(&g_f4fg_on, __ATOMIC_ACQUIRE);
        /* F5: two with the x3 store and FSR3 in Mode 40->120; F5d S6: three with the x4 store in UNLOCK 120HZ (gens=3,
         * out = base x 4) */
        const uint32_t gcapv = f5_gens_cap();
        const uint32_t gcap = gcapv > 1u ? gcapv : 1u;
        const uint32_t gn = fgon ? (g_gens > gcap ? gcap : (uint32_t)g_gens) : 0u;
        char hz[16] = "-";
        if (gn != 0u && g_vblank_ticks != 0u)
            snprintf(hz, sizeof(hz), "%u", (unsigned)((double)g_tsc_hz * 100.0 / (double)g_vblank_ticks + 0.5));
        /* F4s: measured real= / total= (fps x100) - only while frame generation presents (Mode OFF flips directly and
         * these counters stand still): without them the overlay falls back to base= / out= */
        const uint64_t mr = __atomic_load_n(&g_real_flips, __ATOMIC_RELAXED);
        const uint64_t mg = __atomic_load_n(&g_submit_ok, __ATOMIC_RELAXED);
        const uint64_t dmr = mr - m_real, dmg = mg - m_gen;
        m_real = mr;
        m_gen = mg;
        char meas[48] = "";
        if (gn != 0u && dmr != 0u && s > 0.0)
            snprintf(meas, sizeof(meas), " real=%u total=%u", (unsigned)((double)dmr * 100.0 / s + 0.5),
                     (unsigned)((double)(dmr + dmg) * 100.0 / s + 0.5));
        /* F4s step 4: the generator of the frames shown (fsr4_f4s.inc f4s_block_gen) */
        const int engv = __atomic_load_n(&g_f4s_eng, __ATOMIC_ACQUIRE);
        const char *const eng = !fgon ? "-" : engv == 2 ? "lsfg" : engv ? "fsr3" : "mvfg";
        /* the OnionHEN overlay's DRAWS / GPU TIME (fsr4_rstat.inc): draws= dapx= prims= papx= gpu= gb= gfg= */
        char rkeys[160];
        rstat_tick(rkeys, sizeof(rkeys));
        /* F5h: the dynamic count - dyn=off, x2 / x3 / x4, or x2-30 (x4's fallback: 30 real + 1 generated, 2 vblanks
         * each); at the end, after the keys the overlay reads */
        const bool f5h = __atomic_load_n(&g_f5d_on, __ATOMIC_ACQUIRE) && __atomic_load_n(&g_f5h.on, __ATOMIC_ACQUIRE);
        char dyn[16];
        if (!__atomic_load_n(&g_f5d_on, __ATOMIC_ACQUIRE))
            snprintf(dyn, sizeof dyn, "off");
        else if (f5h)
            snprintf(dyn, sizeof dyn, "x2-30");
        else
            snprintf(dyn, sizeof dyn, "x%u", (unsigned)__atomic_load_n(&g_f5d.n, __ATOMIC_ACQUIRE));
        char line[420];
        const int n = snprintf(line, sizeof(line),
                               "v=1 seq=%llu fg=%u eng=%s gens=%u base=%u out=%u%s hz=%s hdr=%u ul=%d ups=%s rin=%ux%u "
                               "rout=%ux%u%s dyn=%s\n",
                               (unsigned long long)++seq, gn != 0u ? 1u : 0u, eng, gn, c100,
                               c100 * (1u + gn), meas, hz, menu_hdr_now() ? 1u : 0u, menu_ups_state(),
                               fsr4 ? (prism5 ? "prism5_fsr31" : hybrid ? "helixsr_k_hybrid" : helix_k ? "helixsr_k" : fast ? "helixsr_fast" : helix ? "helixsr" : full ? "fsr4full" : "fsr4")
                                    : __atomic_load_n(&g_ul_on, __ATOMIC_ACQUIRE) ? "taa"
                                                                                  : "off",
                               have ? K.lw : 0u, have ? K.lh : 0u, have ? K.ow : 0u, have ? K.oh : 0u, rkeys, dyn);
        const int fd = open(F4_STATUS ".tmp", O_WRONLY | O_CREAT | O_TRUNC, 0777);
        if (fd >= 0)
        {
            (void)!write(fd, line, (size_t)n);
            close(fd);
            (void)rename(F4_STATUS ".tmp", F4_STATUS);
        }
        /* F4z: the same values for the module's own stats bar (menu.inc menu_bar_f4): the two bars say the same */
        {
            menu_bar_f4 bar = {};
            const bool m = meas[0] != 0;
            bar.real_x100 = m ? (unsigned)((double)dmr * 100.0 / s + 0.5) : c100;
            bar.total_x100 = m ? (unsigned)((double)(dmr + dmg) * 100.0 / s + 0.5) : c100 * (1u + gn);
            bar.fg = gn != 0u;
            bar.ups = fsr4 ? (prism5 ? MB_UPS_PRISM5 : hybrid ? 7 : helix_k ? 6 : fast ? 5 : helix ? 4 : full ? 3 : 2) : __atomic_load_n(&g_ul_on, __ATOMIC_ACQUIRE) ? 1 : 0;
            bar.ul = menu_ups_state();
            bar.rin_w = have ? K.lw : 0u, bar.rin_h = have ? K.lh : 0u;
            bar.rout_w = have ? K.ow : 0u, bar.rout_h = have ? K.oh : 0u;
            const auto key = [&](const char *k) { /* draws= / dapx= of rstat_tick's keys; "-" -> -1 */
                const char *at = strstr(rkeys, k);
                if (!at)
                    return -1;
                at += strlen(k);
                return *at >= '0' && *at <= '9' ? (int)strtol(at, nullptr, 10) : -1;
            };
            bar.draws = key(" draws="), bar.dapx = key(" dapx="), bar.papx = key(" papx=");
            {
                const char *at = strstr(rkeys, " prims="); /* up to 4e9: not an int */
                at = at ? at + 7 : nullptr;
                bar.prims = at && *at >= '0' && *at <= '9' ? strtoll(at, nullptr, 10) : -1;
            }
            bar.gpu_pct = rstat_busy_pct(); /* F5f: the bar only, not the status line (rstat_gpu.h) */
            bar.f5h = f5h && gn != 0u;
            menu_bar_f4_put(bar);
            gfxset_tick(rkeys, bar.real_x100); /* F4z: ps5-gfxset.txt (reads only) */
        }
        /* F4e: the jitter's phase - the render thread's notes, as they come (at most F4_JLOG_CALLS a request) */
        {
            const uint64_t jw = __atomic_load_n(&g_f4_jlog_w, __ATOMIC_ACQUIRE);
            if (jw - j_read > F4_JLOG)
                j_read = jw - F4_JLOG; /* lapped (never, at 12 a request): the oldest are gone */
            for (; j_read < jw; j_read++)
            {
                const f4_jrec r = g_f4_jlog[j_read % F4_JLOG];
                float f[6];
                memcpy(&f[0], r.jit[0], 8);
                memcpy(&f[2], r.jit[1], 8);
                memcpy(&f[4], r.ubo, 8);
                F4L("jitter phase: apply %llu | before: counter %u (mod %u) jitter %+.5f %+.5f | after: counter %u "
                    "(mod %u) jitter %+.5f %+.5f%s | +0x190: %08x %08x %08x %08x | block %s, UBO jitter %+.5f %+.5f "
                    "(%s)\n",
                    (unsigned long long)r.call, r.cnt[0], r.mod[0], (double)f[0], (double)f[1], r.cnt[1], r.mod[1],
                    (double)f[2], (double)f[3],
                    r.jit[0][0] != r.jit[1][0] || r.jit[0][1] != r.jit[1][1] ? " (the apply CHANGED it)" : " (unchanged)",
                    r.tab[0], r.tab[1], r.tab[2], r.tab[3], r.inserted ? "inserted" : "not inserted", (double)f[4],
                    (double)f[5], k_f4_jitname[__atomic_load_n(&g_f4_jitmode, __ATOMIC_ACQUIRE) & 3]);
            }
        }
        /* F4f: the census of what the game's upscaler recorded - the render thread's records, as they come (at most
         * F4_CEN_FRAMES a READY; the ring holds two requests' worth) */
        {
            const uint64_t cw = __atomic_load_n(&g_f4_cen_w, __ATOMIC_ACQUIRE);
            if (cw - c_read > F4_CEN)
                c_read = cw - F4_CEN;
            for (; c_read < cw; c_read++)
            {
                static f4_taa_rec r; /* this thread's alone; not on its stack */
                r = g_f4_cen[c_read % F4_CEN];
                char t[900];
                size_t tl = 0;
                t[0] = 0;
                for (uint32_t f = 0; f < 12u; f++)
                    if (r.flags & (1u << f))
                        f4_cat(t, sizeof(t), &tl, "%s%s", tl ? ", " : "", k_f4wf_name[f]);
                F4L("TAA census: apply %llu | %u words between the buffer's pointer before the apply and our block, "
                    "%u walked, %u packets (type 0: %u, type 2: %u, one-word NOPs: %u) | for SKIP: %s%s | flagged: %s\n",
                    (unsigned long long)r.call, r.words, r.walked, r.packets, r.type0, r.type2, r.nop1,
                    k_f4w_name[r.verdict < 6u ? r.verdict : 1u], r.verdict == F4W_OK ? "" : " - it would NOT be patched",
                    tl ? t : "nothing");
                if (r.verdict == F4W_BROKEN || r.verdict == F4W_REFUSED)
                    F4L("TAA census: apply %llu | the first packet not on the list: header %08x (type %u, opcode %02x, "
                        "%u words) at word %u\n",
                        (unsigned long long)r.call, r.why_h, r.why_h >> 30, (r.why_h >> 8) & 0xffu,
                        (r.why_h >> 30) == 2u || r.why_h == F4_NOP1 ? 1u : ((r.why_h >> 16) & 0x3fffu) + 2u, r.why_at);
                tl = 0;
                t[0] = 0;
                for (uint32_t op = 0; op < 256u; op++)
                    if (r.hist[op])
                        f4_cat(t, sizeof(t), &tl, " %02x x%u", op, (unsigned)r.hist[op]);
                F4L("TAA census: apply %llu | type-3 packets by opcode:%s\n", (unsigned long long)r.call, tl ? t : " none");
                tl = 0;
                t[0] = 0;
                for (uint32_t d = 0; d < r.ndisp && d < F4_TAA_MAX_DISP; d++)
                {
                    if (((r.disp_h[d] >> 8) & 0xffu) == 0x15u)
                        f4_cat(t, sizeof(t), &tl, " | word %u DIRECT %u x %u x %u (header %08x, initiator %08x)",
                               r.disp_at[d], r.disp_w[d][0], r.disp_w[d][1], r.disp_w[d][2], r.disp_h[d], r.disp_w[d][3]);
                    else
                        f4_cat(t, sizeof(t), &tl, " | word %u INDIRECT offset %u (header %08x, initiator %08x)",
                               r.disp_at[d], r.disp_w[d][0], r.disp_h[d], r.disp_w[d][1]);
                }
                for (uint32_t d = 0; d < r.nib; d++)
                    f4_cat(t, sizeof(t), &tl, " | INDIRECT_BUFFER words %08x %08x %08x", r.ib[d][0], r.ib[d][1], r.ib[d][2]);
                F4L("TAA census: apply %llu | %u dispatch packet%s%s\n", (unsigned long long)r.call, r.ndisp,
                    r.ndisp == 1u ? "" : "s", t);
                /* F4h: every wait and what SKIP makes of it on this frame's words */
                for (uint32_t k = 0; k < r.nwait && k < F4_TAA_MAX_WAIT; k++)
                {
                    const f4_taa_wait &q = r.wait[k];
                    F4L("TAA census: apply %llu | wait %u of %u at word %u: control %08x (function %s, %s, engine %s), "
                        "address %#llx, reference %08x, mask %08x, poll %u | for SKIP: %s | writer: %s at word %u, value "
                        "%08x\n",
                        (unsigned long long)r.call, k + 1u, r.nwait, q.at, q.ctl, k_f4pm_func[f4pm_wait_func(q.ctl)],
                        f4pm_wait_space(q.ctl) == 1u ? "memory" : f4pm_wait_space(q.ctl) == 0u ? "REGISTER" : "space ?",
                        f4pm_wait_engine(q.ctl) ? "PFP" : "ME", (unsigned long long)q.addr, q.ref, q.mask, q.poll,
                        k_f4q_name[q.why < 9u ? q.why : 2u], q.wr_op ? f4pm_op_name(q.wr_op) : "none", q.wr_at, q.wr_val);
                }
            }
        }
        /* F4r (P4): the dumps - three lines (the object in two), then the words that differ from the first dump */
        {
            static uint32_t r_seen = 0;
            static bool have_first = false;
            static f4r_dump D, F; /* this thread's alone: the one just read, the first one */
            const uint32_t s0 = __atomic_load_n(&g_f4r_seq, __ATOMIC_ACQUIRE);
            if (s0 != r_seen && !(s0 & 1u))
            {
                memcpy(&D, &g_f4r_dump, sizeof(D));
                __atomic_thread_fence(__ATOMIC_ACQUIRE);
                if (__atomic_load_n(&g_f4r_seq, __ATOMIC_ACQUIRE) == s0) /* else: written meanwhile, next second */
                {
                    r_seen = s0;
                    const uint32_t nsw = __atomic_load_n(&g_ul_render_switches, __ATOMIC_ACQUIRE),
                                   nsm = __atomic_load_n(&g_ul_same_resets, __ATOMIC_ACQUIRE),
                                   nrs = __atomic_load_n(&g_ul_resets_seen, __ATOMIC_ACQUIRE);
                    char tag[64];
                    if (!have_first)
                        snprintf(tag, sizeof(tag), "%s", nrs == 0u ? "launch" : "first (after resets)");
                    else
                        snprintf(tag, sizeof(tag), "reset %u", nrs);
                    F4L("F4r dump %s render %ux%u output %ux%u | apply %llu, phase %u of %u, resets seen %u (live render "
                        "switches %u, same-size %u), slot-10 calls inside resets %llu\n",
                        tag, D.lw, D.lh, D.ow, D.oh, (unsigned long long)D.call, D.cnt % (D.cyc ? D.cyc : 1u), D.cyc, nrs,
                        nsw, nsm, (unsigned long long)D.gen);
                    for (uint32_t h = 0; h < 2u; h++)
                    {
                        char t[600];
                        size_t tl = 0;
                        t[0] = 0;
                        for (uint32_t j = h * 56u; j < (h + 1u) * 56u; j++)
                            f4_cat(t, sizeof(t), &tl, " %08x", D.obj[j]);
                        F4L("F4r dump %s | obj+%#x:%s\n", tag, 0x40u + h * 56u * 4u, t);
                    }
                    {
                        char t[440];
                        size_t tl = 0;
                        t[0] = 0;
                        for (uint32_t j = 0; j < 22u; j++)
                            f4_cat(t, sizeof(t), &tl, " %016llx", (unsigned long long)D.in[j]);
                        F4L("F4r dump %s | in:%s\n", tag, t);
                    }
                    if (D.cb_ok)
                    {
                        char t[520];
                        size_t tl = 0;
                        t[0] = 0;
                        for (uint32_t j = 0; j < F4R_CB_WORDS; j++)
                            f4_cat(t, sizeof(t), &tl, " %08x", D.cb[j]);
                        F4L("F4r dump %s | taa cb @%#llx (DMA_DATA control %08x, %u bytes, %u in the range):%s\n", tag,
                            (unsigned long long)D.cb_src, D.cb_ctl, D.cb_bytes & 0x3ffffffu, D.ndma, t);
                    }
                    else
                        F4L("F4r dump %s | taa cb: not readable (%s; source %#llx, control %08x)\n", tag,
                            D.ndma == 0u ? "no DMA_DATA in the range, or no range walked" : "not an address in memory",
                            (unsigned long long)D.cb_src, D.cb_ctl);
                    if (!have_first)
                    {
                        memcpy(&F, &D, sizeof(F));
                        have_first = true;
                    }
                    else if (D.lw == F.lw && D.lh == F.lh && D.ow == F.ow && D.oh == F.oh)
                    {
                        char to[420], tc[300];
                        size_t ol = 0, cl = 0;
                        to[0] = tc[0] = 0;
                        uint32_t no = 0, nc = 0, ni = 0;
                        for (uint32_t j = 0; j < F4R_OBJ_WORDS; j++)
                            if (D.obj[j] != F.obj[j] && no++ < 40u)
                                f4_cat(to, sizeof(to), &ol, " +%#x", 0x40u + 4u * j);
                        for (uint32_t j = 0; j < 22u; j++)
                            ni += D.in[j] != F.in[j];
                        if (D.cb_ok && F.cb_ok)
                            for (uint32_t j = 0; j < F4R_CB_WORDS; j++)
                                if (D.cb[j] != F.cb[j] && nc++ < 40u)
                                    f4_cat(tc, sizeof(tc), &cl, " %u", j);
                        F4L("F4r diff %s vs the first dump (same render %ux%u, output %ux%u): obj words differ: %u%s%s ; in "
                            "words differ: %u of 22 ; cb words differ: %s%u%s%s\n",
                            tag, D.lw, D.lh, D.ow, D.oh, no, no ? " at" : "", to, ni, D.cb_ok && F.cb_ok ? "" : "(not both readable) ",
                            nc, nc ? " at" : "", tc);
                    }
                    else
                        F4L("F4r diff %s: render %ux%u output %ux%u, the first dump %ux%u -> %ux%u - not the same sizes, "
                            "no diff\n",
                            tag, D.lw, D.lh, D.ow, D.oh, F.lw, F.lh, F.ow, F.oh);
                }
            }
        }
        /* F4h: the first census frame's words, whole: hex, then every packet decoded (fsr4_f4_pm4.h) */
        {
            const uint32_t s0 = __atomic_load_n(&g_f4_dump.seq, __ATOMIC_ACQUIRE);
            if (s0 != dump_seen && !(s0 & 1u))
            {
                static uint32_t dw[F4_DUMP_WORDS]; /* this thread's alone */
                static f4_taa_rec dr;
                const uint32_t dn = g_f4_dump.n <= F4_DUMP_WORDS ? g_f4_dump.n : F4_DUMP_WORDS, dtotal = g_f4_dump.total;
                const uint64_t dcall = g_f4_dump.call;
                memcpy(dw, g_f4_dump.w, (size_t)dn * 4u);
                if (__atomic_load_n(&g_f4_dump.seq, __ATOMIC_ACQUIRE) == s0) /* else: written meanwhile, next second */
                {
                    dump_seen = s0;
                    F4L("TAA words: apply %llu | the game's upscaler recorded %u words; %u of them follow (hex, 8 a "
                        "line), then each packet\n",
                        (unsigned long long)dcall, dtotal, dn);
                    for (uint32_t i = 0; i < dn; i += 8u)
                    {
                        char t[160];
                        size_t tl = 0;
                        t[0] = 0;
                        for (uint32_t j = i; j < dn && j < i + 8u; j++)
                            f4_cat(t, sizeof(t), &tl, " %08x", dw[j]);
                        F4L("TAA words: %4u:%s\n", i, t);
                    }
                    f4_taa_walk(dw, dn, &dr); /* the waits' verdicts for the text (the same code SKIP runs) */
                    uint32_t i = 0, wk = 0;
                    while (i < dn)
                    {
                        const uint32_t h = dw[i];
                        const uint32_t size = ((h >> 30) == 2u || h == F4_NOP1) ? 1u : ((h >> 16) & 0x3fffu) + 2u;
                        if ((h >> 30) == 1u || size > dn - i)
                        {
                            F4L("TAA packet: word %u: %08x - not a packet this walk follows (or cut by the %u-word "
                                "limit): stopped\n",
                                i, h, F4_DUMP_WORDS);
                            break;
                        }
                        const f4_taa_wait *q = nullptr;
                        if ((h >> 30) == 3u && h != F4_NOP1 && ((h >> 8) & 0xffu) == 0x3cu)
                        {
                            if (wk < dr.nwait && wk < F4_TAA_MAX_WAIT && dr.wait[wk].at == i)
                                q = &dr.wait[wk];
                            wk++;
                        }
                        char t[700];
                        f4pm_packet_text(dw + i, size, i, q, t, sizeof(t));
                        F4L("TAA packet: %s\n", t);
                        i += size;
                    }
                    F4L("TAA words: apply %llu | for SKIP this frame: %s (%u dispatch packet%s, %u wait%s)\n",
                        (unsigned long long)dcall, k_f4w_name[dr.verdict < 6u ? dr.verdict : 1u], dr.ndisp,
                        dr.ndisp == 1u ? "" : "s", dr.nwait, dr.nwait == 1u ? "" : "s");
                }
            }
        }
        /* F4f, SKIP: the first frame it patched, and the first it refused with the reason - once each */
        if (!said_skip && __atomic_load_n(&g_f4c.skip_frames, __ATOMIC_ACQUIRE) != 0)
        {
            said_skip = true;
            F4L("Game TAA under FSR4 = SKIP: patching - on frames with our block the TAA's dispatch packets become NOPs "
                "of the same length (%llu packets on %llu frames so far); the output's alpha and the TAA's history are "
                "no longer refreshed by the game\n",
                (unsigned long long)g_f4c.skip_disp, (unsigned long long)g_f4c.skip_frames);
            /* F4h: what the first patched frame stood on - every wait it kept, and why */
            if (__atomic_load_n(&g_f4_skip_ok.set, __ATOMIC_ACQUIRE) != 0)
            {
                F4L("Game TAA under FSR4 = SKIP: first patched at apply %llu - %u words, %u dispatch packet(s) made "
                    "NOPs, %u wait(s) kept%s\n",
                    (unsigned long long)g_f4_skip_ok.call, g_f4_skip_ok.words, g_f4_skip_ok.ndisp, g_f4_skip_ok.nwait,
                    g_f4_skip_ok.nwait ? ":" : "");
                for (uint32_t k = 0; k < g_f4_skip_ok.nwait && k < F4_TAA_MAX_WAIT; k++)
                {
                    const f4_taa_wait &q = g_f4_skip_ok.wait[k];
                    F4L("Game TAA under FSR4 = SKIP: kept wait at word %u: memory %#llx, (value & %08x) %s %08x, engine "
                        "%s - satisfied by the %s at word %u of the same range, which stays and writes %08x there\n",
                        q.at, (unsigned long long)q.addr, q.mask, k_f4pm_func[f4pm_wait_func(q.ctl)], q.ref,
                        f4pm_wait_engine(q.ctl) ? "PFP" : "ME", f4pm_op_name(q.wr_op), q.wr_at, q.wr_val);
                }
            }
        }
        if (!said_skip_why && __atomic_load_n(&g_f4_skip_why.set, __ATOMIC_ACQUIRE) != 0)
        {
            said_skip_why = true;
            char t[400];
            size_t tl = 0;
            t[0] = 0;
            for (uint32_t f = 0; f < 12u; f++)
                if (g_f4_skip_why.flags & (1u << f))
                    f4_cat(t, sizeof(t), &tl, "%s%s", tl ? ", " : "", k_f4wf_name[f]);
            F4L("Game TAA under FSR4 = SKIP: NOT patched at apply %llu, the TAA ran (said once; counted in the 15 s TAA "
                "line) - %s | %u words, the first packet not on the list: header %08x (type %u, opcode %02x) at word "
                "%u | flagged: %s\n",
                (unsigned long long)g_f4_skip_why.call, k_f4w_name[g_f4_skip_why.verdict < 6u ? g_f4_skip_why.verdict : 1u],
                g_f4_skip_why.words, g_f4_skip_why.why_h, g_f4_skip_why.why_h >> 30, (g_f4_skip_why.why_h >> 8) & 0xffu,
                g_f4_skip_why.why_at, tl ? t : "nothing");
            for (uint32_t k = 0; k < g_f4_skip_why.nwait && k < 4u; k++) /* F4h: the waits, each with its verdict */
                F4L("Game TAA under FSR4 = SKIP: wait %u of %u at word %u: control %08x, address %#llx, reference %08x, "
                    "mask %08x - %s | writer: %s at word %u, value %08x\n",
                    k + 1u, g_f4_skip_why.nwait, g_f4_skip_why.wait[k].at, g_f4_skip_why.wait[k].ctl,
                    (unsigned long long)g_f4_skip_why.wait[k].addr, g_f4_skip_why.wait[k].ref, g_f4_skip_why.wait[k].mask,
                    k_f4q_name[g_f4_skip_why.wait[k].why < 9u ? g_f4_skip_why.wait[k].why : 2u],
                    g_f4_skip_why.wait[k].wr_op ? f4pm_op_name(g_f4_skip_why.wait[k].wr_op) : "none",
                    g_f4_skip_why.wait[k].wr_at, g_f4_skip_why.wait[k].wr_val);
        }
        /* the counters, every 15 s while FSR4 was ever picked (the log exists from then on) */
        if (++ticks % 15u != 0)
            continue;
        /* F4d: the window as it really was (15 sleeps of 1 s are longer than 15 s), whether the line is written or not */
        const uint64_t w_ticks = now - w_tsc;
        const uint64_t w_dc = calls - w_calls;
        const uint64_t flips = __atomic_load_n(&g_flips, __ATOMIC_RELAXED); /* the worker's: the game's flips taken */
        const uint64_t w_df = flips - w_flips;
        w_tsc = now;
        w_calls = calls;
        w_flips = flips;
        if (g_f4.base == 0 || g_label == nullptr)
            continue;
        /* GPU time of the last blocks: the two timestamps around each (10 ns ticks) */
        double ms_min = 1e30, ms_sum = 0.0;
        int ms_n = 0;
        /* F4f: the game's TAA - from the timestamp in front of the upscaler's commands to the block's head (taa), and
         * to the block's end (all); only a head that follows its TAA timestamp within 50 ms is the same frame's */
        double taa_min = 1e30, taa_sum = 0.0, all_sum = 0.0;
        int taa_n = 0;
        /* F4l: RCAS - from the stamp in front of it to the block's end; only a stamp between the block's two is this
         * block's (a slot's last RCAS stamp stays behind when its next block has none) */
        double rc_min = 1e30, rc_sum = 0.0, ch_sum = 0.0;
        int rc_n = 0;
        ps5vk_flush_cpu_cache((const void *)f4_ts(0, 0), F4_RING * 32u); /* + F4l's RCAS stamps */
        ps5vk_flush_cpu_cache((const void *)f4_marker(), 4);
        ps5vk_flush_cpu_cache((const void *)f4_fence(), 8);
        for (uint32_t i = 0; i < F4_RING; i++)
        {
            const uint64_t a = *f4_ts(i, 0), b = *f4_ts(i, 1);
            if (a != 0 && b > a && b - a < 100000000ull)
            {
                const double ms = (double)(b - a) / 100000.0;
                ms_min = ms < ms_min ? ms : ms_min;
                ms_sum += ms;
                ms_n++;
                const uint64_t m = *f4_ts_rcas(i);
                if (m > a && m < b)
                {
                    const double rm = (double)(b - m) / 100000.0;
                    rc_min = rm < rc_min ? rm : rc_min;
                    rc_sum += rm;
                    ch_sum += (double)(m - a) / 100000.0;
                    rc_n++;
                }
                const uint64_t t0 = *f4_ts_taa(i);
                if (t0 != 0 && a > t0 && a - t0 < 5000000ull)
                {
                    const double tm = (double)(a - t0) / 100000.0;
                    taa_min = tm < taa_min ? tm : taa_min;
                    taa_sum += tm;
                    all_sum += (double)(b - t0) / 100000.0;
                    taa_n++;
                }
            }
        }
        const uint64_t c1[7] = {calls, ins, g_f4c.notready, g_f4c.keymiss, g_f4c.noroom, g_f4c.resets, g_f4c.bridged};
        const int var = g_f4.var, phase = g_f4.phase;
        const uint32_t jbits[2] = {g_f4_jit[0], g_f4_jit[1]};
        float jlog[2];
        memcpy(jlog, jbits, 8);
        static const char *const pn[4] = {"none", "building", "ready", "draining"};
        char f4r_line[200]; /* F4r (P5): how dirty the pictures are, and the motion factor when it is a test */
        {
            const int mk = f4r_mvk_now();
            const int ml = snprintf(f4r_line, sizeof(f4r_line),
                                    " | live render switches %u (same-size resets %u), render at launch %ux%u",
                                    __atomic_load_n(&g_ul_render_switches, __ATOMIC_ACQUIRE),
                                    __atomic_load_n(&g_ul_same_resets, __ATOMIC_ACQUIRE), g_ul_boot_rw, g_ul_boot_rh);
            if (mk != 1000 && ml > 0 && (size_t)ml < sizeof(f4r_line))
                snprintf(f4r_line + ml, sizeof(f4r_line) - (size_t)ml, " | mv k %.3f", (double)mk / 1000.0);
        }
        F4L("15 s: chain %s (%s%s) render %ux%u output %ux%u | applies %llu, inserted %llu, skipped: not ready %llu, "
            "other images %llu, no room %llu | history resets %llu, gaps bridged %llu%s | totals: inserted %llu of %llu, "
            "not ready %llu, "
            "other images %llu, no room %llu, not in the buffer %llu, layout bad %llu | blocks built %llu, build "
            "fails %llu, images refused %llu, chain builds %llu | block %llu words, GPU %s%.2f ms min %.2f ms avg "
            "(%d blocks), TAA %.2f ms (%d) | marker %u of %llu, fence %u of %u | jitter in the UBO %+.4f %+.4f (%s)%s\n",
            var >= 0 ? f4_var_tab[var].name : "-", pn[phase & 3], g_f4.dead ? ", OFF for the session" : "", have ? K.lw : 0u,
            have ? K.lh : 0u, have ? K.ow : 0u, have ? K.oh : 0u, (unsigned long long)(c1[0] - c0[0]),
            (unsigned long long)(c1[1] - c0[1]), (unsigned long long)(c1[2] - c0[2]), (unsigned long long)(c1[3] - c0[3]),
            (unsigned long long)(c1[4] - c0[4]), (unsigned long long)(c1[5] - c0[5]),
            (unsigned long long)(c1[6] - c0[6]),
            __atomic_load_n(&g_f4_gapreset, __ATOMIC_ACQUIRE) ? " (TEST gap-reset: none bridged)" : "",
            (unsigned long long)ins,
            (unsigned long long)calls, (unsigned long long)g_f4c.notready, (unsigned long long)g_f4c.keymiss,
            (unsigned long long)g_f4c.noroom, (unsigned long long)g_f4c.nocb, (unsigned long long)g_f4c.layout_bad,
            (unsigned long long)g_f4c.builds, (unsigned long long)g_f4c.build_fails, (unsigned long long)g_f4c.key_bad,
            (unsigned long long)g_f4c.rebuilds, (unsigned long long)g_f4c.words, ms_n ? "" : "(no timestamps) ",
            ms_n ? ms_min : 0.0, ms_n ? ms_sum / ms_n : 0.0, ms_n, taa_n ? taa_sum / taa_n : 0.0, taa_n,
            (unsigned)*f4_marker(),
            (unsigned long long)g_f4c.last_seq, (unsigned)*f4_fence(), g_f4.fence_val, (double)jlog[0], (double)jlog[1],
            k_f4_jitname[__atomic_load_n(&g_f4_jitmode, __ATOMIC_ACQUIRE) & 3], f4r_line);
#if G6_PRISM5_FSR31
        /* Sample even while another chain is live, so a switch cannot carry failures forward. */
        static uint64_t p5_fails = 0;
        const uint64_t fails = __atomic_load_n(&g_f4c.p5_build_fails, __ATOMIC_RELAXED);
        if (var >= 0 && f4_fam_p5(f4_var_tab[var].family))
        {
            const f4_variant &V = f4_var_tab[var];
            F4L("15 s prism5_fsr31: %ux%u -> %ux%u (%s) | pool %.1f MiB | GPU %s%.2f ms min %.2f ms avg (%d blocks), RCAS "
                "%.2f ms avg | applies %llu, inserted %llu, resets %llu, build_fails %llu\n",
                V.lw, V.lh, V.ow, V.oh, pn[phase & 3], (double)g_f4.pool_bytes / 1048576.0, ms_n ? "" : "(no timestamps) ",
                ms_n ? ms_min : 0.0, ms_n ? ms_sum / ms_n : 0.0, ms_n, rc_n ? rc_sum / rc_n : 0.0,
                (unsigned long long)(c1[0] - c0[0]), (unsigned long long)(c1[1] - c0[1]),
                (unsigned long long)(c1[5] - c0[5]), (unsigned long long)(fails - p5_fails));
        }
        p5_fails = fails;
#endif
        memcpy(c0, c1, sizeof(c0));
        {
            /* F4l: the sharpness, what reached the GPU and what RCAS costs there */
            static uint64_t w_rcas = 0, w_ins = 0;
            const uint64_t rb = __atomic_load_n(&g_f4c.rcas_blocks, __ATOMIC_ACQUIRE);
            const int now = f4_sharp_now();
            F4L("15 s sharpness: %s (s %.2f)%s%s | blocks with RCAS inserted %llu of %llu | RCAS on the GPU %s%.2f ms min "
                "%.2f ms avg (%d blocks: last chain kernel done -> block end) | chain without it %.2f ms avg\n",
                k_f4_sharp_name[now], (double)k_f4_sharp_s[now],
                __atomic_load_n(&g_f4_sharp_force, __ATOMIC_ACQUIRE) == 0 ? " forced OFF (comparison)" : "",
                g_f4.rcas_ok ? "" : " - RCAS not built", (unsigned long long)(rb - w_rcas),
                (unsigned long long)(ins - w_ins), rc_n ? "" : "(no stamps) ", rc_n ? rc_min : 0.0,
                rc_n ? rc_sum / rc_n : 0.0, rc_n, rc_n ? ch_sum / rc_n : 0.0);
            w_rcas = rb;
            w_ins = ins;
        }
        {
            /* F4u: the colour grade, what reached the GPU and what the last dispatch (RCAS and / or the grade) costs */
            static uint64_t w_col = 0, w_ins2 = 0;
            const uint64_t cb = __atomic_load_n(&g_f4c.color_blocks, __ATOMIC_ACQUIRE);
            const int now = f4_color_now();
            F4L("15 s color: %s (contrast %.2f, vibrance %.2f)%s%s | sharpness %s | blocks with the grade inserted %llu "
                "of %llu | last dispatch (RCAS and / or grade) on the GPU %s%.2f ms min %.2f ms avg (%d blocks) | UBO "
                "byte 100 = 0x%08x\n",
                k_f4_color_name[now], (double)k_f4_color_con[now], (double)k_f4_color_vib[now],
                __atomic_load_n(&g_f4_color_force, __ATOMIC_ACQUIRE) >= 0 ? " forced (comparison)" : "",
                __atomic_load_n(&g_f4_color_split, __ATOMIC_ACQUIRE) ? " split test" : "",
                k_f4_sharp_name[f4_sharp_now()], (unsigned long long)(cb - w_col), (unsigned long long)(ins - w_ins2),
                rc_n ? "" : "(no stamps) ", rc_n ? rc_min : 0.0, rc_n ? rc_sum / rc_n : 0.0, rc_n, f4_grade_word());
            w_col = cb;
            w_ins2 = ins;
        }
        /* F4f: the game's TAA in GPU time, a line of its own. Both timestamps are written when the GPU's pipe reaches
         * them: "TAA" is what ran between the upscaler's first command and the block's head; if the TAA's compute
         * were still running at the head (the block's opening barrier, after the head, waits for it), that part shows
         * in the block's own time instead - "start to block end" holds both whichever way, so that figure with the
         * TAA run and with it skipped is the whole gain. */
        {
            const uint64_t tt = __atomic_load_n(&g_f4c.taa_ts, __ATOMIC_RELAXED);
            F4L("15 s TAA: the game's TAA on the GPU %s%.2f ms min %.2f ms avg (%d blocks: upscaler start -> block "
                "head) | upscaler start -> block end %.2f ms avg | timestamps in front of the upscaler: %llu, %llu in "
                "all%s\n",
                taa_n ? "" : "(no pair) ", taa_n ? taa_min : 0.0, taa_n ? taa_sum / taa_n : 0.0, taa_n,
                taa_n ? all_sum / taa_n : 0.0, (unsigned long long)(tt - w_taa_ts), (unsigned long long)tt,
                __atomic_load_n(&g_f4_nots, __ATOMIC_ACQUIRE) ? " (timestamps are off: " F4_FLAG_NOTS ")" : "");
            w_taa_ts = tt;
            const uint64_t sk[3] = {__atomic_load_n(&g_f4c.skip_frames, __ATOMIC_RELAXED),
                                    __atomic_load_n(&g_f4c.skip_disp, __ATOMIC_RELAXED),
                                    __atomic_load_n(&g_f4c.skip_refused, __ATOMIC_RELAXED)};
            F4L("15 s TAA skip: Game TAA under FSR4 = %s | frames with the TAA's dispatches skipped %llu (%llu "
                "dispatch packets), frames with our block where the TAA still ran because its words did not pass the "
                "list %llu | in all: %llu frames, %llu packets, %llu not passed\n",
                __atomic_load_n(&g_f4_skiptaa, __ATOMIC_ACQUIRE) ? "SKIP (default)" : "RUN",
                (unsigned long long)(sk[0] - w_skip[0]), (unsigned long long)(sk[1] - w_skip[1]),
                (unsigned long long)(sk[2] - w_skip[2]), (unsigned long long)sk[0], (unsigned long long)sk[1],
                (unsigned long long)sk[2]);
            {
                /* F4q 6.5: the upscaler's shape over the window */
                static uint64_t w_sh[8] = {0, 0, 0, 0, 0, 0, 0, 0};
                static uint64_t w_mud = 0;
                const uint64_t mud = __atomic_load_n(&g_f4q_sh.mid_ud, __ATOMIC_RELAXED);
                const uint64_t sh[8] = {__atomic_load_n(&g_f4q_sh.known, __ATOMIC_RELAXED),
                                        __atomic_load_n(&g_f4q_sh.other, __ATOMIC_RELAXED),
                                        __atomic_load_n(&g_f4q_sh.held, __ATOMIC_RELAXED),
                                        __atomic_load_n(&g_f4q_sh.back_resets, __ATOMIC_RELAXED),
                                        __atomic_load_n(&g_flip_seq, __ATOMIC_RELAXED),
                                        __atomic_load_n(&g_f4c.calls, __ATOMIC_RELAXED),
                                        __atomic_load_n(&g_f4q_sh.mid, __ATOMIC_RELAXED),
                                        __atomic_load_n(&g_f4q_sh.mid_bad, __ATOMIC_RELAXED)};
                f4_key pk = {};
                uint64_t pc, pt;
                (void)f4_pub_read(&pk, &pc, &pt);
                F4L("15 s shape: known (2: %ux%u + %ux%u) on %llu frames | other on %llu (last %u dispatches, extra "
                    "%ux%u, first at apply %llu) | blocks held for the shape %llu, history resets on return %llu | put "
                    "before the extra pass %llu (tail not movable %llu, the game's user data not found %llu) | SKIP "
                    "patched %llu | flips %llu, applies %llu%s%s%s\n",
                    (pk.lw + 7u) / 8u, (pk.lh + 7u) / 8u, (pk.ow + 7u) / 8u, (pk.oh + 7u) / 8u,
                    (unsigned long long)(sh[0] - w_sh[0]), (unsigned long long)(sh[1] - w_sh[1]),
                    (unsigned)g_f4q_sh.last_nd, (unsigned)g_f4q_sh.ex_w, (unsigned)g_f4q_sh.ex_h,
                    (unsigned long long)g_f4q_sh.first_other, (unsigned long long)(sh[2] - w_sh[2]),
                    (unsigned long long)(sh[3] - w_sh[3]), (unsigned long long)(sh[6] - w_sh[6]),
                    (unsigned long long)(sh[7] - w_sh[7]), (unsigned long long)(mud - w_mud),
                    (unsigned long long)(sk[0] - w_skip[0]),
                    (unsigned long long)(sh[4] - w_sh[4]), (unsigned long long)(sh[5] - w_sh[5]),
                    __atomic_load_n(&g_f4q_focus_insert, __ATOMIC_ACQUIRE) ? " | TEST focus-insert" : "",
                    __atomic_load_n(&g_f4q_focus_fg, __ATOMIC_ACQUIRE) ? " | focus-fg" : " | focus-fg OFF",
                    __atomic_load_n(&g_f4q_focus_mid, __ATOMIC_ACQUIRE) ? " | focus-mid" : " | focus-mid OFF");
                memcpy(w_sh, sh, sizeof(w_sh));
                w_mud = mud;
            }
            memcpy(w_skip, sk, sizeof(w_skip));
        }
        /* F4d: the real frame rate and what paces it. A line of its own (flog cuts at 1024 bytes). The limiter's
         * figures are the worker's plain globals, read here as write_counters reads them from the housekeeping thread;
         * a figure caught mid-change is one window's line at the most. */
        {
            const uint64_t per = __atomic_load_n(&g_period_ticks, __ATOMIC_RELAXED);
            const uint64_t vbl = __atomic_load_n(&g_vblank_ticks, __ATOMIC_RELAXED);
            const uint64_t hz = __atomic_load_n(&g_tsc_hz, __ATOMIC_RELAXED);
            const uint32_t gfps = __atomic_load_n(&g_game_fps, __ATOMIC_RELAXED);
            const int mode = g_ival[IT_MODE];
            const double w_s = hz ? (double)w_ticks / (double)hz : 0.0;
            const uint64_t gr = __atomic_load_n(&g_f4c.gpu_resets, __ATOMIC_RELAXED);
            const uint64_t ef = __atomic_load_n(&g_f4c.exp_frames, __ATOMIC_RELAXED);
            const uint64_t emv = __atomic_load_n(&g_f4c.exp_moving, __ATOMIC_RELAXED);
            const uint64_t ech = __atomic_load_n(&g_f4c.exp_changed, __ATOMIC_RELAXED);
            const int em = __atomic_load_n(&g_f4_expmode, __ATOMIC_ACQUIRE);
            F4L("15 s exposure: %s | history resets raised on the GPU (the exposure kernel's, read back 8 blocks "
                "later) %llu, %llu in all | of %llu frames read back: moving after %llu, changed in %llu | the history "
                "follows the exposure (2b): %s\n",
                k_f4_expname[em >= 0 && em <= 4 ? em : 0], (unsigned long long)(gr - w_gpu_resets),
                (unsigned long long)gr, (unsigned long long)(ef - w_exp[0]), (unsigned long long)(emv - w_exp[1]),
                (unsigned long long)(ech - w_exp[2]),
                __atomic_load_n(&g_f4_hist_off, __ATOMIC_ACQUIRE) ? "OFF (TEST " F4_FLAG_HIST_OFF ")"
                : g_f4.set_hist != VK_NULL_HANDLE                  ? "on, in the frames it changed in"
                                                                   : "OFF (the kernel or its set failed)");
            w_gpu_resets = gr;
            w_exp[0] = ef, w_exp[1] = emv, w_exp[2] = ech;
            {
                /* i6b: the window's levels (log2; +1 = one stop brighter), then a new window */
                const uint32_t n = g_f4_expw.n;
                if (n && g_f4_expw.seen == __atomic_load_n(&g_f4_expw_req, __ATOMIC_ACQUIRE))
                    F4L("15 s exposure levels (log2, min / mean / max of %u frames): exposure %.2f / %.2f / %.2f | "
                        "geometric mean %.2f / %.2f / %.2f | arithmetic mean %.2f / %.2f / %.2f\n",
                        n, (double)g_f4_expw.mn[0], g_f4_expw.s[0] / n, (double)g_f4_expw.mx[0],
                        (double)g_f4_expw.mn[1], g_f4_expw.s[1] / n, (double)g_f4_expw.mx[1],
                        (double)g_f4_expw.mn[2], g_f4_expw.s[2] / n, (double)g_f4_expw.mx[2]);
                __atomic_add_fetch(&g_f4_expw_req, 1u, __ATOMIC_ACQ_REL);
            }
            F4L("15 s pacing: real %.2f fps (%llu applies in %.2f s; %.2f by the game's %llu flips) | mode %s | game "
                "frame rate %u (0 = free) | limiter %.2f fps (%llu vblank%s a frame%s) | output %.2f Hz\n",
                w_s > 0.0 ? (double)w_dc / w_s : 0.0, (unsigned long long)w_dc, w_s,
                w_s > 0.0 ? (double)w_df / w_s : 0.0, (unsigned long long)w_df,
                mode < 0 || mode > MODE_OTHER                     ? "?"
                : !__atomic_load_n(&g_f4fg_on, __ATOMIC_ACQUIRE) ? MD_IT[IT_MODE].vals[mode]
                : g_f5_x3 && mode == MODE_40_120                 ? MD_F5_MODE_NAME        /* F5: the x3 layout's first slot */
                                                                 : MD_MODE_FG_NAMES[mode], /* F4i/F4j: MOTION runs */
                gfps,
                per ? (double)hz / (double)per : 0.0, (unsigned long long)(vbl ? (per + vbl / 2u) / vbl : 0u),
                vbl && (per + vbl / 2u) / vbl == 1u ? "" : "s", g_hold2 ? ", 30 held at 120 Hz" : "",
                vbl ? (double)hz / (double)vbl : 0.0);
            /* F4j: UNLOCK FG 120HZ - the real frame interval, the generated frame's phase and how the intervals fall
             * on the vblanks (the flip hook's counts), this window */
            static uint64_t w_hist[5] = {}, w_gen = 0, w_ronly = 0;
            uint64_t dh[5];
            for (int i = 0; i < 5; i++)
            {
                const uint64_t h = __atomic_load_n(&g_f4j_hist[i], __ATOMIC_RELAXED);
                dh[i] = h - w_hist[i];
                w_hist[i] = h;
            }
            const uint64_t gen = __atomic_load_n(&g_generated, __ATOMIC_RELAXED),
                           ronly = __atomic_load_n(&g_real_only, __ATOMIC_RELAXED);
            if (__atomic_load_n(&g_f4j_adapt, __ATOMIC_ACQUIRE))
            {
                const uint64_t ema = __atomic_load_n(&g_f4j_ema, __ATOMIC_RELAXED);
                F4L("F4j: unlock + FG: real interval %.2f ms = %.2f vblanks, t %.3f | real intervals of 2/3/4/5/6+ "
                    "vblanks: %llu/%llu/%llu/%llu/%llu | generated shown %llu, real only %llu\n",
                    hz ? (double)ema * 1000.0 / (double)hz : 0.0, vbl ? (double)ema / (double)vbl : 0.0, (double)g_f4j_t,
                    (unsigned long long)dh[0], (unsigned long long)dh[1], (unsigned long long)dh[2],
                    (unsigned long long)dh[3], (unsigned long long)dh[4], (unsigned long long)(gen - w_gen),
                    (unsigned long long)(ronly - w_ronly));
            }
            w_gen = gen;
            w_ronly = ronly;
        }
    }
    return nullptr;
}
