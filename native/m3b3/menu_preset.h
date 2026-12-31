#pragma once
/* Caller supplies menu row definitions and flog. */
#if !G6_EXTRAS
/* Slim: a key (lower case) of a compiled-out feature: a name below, with or without "patch-" before it, alone or with
 * "-..." / ".txt" after it (weather-story, fov-90, nodof-off, tr-freeze). An old preset may hold one: it changes no row
 * and is not worth a log line. A typo is. The names follow ../one/legacy_extras.h (slim_migration_test.cpp compares
 * them); one small loop, as the early module region counts whole 16 KiB pages (check_hx_region.py). */
static bool mp_retired_key(const char *key)
{
    static const char names[] = "trainer\0tr\0look\0lk\0world\0weather\0fov\0seriess\0seriesx\0gamegfx\0game-graphics\0"
                                "gfxtab\0gfxprobe\0gfxset\0qualitylock\0lodlock\0lightgfx\0novignette\0nodarkedges\0"
                                "nodof\0nolensflare\0";
    if (strncmp(key, "patch-", 6) == 0)
        key += 6;
    for (const char *p = names; *p;)
    {
        const size_t n = strlen(p);
        if (strncmp(key, p, n) == 0 && (key[n] == 0 || key[n] == '-' || key[n] == '.'))
            return true;
        p += n + 1;
    }
    return false;
}
#endif
#define MP_MAXNAMES 8
#define MP_AUTO_VAL -2 /* a player's "key=auto": what AUTO picks on this console */
struct mp_preset
{
    char name[16];      /* as the row shows it: capitals, digits, spaces, - . % */
    char file[48];      /* a player's: its file in MP_DIR */
    int8_t v[IT_COUNT]; /* -1: the row is left as it is */
};
/* the keys of a preset file, and the values each one takes (in the row's order) */
struct mp_key
{
    const char *key;
    int id;
    const char *names[MP_MAXNAMES];
};
static const mp_key MP_KEYS[] = {
#if G6_HELIXSR_K_BYOF
    {"upscaler", IT_UPSCALER, {"off", "taa", "fsr4", "fsr4full", "helixsr",
#if G6_HX_FAST
                               "helixsr-fast",
#endif
                               "helixsr-k", "helixsr-k-hybrid"}},
    /* Keep saved indices stable. With no preset key, retain the switch pick (default CR-SHARP). */
    {"hybrid-finish", IT_HXK_FINISH, {"easu", "lanczos2-ar", "catmull-rom", "jinc2-ar", "bilinear", "cr-sharp", "ls1"}},
#endif
#if G6_HX_FAST
    {"fast-finish", IT_HXE_FINISH, {"catmull-rom", "lanczos2-ar", "jinc2-ar", "easu", "bilinear", "cr-sharp", "ls1"}},
#endif
#if G6_HX_DF
    {"dark-spot-fix", IT_HX_DF, {"off", "low", "med", "high", nullptr, nullptr}},
#endif
    {"mode", IT_MODE, {"40-120", "60-120", "30-60", "unlocked", "off", "lock60-fg"}},
    {"generator", IT_GEN, {"motion", "lsfg", "fsr3", "motion-x", "lsfg4", nullptr}},
    {"sharpness", IT_RCAS, {"off", "low", "med", "high", nullptr, nullptr}},
    {"color", IT_COLOR, {"off", "subtle", "vivid", "cinema", nullptr, nullptr}},
    {"blur", IT_BLUR, {"on", "off", nullptr, nullptr, nullptr, nullptr}},
    {"hud", IT_HUD, {"detect", "always", "soft", nullptr, nullptr, nullptr}},
    {"uimask", IT_UIMASK, {"on", "off", "show", nullptr, nullptr, nullptr}},
    {"scenes", IT_SCENE, {"real", "blend", nullptr, nullptr, nullptr, nullptr}},
    {"guard", IT_GUARD, {"on", "off", nullptr, nullptr, nullptr, nullptr}},
    {"flow", IT_FLOW, {"auto", "50", "75", "100", nullptr, nullptr}},
    {"antilag", IT_ANTILAG, {"off", "on", nullptr, nullptr, nullptr, nullptr}},
};
#define MP_NKEYS ((int)(sizeof(MP_KEYS) / sizeof(MP_KEYS[0])))

/* a preset's name as the row can show it: capitals, digits, spaces, - . % (the pill's letters) */
static void mp_set_name(mp_preset &p, const char *src, size_t len)
{
    size_t o = 0;
    bool space = true;
    for (size_t i = 0; i < len && src[i] && o < sizeof(p.name) - 1; i++)
    {
        char c = src[i];
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 32);
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '%'))
            c = ' ';
        if (c == ' ' && space)
            continue;
        space = c == ' ';
        p.name[o++] = c;
    }
    while (o && p.name[o - 1] == ' ')
        o--;
    p.name[o] = 0;
}
static char *mp_trim(char *s)
{
    while (*s == ' ' || *s == '\t' || *s == '\r')
        s++;
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r'))
        s[--n] = 0;
    return s;
}
static bool mp_parse_text(const char *file, char *buf, mp_preset &p)
{
    memset(p.v, -1, sizeof(p.v));
    snprintf(p.file, sizeof(p.file), "%s", file);
    const char *dot = strrchr(file, '.');
    mp_set_name(p, file, dot ? (size_t)(dot - file) : strlen(file));
    int set = 0, line_no = 0;
    char *next = nullptr;
    for (char *line = buf; line && *line; line = next)
    {
        next = strchr(line, '\n');
        if (next)
            *next++ = 0;
        line_no++;
        char *t = mp_trim(line);
        char *eq = strchr(t, '=');
        if (!*t || *t == '#' || !eq)
            continue;
        *eq = 0;
        char *hash = strchr(eq + 1, '#'); /* a comment after the value */
        if (hash)
            *hash = 0;
        char *key = mp_trim(t), *val = mp_trim(eq + 1);
        for (char *c = key; *c; c++)
            *c = (char)(*c >= 'A' && *c <= 'Z' ? *c + 32 : *c);
        if (strcmp(key, "name") == 0)
        {
            mp_set_name(p, val, strlen(val));
            continue;
        }
        char lv[32];
        size_t o = 0;
        for (const char *c = val; *c && o < sizeof(lv) - 1; c++)
        {
            if ((uint8_t)c[0] == 0xe2 && (uint8_t)c[1] == 0x86 && (uint8_t)c[2] == 0x92) /* "→" */
            {
                lv[o++] = '-', c += 2;
                continue;
            }
            if (*c != '%' && *c != ' ')
                lv[o++] = (char)(*c >= 'A' && *c <= 'Z' ? *c + 32 : *c);
        }
        lv[o] = 0;
        int ki = -1, vi = -1;
        for (int k = 0; k < MP_NKEYS && ki < 0; k++)
            if (strcmp(key, MP_KEYS[k].key) == 0 || (strcmp(key, "colour") == 0 && MP_KEYS[k].id == IT_COLOR))
                ki = k;
        if (ki >= 0)
        {
            for (int j = 0; j < MP_MAXNAMES && vi < 0; j++)
                if (MP_KEYS[ki].names[j] && strcmp(lv, MP_KEYS[ki].names[j]) == 0)
                    vi = j;
            if (vi < 0 && strcmp(lv, "auto") == 0)
                vi = MP_AUTO_VAL;
            if (vi < 0 && MP_KEYS[ki].id == IT_GEN && strcmp(lv, "hybrid") == 0)
                vi = GEN_FSR3; /* the hybrid is gone (2026-12-03): its presets run FSR3 */
            if (vi < 0 && MP_KEYS[ki].id == IT_UIMASK && strcmp(lv, "debug") == 0)
                vi = UIM_SHOW; /* v1.3: accept uimask=debug alias alongside show */
            if (vi < 0 && MP_KEYS[ki].id == IT_UPSCALER && strcmp(lv, "native") == 0)
                vi = UPS_OFF; /* v1.4.3b: the row's name; "off" is what is written, so older builds read it too */
        }
        const int id = ki >= 0 ? MP_KEYS[ki].id : -1;
        if (id == IT_UPSCALER && vi == MP_AUTO_VAL) vi = -1;
        if (id >= 0 && vi >= MD_IT[id].nvals) /* FSR3 / HYBRID in a build without FSR3 */
            vi = -1;
#if !G6_EXTRAS
        if (id < 0 && mp_retired_key(key))
            continue;
#endif
        if (id < 0 || vi == -1)
        {
            flog("/data/ps5-framegen-logs/ps5-worker.txt", "presets: %s line %d: \"%s=%s\" not known - left out\n", file, line_no, key,
                 val);
            continue;
        }
        p.v[id] = (int8_t)vi;
        set++;
    }
    if (!p.name[0])
        snprintf(p.name, sizeof(p.name), "PRESET");
    return set > 0;
}
