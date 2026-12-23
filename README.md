<div align="center">

# CODGhostsiOS

**Call of Duty: Ghosts for Xbox 360, recompiled to native ARM64 and rendered with Metal on an iPhone.**

![Platform](https://img.shields.io/badge/platform-iOS%2026-black)
![CPU](https://img.shields.io/badge/CPU-native%20ARM64-blue)
![Graphics](https://img.shields.io/badge/graphics-direct%20Metal-orange)
![Frame rate](https://img.shields.io/badge/iPhone%20Duo-up%20to%2060%20FPS-brightgreen)
![Status](https://img.shields.io/badge/status-experimental-yellow)

</div>

This is an experimental static recompilation of the campaign of the Xbox 360 release of Call of Duty: Ghosts, built with [ReXGlue](https://github.com/rexglue/rexglue-sdk). The game's PowerPC code is translated to C++ ahead of time and compiled for the phone, so no CPU is emulated at run time. Graphics go straight to Metal through the [XeniOS](https://github.com/xenios-jp/XeniOS) renderer. On an iPhone Duo the first 22 minutes of play averaged 59.6 FPS against the game's 60 FPS cap. Scenes played for the first time run slower while their shaders are built.

This repository holds only the build recipe, the iOS app shell, the Metal driver glue and the runtime patches. It contains no game code or assets. You need your own disc images and your own iOS signing.

## Contents

- [Status](#status)
- [How it works](#how-it-works)
- [What you need](#what-you-need)
- [Build](#build)
- [Install and run](#install-and-run)
- [Controls, HUD and settings](#controls-hud-and-settings)
- [Performance](#performance)
- [Technical notes](#technical-notes)
- [Repository layout](#repository-layout)
- [License](#license)

## Status

| Area | State |
| --- | --- |
| Boot, title screen, menus, first-run settings | Working on macOS and on an iPhone Duo |
| Campaign | The opening mission, "Ghost Stories", played on the iPhone Duo in two sessions, including its space station section and the return to the ground. The start of the second, "Brave New World", played on macOS |
| Saves | Checkpoints and **Resume Game** work, also after quitting the app |
| Multiplayer and Squads | Not supported: choosing Multiplayer ends the game, see [Known issues](#known-issues) |
| Install Disc content | Installed by the app in 2.8 s on the iPhone Duo, see [Install Disc](#install-disc) |
| Frame rate | Mean 59.6 FPS over the first 22 minutes of play on the iPhone Duo; 34–60 FPS in scenes whose shaders were being built; see [Performance](#performance) |
| Shaders | Compiled before first use, and every stored pipeline built behind a progress screen at launch, see [Shader compilation](#shader-compilation) |

### Known issues

- Multiplayer and Squads are a separate executable on the disc (`default_mp.xex`). The game asks the system to start it in place of the campaign, which the runtime cannot do, so the title exits.
- A shader the bundled store does not hold is compiled the first time it is drawn, which pauses that frame. Each one pauses only once on a device. The worst pause in the two sessions was 3.4 s. The store covers the opening mission and the first rooms of the second.
- 14 of the 109 windows in the second session ran at 43.9–56.9 FPS without any frame over 50 ms. In most of them the renderer's command thread was the busiest, at up to 87% of a core. The cause is not yet diagnosed.
- The GPU was 84–91% busy for long stretches of the first session at 60 FPS, so there is little headroom left there.
- Past the first rooms of the second mission, the campaign has not been tried.
- The touch layout is the generic one shared by these ports. A controller is the better choice.

## How it works

```mermaid
flowchart LR
    A[default.xex<br/>PowerPC] -->|ReXGlue codegen| B[100 C++ files]
    B -->|clang, ARM64| C[Native game code]
    C --> D[ReXGlue runtime<br/>kernel, XAM, files, audio, input]
    C --> E[Xenos GPU emulation]
    E -->|direct Metal driver| F[iPhone GPU]
```

| Layer | Approach |
| --- | --- |
| CPU | Recompiled ahead of time to native ARM64. Nothing is interpreted or JIT-compiled. |
| GPU | Emulated. Xbox 360 graphics commands and shaders are translated straight to Metal by the bundled driver. |
| System | Reimplemented. ReXGlue provides the Xbox kernel, XAM, file system, audio and input. |

### Direct Metal driver

The app renders straight to Metal, without Vulkan or MoltenVK, using the XeniOS renderer packaged as a ReXGlue graphics driver in [metal-driver](metal-driver). It is the driver from [RivalsiOS](https://github.com/ibuhs/RivalsiOS) and [CODMW3iOS](https://github.com/ibuhs/CODMW3iOS), with one addition: it can build every stored pipeline before the game starts. The driver needs iOS 26.

When the driver is bundled the app uses it. Without it, or with `CODGHOSTS_GPU=vulkan` in the environment, the app falls back to ReXGlue's Vulkan driver on MoltenVK. That path has not been tested with this game.

## What you need

- An Apple Silicon Mac with Xcode, CMake, Ninja and Python 3.9 or later
- The [ReXGlue 0.13.1](https://github.com/rexglue/rexglue-sdk/releases/tag/v0.13.1) macOS ARM64 SDK
- The [MoltenVK 1.4.2](https://github.com/KhronosGroup/MoltenVK/releases/expanded_assets/v1.4.2) iOS release, which the runtime links
- A [XeniOS](https://github.com/xenios-jp/XeniOS) checkout built for iOS, for the Metal driver
- Your own Call of Duty: Ghosts disc images, Game Disc and Install Disc, in the revision below
- An iOS development signing identity, or another way to sideload

### Verified disc revision

| Field | Value |
| --- | --- |
| Release | Call of Duty: Ghosts, two discs |
| Title ID | `415608FC` |
| Game Disc media ID | `3CC5A411` |
| Executable version | `0.0.0.5` |
| Executable used | `default.xex` (campaign) |
| Install Disc package | `8C7CB7BEC20F69AFB35D9D2461CD7C528BD1714141`, 2,099,101,696 bytes |

[disc-manifest.json](disc-manifest.json) pins the hash of the Game Disc's `default.xex`. `stage.py` refuses any other revision. [tools/extract_install_content.py](tools/extract_install_content.py) checks the size and hash of the package.

## Build

All commands run from the repository root. Everything generated lands in `local/`, which git ignores. Keep it private: it holds the original executable, the generated C++, the compiled game code and any recorded shaders.

### 1. Translate the game code

```sh
rexglue_sdk='/path/to/extracted/rexglue-sdk'
python3 stage.py '/path/to/COD Ghosts.iso'
cd local && "$rexglue_sdk/bin/rexglue" codegen codghosts_manifest.toml && cd ..
```

`stage.py` verifies the disc revision and the executable's hash, then stages it. Code generation writes 100 C++ files in about 4 seconds.

### 2. Build the iOS runtime

The released ReXGlue 0.13.1 libraries target macOS, so the runtime is built from source with the [runtime patches](runtime-patches) applied. Set `moltenvk_ios` to the full path of `static/MoltenVK.xcframework/ios-arm64/libMoltenVK.a` in the MoltenVK package.

```sh
git clone --branch v0.13.1 --recurse-submodules \
  https://github.com/rexglue/rexglue-sdk.git local/rexglue-source
for patch in runtime-patches/*.patch; do
  git -C local/rexglue-source apply "$PWD/$patch" || break
done
moltenvk_ios='/path/to/ios-arm64/libMoltenVK.a'
ios_sdk=$(xcrun --sdk iphoneos --show-sdk-path)
cmake -S local/rexglue-source -B local/rexglue-source/out/build/ios-arm64 -G Ninja \
  -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 \
  -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_MACOSX_BUNDLE=OFF \
  -DCMAKE_BUILD_TYPE=Release -DREXGLUE_BUILD_TESTS=OFF -DREXGLUE_ENABLE_TRACY=OFF \
  -DIconv_IS_BUILT_IN=OFF -DIconv_LIBRARY="$ios_sdk/usr/lib/libiconv.tbd" \
  -DREXGLUE_IOS_MOLTENVK_LIBRARY="$moltenvk_ios"
cmake --build local/rexglue-source/out/build/ios-arm64 --parallel 8 --target \
  rexapp rexxam rexxbdm rexfilesystem rexapu rexhid rexui rexgpu-xenos-vulkan \
  rexapu-sdl3 rexhid-sdl3 rexui-sdl3
```

The app expects the finished `.dylib` files in `local/rexglue-source/out/ios-arm64`.

### 3. Build the Metal driver

The driver compiles the XeniOS graphics sources unmodified against the stand-in headers in [metal-driver/shim](metal-driver/shim) and links XeniOS's own static libraries. Build XeniOS for iOS first, following its instructions, with Ninja in Release mode. This project was built against XeniOS commit `0761cac`.

```sh
XENIOS_SOURCE='/path/to/XeniOS' \
XENIOS_BUILD='/path/to/XeniOS/ios-release-build' \
REXGLUE_SDK="$rexglue_sdk" \
  metal-driver/build-ios.sh
```

The result is `local/xenios-gpu/ios/librexgpu-xenos-metal.dylib`.

### 4. Build the app

```sh
cmake -S ios-app -B local/build-ios -G Ninja \
  -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 \
  -DCMAKE_BUILD_TYPE=Release -DREXGLUE_RECOMP_OPTIMIZATION=O1 \
  -DREXGLUE_SDK="$rexglue_sdk" -DREXGLUE_IOS_SOURCE="$PWD/local/rexglue-source" \
  -DCODGHOSTS_METAL_DRIVER="$PWD/local/xenios-gpu/ios/librexgpu-xenos-metal.dylib"
cmake --build local/build-ios --parallel 8
```

**Shader store.** Any `*.xsh` and `*.xpso` files in `local/shader-store` are copied into the app, and the app adds them to its shader cache at launch, see [Shader compilation](#shader-compilation). The folder is optional. Its files hold the game's own shader code, so they stay private like the rest of `local/`.

### Windowed macOS build for testing

`stage.py` also copies [mac-app](mac-app), [game_fixes.cpp](game_fixes.cpp), [install_content.h](install_content.h) and [renderer_options.h](renderer_options.h) into `local/`, which makes `local/` a buildable source tree for the same translated code. It is the quickest way to check a change before touching a phone. For Metal on the Mac, build XeniOS for macOS, run `metal-driver/build-mac.sh` with the same variables as above, and copy `local/xenios-gpu/librexgpu-xenos-metal.dylib` next to the executable. The SDK's build step does not copy it.

```sh
cmake -S local -B local/build-mac -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DREXGLUE_RECOMP_OPTIMIZATION=O1 \
  -Drexglue_DIR="$rexglue_sdk/lib/cmake/rexglue"
cmake --build local/build-mac --parallel 10
local/build-mac/codghosts --app.root="$PWD/local/mac-run" \
  --title.game_root='/path/to/COD Ghosts.iso' \
  --gpu.driver=metal --apu.mute=true --ui.fullscreen=false \
  --hid.shared_pads=true --kernel.headless=true \
  --runtime.title_memory_mb=0
```

**Scripted gamepad.** With `CODGHOSTS_INPUT=/path/to/input.txt` in the environment, the macOS build attaches a virtual gamepad and plays that file whenever it appears, then deletes it: one command per line, such as `a 0.1`, `stick-up+a 0.2`, `hold rt` or `wait 2` ([mac-app/input_script.cpp](mac-app/input_script.cpp)). It drives the game without keyboard focus.

## Install and run

1. Sign `local/build-ios/codghosts.app` with your development identity, or sideload it. The bundle ID is `org.codghostsrecomp.ios`. The bundle contains compiled game code, so keep it with your private build outputs.
2. Copy the verified Game Disc image to `Documents/COD Ghosts.iso` inside the app's container.
3. Extract the content package from the Install Disc with `python3 tools/extract_install_content.py '/path/to/Install Disc.iso' <folder>` and copy the resulting `8C7CB7BEC20F69AFB35D9D2461CD7C528BD1714141` file to `Documents/` as well.
4. Launch **COD Ghosts** from the home screen. The first launch installs the package and deletes the copy, then builds the stored shaders behind a **Preparing shaders** screen.

On the first launch the brightness and margin screens accept **A** only after the slider has been moved. The opening film cannot be skipped the first time; later, hold **A**. Xbox Live features are not available.

**Icon.** To use your own icon, place an asset catalog with an `AppIcon.appiconset` at `local/AppIcon.xcassets` before configuring, or pass `-DCODGHOSTS_APP_ICON_ASSETS=/path/to/AppIcon.xcassets`.

**Memory.** The [entitlements file](ios-app/App.entitlements) requests the [Increased Memory Limit](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.developer.kernel.increased-memory-limit) entitlement. The test builds were signed with a wildcard development profile that does not grant it, and the game ran without it.

**System dialogs.** The app runs the runtime with `--kernel.headless=true`, so Xbox system dialogs (keyboard, message boxes) return their default answer instead of waiting on a window that touch and gamepad input cannot reach.

## Controls, HUD and settings

**Touch controls.** The landscape overlay provides two analog sticks, a D-pad, ABXY, both bumpers and triggers, stick clicks, View and Menu. Tap **Layout** to drag individual controls, then **Done** to play. Positions are saved, and **Reset** restores the default layout. A connected controller hides the touch controls.

**Fit and Fill.** The switch keeps the original aspect ratio (**Fit**) or stretches the image to the full display (**Fill**).

**Performance HUD.** The panel shows FPS, the app's CPU share, GPU use, memory footprint and the iOS [thermal state](https://developer.apple.com/documentation/foundation/processinfo/thermalstate-swift.enum). The gear button opens the settings panel, where the HUD can be turned off. The FPS figure covers half a second, so a single long frame shows as a brief drop to a few FPS.

**Recorded Shaders.** The settings panel shows how many shaders and pipelines the phone has recorded. **Share** sends a copy through the iOS share sheet (AirDrop, Messages, Mail, Files). **Import** takes store files someone else shared and adds what is new the next time the game starts, behind the **Preparing shaders** screen. Files recorded for another game or by another version of the app are refused.

**Background shader compilation.** This switch in the settings panel decides what happens to a shader the bundled store does not hold. Off, the default, compiles it before its first draw, which pauses that frame. On compiles it in the background, which can reduce pauses in new areas, though some draws still wait and effects can briefly be missing or look wrong. It takes effect after the game is fully closed and opened again. The stored shaders are built at launch either way.

## Performance

Measured on an iPhone Duo with the direct Metal driver. The driver writes one line to `Documents/logs` for every 300 frames the game presents, which is a 5-second window at 60 FPS, with the frame rate, the longest frame, the share of time the GPU was busy, the busiest threads and the phone's thermal state. The figures below come from those lines.

**First launch after a clean install, about 28 minutes** (title, menus, opening film, opening mission). The phone was at thermal state 1 for the first 7 minutes and at 2 after that. The app carried a store of 776 shaders and 730 pipelines recorded on macOS, which covered the start of the mission.

| Part | Windows | Frame rate | Longest frame | GPU busy |
| --- | --- | --- | --- | --- |
| Title, menus, opening film | 27 | 24 at 59.4–60.1 FPS, 3 at 56.2–57.9; mean 59.7 | 214 ms | 5–12% |
| First 22 minutes of play | 269 | 235 at 59.5 FPS or above, 29 at 55–59.4, 5 below; mean 59.6, minimum 39.7 | 500 ms | 20–91% |
| Last 3 minutes, new scenes | 28 | 5 at 59.5 FPS or above, 4 at 55–59.4, 19 below; mean 48.0, minimum 28.4 | 3,367 ms | 16–76% |

**Second launch, 10 minutes** (the space station section, then the return to the ground). Thermal state 2 throughout, 109 windows, mean 55.2 FPS: 36 at 59.5 FPS or above, 36 at 55–59.4 and 37 below, with a minimum of 34.2 and a longest frame of 1,450 ms.

The start of the space station section was played twice in that session. The first 95 seconds averaged 57.9 FPS with a minimum of 51.1 the first time, and 59.3 FPS with a minimum of 56.6 the second time, when its shaders had been recorded.

The two sessions recorded 679 shaders and 996 pipelines that the bundled store did not hold. They have since been added to it, with more from later runs on the phone and macOS, and it now holds 1,530 shaders and 1,819 pipelines.

**Launch.** On the first launch after a clean install, the app installed the Install Disc's package in 2.8 s, copied 776 shaders and 730 pipelines into its cache in 11 ms and built them in 6.5 s. The second launch built 1,265 pipelines in 233 ms.

**macOS.** On an Apple M5 Max: title and menus at 60.0 FPS with the GPU 2–3% busy, the opening forest at 59.8–60.0 FPS with the GPU 18–25% busy, and the street during the attack at 56.6–60.0 FPS, with frames of 50–243 ms while new shaders were built and checkpoints reloaded.

## Technical notes

### Recompilation

ReXGlue 0.13.1 generated 100 C++ files holding about 32,000 functions from the verified `default.xex`. The [manifest](codghosts_manifest.toml) maps the C runtime's `setjmp` (`0x826404E0`) and `longjmp` (`0x82643300`) so that ReXGlue emits real non-local jumps, which the game's script engine uses to recover from errors. Both were found before the first run by their register save and restore (`std r13,152(r3)`, `ld r13,152(r7)`).

The local [registration template](templates/codegen/register_cpp.inja) walks the existing function mapping table instead of emitting one call per function, which keeps that unit quick to compile.

### Jump tables

ReXGlue misread four table jumps. It reads the number of entries from the nearest comparison and turns any other index into a trap.

- **AI states.** `sub_822E6128` looks up the handler for an actor's state and jumps to it. The handlers are separate functions, but the jump was translated as a `switch` with four empty cases, so the game crashed at the start of the second mission, when the dog's AI first changed state. [game_fixes.cpp](game_fixes.cpp) replaces the function with the same steps ending in a call to the handler.
- **Decoder tables.** Three functions (`sub_82688660`, `sub_8268AF48`, `sub_8268C5C0`) have tables of 11 entries, of which only 8, 8 and 4 were translated. The [manifest](codghosts_manifest.toml) lists all of them.

The four were found by comparing each of the 183 generated switches with its bounds check.

### Texture pool moves

Tree bark and bushes in the opening mission showed small black rectangles, in different places on each launch. The game streams textures into a memory pool and closes gaps in it on the GPU: a vertex shader reads 64 bytes per point and exports them to the new address. When a texture slides down by less than its own size, source and destination overlap. The console's GPU runs the points in order, so each source is read before it is overwritten. Apple GPUs run them in parallel, and parts of the texture were lost.

[game_fixes.cpp](game_fixes.cpp) wraps the function that draws one move (`sub_82526858`) and draws an overlapping move in pieces no longer than the distance moved. Each piece is its own draw, and the driver already puts a barrier between draws that touch the same memory. On macOS the same tree seen from the same spot was clean afterwards, at the same frame rate.

### Install Disc

The second disc holds one content package with the loading film of every mission, the films shown on screens inside the missions, and one texture archive. The app installs it itself ([install_content.h](install_content.h)): when the package is in `Documents/` at launch, it is installed into the content store, replacing an earlier install, and the copy is deleted. A failed install leaves both in place.

### Memory

The game goes past the runtime's default 480 MiB title memory limit right after its first screen, which ends the title. The app removes the limit with `--runtime.title_memory_mb=0`.

### Shader compilation

XeniOS compiles new shaders on background threads by default and meanwhile skips the draw or draws without the pixel shader, which shows as black flashes or wrong colours the first time something appears. With the **Background shader compilation** switch off, as it is by default, the app sets `--async_shader_compilation=false` ([renderer_options.h](renderer_options.h)), so each new shader is compiled before its first draw instead.

The app also sets `--metal_prebuild_stored_pipelines=true`, an option of this project's [driver](metal-driver/metal_driver.mm). At launch the driver builds every pipeline in the stored cache on its compile threads before the game starts, and the app shows a **Preparing shaders** screen with a progress bar. Compilation then returns to the synchronous mode for anything new.

The stored cache grows as the game is played. [shader_store_seed.h](ios-app/shader_store_seed.h) adds the shaders and pipelines bundled in the app to the cache on each launch, keeping what the device recorded itself, and [tools/merge_shader_store.py](tools/merge_shader_store.py) merges recordings from several devices into one store. It takes folders or the files players send from **Recorded Shaders**, recognising each file by its header and the title ID its name starts with. Imports in the app are staged and added at the next launch, because the driver appends to the store files while the game runs. The driver records pipelines per graphics API, so recordings from Vulkan or Direct3D emulators cannot be used.

### Audio

The [iOS audio driver](ios-app/remoteio.mm) feeds a stereo RemoteIO device from a ring buffer kept about 32 ms full. A mixer thread at the user-interactive scheduling class asks ReXGlue for one 256-sample period every 5.33 ms, matching the Xbox audio frame interval, and makes up periods it missed after a late wake-up. The device callback only copies what is there.

### Runtime patches

| Patch | Purpose |
| --- | --- |
| [0001](runtime-patches/0001-darwin-vm-region.patch) | Memory region queries on Darwin |
| [0002](runtime-patches/0002-ios-runtime-build.patch) | Build the runtime libraries for iPhoneOS |
| [0003](runtime-patches/0003-ios-metal-presentation.patch) | Present through the UIKit window's Metal layer |
| [0004](runtime-patches/0004-ios-guest-memory.patch) | Guest memory backing on iOS |
| [0005](runtime-patches/0005-stream-large-disc-images.patch) | Read large disc images in chunks when a whole-file mapping fails |
| [0006](runtime-patches/0006-ios-gpu-timing.patch) | GPU timing for the HUD |
| [0007](runtime-patches/0007-sdl-display-pixel-density.patch) | Selectable output pixel density |
| [0008](runtime-patches/0008-integer-resolve-destinations.patch) | Correct integer-format render-target copies |
| [0009](runtime-patches/0009-readback-size-limit.patch) | `gpu.xenos.readback_resolve_max_kb` |
| [0010](runtime-patches/0010-idle-yield-sleep.patch) | Idle workers sleep instead of spinning |
| [0011](runtime-patches/0011-guest-memory-uploads-at-submission-start.patch) | `gpu.vulkan.upload_guest_memory_at_submission_start` |
| [0012](runtime-patches/0012-pause-gpu-while-inactive.patch) | Stop GPU work while the app is not active |
| [0013](runtime-patches/0013-resolve-to-texture.patch) | `gpu.xenos.resolve_to_texture` |
| [0014](runtime-patches/0014-no-placeholder-pipelines.patch) | No render-thread stalls for shader compilation |
| [0015](runtime-patches/0015-reset-gpu-ring-on-initialization.patch) | Reset both GPU ring positions when a ring is initialized again |
| [0016](runtime-patches/0016-memexport-readback-changed-words.patch) | Copy back only the words a shader export changed |
| [0017](runtime-patches/0017-stream-large-packages.patch) | Read large STFS packages in chunks when a whole-file mapping fails |

The patches are shared with the other ports they were written for. 0007 to 0016 affect the Vulkan fallback driver only.

## Repository layout

| Path | Contents |
| --- | --- |
| [stage.py](stage.py), [tools/](tools) | Disc verification and staging, Install Disc package extraction, shader store merging |
| [codghosts_manifest.toml](codghosts_manifest.toml), [disc-manifest.json](disc-manifest.json) | Recompilation manifest and pinned disc hash |
| [game_fixes.cpp](game_fixes.cpp), [install_content.h](install_content.h), [renderer_options.h](renderer_options.h) | AI state and texture pool hooks, Install Disc package install and renderer options, shared by both hosts |
| [templates/](templates) | Code generation template |
| [ios-cpu/](ios-cpu) | Build of the recompiled executable |
| [ios-app/](ios-app) | App shell: entry point, touch overlay, settings, audio driver, shader store seeding and sharing |
| [mac-app/](mac-app) | Windowed macOS host for testing, with the scripted gamepad |
| [metal-driver/](metal-driver) | Direct Metal graphics driver built on the XeniOS renderer |
| [runtime-patches/](runtime-patches) | Patches for the ReXGlue 0.13.1 runtime |
| [third-party/](third-party) | Upstream license notices |
| `local/` | Your private build outputs, ignored by git |

## License

The ReXGlue-derived patches and code generation template retain the [upstream license notice](third-party/ReXGlue-LICENSE). The Metal driver's stand-in headers mirror interfaces from XeniOS and Xenia, whose [license notice](third-party/XeniOS-LICENSE) is included.

Call of Duty and Call of Duty: Ghosts are the property of their respective owners. This project is not affiliated with or endorsed by them, ships none of their code or assets, and requires discs you own.
