<p align="center"><picture><source media="(max-width: 600px) and (prefers-color-scheme: dark)" srcset="docs/page/hero-m-dark.svg"><source media="(max-width: 600px) and (prefers-color-scheme: light)" srcset="docs/page/hero-m-light.svg"><source media="(prefers-color-scheme: dark)" srcset="docs/page/hero-dark.svg"><img src="docs/page/hero-light.svg" width="816" alt="Enhanced Pinball X. Your Visual Pinball X tables, smooth on small graphics chips."></picture></p>
<p align="center"><a href="https://github.com/itsbeko/enhanced-pinball-x/releases/download/v1.0.0/EnhancedPinballX-1.0-windows-x64.zip"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/windows-dark.svg"><img src="docs/page/windows-light.svg" width="408" alt="Download for Windows, 10 or 11, 64-bit"></picture></a><a href="https://github.com/itsbeko/enhanced-pinball-x/releases/download/v1.0.0/EnhancedPinballX-1.0-linux-x64.tar.gz"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/linux-dark.svg"><img src="docs/page/linux-light.svg" width="408" alt="Download for Linux, 64-bit, glibc 2.38 or newer"></picture></a></p>
<p align="center"><a href="#how-it-works"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/nav-how-dark.svg"><img src="docs/page/nav-how-light.svg" width="138" alt="How it works"></picture></a><a href="#benchmark"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/nav-bench-dark.svg"><img src="docs/page/nav-bench-light.svg" width="138" alt="Benchmark"></picture></a><a href="#play"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/nav-play-dark.svg"><img src="docs/page/nav-play-light.svg" width="138" alt="Play"></picture></a><a href="#known-limits"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/nav-limits-dark.svg"><img src="docs/page/nav-limits-light.svg" width="138" alt="Known limits"></picture></a><a href="#build"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/nav-build-dark.svg"><img src="docs/page/nav-build-light.svg" width="138" alt="Build"></picture></a><a href="CONTRIBUTING.md"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/nav-contribute-dark.svg"><img src="docs/page/nav-contribute-light.svg" width="138" alt="Contribute"></picture></a></p>
<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/demo-dark.webp"><img src="docs/page/demo-light.webp" width="816" alt="A game on the Visual Pinball example table. On the left, the whole table. On the right, only the small squares around the ball, the flippers and the lamps that change from one image to the next."></picture></p>
<p align="center"><sub>A real game in EPX, on the example table that comes with Visual Pinball X.<br>On the right, only the squares that changed since the last image are lit: about 1.6% of the screen on average here.</sub></p>

<a name="how-it-works"></a>

<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/t-how-it-works-dark.svg"><img src="docs/page/t-how-it-works-light.svg" width="560" alt="How it works. A pinball table hardly moves. So why draw it all again?"></picture></p>

<p align="center">Only the ball, two flippers and a few lamps change. Visual Pinball X still builds a full new picture for every image.<br><b>EPX draws again only the parts that change.</b> ROMs, score displays (DMD) and backglasses work as they do in Visual Pinball.</p>

<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/card-less-dark.svg"><img src="docs/page/card-less-light.svg" width="272" alt="Less to draw. The screen is cut into 64 × 64 cells. EPX works out which ones a ball, a flipper or a lamp can touch, and leaves the others alone. When nothing changes, nothing is drawn."></picture><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/card-modes-dark.svg"><img src="docs/page/card-modes-light.svg" width="272" alt="Two picture modes. Exact aims for the same picture as Visual Pinball X. Performance is for small chips: shorter lamp fades, simpler clear plastics, lighter colours, a resolution chosen for each table."></picture><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/card-ready-dark.svg"><img src="docs/page/card-ready-light.svg" width="272" alt="Ready before the first ball. What the graphics driver has to compile is compiled behind the loading screen, not in the middle of your game."></picture></p>

<a name="benchmark"></a>

<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/t-benchmark-dark.svg"><img src="docs/page/t-benchmark-light.svg" width="560" alt="Benchmark. Same machine, same tables, same keys."></picture></p>
<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/stat-exact-dark.svg"><img src="docs/page/stat-exact-light.svg" width="272" alt="5.6× the frames of Visual Pinball X, in exact mode"></picture><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/stat-perf-dark.svg"><img src="docs/page/stat-perf-light.svg" width="272" alt="7.0× the frames of Visual Pinball X, in performance mode"></picture><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/stat-60-dark.svg"><img src="docs/page/stat-60-light.svg" width="272" alt="10 of 10 tables above 60 fps on average. Visual Pinball X: 0 of 10."></picture></p>
<p align="center"><picture><source media="(max-width: 600px) and (prefers-color-scheme: dark)" srcset="docs/page/bench-fps-m-dark.svg"><source media="(max-width: 600px) and (prefers-color-scheme: light)" srcset="docs/page/bench-fps-m-light.svg"><source media="(prefers-color-scheme: dark)" srcset="docs/page/bench-fps-dark.svg"><img src="docs/page/bench-fps-light.svg" width="816" alt="Bar chart: average frames per second of each table with Visual Pinball X, EPX exact and EPX performance. The figures are in the table below."></picture></p>
<p align="center"><picture><source media="(max-width: 600px) and (prefers-color-scheme: dark)" srcset="docs/page/bench-p99-m-dark.svg"><source media="(max-width: 600px) and (prefers-color-scheme: light)" srcset="docs/page/bench-p99-m-light.svg"><source media="(prefers-color-scheme: dark)" srcset="docs/page/bench-p99-dark.svg"><img src="docs/page/bench-p99-light.svg" width="816" alt="Bar chart: length of the slowest 1% of frames for each table, in milliseconds. The figures are in the table below."></picture></p>
<p align="center"><b>What is not perfect yet:</b> even in performance mode, the slowest frames of White Water, Funhouse, Dr. Dude and Scared Stiff do not hold 60 fps. On AC/DC, the slow frames of EPX in exact mode are longer than those of Visual Pinball X.</p>

<details>
<summary><b>All the figures</b></summary>
<br>

| Table | VPX | EPX exact | EPX performance | VPX P99 | EPX exact P99 | EPX performance P99 |
|---|--:|--:|--:|--:|--:|--:|
| White Water | 26 fps | 89 fps | 198 fps | 41.1 ms | 26.9 ms | 17.3 ms |
| Funhouse | 27 fps | 169 fps | 167 fps | 43.4 ms | 27.8 ms | 24.1 ms |
| The Addams Family | 28 fps | 332 fps | 329 fps | 40.3 ms | 11.0 ms | 13.7 ms |
| Creature from the Black Lagoon | 29 fps | 170 fps | 253 fps | 36.9 ms | 20.1 ms | 13.7 ms |
| Medieval Madness | 30 fps | 269 fps | 261 fps | 35.2 ms | 8.2 ms | 14.7 ms |
| Dr. Dude and His Excellent Ray | 31 fps | 145 fps | 162 fps | 38.3 ms | 26.6 ms | 19.9 ms |
| Scared Stiff | 33 fps | 181 fps | 227 fps | 39.3 ms | 30.4 ms | 20.1 ms |
| AC/DC | 36 fps | 121 fps | 180 fps | 29.3 ms | 34.6 ms | 14.5 ms |
| Twilight Zone | 42 fps | 276 fps | 297 fps | 24.9 ms | 8.1 ms | 6.8 ms |
| Attack from Mars | 49 fps | 204 fps | 238 fps | 21.5 ms | 9.3 ms | 8.4 ms |

P99: 99% of the frames took less time than this. Every run is in [benchmark/runs.csv](benchmark/runs.csv).

</details>

<details>
<summary><b>How it was measured</b></summary>
<br>

- **Machine:** Intel Core i5-8500 with its built-in Intel UHD 630 graphics held at 1100 MHz, Debian 13, Mesa 25.0.7, Vulkan. Table at 1080 × 1920, plus a backglass and a score display.
- **Compared:** Visual Pinball X 10.8.1, unmodified, at revision `af26b2d93` (the revision EPX is built from), and EPX 1.0. Same settings file, same tables, same ROMs, vertical sync off, no frame limit.
- **Same picture?** Exact mode aims for the same picture as Visual Pinball X. Performance mode does not: it simplifies some effects. Both ran at full resolution.
- **Each run:** a fresh start, 20 seconds of waiting, then 30 seconds of a game played by a script with the same keys. Two runs for each table and engine. No run was removed.
- **Timing:** taken outside the engines, by the same Vulkan layer for all of them, each time a frame is sent to the screen.

**Limits.** This is one machine, and the EPX project made these measurements itself. The ball never rolls exactly the same way twice. EPX draws less when little moves, which raises its average. When nothing changes it sends no frame at all, and that pause counts here as a slow frame, which makes its slow frames look worse. These are frames produced: a 60 Hz screen shows 60 of them.

</details>

<a name="play"></a>

<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/t-play-dark.svg"><img src="docs/page/t-play-light.svg" width="560" alt="Play. Three steps, and the ball is yours."></picture></p>
<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/step-1-dark.svg"><img src="docs/page/step-1-light.svg" width="272" alt="1. Download. Get EPX for Windows or Linux, and unzip it."></picture><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/step-2-dark.svg"><img src="docs/page/step-2-light.svg" width="272" alt="2. Open EPX. No installer. The launcher opens."></picture><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/step-3-dark.svg"><img src="docs/page/step-3-light.svg" width="272" alt="3. Drop a table. Or a whole folder of tables. Then press Play."></picture></p>
<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/launcher-dark.svg"><img src="docs/page/launcher-light.svg" width="816" alt="The EPX launcher: the list of tables on the left, a few settings on the right, and a Play button."></picture></p>

<a name="keys"></a>

<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/t-keys-dark.svg"><img src="docs/page/t-keys-light.svg" width="560" alt="Keys. The ones you need to start."></picture></p>
<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/key-flippers-dark.svg"><img src="docs/page/key-flippers-light.svg" width="272" alt="Flippers: Left Shift and Right Shift"></picture><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/key-plunger-dark.svg"><img src="docs/page/key-plunger-light.svg" width="272" alt="Plunger: Enter: hold it, then let go"></picture><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/key-coin-dark.svg"><img src="docs/page/key-coin-light.svg" width="272" alt="Coin: 5"></picture><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/key-start-dark.svg"><img src="docs/page/key-start-light.svg" width="272" alt="Start: 1"></picture><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/key-settings-dark.svg"><img src="docs/page/key-settings-light.svg" width="272" alt="Settings: F12"></picture><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/key-menu-dark.svg"><img src="docs/page/key-menu-light.svg" width="272" alt="Menu: Esc"></picture></p>

<a name="files"></a>

<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/t-files-dark.svg"><img src="docs/page/t-files-light.svg" width="560" alt="Good to know. Tables and ROMs are not included."></picture></p>
<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/need-cpu-dark.svg"><img src="docs/page/need-cpu-light.svg" width="272" alt="Processor. 64-bit, with AVX2: most of them since 2013."></picture><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/need-gpu-dark.svg"><img src="docs/page/need-gpu-light.svg" width="272" alt="Graphics. Any chip with Vulkan, even a small built-in one."></picture><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/need-os-dark.svg"><img src="docs/page/need-os-light.svg" width="272" alt="System. Windows 10 or 11. Linux with glibc 2.38: Debian 13, Ubuntu 24.04…"></picture></p>
<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/card-files-dark.svg"><img src="docs/page/card-files-light.svg" width="408" alt="Files next to the table: My Table.vpx, My Table.directb2s for the backglass (optional), pinmame/roms/rom.zip if the table needs a ROM."></picture><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/card-settings-dark.svg"><img src="docs/page/card-settings-light.svg" width="408" alt="EPX.epx has a [Settings] section in plain words, for example Performance = 1, MaxFPS = 120, Backglass = 1, DMD = 1."></picture></p>
<p align="center"><sub>A settings file with the table's name next to it (<code>My Table.epx</code>) changes that table only. The launcher is in English and French.</sub></p>

<a name="known-limits"></a>

<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/t-known-limits-dark.svg"><img src="docs/page/t-known-limits-light.svg" width="560" alt="Known limits. What EPX does not do, or not yet."></picture></p>
<p align="center"><picture><source media="(max-width: 600px) and (prefers-color-scheme: dark)" srcset="docs/page/notice-m-dark.svg"><source media="(max-width: 600px) and (prefers-color-scheme: light)" srcset="docs/page/notice-m-light.svg"><source media="(prefers-color-scheme: dark)" srcset="docs/page/notice-dark.svg"><img src="docs/page/notice-light.svg" width="816" alt="EPX 1.0 is based on Visual Pinball X 10.8.1, as it was on 20 August 2026. Tables made for 10.9 may not work properly yet."></picture></p>
<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/limit-lights-dark.svg"><img src="docs/page/limit-lights-light.svg" width="408" alt="Big light shows. When many lamps flash at once, much of the screen really changes, and those frames take longer."></picture><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/limit-windows-dark.svg"><img src="docs/page/limit-windows-light.svg" width="408" alt="Not on Windows yet. PuP videos, ZeDMD panels and DOF feedback hardware do not work in the Windows version."></picture><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/limit-editor-dark.svg"><img src="docs/page/limit-editor-light.svg" width="408" alt="Not a table editor. EPX plays tables. To make them, use Visual Pinball X."></picture><a href="https://github.com/itsbeko/enhanced-pinball-x/issues/new/choose"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/help-dark.svg"><img src="docs/page/help-light.svg" width="408" alt="Something looks wrong?. Open an issue here, not at Visual Pinball. →"></picture></a></p>

<p align="center"><sub>In your issue, please give the table's name and version, your graphics chip, and <code>last-game.log</code><br>(Windows: <code>%APPDATA%\EPX</code>, Linux: <code>~/.local/share/EPX</code>). The rules are in <a href="CONTRIBUTING.md">CONTRIBUTING.md</a>.</sub></p>

<a name="build"></a>
<br>

<details>
<summary><b>Build EPX yourself</b></summary>
<br>

The engine builds like Visual Pinball X: see [make/README.md](make/README.md). Use the BGFX renderer. On Windows, `platforms/windows-x64/external-epx.sh` builds the libraries without MSYS2; on Linux, use `platforms/linux-x64/external-epx.sh`. Both apply the EPX fixes to bgfx, and the Linux one also fixes PinMAME's timing.

The launcher is in [`launcher/`](launcher) (Rust): `cargo build --release`.

The code of EPX is in `src/renderer/Epx*.h`, `src/renderer/VPin*.h` and `src/core/EpxReglages.h`. Its comments are in French.

</details>

<details open>
<summary><b>Credits and licence</b></summary>
<br>

EPX exists because of [Visual Pinball X](https://github.com/vpinball/vpinball) and the people who have built it since 2000: Randy Davis, the Visual Pinball development team and its contributors. It also uses [PinMAME](https://github.com/vpinball/pinmame), [bgfx](https://github.com/bkaradzic/bgfx), [SDL](https://www.libsdl.org) and the other libraries listed in [docs/license.txt](docs/license.txt). The launcher uses the Liberation Sans font (SIL Open Font License 1.1). EPX is not made or endorsed by the Visual Pinball team.

The code added for EPX is under the GNU GPL v3 or later. Files that come from Visual Pinball X keep their own licence: most are GPL v3 or later, and some are still under an older licence that **forbids selling them or using them in a commercial product**. Because EPX contains both, it is free and must stay free. See [LICENSE](LICENSE).

EPX was written with the help of an AI, then measured and checked on real tables.

</details>

<br>

<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/page/footer-dark.svg"><img src="docs/page/footer-light.svg" width="816" alt="Enhanced Pinball X. Free and open source."></picture></p>

<details>
<summary><b>This page as plain text</b> (for screen readers, search engines and AI assistants)</summary>
<br>

**What it is.** Enhanced Pinball X (EPX) is a free, open source program that plays Visual Pinball X tables (`.vpx` files) smoothly on small graphics chips, such as the graphics built into Intel processors. It is a fork of [Visual Pinball X](https://github.com/vpinball/vpinball) 10.8.1 (revision `af26b2d93`, 20 August 2026). It is not made or endorsed by the Visual Pinball team. Version: 1.0. Systems: Windows 10 and 11, and Linux, 64-bit.

**How it works.** Visual Pinball X builds a full new picture for every frame. EPX cuts the screen into 64 × 64 cells, works out which cells a moving ball, a flipper or a lamp can touch, and draws only those again. When nothing changes, it draws nothing. What the graphics driver has to compile is compiled behind the loading screen.

**Two picture modes.** Exact aims for the same picture as Visual Pinball X. Performance is for small graphics chips: shorter lamp fades, simpler clear plastics, lighter colours, and a resolution chosen for each table.

**Compatibility.** Tables do not have to be converted or edited. ROMs (through PinMAME), score displays (DMD) and `.directb2s` backglasses work as they do in Visual Pinball. Tables and ROMs are not included.

**Benchmark.** On an Intel UHD 630 at 1080 × 1920, over 10 tables, two runs of 30 seconds each, EPX produced on average (geometric mean) 5.6 times the frames of Visual Pinball X 10.8.1 in exact mode, and 7.0 times in performance mode. Tables above 60 fps on average: Visual Pinball X 0 of 10, EPX exact 10 of 10, EPX performance 10 of 10. Tables where 99% of frames hold 60 fps: Visual Pinball X 0, EPX exact 4, EPX performance 6. Average frames per second, in the order Visual Pinball X, EPX exact, EPX performance: White Water 26, 89, 198; Funhouse 27, 169, 167; Addams Family 28, 332, 329; Creature 29, 170, 253; Medieval Madness 30, 269, 261; Dr. Dude 31, 145, 162; Scared Stiff 33, 181, 227; AC/DC 36, 121, 180; Twilight Zone 42, 276, 297; Attack from Mars 49, 204, 238. The EPX project made these measurements itself, on one machine.


**Install.** Download the archive for [Windows](https://github.com/itsbeko/enhanced-pinball-x/releases/download/v1.0.0/EnhancedPinballX-1.0-windows-x64.zip) or [Linux](https://github.com/itsbeko/enhanced-pinball-x/releases/download/v1.0.0/EnhancedPinballX-1.0-linux-x64.tar.gz), unzip it, start `EPX`, drop a table or a folder of tables on the window, and press Play. There is no installer.

**Requirements.** A 64-bit processor with AVX2 (most since 2013), a graphics chip with Vulkan, and on Linux glibc 2.38 or newer (Debian 13, Ubuntu 24.04, Fedora 39).

**Keys.** Left Shift and Right Shift: flippers. Enter: plunger. 5: coin. 1: start. F12: all the settings. Esc: menu, quit.

**Files.** Put `My Table.directb2s` (backglass, optional) and `pinmame/roms/rom.zip` (if the table needs a ROM) in the same folder as `My Table.vpx`. Settings are in `EPX.epx`, in a `[Settings]` section with names such as `Performance`, `MaxFPS`, `Backglass` and `DMD`. A file named `My Table.epx` next to the table changes that table only.

**Known limits.** Changes made to Visual Pinball X after 20 August 2026 are not included, and tables made for 10.9 may not work properly yet. Frames take longer when many lamps flash at once. On Windows, PuP videos, ZeDMD panels and DOF feedback hardware do not work. EPX has no table editor. The engine draws with Vulkan only.

**Code.** The engine is C++ (`src/renderer/Epx*.h`, `src/renderer/VPin*.h`, `src/core/EpxReglages.h`), the launcher is Rust (`launcher/`). New code is GPL v3 or later. Some files from Visual Pinball X keep an older licence that forbids selling them or using them in a commercial product. EPX was written with the help of an AI.

</details>
