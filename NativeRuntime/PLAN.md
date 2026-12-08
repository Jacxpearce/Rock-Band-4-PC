# RB4 Native Runtime

Rock Band 4's own x86-64 code, run directly on Windows with a runtime written for this project. It does not use shadPS4: the loader, the linker and every PS4 system function here are this project's own code, written from the formats' and the APIs' public descriptions and from what the game is seen to do.

The shadPS4-based build (RB4Recomp, build 22) stays the playable one until this runtime catches up.

## How it works

1. **Loader** (`src/loader`): reads the player's eboot.bin and the game's .prx files (fake-signed SELF or plain ELF). It places them at fixed addresses from 0x40000000 and links them: 106,984 relocations, symbols bound between modules, and the system C library's functions bound to the game's own libc.prx. What is left are the 1,058 import slots the runtime fills.
2. **Host** (`src/host`, `RB4Native.exe`): maps that image into the process, points every import at the runtime's implementation, or at a stub that logs its first call and returns 0. It then starts libSceFios2 and libc and enters the game.
3. **The game's code runs unmodified.** No instruction in the six modules needs patching on Windows: there are no direct thread-pointer (fs:) reads and no AMD-only instructions. The only difference is the calling convention: the game uses System V, so the runtime is built with clang-cl and every function the game calls is `SYSV`.

`build.bat` builds it, `run.bat` runs it from the developer copy of the code (`_build\_dev_game_code_do_not_ship`) with /app0 = `RB4Recomp\assets`, and `iterate.bat` does both. The log is `build\RB4Native.log`. After 20 seconds (RB4NATIVE_TIMEOUT) it logs where the main thread is, the last calls into the runtime, and stops. On a crash it logs the fault, the registers, a rough call stack and the last calls.

## What the game needs (notes/runtime_surface.tsv)

744 PS4 functions from 52 system libraries:

| Group | Functions | How |
|---|---|---|
| Online and PSN (NpTus, NpMatching2, Http, Ssl, NpWebApi, NpScore, ...) | ~256 | "offline" answers |
| Operating system (libkernel, ScePosix, threads, memory, files, time) | ~250 | real implementations |
| Services (user, system settings, PlayGo, pad, save data, app content, ...) | ~130 | real or simple |
| Audio (AudioOut, Ajm decoder, AudioIn) | ~25 | real (WASAPI) |
| Video decode (Videodec2) | 9 | for Bink, if the game uses the hardware decoder |
| Graphics (GnmDriver 97, VideoOut 9) | 106 | **the big one**: the game builds GPU command buffers itself, so the runtime needs its own command processor and its own translator from the PS4's GCN shaders to PC shaders |

## Status, 7 December 2026

- Done: loader and linker; host; threads (pthread, mutexes, condition variables, rwlocks, keys, once, semaphores); time; errno; memory (flexible, direct, mmap); files (/app0 on the installed game, writable places under build\data); user, system service, PlayGo, app content, sysmodule, clock and pad (no controller connected yet).
- The game boots: libc starts, its main() runs, it maps about 5 GiB of direct memory, starts about 30 threads (Fios, FMOD, Bink, network polling, pad), loads FMOD, reads its files, looks for its profile save, sets up video output and the GPU, and sends audio.
- It then waits: the main thread blocks on the display and GPU side (VideoOut flips, the GPU's completion events, sceKernelWaitEqueue), which are stubs.

## Next

1. Event queues (sceKernelCreateEqueue / WaitEqueue) and VideoOut with a window, with flips completing at 60 Hz, so the main loop runs with no picture.
2. GnmDriver as a "null GPU": accept submissions and signal completion, so the game reaches its menus with no picture, with audio and input working.
3. AudioOut on WASAPI; the pad on XInput/SDL with the CRKD guitar mapping; save data.
4. The graphics: a PM4 command processor and a GCN to SPIR-V shader translator of this project's own, then the native-renderer plan (`..\NativeRenderer\PLAN.md`) on top.

Steps 1-3 are weeks of work. Step 4 is months.
