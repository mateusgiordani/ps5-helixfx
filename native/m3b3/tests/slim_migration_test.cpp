// SPDX-License-Identifier: GPL-3.0-only
#include <cassert>
#include <dirent.h>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>
#include "../menu_draw.h"
#include "../../one/game_patches.h"

#include <cstdarg>
#include <string>
static int logs;
static std::string g_log;
static void out(const char *fmt, ...)
{
    ++logs;
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    g_log += line;
}
static void flog(const char *, const char *fmt, ...)
{
    ++logs;
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    g_log += line;
}
#include "../menu_preset.h"
#define ONE_TESTER 0
#include "../../one/cleanup.inc"

namespace fs = std::filesystem;
int main(int argc, char **argv)
{
    static_assert(!G6_EXTRAS && GP_COUNT == 15);
    char legacy[] = "name=legacy\r\nweather=on\ntrainer=yes\nupscaler=helixsr-k-hybrid\n"
                    "look=42\nfov=140\nmode=60-120\ngenerator=lsfg4\nhybrid-finish=ls1\n"
                    "weather-story=on\nTrainer = on\npatch-weather=on\npatch-fov-90=on\nfov-90=on\nworld=1\n"
                    "seriess-low=on\ngamegfx=on\nnovignette=on\nnodof-off=1\ntr-freeze=on\nlk-bloom=3\n";
    mp_preset p{};
    assert(mp_parse_text("old.txt", legacy, p) && !logs);
    assert(!strcmp(p.name, "LEGACY"));
    for (int id = 0; id < IT_COUNT; ++id)
        assert(p.v[id] == (id == IT_UPSCALER ? (int)UPS_HELIXSR_K_HYBRID : id == IT_GEN ? (int)GEN_LSFG4 :
                           id == IT_MODE ? (int)MODE_60_120 : id == IT_HXK_FINISH ? MD_FIN_LS1 : -1));
    char fast[] = "upscaler=helixsr-fast\nfast-finish=bilinear\nhybrid-finish=ls1\ndark-spot-fix=med\n";
    assert(mp_parse_text("fast.txt", fast, p) && !logs);
    assert(p.v[IT_UPSCALER] == UPS_HELIXSR_FAST && p.v[IT_HXE_FINISH] == 4 &&
           p.v[IT_HXK_FINISH] == MD_FIN_LS1 && p.v[IT_HX_DF] == 2);
    char sharp[] = "hybrid-finish=cr-sharp\nfast-finish=catmull-rom\n";
    assert(mp_parse_text("sharp.txt", sharp, p) && p.v[IT_HXK_FINISH] == 5 && p.v[IT_HXE_FINISH] == 0);
    char lanczos[] = "hybrid-finish=lanczos2-ar\n";
    assert(mp_parse_text("lanczos.txt", lanczos, p) && p.v[IT_HXK_FINISH] == 1 && p.v[IT_HXE_FINISH] == -1);
    char partial[] = "trainer=on\ngenerator=fsr3\nlook=old";
    assert(mp_parse_text("partial.txt", partial, p) && p.v[IT_GEN] == GEN_FSR3 && p.v[IT_UPSCALER] == -1 && !logs);
    /* the parser's own short list against legacy_extras.h: every switch a preset could name, with and without patch- */
    for (const char *key : {"trainer", "look", "look.txt", "tr-freeze", "lk-bloom", "patch-weather", "patch-weather-story",
                            "patch-seriess", "patch-seriess-low", "patch-seriesx", "patch-gamegfx", "patch-gamegfx-full",
                            "game-graphics.txt", "gfxset-shots", "patch-gfxtab", "patch-gfxprobe", "patch-fov-70",
                            "patch-fov-140", "patch-qualitylock", "patch-lodlock", "patch-lightgfx", "patch-novignette-off",
                            "patch-nodarkedges", "patch-nodof", "patch-nolensflare-off"})
        assert(fg_legacy_extra(key) && mp_retired_key(key) && mp_retired_key(key + (strncmp(key, "patch-", 6) ? 0 : 6)));
    for (const mp_key &k : MP_KEYS)
        assert(!mp_retired_key(k.key));
    for (const char *key : {"", "patch-", "t", "trainers", "weathr", "loook", "fov90", "true", "colour", "future-option"})
        assert(!mp_retired_key(key));
    /* a typo and a future key are logged with file, line and text; the retired and good lines around them are not */
    char typo[] = "trainer=on\ngenerater=fsr3\nmode=60-120\nweathr=on\nfuture-option=3\nhybrid-finish=bilinaer\n";
    assert(mp_parse_text("typo.txt", typo, p) && logs == 4);
    assert(p.v[IT_MODE] == (int)MODE_60_120 && p.v[IT_GEN] == -1 && p.v[IT_HXK_FINISH] == -1);
    for (const char *want : {"typo.txt line 2: \"generater=fsr3\" not known", "line 4: \"weathr=on\"",
                             "line 5: \"future-option=3\"", "line 6: \"hybrid-finish=bilinaer\""})
        assert(g_log.find(want) != std::string::npos);
    assert(g_log.find("trainer") == std::string::npos && g_log.find("60-120") == std::string::npos);
    logs = 0, g_log.clear();

    assert(argc == 2);
    const fs::path root = argv[1];
    const fs::path q = root / "ps5-framegen-retired";
    const auto sw = [&](std::string key) { return root / ("ps5-fg-" + key); };
    const auto rq = [&](std::string key) { return q / ("ps5-fg-" + key); };
    const auto text = [](const fs::path &f) { std::ifstream i(f); return std::string(std::istreambuf_iterator<char>(i), {}); };
    /* retired: moved to the quarantine with their contents, never deleted */
    const char *gone[] = {"trainer", "look", "tr-weather", "lk-state", "patch-weather", "patch-weather-story",
                          "patch-seriess", "patch-seriess-low", "patch-seriesx", "patch-gamegfx", "patch-gamegfx-full",
                          "patch-gfxtab", "patch-gfxprobe", "look.txt", "gfx-up-armed.txt", "gfx-up-tripped.txt",
                          "gfx-kbase.txt", "tr-slots.txt", "game-graphics.txt", "allow-weather-fix"};
    /* owner-review: left exactly where they are */
    const char *review[] = {"patch-fov-70", "patch-fov-80", "patch-fov-90", "patch-fov-110", "patch-fov-120",
                            "patch-fov-130", "patch-fov-140", "patch-qualitylock", "patch-lodlock",
                            "patch-lightgfx", "patch-novignette", "patch-nodarkedges", "patch-nodof",
                            "patch-nolensflare", "patch-lightgfx-off", "patch-novignette-off", "patch-nodarkedges-off",
                            "patch-nodof-off", "patch-nolensflare-off"};
    const char *keep[] = {"upscaler-helixsr-fast", "hx-fast-finish-bilinear", "hx-df-high", "upscaler-taa", "upscaler-helixsr", "upscaler-helixsr-k", "upscaler-helixsr-k-hybrid",
                          "upscaler-fsr4", "f4-fg", "mvfg", "fsr3", "lsfg", "lsfg4", "gens0", "gens1", "fan-60",
                          "stats", "antilag", "compare", "capture", "shot-clean", "f4k", "f4v", "f4k-fg",
                          "output-4k", "render-720", "render-1080", "profile-balanced", "patch-noblur-off",
                          "patch-pssr-35-off", "patch-120hz", "vp-weatherfix", "xml-123", "presets", "lookalike",
                          "trainer2", "patch-gfxprobe-backup", "patch-seriesx-other", "patch-gamegfx2"};
    for (auto k : gone) std::ofstream(sw(k)) << "user:" << k;
    for (auto k : review) assert(fg_owner_review(k) && fg_legacy_extra(k) && !fg_retired_extra(k));
    for (auto k : review) std::ofstream(sw(k)) << "review:" << k;
    for (auto k : keep) std::ofstream(sw(k)) << 1;
    for (auto &patch : GP_PATCHES) fs::create_directory(sw(std::string("patch-") + patch.id));
    for (int i = 0; i < 96; ++i) fs::create_directory(sw("tr-" + std::to_string(i)));
    /* a user's Look & World folder with files in it moves whole */
    fs::create_directory(sw("lk-saved"));
    std::ofstream(sw("lk-saved") / "row1") << "warm";
    const auto logdir = root / "ps5-framegen-logs";
    fs::create_directory(logdir);
    for (auto file : {"ps5-trainer-thunk.txt", "ps5-look-thunk.txt", "ps5-worker.txt"})
        std::ofstream(logdir / file) << file;
    /* a retired name that is a symlink moves as the link; its target stays */
    fs::create_symlink(sw("shot-clean"), sw("lk-link"));
    assert(!fs::exists(q));
    const int moved = fg_migrate_extras(root.c_str());
    const int expect = (int)(sizeof(gone) / sizeof(*gone)) + 96 + 1 /* lk-saved */ + 1 /* lk-link */ + 2 /* thunks */;
    assert(moved == expect && logs == 1);
    assert(g_log.find("slim migration: moved " + std::to_string(expect) + " retired entries") != std::string::npos);
    assert(g_log.find("(kept, not deleted)") != std::string::npos && g_log.find(" ...") != std::string::npos);
    assert(fs::is_directory(q) && !fs::is_symlink(q));
    for (auto k : gone) assert(!fs::exists(sw(k)) && text(rq(k)) == std::string("user:") + k);
    for (auto k : review) assert(text(sw(k)) == std::string("review:") + k && !fs::exists(rq(k)));
    for (auto k : keep) assert(fs::file_size(sw(k)) == 1);
    for (auto &patch : GP_PATCHES) assert(fs::is_directory(sw(std::string("patch-") + patch.id)));
    for (int i = 0; i < 96; ++i) assert(!fs::exists(sw("tr-" + std::to_string(i))) && fs::is_directory(rq("tr-" + std::to_string(i))));
    assert(text(rq("lk-saved") / "row1") == "warm");
    assert(fs::is_symlink(rq("lk-link")) && !fs::exists(fs::symlink_status(sw("lk-link"))) && fs::file_size(sw("shot-clean")) == 1);
    assert(!fs::exists(logdir / "ps5-trainer-thunk.txt") && !fs::exists(logdir / "ps5-look-thunk.txt"));
    assert(text(q / "ps5-trainer-thunk.txt") == "ps5-trainer-thunk.txt" && text(q / "ps5-look-thunk.txt") == "ps5-look-thunk.txt");
    assert(fs::exists(logdir / "ps5-worker.txt"));

    /* idempotent: nothing more to move, nothing logged */
    assert(fg_migrate_extras(root.c_str()) == 0 && logs == 1);

    /* a collision never replaces what the quarantine holds: the new one is <name>.1 */
    std::ofstream(sw("tr-slots.txt")) << "second";
    std::ofstream(sw("look.txt")) << "second-look";
    std::ofstream(rq("look.txt.1")) << "older-1";
    assert(fg_migrate_extras(root.c_str()) == 2 && logs == 2);
    assert(text(rq("tr-slots.txt")) == "user:tr-slots.txt" && text(rq("tr-slots.txt.1")) == "second");
    assert(text(rq("look.txt")) == "user:look.txt" && text(rq("look.txt.1")) == "older-1" &&
           text(rq("look.txt.2")) == "second-look");
    /* every suffix taken: left in place, named in the failure line */
    for (int i = 0; i < 10; ++i) std::ofstream(i ? rq("trainer." + std::to_string(i)) : rq("trainer")) << "q" << i;
    std::ofstream(sw("trainer")) << "third";
    /* a move in the logs folder after the root's failure must not hide it */
    std::ofstream(logdir / "ps5-look-thunk.txt") << "thunk-2";
    g_log.clear();
    assert(fg_migrate_extras(root.c_str()) == -1 && logs == 4);
    assert(text(sw("trainer")) == "third" && text(q / "ps5-look-thunk.txt.1") == "thunk-2");
    assert(g_log.find("could not move 1 entry (left in place): ps5-fg-trainer\n") != std::string::npos);
    assert(g_log.find("moved 1 retired entry") != std::string::npos);
    fs::remove(sw("trainer"));

    /* a quarantine path that is a symlink (or a file) stops the migration: nothing moved, nothing lost */
    fs::rename(q, root / "q-real");
    fs::create_directory(root / "elsewhere");
    fs::create_directory_symlink(root / "elsewhere", q);
    std::ofstream(sw("lk-state")) << "kept-in-place";
    g_log.clear();
    assert(fg_migrate_extras(root.c_str()) == -1 && logs == 6);
    assert(g_log.find(q.string() + " unavailable (errno ") != std::string::npos &&
           g_log.find("ps5-fg-lk-state") != std::string::npos);
    assert(text(sw("lk-state")) == "kept-in-place" && fs::is_empty(root / "elsewhere"));
    fs::remove(q);
    std::ofstream(q) << "a file";
    assert(fg_migrate_extras(root.c_str()) == -1 && text(sw("lk-state")) == "kept-in-place");
    fs::remove(q);
    fs::rename(root / "q-real", q);
    assert(fg_migrate_extras(root.c_str()) == 1 && text(rq("lk-state.1")) == "kept-in-place");

    /* a symlinked logs folder is skipped */
    fs::rename(logdir, root / "external");
    fs::create_directory_symlink(root / "external", logdir);
    std::ofstream(logdir / "ps5-look-thunk.txt") << 1;
    assert(fg_migrate_extras(root.c_str()) == -1);
    assert(fs::exists(logdir / "ps5-look-thunk.txt"));
    /* zero loss overall: every owner-review switch still in place */
    for (auto k : review) assert(text(sw(k)) == std::string("review:") + k);
    puts("slim preset and startup migration PASS");
}
