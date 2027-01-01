# City Evolution

**Build a city. Shape its future.**

![City Evolution — a city by the water](data/images/evolution/city-menu.png)

City Evolution is an open-source city-building simulation developed by **Levan at Biscuit Maker Games**. Grow a small settlement into a modern city where industry, transportation, technology, public services and political decisions are connected.

[**Download City Evolution**](https://github.com/Levan7/city-evolution/releases) · [**Illustrated player wiki**](https://github.com/Levan7/city-evolution/wiki) · [Report an issue](https://github.com/Levan7/city-evolution/issues) · [Changelog](CHANGELOG.md)

[![Support City Evolution on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/levan4kgaming)

## Preview 41 Hotfix 2 — Workforce & Freight

- **City Hall → Resources / workforce:** see actual stocks of every commodity (including gold and oil), separated into transport, stores and other buildings, as well as housing and daily supply readiness.
- **Transport report → Goods and freight:** inspect clickable shortage locations, station labor and power, warehouse deliveries and route capacity. A warehouse or a road's inventory is not proof that consumers receive their supplies.
- Improved daily labor distribution through markets and modest immigration for supplied neighborhoods with jobs. Labor readiness measures consumers, not route stock.
- Less repeated map rendering on hills; preserve visible waterfall and transport animation. Night school artwork no longer alternates the playground frames. Press **Q** or **Esc** to return to the query tool. Steelworks are in Industry under Heavy industry.

## Preview 41 Hotfix 1 — Hills & Legends

- Market, warehouse and service coverage follows terrain during construction and inspection, including distant overview and flat planning views.
- Mayor areas, districts and City Park selections work across hills and cliffs; their boundaries follow slopes and invalid releases can be retried.

## Preview 41 — Hills & Legends

- In **New world**, cycle **Terrain** between Flat, Rolling hills, Mountainous, and Alpine highlands. The last setting preserves the dramatic mountains; hills and valleys remain available for development.
- Hover over clear land: **[** lowers, **]** raises, and **\** levels a 3×3 area to the centre tile. Earthworks cost $50 per changed tile-level. Farms and ordinary buildings automatically grade suitable clear slopes to a level foundation; water and occupied infrastructure are protected. Roads follow connected ramps rather than separate steps.
- Build **Cable car stations and cable lines** from Elevated (8% technology) to carry passengers across mountains and water. Fares, staffing, electricity and capacity are part of the transport report.
- Build a **Lake resort** beside water from Civic (12% technology); supply its daily inputs for service revenue and visitor demand. Connected roads already carry water to buildings.
- Build **Dracula’s Castle** from the Civic menu at 0% technology ($6,000 once, 5×5). The privately maintained estate has no city upkeep and attracts tourists year-round. Enable **Supernatural events** at world creation to generate a free castle on a suitable highland summit; rare midnight visitors are atmospheric events.
- Natural relief generates at most one sculpted side canyon on suitable maps of 100×100 and larger. A wide animated waterfall flows from an elevated lake into a lower pool; original rivers, lakes and the coast remain level for boats and port routes.
- Toggle the terrain view using the minimap's terrain button. Whole-city zoom retains raised terrain in the cached overview. Land and water height is preserved in saves; start a new Natural relief world to generate the new mountains.

## Preview 40 Hotfix 1 — Living Coasts & City Services

- Connected warehouses recover small parcels of goods from transport tiles and meet immediate customer needs before building reserves.
- Staffed markets deliver actual goods to linked homes, services and workplaces. Goods are conserved and receiving permissions still apply.
- The City Times separates active problems, historical news and monthly financial/population history. Click an affected building to highlight it; goods reports show the stock and daily need.
- Fishing boats stop to fish in rivers and at sea; coastal ports have inbound and outbound container ships, with small coastal birds. These visuals do not generate additional resources.
- Police stations can be financed on credit once the 0.5% technology requirement is reached.
- City Evolution now uses its own executable, desktop identity and save/configuration directories. Linux defaults to `~/.local/share/city-evolution/` and `~/.config/city-evolution.conf`; Windows portable releases store saves in `CityEvolutionData/`. New installations start fresh, without deleting older files.

## Preview 40 — Four Seasons & Tourism

- Follow advisor, property and newspaper links to a marked building footprint and its inspection report.
- Build a ski resort, golf course or concert hall in Civic. Staffed, supplied sites attract hotel guests and earn service revenue. Skiing peaks in winter and golf in summer on the simulation calendar.
- City Outlook starts in spring. The first four seasons last one hour of play each, then two hours each. Save your progress, select a fixed season or preview the cycle in Quick mode. Holiday snow takes priority from November 15 through January 15.
- Lower fresh sound effects settings by about 5%. Existing preferences and music stay unchanged.

## Preview 39 Hotfix 1 — Civic Balance & Inspection Audio

- Inspect any building or map object with audible feedback, including the Gothic and modern City Hall, Parliament, housing and newer industries. Existing music and effects balance stays unchanged.
- Police unlock at **0.5% technology**. Corruption has a three-month grace period once police are available, rather than penalizing a village before it can build a station.
- Demonstrations may be peaceful even in an early settlement. Unrest fires become possible at **1% technology**, when firefighters unlock. Unanswered fires still destroy and eventually rebuild the civic landmark; ordinary fires preserve its architecture.

## Preview 39 — Living Waters & Railway Eras

- Watch translucent waves wash towards the banks of rivers, lakes and oceans, with gentle surface ripples and expanding rain rings. At maximum zoom-out the cached overview remains lightweight.
- Build connected railway stations: early services use steam locomotives and coaches, while advancing technology brings later steam, diesel and electric trains. Steam and diesel leave animated exhaust, and historical steam services can survive into the modern era.
- Horses, carriages, cars and pedestrians choose new connected routes when they reach the end of their trip. New villages start with $100,000; empty worlds retain $200,000.
- Keep previous saves, soundtracks and the 1% fire station unlock. Expand regression coverage for route reversals, water, rail animation, HUD initialization and audio.

## Preview 38 Hotfix 3 — Stability & Performance

- Zoom out to a fast, cached city overview. Roads, buildings, water, forests, snow and district boundaries remain visible. Zoom back in for the full isometric artwork and animations.
- Fire stations unlock at **1% technology**. Fires still expire naturally without firefighters, and damaged civic landmarks rebuild.
- Fix deferred construction cleanup when exiting a city after bulldozing, improve error handling and expand native and sanitizer regression checks.
- Existing cities retain their terrain and saved buildings. The soundtracks, audio balance and full-detail building artwork are unchanged.

## Preview 38 Hotfix 2 — Construction & Civic Fixes

- Successful manual construction, transit placement, water placement and City Park construction now use a consistent construction sound, even when an object has no individual sound sample.
- Reduce sound-effect gain by 7% relative to Hotfix 1; leave music and saved slider values unchanged.
- Pan with the middle mouse button while selecting a City Park or district. The selected tool remains active.
- Replace recurring debt-crossing interruptions with a deduplicated City Times notice. Actual unaffordable purchases remain blocked and explained.
- Reduce Gothic home and Gothic City Hall sprite heights while preserving their tile footprints and night/snow rendering.
- Hotfix 2 originally unlocked fire stations at 0% technology (superseded by Hotfix 3’s 1% unlock). Ruined civic landmarks and ordinary fires burn out naturally without crews; civic rebuilding takes 30 game days and preserves the historical modernization rules.

## Preview 38 Hotfix 1 — Audio & Terrain Balance

- Restore ordinary effects to 90% of their pre-Preview 38 gain at the same SoundFX setting, and raise music by 10% over Preview 38. Preserve individual volume preferences and the audio recordings. Smooth peak protection helps prevent overload during overlapping sounds.
- Remove scattered tiny surface-water spots from newly generated terrain while preserving underground water and major waterways.
- Use a smaller coast on 150×150 maps and expand coastline gradually with map size. Keep rivers narrower on medium maps, leaving more contiguous construction land.
- Existing city saves retain their terrain; unwanted water tiles can be cleared manually with the bulldozer. The barren sandbox remains unchanged.

## What's new in Preview 38 — City Voices & Midnight Skies

- Visit **City Hall → Advisors**. Each of the nine departments opens with a headline, a personal note about your city and a suggestion for what to do next. The detailed figures, affected buildings and **Go to** links follow.
- Christmas trees and holiday snowfall run from **November 15 through January 15** on your computer's calendar. Your usual weather settings return on January 16.
- Keep your city open as December 31 turns into January 1 at local midnight. Watch a 24-second fireworks show over your streets, with a burst of color at the finale.
- Listen to **River Windows**, **The Last Tram** and **Gardens Above the City**. The Default soundtrack now has six original tracks totaling 15 minutes. Classic remains available in Settings.
- **Balanced audio mix.** The music is clearer at ordinary listening volumes, with gentler building sounds, interface clicks, bells and weather ambience. Music and SoundFX still have separate controls, and both soundtracks retain their original recordings.

## Also in Preview 37

- Open **City Hall → Advisors** for nine departmental reports. Follow a shortage to a particular building or look up its inputs, outputs and cost. Elections can bring new faces to the council.
- Choose from ten five-year plans. Approval lets the mayor build in your selected area. Check the plan for progress and the Mayor tab for any obstacles.
- Watch ambulances and medical carriages travel from health centres and regional hospitals to sick households.
- Choose **Default** or **Classic** music in Settings.

## Game systems

City Evolution is designed around connected, measurable city systems. The following overview covers the cumulative features through Preview 40.

| Area | Changes |
| --- | --- |
| World creation | Six map sizes from 50 × 50 to 400 × 400, with starter villages, empty natural landscapes, optional tree removal, and barren flatland. Classic scenarios retain their own maps. |
| City government | City Hall brings together approval, elections, advisors, city news, districts, workforce and development plans. Name districts and give them a purpose such as farming, industry, trade, education or technology. Ten plan focuses cover housing, public services, industrial supply chains and financial recovery. |
| Mayor and finances | Choose limited or full mayor autonomy and let the mayor work within a selected area or across the city. Control construction permissions, pace and spending, and review its decisions. Income, goods and coal taxes and export proceeds post monthly, with annual totals retained. Preview monthly income tax before changing it, set a tax ceiling, propose a higher legal limit at elections, and automate income tax and service funding independently. Financial advice separates operating costs from construction and flags deficits, low reserves and debt. |
| Law, order and finance | Historical City Hall preservation, protests, locally effective police patrols, theft and investigations, corruption scandals, courts and municipal lending. Financial results and citizen wellbeing respond to service and interest-rate choices. |
| People and jobs | The expanded workforce tracks education, skills and retirement. Schools and universities train workers, specialized industries depend on qualified staff, and access to homes, jobs and supplies influences settlement. Advisors distinguish unemployment, housing shortages and supply problems. |
| Passenger transport | Build bus stops and terminals, passenger rail, underground metro and elevated metro. Walking coverage, staffing, connections, transfers, capacity and adjustable fares determine service. Bus terminals have a larger catchment than ordinary stops. Direct routes carry labor to jobs and groceries to homes. Follow routes in the transport report, inspect stop coverage on the map, and jump to crowded stops from City Advisors. |
| Freight and trade | Warehouses buffer and ship goods along connected road, track and rail corridors. They can bridge rail and road, supply industry directly or feed local markets. Markets reach 14 tiles. Warehouses serve nearby buildings and relay surplus to other connected warehouses. The larger distribution center holds four times as much stock. Market controls distinguish local receiving and supplying from port imports and exports. Warehouses prioritize local buyers before sending surplus to ports. Selected infrastructure can be built when city cash is negative. |
| Power and buildings | Roads and tracks carry local low-voltage power from staffed generation or substations to occupied homes, with distance losses and supply warnings. City Parks can be drawn at different sizes to reduce nearby pollution. New building choices include a church, warehouses, cafés, food halls, technology campuses, police stations, three apartment towers, three office towers, a football stadium, computer and car factories, and a nuclear power station. |
| Public services and health | Set education, healthcare, fire and police funding in 5% steps from 0% to 200%. Fire engines, ambulances and police crews route to actual incidents. Pollution illness and optional seasonal flu affect households, with recovery and temporary immunity in the flu simulation. The game also includes a rare hidden event. |
| Art, animation and sound | New and revised buildings, thumbnails and illustrated Help, more varied housing and stock details, animated pedestrians and route-following traffic. Horses and carriages give way to motor vehicles as technology advances. Buildings retain their production and construction stages. Day and night lighting, weather, street lamps, storm ambience and a church bell add visible and audible changes. |
| Interface and desktop support | Reworked main menu, construction drawers, speed controls, city management windows and minimap. Management windows pause the simulation. Name manual saves or recover the latest autosave, taken every 30 minutes of active play. The minimap supports scroll zoom and click navigation, with improved overlays and statistics. The portable Windows launcher and Linux AppImage bundle the game runtime. The Linux build supports Wayland and X11, automatic UI scaling and desktop audio fallback. A background loader prepares sound effects and map sprites for a faster startup. |

Full release history is in [CHANGELOG.md](CHANGELOG.md). Press **F1** in the
game for illustrated Help.

## Play

Download a package from Releases. On Windows, extract the whole ZIP and open
**City Evolution.exe**. On Linux, make the AppImage executable and launch it.
Preview builds are for testing. Back up saves before trying a new version.

## Build from source

Build with CMake and the [required dependencies](doc/DEPENDENCIES.md). On Ubuntu
24.04, [the build script](contrib/build-ubuntu-2404.sh) builds the SDL dependencies
and game. With SDL already installed:

```sh
cmake -S . -B build -DENABLE_NLS=OFF -DLINCITYNG_EVOLUTION_CHECKS=ON
cmake --build build --parallel
./build/bin/city-evolution --app-data build/share/city-evolution
```

The optional simulation checks are built under `build/tests/city-evolution`.
Run the Python checks in `tests/` individually. See the
[build options](doc/BUILD_OPTIONS.md) and
[Preview 36 release preparation](doc/AUDIT-Preview-36.md) for verification details and limitations.

## Project history and licensing

City Evolution is developed by Levan at Biscuit Maker Games, building on the original LinCity-NG C++ source and assets. Thanks to the original contributors who made this foundation possible.

The project remains open-source under GPL-2.0-or-later. Existing source copyright notices and asset licenses are preserved. See the [original acknowledgments](data/gui/upstreamcredits.xml), [upstream README](doc/UPSTREAM-README.md), and the `COPYING*.txt` files for licensing details. The in-game About menu separates City Evolution's development credits from the original project acknowledgments.

## Soundtrack

Choose **Settings → Soundtrack** to switch between the original ambient score created for City Evolution with OpenAI Sound and the remastered classic LinCity-NG tracks. The volume and track controls work with both playlists.
