# City Evolution

**Build a settlement. Govern a city. Shape a regional economy.**

City Evolution is a free, open-source isometric city-building and economic
simulation. Start with a small village, develop connected neighborhoods,
manage trade and public services, and grow into a modern city. Choose how much
responsibility to delegate to your Mayor, or manage every decision yourself.

**[Download City Evolution](https://github.com/Levan7/city-evolution/releases)**
· **[Player wiki](https://github.com/Levan7/city-evolution/wiki)**
· [What's new](CHANGELOG.md)
· [Report an issue](https://github.com/Levan7/city-evolution/issues)

![City Evolution — waterfront city at sunset, main-menu artwork](data/images/evolution/city-menu.png)

## Build a city that works

A successful city is more than a collection of buildings. Food, water, labor,
power, freight, services and mobility all interact. Follow the supply chains,
balance your budget and make decisions that help your city develop.

- **Develop a living economy.** Grow farms, fisheries and forestry, process
  materials in specialized industries, and trade through ports. Manage
  warehouses, commodity stocks, supply routes, and technology.
- **Govern with the Mayor.** Build manually, delegate a district under a
  limited mandate, or enable full autonomy. Set taxes, oversee public funding,
  approve development plans, manage districts and follow elections.
- **Connect people and places.** Design road and freight networks and operate
  buses, passenger rail, underground metro and elevated metro. Route access,
  capacity, staffing, walking distance and fares affect the network.
- **Power and protect your neighborhoods.** Supply electricity through local
  generation and connected grids. Fund education, health care, police and fire
  services, and respond to pollution, illness and emergencies.
- **Grow from village to metropolis.** Train skilled workers, unlock industry
  and new architecture, improve land value, and develop leisure, tourism and
  high-technology businesses.
- **Experience a changing world.** Day and night, seasons, rain, winter snow,
  regional events, changing vehicle eras and animated city life bring the
  isometric world to life.

## Explore the game

![Preview 34 Hotfix 3 — actual winter rendering in a test settlement with snow-covered terrain and trees, roads, houses and farms](doc/screenshots/preview34-winter.jpg)

*Preview 34 Hotfix 3 · In-game winter rendering from an automated test settlement.*

Explore the **[illustrated building encyclopedia](https://github.com/Levan7/city-evolution/wiki/Illustrated-Building-Index)**,
covering all 96 build-menu entries, with each object's purpose, required inputs,
outputs, cost and technology unlock.

## Download and play

| Platform | How to start |
| --- | --- |
| **Windows (64-bit)** | Download the Windows ZIP from [Releases](https://github.com/Levan7/city-evolution/releases), extract the entire archive and open **City Evolution.exe**. |
| **Linux (x86-64)** | Download the Linux AppImage from [Releases](https://github.com/Levan7/city-evolution/releases), make it executable and launch it. |

**Current preview:** [Preview 34 Hotfix 3](https://github.com/Levan7/city-evolution/releases/tag/v0.34.3-preview).
This edition improves winter visuals, resolves snow-related animation
flickering, and improves Council advice and first-run configuration handling.
See the [changelog](CHANGELOG.md) for the full history.

City Evolution is under active development. Preview builds are intended for
testing; back up your saves before upgrading. The Linux package is built on
Ubuntu 24.04, so older distributions may require a source build.

## Learn to play

The [City Evolution Wiki](https://github.com/Levan7/city-evolution/wiki)
is the detailed player guide, with gameplay examples, reference tables and
troubleshooting.

| Guide | Topics |
| --- | --- |
| [Getting started](https://github.com/Levan7/city-evolution/wiki/Getting-Started) | Create a world, build your first settlement and learn the controls. |
| [Economy and budget](https://github.com/Levan7/city-evolution/wiki/Economy-and-Budget) | Resources, tax revenue, workforce and funding. |
| [Mayor and autonomy](https://github.com/Levan7/city-evolution/wiki/Mayor-and-Autonomy) | Work areas, spending limits and planning decisions. |
| [Transport and freight](https://github.com/Levan7/city-evolution/wiki/Transport-and-Freight) | Passenger networks, commodities and logistics. |
| [Building catalogue](https://github.com/Levan7/city-evolution/wiki/Illustrated-Building-Index) | Buildings, infrastructure and tools with illustrated entries. |
| [Troubleshooting & FAQ](https://github.com/Levan7/city-evolution/wiki/Troubleshooting-and-FAQ) | Diagnose shortages, missing connections and common issues. |

Press **F1** in-game for contextual Help.

## Development and contributions

Build from source using CMake and the [required dependencies](doc/DEPENDENCIES.md).
On Ubuntu 24.04, [the provided build script](contrib/build-ubuntu-2404.sh) builds
the SDL dependencies and game. With the required dependencies already installed:

```sh
cmake -S . -B build -DENABLE_NLS=OFF -DLINCITYNG_EVOLUTION_CHECKS=ON
cmake --build build --parallel
./build/bin/lincity-ng --app-data build/share/lincity-ng
```

Optional simulation tests are built under `build/tests/city-evolution`.
See [build options](doc/BUILD_OPTIONS.md), [contribution guidelines](CONTRIBUTING.md)
and the [Preview 18 audit](doc/AUDIT-Preview-18.md). To report a reproducible issue,
include your game version, operating system, steps to reproduce and, where
possible, a save or screenshot.

## Support City Evolution

If you enjoy the project, star the repository, share the game, report bugs or
contribute improvements. You can also support development on Ko-fi.

[![Support City Evolution on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/levan4kgaming)

## Credits and license

City Evolution is developed by **Levan** (Biscuit Maker Games). The project
originated from [LinCity-NG](https://github.com/lincity-ng/lincity-ng) and builds
on the original LinCity simulation. Many thanks to the original authors and
contributors whose open-source work made this project possible. See the
[upstream README and attribution](doc/UPSTREAM-README.md).

The source is distributed under the GNU General Public License; original
license notices are retained. See [COPYING.txt](COPYING.txt) for software
terms and [COPYING-data.txt](COPYING-data.txt),
[COPYING-fonts.txt](COPYING-fonts.txt) and [COPYING-dll.txt](COPYING-dll.txt)
for the applicable data, font and bundled-library notices.
