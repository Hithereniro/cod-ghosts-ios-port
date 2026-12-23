# Origin and private-work note

This is Hamza's private working copy for the Call of Duty: Ghosts iOS
log-system build (GhostLog build 6), targeted at his iPhone 11 Pro.

- Source origin: `ibuhs/CODGhostsiOS` on GitHub, as supplied by Hamza.
  Whether that repository exactly matches the v2.10 game already set up
  on Hamza's phone is **unproven**: the source is version 0.1.0 build 5
  with an Xbox-labelled overlay, while Hamza's archive is "v2.10" and he
  described a PlayStation layout. The IPA in his archive still has to be
  read and compared before any build is installed over his setup.
- Changes in this copy are logging-only: `ios-app/ghost_log.h`, logging
  hooks in `ios-app/main.mm`, `ios-app/game_overlay.mm` and
  `metal-driver/metal_driver.mm`, and `CFBundleVersion` 5 to 6 in
  `ios-app/Info.plist.in` (bundle identifier unchanged). The complete
  diff is in `docs/ghostlog-build6.diff`; the inspection report is in
  `docs/INSPECTION.md`.
- This repository must never contain Hamza's game data: no disc images,
  `default.xex`, generated code from his data, IPA/app bundles, saves,
  recorded shader stores, signing certificates/profiles, or secrets.
  Those stay in the ignored `local/` tree on his own machine. See
  `.gitignore`.
- Upstream license notices are kept in `third-party/`.
