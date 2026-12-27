# K BYOF frame recorder and RADV replay

Experimental, 2026-12-21. Isolated from the default ELF. No menu, console deployment or change to the E loader.

## What ran

- `native/m3b3/fsr4/helixsr_k_byof.inc` loads HXPS5K01 through f4_stream, verifies each part before use, uploads table slices, and compiles 33 stages one by one. The non-host path sets the existing shader_cache scope around the backend compile call. Cache setup, crash marker and teardown belong to the caller. Use a fresh pending backend per attempt and destroy it on any error. Checksums detect accidental damage. Supply only trusted local shaders.
- The worker retains 10,304 bytes of model state and needs a 4,852-byte frame object. Its largest file part was 3,619,700 bytes, including the span headers. The host adapter also stages a copy for a single upload. The model itself is never embedded.
- Exposure refreshes on even feature frames. Its current and previous images have fixed roles, with a final copy to the previous image. The two other persistent image pairs swap each frame. A reset points both exposure reads to the current image and restarts the 8-phase network cycle. Motion inputs are low resolution, HDR with inverted depth. The generated jitter and grids reproduce the recorded synthetic sequence.
- `native/m3b3/fsr4/hxk_record.h` dispatches the prepared Vulkan slots using 96-byte pushes and two arena windows. Input writes role 5. ENC4, DEC5 and DEC4 repeatedly read and write temporaries in roles 3, 10 and 12. Sharing a role does not prove that byte ranges are independent. We retained their serial execution. The narrow experiment uses compute dependencies for produced buffer regions and the exposure image, and an execution dependency before the final exposure copy (write after read). The caller still synchronizes external transfers and next-frame history. This is a conservative resource scope experiment, not a proof of the minimum number of barriers.
- The checked-in ps5vk driver ignores CmdPipelineBarrier2 in `driver/ps5vk_draw.c`. Its end-of-dispatch synchronization lives in `driver/ps5vk_compute.c`, including cache visibility. Leave it enabled. RADV results do not establish a PS5 speedup.

## Results on BC250

At 1280x720 to 2560x1440, both the base bundle and the Wave32-tagged bundle (SHA-256 prefix a291564175ab) matched all 480 reference output CRC32Cs with each combination of subgroup 32 or 64 and global or scoped barriers. Eight runs in total. The extracted text file containing scene, frame and CRC had SHA-256 prefix 1f73267a0ad6 in every run. This checks final output by checksum, not byte equality of intermediate tensors. The replay forces subgroup size independently of the PSBC generator tag. GPU timings varied substantially between runs, including medians from 5.15 to 9.83 ms at subgroup 64. No controlled timing or promotion result.

Host ASan/UBSan tests passed for both files with g++ and clang++-22. They cover extent and budget rejection, a compile failure on the last stage, template patching, parity and resets.

## Reproduction

Run the sanitizer script from the project root. For the Vulkan replay use a fresh private work directory, the same scene.h as the reference capture, Vulkan headers in INC, and absolute paths to MODEL and REFERENCE. The adapter reuses the upstream replay fixture for allocation, reflection, descriptors, traffic and capture. It reads all 33 shaders, weights and rule tables directly from MODEL and needs no other network files.

```sh
bash native/m3b3/fsr4/tests/run_hxk_runtime_test.sh "$MODEL"
SRC="$PWD"
cd "$WORK"
python3 "$SRC/tools/helixsr/k_runtime_replay.py" "$SRC/tools/helixsr/k_frame.cpp" > runtime.cpp
g++ -std=c++17 -O2 -msse4.2 -ffp-contract=off -I"$INC" -I"$SRC/native/m3b3/fsr4" runtime.cpp -o runtime /usr/lib64/libvulkan.so.1 -lpthread
set -e
for wave in 32 64; do
  for mode in global narrow; do
    unset K_NARROW
    if [ "$mode" = narrow ]; then export K_NARROW=1; fi
    ./runtime 480 "$wave" "$MODEL" > "$mode-$wave.txt"
    cut -d' ' -f1-3 "$mode-$wave.txt" > "$mode-$wave.crc"
    cmp "$REFERENCE" "$mode-$wave.crc"
  done
done
```

## Device allocation and rollback

The adapter now uses hxk_resources.h for its three internal buffers and seven images. It queries device limits, memory requirements and compatible device-local memory types. Each resource receives a separate allocation bound at offset zero. Pass the remaining budget after accounting for external costs. The allocator checks every charge before allocating, releases partial resources on failure and rejects reuse until release. Retire all users before release. The replay submits synchronously.

On the RX 7800 XT, tests/hxk_resources_test.cpp allocated 280381184 bytes with the usual flags and 281134848 with color-attachment capability on the five large internal images. Both paths rejected a budget one byte short, succeeded at the exact budget and tolerated a second release. On BC250 the same allocator requested 280381184 and 281118464 bytes. Both BC250 runs used the base package, subgroup 32, narrow barriers and matched all 480 reference CRCs, including resets. Set K_COLOR_ATTACHMENT=1 for the second run and leave it unset for the first. The usage flag does not prove a particular memory layout on RADV. None of these byte counts measures the console allocation.

## Console gate still open

The 1440p K path requires an extent of at least 5120 for image 84/85. The preflight accepts this layout only. Internal data alone needs 276,448,520 bytes (263.64 MiB), including the 80,946,432-byte arena, two 8,294,400-byte reduction buffers, RG16F exposure pair and 5120x2880 pair, RGBA16F 2560x1440 history pair and 640x384 temporary. The remaining 56.36 MiB under a 320 MiB budget must cover actual alignment, allocations, descriptors, pipeline code and concurrent resources. Do not assume it fits. The host allocates the external color, depth, motion and final output separately.

Missing before a live test are the PS5 integration (reserve accounting, pipeline/descriptor ownership, teardown and ring fences), game motion and depth validation, device-limit check against the actual driver, cache cold/warm validation, module size gate, offline console CRC replay and menu wiring. Keep the default build untouched until these pass.

## Target compilation only

WSL command `bash tools/helixsr/check_k_target.sh` produced a target object using the existing SDK. It instantiates the BYOF reader, shader cache path, Vulkan allocation and command recording. Compilation succeeded with 9480 bytes text and 65712 bytes BSS in a separate translation unit. This includes the stream scratch and cache globals that can be shared in a single translation unit. Do not subtract this object size directly from the module margin. The compile fixture intentionally leaves the pipeline and upload callbacks undefined. It cannot run by itself.

The checked driver source discards the dependencies passed to ps5vk_CmdPipelineBarrier2 in driver/ps5vk_draw.c. The normal dispatch path in driver/ps5vk_compute.c inserts its own synchronization unless compute_barrier_off is set. The resource-scoped RADV experiment does not establish a console speedup. Keep the dispatch synchronization enabled pending target validation.

## Push constants and set 0 binding 32

ps5vk reserves set 0 binding 32 (PSBC_GALLIUM_UBO_BINDING_BASE) for the push block's descriptor in every pipeline whose layout has a push range (driver/ps5vk_draw.c). A shader that also has its own resource at 32 loses that resource without an error.

Stages 0 to 4 of the K package declare a push block they never read and have their main input at 32. The runtime used to give a push range to every shader that declared one, so on the console the reduction, both exposure images and the input stage's previous exposure were wrong. That was the cause of the blocks and halos (2026-12-21). The network stages 5 to 32 read their push constants and have nothing at 32.

hxk_f4_reflect_spv now sets has_push only when a function reads the block, and refuses a shader that reads it and also uses binding 32. tests/hxk_f4_reflect_test.cpp checks this for all 33 stages. The machine code did not change; only the layouts did. RADV cannot show this defect.

To inspect a live run, put a file at /data/ps5-fg-hxk-dump. The module holds the chain until the GPU is done, writes the UBOs, arena, reduction buffers and seven images to /data/ps5-framegen-logs/hxk-dump.bin (about 200 MB at 1440p) and removes the switch. With /data/ps5-fg-hxk-tiled on, images 82..86 are raw 64 KiB tiles and their sections are named t82..t86. The dump is derived from the network: keep it local. A healthy one has reduced[0] equal to the sum of the 450 values in sums, and image 81 equal to image 80.
