# Preview 38 Hotfix 3 — stability and rendering review

Base: the published v0.38.2-preview commit 1e39151742b5742be5aeb38e764678478c46bc15.

## Maximum zoom-out
The old diagonal scan visited the entire inverse-projected screen, even when
mostly outside the small playable map. With tiles about 4×2 pixels at minimum
zoom and a 1920×1080 viewport, the scan visits roughly half a million cells
per terrain pass (including blank tiles). The animation loop then invalidates
the cached map as often as 30 times per second. Blank texture draws, snow
layers, sprite modulation, lamps and actor rendering multiply the burden.

Hotfix 3 clips diagonal scans at distant zoom levels and uses a separate,
cached, natural-colored isometric raster when tiles are about eight pixels
wide or smaller. Each playable tile has its own diamond. The map texture is
reused across panning/weather animation, while changes to terrain, lighting,
snow, transit layers or city ownership update it. The whole-city view
intentionally simplifies sprites and hides individual street/emergency
actors at this scale; close zoom renders the full original artwork.
Districts, selection, surveys, analytical overlays and weather particles
remain available. No simulation data or saved camera coordinate changes.

## Audit decisions
- Accept the user's supplied ownership fix, calling the same isDead()
  predicate used by the daily destruction sweep. Live constructions remain
  MapTile-owned. Test close after bulldozing and replacing on the same tile,
  with and without advancing a game day.
- Fire station unlock: 1% (10,000 of 1,000,000 tech), with an exact boundary
  test. Existing stations and finite-fire/reconstruction rules remain.
- The previous source already removed the global release -w switch; the
  remaining -w was an include-what-you-use argument. Enable -Wall in normal
  builds and enforce return type, initialization and format diagnostics
  in strict builds. Legacy diagnostics remain visible instead of making
  every existing warning a release blocker.
- Add runtime handling to recoverable invalid action, message, save slot
  and statistics cases, plus guard pollution and stale base detach paths.
  Keep unrelated internal debug assertions; 27 assert(false) sites remain
  in the tree, including invariants in low-level code. Do not blindly
  remove assertions or claim a complete exception-safety rewrite.
- The audio script exits cleanly with no build, rejects explicitly invalid
  binaries and checks the compiled gain helper before decoding any assets.
- Add native packaged Linux smoke testing and an ownership regression
  with LeakSanitizer enabled on GitHub Actions.

## Local validation
All 22 non-audio integration programs built and passed using the real
simulation with existing inert display/audio adapters, ASan + UBSan.
The save robustness test was rerun after restoring its sparse checkout
fixture (passed). LeakSanitizer cannot inspect this executor, and vptr
instrumentation is disabled for the headless adapters. The supplied
auditor reports that the leak disappeared with the original patch; CI
must independently verify that with detect_leaks=1.

The six changed native UI translation units compiled using GCC in release
mode against SDL3 headers; no full native link/run was possible here.
Overview geometry, exact diagonal clipping, snow/water/road tint and
rasterized tile coverage passed ASan/UBSan for sizes through 400×400.
The audio mixer unit test, world-setup policy, crash logger, release label,
dependency integrity, protected menu and standalone audio check passed.
No production music, sound effects or art were modified.

Actual application FPS, the real AppImage screenshot suite and packaged
smoke test, Windows build/runtime, Fedora/Wayland and real audio output
require CI or a player machine. Do not claim a measured FPS improvement
until that test runs. Review the newly captured overview-150.png and
overview-400.png artifacts before publishing.
