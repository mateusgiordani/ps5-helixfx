/* l60_pace_test.cpp - host tests for native/m3b3/l60_pace.h (v1.3) */
#include "../l60_pace.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

static int g_fails = 0;
#define CHECK(cond, ...)                                                                                               \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(cond))                                                                                                   \
        {                                                                                                              \
            fprintf(stderr, "FAIL line %d: ", __LINE__);                                                               \
            fprintf(stderr, __VA_ARGS__);                                                                              \
            fprintf(stderr, "\n");                                                                                     \
            g_fails++;                                                                                                 \
        }                                                                                                              \
    } while (0)

int main(void)
{
    const uint64_t hz = 2400000000ull; /* 2.4 GHz TSC */
    const uint64_t vb60 = hz / 60ull;
    const uint64_t vb120 = hz / 120ull;
    const uint64_t vb5994 = (uint64_t)((double)hz / 59.94);

    /* E1: slot_ticks always targets ~60 Hz on both 60 Hz and 120 Hz outputs */
    CHECK(l60_slot_ticks(vb60, hz) == vb60, "60 Hz slot should be 1*vb");
    CHECK(l60_slot_ticks(vb120, hz) == 2ull * vb120, "120 Hz slot should be 2*vb even without hold2");
    CHECK(l60_slot_ticks(vb5994, hz) == vb5994, "59.94 Hz slot should be 1*vb");
    CHECK(l60_slot_ticks(0, hz) == 0, "zero vb returns 0");

    // FSR3 primes history even in a real-only slot. The next generated slot must be usable.
    for (int fps = 32; fps <= 40; fps += fps == 32 ? 3 : 5)
    {
        uint64_t acc = 0, last = 0;
        int made = 0, resumed = 0;
        bool skipped = false;
        for (uint64_t seq = 1; seq <= (uint64_t)fps * 10; ++seq)
        {
            uint8_t g = 0;
            float phase = 0;
            l60_step(hz / fps, vb60, &acc, false, false, &g, &phase);
            const bool prime = l60_fsr3_prime(seq, &last, !g, false);
            CHECK(last == seq && prime == !g, "FSR3 history at %d fps", fps);
            if (!prime) ++made;
            if (!prime && skipped) ++resumed;
            skipped = !g;
        }
        CHECK(std::abs(made - 10 * (60 - fps)) <= 1 && resumed > 0, "FSR3 %d fps: %d frames", fps, made);
    }

    /* Sweep 30..58 fps at 0.5 fps steps across jitter {0, +-2 ms} */
    const double jitters_ms[2] = {0.0, 2.0};
    for (int ji = 0; ji < 2; ji++)
    {
        const double jms = jitters_ms[ji];
        for (int fps2 = 60; fps2 <= 116; fps2++)
        {
            const double fps = fps2 * 0.5;
            uint64_t acc = 0;
            double content_t = 0.0;
            double last_disp = -1.0;
            double min_step = 1e9;
            uint64_t total_disp = 0;
            uint64_t total_gen = 0;
            uint32_t rng = 0x12345678u ^ (uint32_t)fps2 ^ ((uint32_t)ji << 16);
            const int N = 2000;
            const double slot_ms = 1000.0 / 60.0;

            for (int i = 0; i < N; i++)
            {
                rng = rng * 1664525u + 1013904223u;
                const double u = ((double)(rng >> 8) / (double)(1u << 24)) * 2.0 - 1.0;
                const double dt_ms = (1000.0 / fps) + u * jms;
                const uint64_t dt = (uint64_t)(dt_ms * (double)hz / 1000.0);
                uint8_t g = 0;
                float t = 0.0f;
                l60_step(dt, vb60, &acc, false, false, &g, &t);

                const double prev_t = content_t;
                content_t += dt_ms;
                if (g == 1u)
                {
                    CHECK(std::fabs(t - 0.5f) < 1e-6f, "Stage A must emit t=0.5f (got %f)", t);
                    const double gt = prev_t + dt_ms * (double)t;
                    if (last_disp >= 0.0)
                    {
                        const double step = (gt - last_disp) / slot_ms;
                        CHECK(step > 0.0, "non-monotonic gen step at %.1f fps", fps);
                        if (i > 10 && step < min_step)
                            min_step = step;
                    }
                    last_disp = gt;
                    total_disp++;
                    total_gen++;
                }
                if (last_disp >= 0.0)
                {
                    const double step = (content_t - last_disp) / slot_ms;
                    CHECK(step > 0.0, "non-monotonic real step at %.1f fps", fps);
                    if (i > 10 && step < min_step)
                        min_step = step;
                }
                last_disp = content_t;
                total_disp++;
            }
            const double avg_fps = (double)total_disp / (content_t / 1000.0);
            CHECK(std::fabs(avg_fps - 60.0) <= 0.4, "avg fps %.2f off 60.0 at %.1f real fps (j=%.1f)", avg_fps, fps,
                  jms);
            if (jms == 0.0)
                CHECK(min_step >= 0.50, "min step %.3f < 0.50 at %.1f fps", min_step, fps);
            else
                CHECK(min_step >= 0.42, "min step %.3f < 0.42 at %.1f fps jitter", min_step, fps);
            (void)total_gen;
        }
    }

    /* Exact 40 fps regression: Stage A emits t=0.5 (never t<=0.2) and min step = 0.75 */
    {
        uint64_t acc = 0;
        const uint64_t dt40 = hz / 40ull;
        double min_step = 1e9;
        double prev_disp = 0.0, cur = 0.0;
        const double slot_ms = 1000.0 / 60.0;
        for (int i = 0; i < 600; i++)
        {
            uint8_t g = 0;
            float t = 0.0f;
            l60_step(dt40, vb60, &acc, false, false, &g, &t);
            const double a = cur;
            cur += 25.0;
            if (g)
            {
                CHECK(t == 0.5f, "40 fps t must be 0.5");
                const double gt = a + 25.0 * t;
                if (i > 5 && (gt - prev_disp) / slot_ms < min_step)
                    min_step = (gt - prev_disp) / slot_ms;
                prev_disp = gt;
            }
            if (i > 5 && (cur - prev_disp) / slot_ms < min_step)
                min_step = (cur - prev_disp) / slot_ms;
            prev_disp = cur;
        }
        CHECK(min_step >= 0.74, "40 fps Stage A min step should be 0.75, got %.3f", min_step);
    }

    /* Legacy phase_t A/B reproduces old t=0.20..0.33 behavior */
    {
        uint64_t acc = 0;
        const uint64_t dt40 = hz / 40ull;
        bool saw_low_t = false;
        for (int i = 0; i < 30; i++)
        {
            uint8_t g = 0;
            float t = 0.5f;
            l60_step(dt40, vb60, &acc, true, false, &g, &t);
            if (g && t <= 0.34f)
                saw_low_t = true;
        }
        CHECK(saw_low_t, "legacy phase_t mode should still reproduce low-t for A/B");
    }

    /* force_real_only (FX transition) never generates and keeps acc bounded */
    {
        uint64_t acc = vb60 - 1;
        uint8_t g = 1;
        float t = 0.0f;
        l60_step(hz / 35ull, vb60, &acc, false, true, &g, &t);
        CHECK(g == 0u && acc < vb60, "force_real_only must emit 0 gens and keep acc < slot");
    }

    /* E3: drop debt reduces acc cleanly without underflow */
    {
        uint64_t acc = vb60 * 3u / 4u;
        l60_apply_drop_debt(&acc, vb60, 1u);
        CHECK(acc == 0ull, "drop debt should clamp at 0 without underflow");
    }

    /* 200 ms hitch clamp: no runaway acc */
    {
        uint64_t acc = 0;
        uint8_t g = 0;
        float t = 0.0f;
        l60_step(hz / 5ull, vb60, &acc, false, false, &g, &t);
        CHECK(g == 1u && acc < vb60, "200 ms hitch should clamp cleanly (acc=%llu)", (unsigned long long)acc);
    }

    if (g_fails == 0)
        printf("l60_pace_test: ALL PASS\n");
    return g_fails ? 1 : 0;
}
