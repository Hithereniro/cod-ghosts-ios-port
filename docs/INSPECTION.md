# Call of Duty: Ghosts iOS port — inspection + GhostLog build 6

Date: 2026-12-23. Target: Hamza's iPhone 11 Pro. Scope this round: read thoroughly, then
logging-only. No black-screen fix, no layout change, no performance/Metal change was made.

## 1. IPA first — BLOCKED, not yet readable (proven)

- Hamza's public Drive file: `CoD-Ghosts-v2.10.zip`, 10,236,888,142 bytes, ZIP magic `PK`
  verified by ranged request. Workspace before download: 12,211,288,033 bytes (limit 100 GB).
- Download state: 55 of 306 chunks of 32 MiB verified and written
  (1,845,493,760 bytes of real data; the file on disk is preallocated to full size with
  sparse holes, so its size alone is NOT completion). Chunk state:
  `CoD-Ghosts-v2.10.zip.chunks.json`.
- Blocker, proven repeatedly: Google Drive returns its "Quota exceeded / too many users
  have viewed or downloaded this file recently" HTML page (HTTP 200, text/html, 2,040 bytes)
  for full and most ranged requests after the first ~1.8 GB. Small ranges occasionally
  succeed, then quota returns. No SHA-256, no ZIP central directory/EOCD, and therefore no
  IPA extraction or reading was possible yet. Nothing was extracted; `original/` does not
  exist yet because extraction before verification would break Hamza's own rule.
- Therefore IPA facts (Payload/.app, Info.plist, executable, frameworks, provisioning,
  entitlements, bundle id, version, minimum OS, architectures, whether its overlay is
  PlayStation-labelled) are UNKNOWN until the download completes. The repo below is
  version 0.1.0 build 5 in source and Xbox-labelled, while Hamza's archive is "v2.10"
  and he described a PlayStation layout, so the IPA may not match this repo exactly.
  That mismatch must be checked first when the IPA is readable, before any build is
  installed over his existing setup.
- Resume: re-run the ranged downloader later (quota resets with time), verify all 306
  chunks, exact size, SHA-256, ZIP central directory (uncompressed size, file count,
  largest files, traversal/symlinks), check workspace+zip+uncompressed < 100 GB, extract
  pristine to `original/`, read the IPA first, then the data files. Hamza's game data
  stays private, out of any repo and out of any built IPA.

## 2. Repo read thoroughly (ibuhs/CODGhostsiOS, cloned locally, nothing pushed)

64 files, ~8,027 lines, 2 commits. Read in full: README, ios-app/main.mm,
game_overlay.mm, game_settings.mm, CMakeLists, Info.plist.in, renderer_options.h,
metal-driver/metal_driver.mm, build-ios.sh/build-mac.sh, manifest, disc-manifest,
stage.py, game_fixes.cpp, install_content.h. Inventoried/skimmmed by structure:
shader_store_seed/sharing, remoteio, imgui_overlay, shim headers, tools, runtime patches
(17, purposes tabled in README), mac-app.

What it is: Xbox 360 Ghosts campaign statically recompiled (ReXGlue 0.13.1, PowerPC ->
C++ -> native ARM64, ~32,000 functions, 100 generated files), Xenos GPU emulated and
translated straight to Metal by the XeniOS renderer packaged as
`librexgpu-xenos-metal.dylib`. No game code/assets in repo; needs Hamza's own disc
images (Game Disc ISO in Documents + Install Disc content package), generated code in
private `local/`, and his own signing. Bundle id `org.codghostsrecomp.ios`, display name
COD Ghosts, version 0.1.0 build 5, deployment target 18.0, landscape only,
UIFileSharingEnabled (Documents visible in Files app), increased-memory-limit
entitlement requested. Title ID 415608FC, default.xex 0.0.0.5 pinned by hash.

### Working / broken evidence (proven vs claimed vs unknown)

- Claimed by repo README (tested on "iPhone Duo", NOT Hamza's 11 Pro): boot/title/menus/
  first-run settings working; opening mission "Ghost Stories" played incl. space station;
  start of "Brave New World" on macOS; checkpoints/Resume Game work after quit; Install
  Disc content installs in 2.8 s; mean 59.6 FPS first 22 min, 34-60 FPS while new shaders
  build, worst shader pause 3.4 s; GPU 84-91% busy at 60 FPS in session 1.
- Known issues in README: Multiplayer/Squads exit the title (separate default_mp.xex);
  unrecorded shader compiles synchronously before first draw and pauses that frame;
  some 43.9-56.9 FPS windows unexplained (renderer command thread up to 87% of a core);
  past first rooms of mission 2 untested; generic touch layout, controller recommended.
- Hamza's phone (proven): he already has the game set up on his iPhone 11 Pro; he reports
  a black screen (exact moment not yet given/proven), a PlayStation control layout, and
  wants it faster/more native. Everything else about his build is unknown until the IPA
  and a GhostLog session are read. Nothing is claimed fixed.

### Black screen: moment UNPROVEN, hypotheses only

No screenshot/video/log from Hamza's phone yet, so no cause is claimed. Code facts that
GhostLog will now distinguish: (a) the Metal driver is linked
`-miphoneos-version-min=26.0` while the app deployment target is 18.0, and README says
the driver needs iOS 26 — on an older iOS the driver may fail to load and the app falls
back to Vulkan/MoltenVK, which README says is untested with this game; (b) the
"Preparing shaders" prebuild screen is black with a progress bar and on A13 could take
far longer than the 6.5 s first-launch figure from the much faster test phone, looking
like a black screen; (c) synchronous first-use shader compiles pause frames (black
flashes are what async mode caused; sync mode trades them for pauses); (d) guest screens
(menu/loading/cutscene/mission/respawn) are not exposed to the shell, so the pinpoint
signal is last milestone + frame/present counters + heartbeat, which GhostLog records.
No expensive pixel readback was added.

### Current control layout inventory (repo code, game_overlay.mm)

Xbox-style, not PlayStation: Move stick bottom-left, Look stick bottom-right
(106pt x scale, scale = clamp(height/380, 0.82, 1.13)); D-pad cross above Move stick;
ABXY diamond above Look stick (A green south, B red east, X blue west, Y yellow north);
LT/LB and RT/RB pill pairs inward of D-pad/ABXY; L3/R3 beside sticks; View/Menu
62x44 bottom-centre; buttons 46pt x scale (min 44), shoulders 54pt wide; Layout editor
(drag any control, saved to UserDefaults, Reset), Fit/Fill segmented control, gear
Settings, performance HUD (FPS/CPU/GPU/RAM/heat). Buttons fire on TouchDown, release on
up inside/outside/cancel; sticks track one finger each; empty overlay area passes touches
through (hitTest), but there is no free camera-drag area — look is right-stick only.
Physical controller hides touch controls. This is the inventory Hamza's later
phone-game layout change will be measured against; nothing was moved.

### Performance / native / Metal evidence

Already native ARM64 CPU (AOT, no JIT/emulation) and already direct Metal (no
Vulkan/MoltenVK in the normal path), so "translate all files to Metal" is mostly done in
this repo: Xenos shaders are translated to Metal at runtime, stored in
`<TITLE>.xsh` (XESH) + `<TITLE>.metal.xpso` (XEPS) stores, seeded from the bundle and
prebuilt behind "Preparing shaders" at launch before first draw
(`--metal_prebuild_stored_pipelines=true`); new shaders compile synchronously before
first draw by default, with an opt-in Background shader compilation switch (which
violates Hamza's no-background-compiling rule if enabled — default is off, and GhostLog
now logs backlog starts). Settings expose frame-rate limit, readback, texture
compatibility/filtering, command batching, display density, gamma target, render
resolution 1x/2x, FXAA — none were changed. Likely 11 Pro limits vs the test phone:
A13 GPU/CPU headroom (test phone already 84-91% GPU), thermal state, shader-compile
pauses, renderer command-thread load. Any later speed work must come from GhostLog
windows (avg/worst frame, over-50/100/250 counts, GPU busy %, compiles, thermal, RAM),
with no quality/resolution cut unless Hamza orders it.

### Build/install method and proven blocker on this machine

Established path (README): Apple Silicon Mac + Xcode + CMake + Ninja + Python; ReXGlue
0.13.1 macOS ARM64 SDK; MoltenVK 1.4.2 iOS; XeniOS checkout built for iOS (commit
0761cac); stage.py verifies Hamza's disc and stages default.xex; rexglue codegen;
patched ReXGlue runtime built for iOS; metal-driver/build-ios.sh (uses `xcrun --sdk
iphoneos`, /usr/bin/c++, -miphoneos-version-min=26.0); cmake ios-app; sign/sideload;
copy ISO + install package into Documents. Game data stays out of the IPA; the IPA
contains compiled game code and must stay private.

This machine is Linux x86_64 with no Xcode/xcrun/iPhoneOS SDK. Proven by running the
repo's own configure step: CMake fails with "iphoneos is not an iOS SDK" and no
CXX/OBJCXX compiler for iOS. Also missing locally: generated code (needs Hamza's
default.xex from the blocked zip), ReXGlue SDK, MoltenVK, XeniOS build, signing
identity. GitHub Actions was not used and must not be assumed (previous jobs refused
for billing/spending limit; no card/limit change). So no IPA was faked; the logging diff
is ready for the first real Mac build.

## 3. GhostLog system implemented (logging-only, build 6)

Work copy: `work/` (repo copy, .git removed). Complete diff: `ghostlog-build6.diff`
(771 lines). Changed/added files, and nothing else:

1. `ios-app/ghost_log.h` (new) — header-only, fail-safe logger.
2. `ios-app/main.mm` — init, device/bundle line, driver choice, milestones, frame timing.
3. `ios-app/game_overlay.mm` — controls, screen size, prebuild, heartbeat, warnings.
4. `metal-driver/metal_driver.mm` — Metal surface/presenter, present counter, perf window.
5. `ios-app/Info.plist.in` — CFBundleVersion 5 -> 6 only (bundle id unchanged, so it
   installs over the existing app without deleting data, once built/signed the same way).

Every verdict line: `GHOSTLOG PASS|FAIL|ARMED build=6 session=<unix>-<pid> t=<ms>
area=<...> last=<milestone> frames=<n> presents=<n> <detail>`, written with one
write() to `Documents/ghosts-logs/ghostlog-<session>.txt` and mirrored to stderr.
Retrieval: Files app -> On My iPhone -> COD Ghosts -> ghosts-logs (file sharing was
already enabled), or Finder file sharing. Bounded: 8 MB cap per session (FAIL lines
still written), last 10 session files kept, only our own logs rotated. If the file
cannot open, logging disables itself and behaviour is unchanged. No network, no new
permissions, no layout/quality/resolution/shader-timing change.

Coverage, as Hamza specified:
- Performance: 300-frame windows (avg/worst frame ms, over-50/100/250 counts) from the
  app loop; driver 300-guest-frame windows (guest FPS, longest frame, GPU busy %,
  compiles, thermal, shader backlog); 5 s heartbeat (FPS/CPU/GPU/RAM/thermal/size);
  drawable/overlay size+scale+safe area; memory warnings; thermal changes; shader
  store seeding lines with timing; prebuild start/finish; shader backlog start.
- Screen: launch, runtime-init, title-launch, guest-start, metal-attach-title,
  shader-prebuild, pause-settings open/close, background-return milestones (ARMED),
  first host frame and first presented frame (PASS), Metal layer drawable size,
  presenter exists/missing, overlay attach/size changes. Guest menu/loading/cutscene/
  mission/respawn names are not exposed to the shell; counters after guest-start are
  the pinpoint, stated in the log itself.
- Lag: hitch FAIL lines over 250 ms always, over 100 ms at most 1/second, over-50
  counted per window; each with timestamp, last milestone, frame/present counters;
  5 s heartbeat shows last alive point in a freeze.
- Black screens: ARMED at each milestone, PASS on first present, FAIL if no present
  for 10 s after a milestone, FAIL on missing Metal layer/presenter or no UIKit
  window; last milestone + counters on every line. No pixel readback.
- Crashes: SIGSEGV/SIGBUS/SIGABRT/SIGILL/SIGFPE/SIGTRAP handler using only
  async-signal-safe write/fsync, then re-raising the original signal; uncaught
  NSException handler; last-session marker updated at milestones/heartbeats/hitches;
  next launch logs PASS if previous session ended cleanly, FAIL with its last
  milestone/counters if it crashed/was killed (jetsam suspect); memory-warning FAIL
  lines with footprint.
- Controls: ARMED per button by name (A B X Y, D-pad arrows, LB RB LT RT L3 R3 View
  Menu) and per stick (Move/Look), PASS on first press/move, touch-gamepad
  connect/fail verdicts. No control behaviour changed.

Verification done: ghost_log.h compiled and run on this Linux machine with a test
harness (g++ -std=c++20 -Wall -Wextra): session file, ARMED/PASS/FAIL lines, hitch,
300-frame window, first present, clean-exit marker, and next-launch previous-session
PASS all produced exactly as designed. Diff reviewed line by line: logging calls and
the build-number bump only; original values/logic preserved. NOT verified: ObjC++
compilation against iOS SDK/ReXGlue/XeniOS headers, linking, signing, install-over,
and anything on Hamza's phone — all need the Mac build + his test. Nothing is claimed
fixed.

## 4. Exact next steps

1. Finish the zip download when Drive quota resets; verify chunks/size/SHA-256/central
   directory; extract pristine; read IPA first and compare bundle id/version/layout
   with this repo before building anything to install over his setup.
2. Build build 6 on an Apple Silicon Mac by the README path (or another Mac host Hamza
   approves), keeping game data and generated code private and out of the IPA/repo;
   sign the same way as his current install so it installs over the existing app.
3. Hamza tests on iPhone 11 Pro (numbered list in the delivery message), then sends
   the newest `ghosts-logs/ghostlog-*.txt`; black-screen moment, lag and performance
   are then read from evidence, one issue at a time.
