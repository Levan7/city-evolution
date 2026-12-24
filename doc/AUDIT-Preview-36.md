# Preview 36 release preparation

## Tested locally

The C++ simulation was rebuilt as a headless test suite using the project's headless adapters, its bundled fmt/libxml++ and an installed libxml2 runtime. All 17 non-audio integration programs passed with AddressSanitizer and UndefinedBehaviorSanitizer enabled (vptr checking disabled because the headless Mps adapter has no full GUI RTTI implementation; the executor cannot run LeakSanitizer's process inspection). No address/undefined-behavior findings occurred in this run. This is not a full GUI or leak audit.

| Integration test | Result |
| --- | --- |
| airport | PASS |
| autonomy | PASS |
| city-evolution | PASS |
| community | PASS |
| finance | PASS |
| flu | PASS |
| import-math | PASS |
| mayor | PASS |
| network | PASS |
| panel-capacity | PASS |
| Preview 35 | PASS |
| Preview 36 | PASS |
| river-industries | PASS |
| save-robustness | PASS |
| services | PASS |
| street-routes | PASS |
| transit | PASS |

The crash logger test passed. Changed simulation source and test files passed C++17 syntax compilation with format warnings treated as errors.

Static GUI/menu asset checks, release labels and dependency integrity checks passed. The actual GUI XSLT transformation was checked for the new credits, civic drawer and Budget pages, including referenced images and imports. The illustrated encyclopedia contains 101 tool rows. Six Ogg Vorbis tracks passed playlist and decoder checks. The three new ambient tracks are 48 kHz stereo, around −24 to −25 LUFS integrated, with true peaks under −4 dBFS.

## Native release checks

The local preparation environment lacks the SDL3 development toolchain and CMake, so it could not build the complete Linux game or Windows binary, run the graphical screenshot harness, or play the game audio. These are mandatory checks for release rather than assumed successes.

The existing GitHub Actions workflow also builds staging branch `preview36-validation`. Push that branch first to validate Linux, Windows cross-compilation, audio checks and real headless UI screenshots, including the new credits tabs, bank interest controls, court/bank drawer, and winter sprite layers. Inspect the produced native screenshots and log on failure; do not publish a release if CI is red.

The project remains a preview; balancing, long real gameplay sessions and Windows testing on a physical machine are ongoing.
