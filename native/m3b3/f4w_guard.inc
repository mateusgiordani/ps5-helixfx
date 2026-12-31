// SPDX-License-Identifier: GPL-3.0-only
// Included after f4t_views. The LSFG store and graph have already succeeded.
// MOTION slots are idle for the entire life of this store. Only the tags,
// sampler and image views belong to the store. mvfg_destroy runs after ES drain.
static VkDescriptorSet f4wg_check, f4wg_apply;
static F4wgHistory f4wg_history;
static F4wgTally f4wg_tally;

static F4wgHeap f4wg_heap()
{
    F4wgHeap h = {};
    size_t largest = 0, taken = 0, size = 0, cut = 0, live = 0, peak = 0;
    unsigned long long allocs = 0;
    lsfg_heap_hold_stats(&h.refused, &largest, &taken);
    lsfg_heap_arena_stats(&size, &cut, &live, &peak, &allocs, &h.full);
    return h;
}

static const char *f4wg_counts(char (&s)[192])
{
    const auto n = [](F4wgWhy w) { return (unsigned long long)f4wg_tally.why[w]; };
    snprintf(s, sizeof(s),
             "noguard %llu, reset %llu, no views %llu, missing snapshot %llu, render size %llu, stale seq %llu, "
             "tight DCB %llu",
             n(F4WG_WHY_NOGUARD), n(F4WG_WHY_RESET), n(F4WG_WHY_VIEWS), n(F4WG_WHY_SNAPSHOT), n(F4WG_WHY_SIZE),
             n(F4WG_WHY_SEQ), n(F4WG_WHY_DCB));
    return s;
}

static void f4wg_reject(F4wgWhy why)
{
    char s[192];
    if (f4wg_tally.reject(why))
        f4s_log("F4W Guard: no block applied, the first %u eligible generated blocks were all rejected (%s)\n",
                F4WG_SAY, f4wg_counts(s));
}

static const char *f4wg_create(VkDevice d, VmaAllocator va)
{
    static_assert(FG_RW == 1920 && FG_RH == 1080, "compact Guard ABI");
    uint64_t big = 0, sum = 0;
    f4fg_free(&big, &sum);
    if (!f4wg_room(big, sum))
        return big < F4WG_POOL ? "largest block" : "80 MiB headroom";
    // The fixed pool can be built before the first live render switch.
    // es_record and f4wg_record validate each frame against the compact ABI.
    if (lsfg_heap_room(nullptr, nullptr) < F4T_STACK_NEED)
        return "compiler stack";
    if (!g_mv_views[0] || !g_mv_views[1] || !g_mv_views[2])
        return "raw views";
    if (!g_es_cmds_ok || !g_es_on || !g_es_marker || !g_es_hooked)
        return "early snapshot unavailable";
    if (!ps5vk_debug_compute_barrier(d))
        return "dispatch drains disabled";
    VmaPoolCreateInfo pool = {};
    pool.memoryTypeIndex = g_f4t.type;
    pool.blockSize = F4WG_POOL;
    pool.minBlockCount = pool.maxBlockCount = 1;
    if (vmaCreatePool(va, &pool, &g_f4wg_pool) != VK_SUCCESS)
        return "pool allocation";
    if (f4s_pool_free(g_f4wg_pool) < F4WG_BYTES)
        return "pool capacity";
    const VmaPool saved = g_alloc_pool;
    g_alloc_pool = g_f4wg_pool;
    g_fg_snap = fg_buffer(va, F4WG_SNAP, false, nullptr);
    g_fg_keys = fg_buffer(va, F4WG_KEYS, false, nullptr);
    g_fg_masks = fg_buffer(va, F4WG_UI, false, nullptr);
    g_alloc_pool = saved;
    if (!g_fg_snap || !g_fg_keys || !g_fg_masks)
        return "buffer allocation";

    const auto si = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, sb = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
               st = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, cs = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    const VkDescriptorType snap[] = {si, si, sb, sb}, mask[] = {si, sb, sb},
                           resolve[] = {cs, cs, st, sb, sb, sb, st, sb};
    VkDescriptorPoolSize sizes[] = {{si, 3}, {sb, 12}, {cs, 4}, {st, 4}};
    VkDescriptorPoolCreateInfo ci = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    ci.maxSets = ci.poolSizeCount = 4;
    ci.pPoolSizes = sizes;
    if (vkCreateDescriptorPool(d, &ci, nullptr, &g_fg_pool) != VK_SUCCESS)
        return "descriptor pool";
    for (int p : f4wg_passes)
    {
        f4fg_free(&big, &sum);
        if (sum < F4WG_KEEP + F4WG_EXTRA)
            return "compile headroom";
        size_t tail = 0;
        if (lsfg_heap_room(&tail, nullptr) < F4T_STACK_NEED)
            return "compiler stack";
        if (tail < F4WG_TAIL)
            return "module heap chunk end below 16 MiB";
        const F4wgHeap before = f4wg_heap();
        const bool made =
            fg_pass(d, p, p == 0 ? snap : p == 11 ? mask : resolve, p == 0 ? 4 : p == 11 ? 3 : 8, p == 9 ? 14 : p);
        if (const char *stop = f4wg_heap_stop(before, f4wg_heap()))
            return stop;
        if (!made)
            return "pipeline compile";
        VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = g_fg_pool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &g_fg_dsl[p];
        auto &set = p == 0 ? g_fg_set_snap : p == 11 ? g_fg_set_uimask : p == 7 ? f4wg_check : f4wg_apply;
        if (vkAllocateDescriptorSets(d, &ai, &set) != VK_SUCCESS || !set)
            return "descriptor set";
        fg_writer w;
        w.begin(set);
        if (p == 0)
        {
            w.image(si, g_mv_views[0]);
            w.image(si, g_mv_views[1]);
            w.buffer(g_fg_snap, F4WG_SNAP);
        }
        else if (p == 11)
        {
            w.image(si, g_mv_views[2]);
            w.buffer(g_fg_masks, F4WG_UI);
        }
        else
        {
            w.image(cs, g_f4t.pview, g_fg_sampler);
            w.image(cs, g_f4q_gview, g_fg_sampler);
            w.image(st, g_f4t.oview); // binding 2 unused by both optimized modules
            w.buffer(g_fg_keys, F4WG_KEYS);
            w.buffer(g_fg_snap, F4WG_SNAP);
        }
        w.buffer(g_fg_tags, FG_TAGS_BYTES);
        if (p == 7 || p == 9)
        {
            w.image(st, g_f4t.oview);
            w.buffer(g_fg_masks, F4WG_UI);
        }
        w.commit(d);
    }
    f4fg_free(&big, &sum);
    return sum < F4WG_KEEP ? "post-build headroom" : nullptr;
}

static void f4wg_init()
{
    if (!g_fg_nomotion || !g_fg_store_ready || f4wg_ready() || !sw_on(F4WG_SWITCH))
        return;
    f4wg_tally = {};
    if (sw_on(F4WG_NOGUARD))
    {
        f4s_log("Guard: disabled by noguard, 0 MiB allocated\n");
        return;
    }
    const int first = g_fg_owned_buf_n;
    auto d = g_f4.dev;
    auto va = g_f4.va;
    lsfg_heap_scope(1);
    lsfg_heap_hold(1, F4T_HOLD_BUDGET);
    f4t_heap_line("the guard build starts");
    const char *err = f4wg_create(d, va);
    f4t_heap_line(err ? "the guard build stopped" : "the guard is built");
    lsfg_heap_hold(0, 0);
    lsfg_heap_scope(-1);
    if (err)
    {
        if (g_fg_pool)
            vkDestroyDescriptorPool(d, g_fg_pool, nullptr);
        g_fg_pool = VK_NULL_HANDLE;
        g_fg_set_snap = g_fg_set_uimask = f4wg_check = f4wg_apply = VK_NULL_HANDLE;
        for (int p : f4wg_passes)
        {
            if (g_fg_pipe[p])
                vkDestroyPipeline(d, g_fg_pipe[p], nullptr);
            if (g_fg_playout[p])
                vkDestroyPipelineLayout(d, g_fg_playout[p], nullptr);
            if (g_fg_dsl[p])
                vkDestroyDescriptorSetLayout(d, g_fg_dsl[p], nullptr);
            g_fg_pipe[p] = VK_NULL_HANDLE;
            g_fg_playout[p] = VK_NULL_HANDLE;
            g_fg_dsl[p] = VK_NULL_HANDLE;
        }
        while (g_fg_owned_buf_n > first)
        {
            auto &b = g_fg_owned_bufs[--g_fg_owned_buf_n];
            vmaDestroyBuffer(va, b.buf, b.alloc);
            b = {};
        }
        g_fg_snap = g_fg_keys = g_fg_masks = VK_NULL_HANDLE;
        if (g_f4wg_pool)
            vmaDestroyPool(va, g_f4wg_pool);
        g_f4wg_pool = VK_NULL_HANDLE;
        f4s_log("Guard: inactive in F4W (%s), LSFG stays READY\n", err);
        return;
    }
    f4wg_history = {};
    g_fg_uim_layer_found = false;
    g_fg_ui_mapped = false;
    g_fg_uim_search_want = true;
    g_fg_uimask_on = false;
    g_fg_uimask_reset = true;
    __atomic_store_n(&g_f4wg_ready, true, __ATOMIC_RELEASE);
    f4s_log("Guard: built, %s, head fix requested %s\n", f4wg_status(true, g_fg_guard_on),
            g_fg_headfix_on ? "ON" : "OFF");
}

// Both backends leave a compute drain after generation. ps5vk inserts a
// write/read drain per dispatch. v2 compaction stops at the last graph pass.
static void f4wg_record(VkCommandBuffer cmd, uint64_t seq, bool live, bool reset, bool stale, bool cut, bool hdr)
{
    fg_push pc = {};
    pc.seq = (uint32_t)seq;
    uint32_t words[3][8];
    uint64_t in[22];
    const bool views = mv_snapshot(words, in), early = views && fg_use_early(words, seq, true);
    uint32_t w, h;
    if (views && !early && !fg_render_size(words, &w, &h, true))
    {
        // No snapshot was published for this size. Leave even the GPU tags alone.
        f4wg_history = {};
        if (live && !stale && !cut)
            f4wg_reject(!g_fg_guard_on ? F4WG_WHY_NOGUARD : reset || !g_f4q_prev_ok ? F4WG_WHY_RESET : F4WG_WHY_SIZE);
        return;
    }
    const bool reject = reset || stale || cut || !early || !g_f4q_prev_ok;
    pc.stale = 4u | (stale || !early ? 1u : 0u) | (cut || reset ? 2u : 0u);
    fg_dispatch(cmd, 0, g_fg_set_snap, pc, 8, 8); // finalize seq+1 even on skips
    const bool ui = early && mvfg_uimask_can() && g_fg_uim_layer_found && dcbp_is_ui_tsharp(g_mv_ui_words);
    const bool borrow = f4wg_history.valid >= 4;
    const bool paired = f4wg_history.advance(seq, ui ? uim_base(g_mv_ui_words) : 0, reject || g_fg_uimask_reset);
    // Reuse FSR3 step slots only in live LSFG blocks. COPY closes P11.
    const bool apply = live && !reject && g_fg_guard_on && fg_gen_size(seq, pc);
    if (apply)
    {
        g_f4s_rec.steps = g_f4s_rec.on;
        f4s_mark(cmd, F4S_MARK_A, false);
    }
    if (ui && paired)
        mvfg_uimask_check(cmd, seq, f4wg_check, hdr, hdr);
    if (apply)
    {
        pc.hud_mask = 1u | 4u | 32768u | (hdr ? 2u | 2048u : 0u) | (paired && g_fg_uimask_on ? 4096u : 0u) |
                      (g_fg_headfix_on ? FG_GUARD_HEADFIX : 0u);
        pc.ntimes = 1;
        pc.t = pc.t0 = 0.5f;
        pc.stale = 0;
        pc.half_ = 0;
        fg_dispatch(cmd, 7, f4wg_check, pc, 1, 1);
        pc.half_ = 1;
        fg_dispatch(cmd, 7, f4wg_check, pc, FG_HUD_GROUPS * 8u, 8u);
        f4s_mark(cmd, F4S_MARK_B, false);
        pc.stale = g_fg_uim_fallback && paired && borrow ? 3u : 1u;
        for (unsigned stage : f4wg_stages)
        {
            pc.half_ = stage;
            const unsigned w = stage == 3 ? FG_OW / 2 : stage == 4 ? pc.rw : stage ? (pc.rw + 7) / 8 : 1;
            const unsigned h = stage == 3 ? FG_OH / 2 : stage == 4 ? pc.rh : stage ? (pc.rh + 7) / 8 : 1;
            fg_dispatch(cmd, 9, f4wg_apply, pc, w, h);
        }
        f4s_mark(cmd, F4S_MARK_C, false);
        ++g_fg_guard_blocks;
        if (f4wg_tally.apply())
            f4s_log("F4W Guard: first block applied (gen=%s seq=%llu headfix=%d uimask=%d) after %llu rejected\n",
                    lsfg4_chain ? "LSFG 4.0" : "LSFG 3.1", (unsigned long long)seq, g_fg_headfix_on ? 1 : 0,
                    pc.hud_mask & 4096u ? 1 : 0, (unsigned long long)f4wg_tally.rejected);
    }
    else if (live && !stale && !cut)
    {
        f4wg_reject(!g_fg_guard_on                       ? F4WG_WHY_NOGUARD
                    : reset || !g_f4q_prev_ok            ? F4WG_WHY_RESET
                    : !views                             ? F4WG_WHY_VIEWS
                    : early                              ? F4WG_WHY_SEQ
                                                         : F4WG_WHY_SNAPSHOT);
    }
    if (ui)
        mvfg_uimask_pass(cmd, seq);
}
