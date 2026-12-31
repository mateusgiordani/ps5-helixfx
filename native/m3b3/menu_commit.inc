// SPDX-License-Identifier: GPL-3.0-only
// Shared body of the pad handler and native edits. Caller holds the pad lock and supplies id, next and now.
#if G6_FSR4_F4
    const int ups_was = g_ival[IT_UPSCALER], render_was = g_render_size, out_was = g_out_pick;
    if (id == IT_UPSCALER)
        g_ups_press_t = now; /* before g_menu_values: the worker waits for the row to settle */
#endif
    if (id == IT_PRESET)
        mp_apply(next);
    else
        g_ival[id] = next;
#if G6_FSR4_F4
    /* v1.2.1/v1.3.1: MOTION & MOTION-X run exclusively in LOCK 60 FG (x2); leaving LOCK 60 FG or picking x3/x4 auto-switches to FSR3. */
    if (id == IT_MODE)
    {
        if (next == MODE_LOCK60_FG)
        {
            // Preserve the selected generator, including LSFG and FSR3.
            g_ival[IT_FGMULT] = 1; /* X2 */
            if (g_ival[IT_F4FG] < 1)
                g_ival[IT_F4FG] = md_f4fg_press(0, g_f4fg_last_on);
        }
        else if (md_is_motion_family(g_ival[IT_GEN]))
        {
            g_ival[IT_GEN] = GEN_FSR3;
        }
    }
    else if (id == IT_PRESET)
    {
        if (g_ival[IT_MODE] == MODE_LOCK60_FG)
        {
            if (md_is_motion_family(g_ival[IT_GEN]))
                g_ival[IT_FGMULT] = 1; /* X2 */
            if (g_ival[IT_F4FG] < 1)
                g_ival[IT_F4FG] = md_f4fg_press(0, g_f4fg_last_on);
        }
        else if (md_is_motion_family(g_ival[IT_GEN]))
        {
            g_ival[IT_GEN] = GEN_FSR3;
        }
    }
    else if (id == IT_FGMULT && (next == 2 || next == 3) && md_is_motion_family(g_ival[IT_GEN]))
    {
        g_ival[IT_GEN] = GEN_FSR3;
        if (g_ival[IT_MODE] == MODE_LOCK60_FG)
            g_ival[IT_MODE] = MODE_60_120;
    }
#endif
#if G6_EXTRAS
    /* one weather patch at a time (native/one/patches.inc applies only the story fix when both are on): Dynamic weather
     * picks from every cycle with no forecast, the Story Mode Weather Fix sets the chapter's season */
    if (id == IT_WEATHER && next == 1)
        g_ival[IT_WSTORY] = 0;
    else if (id == IT_WSTORY && next == 1)
        g_ival[IT_WEATHER] = 0;
    /* the VI-Patch page's cross-checks: Field of view takes Ultrawide's place (R2); built-in code that leaves frame
     * generation no room switches the largest VI-Patch pick in the way OFF (the last pick wins) - the row's help says so */
    if (id == IT_FOV || id == IT_WSTORY || id == IT_WEATHER || id == IT_OVERLAY)
        md_vp_builtin_set(g_vp, id, md_vp_bmask_of(g_ival[IT_WSTORY], g_ival[IT_FOV], g_ival[IT_OVERLAY]));
#else
    if (id == IT_OVERLAY)
        md_vp_builtin_set(g_vp, id, md_vp_bmask_of(0, 0, g_ival[IT_OVERLAY]));
#endif
    if (id == IT_RENDER && g_render_top_shown >= 0) /* the size picked, from the row as it was shown */
    {
#if G6_HELIXSR_K_BYOF
        if (menu_k_shown >= 0)
            g_render_size = md_k_input(menu_k_shown, next);
        else
#endif
            g_render_size = g_render_top_shown + next < 3 ? g_render_top_shown + next : 2;
    }
    else if (id == IT_OUTPUT)
    {
        g_out_pick = next == OUT_4K ? OUT_4K : OUT_1440;
#if G6_FSR4_F4 && G6_FSR4_FG
        if (g_out_pick == OUT_4K && g_ival[IT_F4FG] && g_render_size == 0)
            g_render_size = 1;
#endif
    }
#if G6_FSR4_F4
    if (id == IT_OUTPUT || g_ival[IT_UPSCALER] != ups_was || g_out_pick != out_was)
    {
        ++g_output_generation;
        __atomic_store_n(&g_f4q_step_fail, false, __ATOMIC_RELEASE);
    }
    if (ab_compare_on(g_ab) && (id == IT_UPSCALER || id == IT_RENDER || id == IT_OUTPUT ||
                                g_ival[IT_UPSCALER] != ups_was || g_render_size != render_was || g_out_pick != out_was))
        g_ab_pick = true; /* before g_menu_values (menu_compare_picked); a preset can change them too */
#endif
    g_menu_values++;
    g_menu_pick_t = now; /* the menu stays open through the gap this pick may cause (menu_gap_kept) */
    menu_refresh();
