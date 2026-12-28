<br>

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="launcher/logo/epx-logo.png">
    <img src="launcher/logo/epx-logo-dark.png" width="620" alt="Enhanced Pinball X">
  </picture>
</p>

<h3 align="center">Your Visual Pinball X tables, smooth on small graphics chips.</h3>

<p align="center">
  Drop a <code>.vpx</code> on the window and play. Nothing to convert, nothing to edit.
</p>

<p align="center">
  <a href="https://github.com/itsbeko/enhanced-pinball-x/releases/download/v1.0.0/EnhancedPinballX-1.0-windows-x64.zip"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/readme/windows-dark.svg"><img src="docs/readme/windows-light.svg" width="290" alt="Download for Windows"></picture></a>
  &nbsp;
  <a href="https://github.com/itsbeko/enhanced-pinball-x/releases/download/v1.0.0/EnhancedPinballX-1.0-linux-x64.tar.gz"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/readme/linux-dark.svg"><img src="docs/readme/linux-light.svg" width="290" alt="Download for Linux"></picture></a>
</p>

<p align="center">
  <!-- BENCHMARK-LINK --><a href="#how-it-works">How it works</a> &nbsp;·&nbsp;
  <a href="#play">Play</a> &nbsp;·&nbsp;
  <a href="#known-limits">Known limits</a> &nbsp;·&nbsp;
  <a href="#build">Build</a> &nbsp;·&nbsp;
  <a href="CONTRIBUTING.md">Contribute</a>
</p>

<br>

<p align="center">
  <img src="docs/readme/demo.webp" width="830" alt="A game on the Visual Pinball example table. On the left, the whole table. On the right, only the small squares around the ball, the flippers and the lamps that change from one image to the next.">
</p>

<p align="center">
  <sub>A real game in EPX, on the example table that comes with Visual Pinball X.<br>On the right, only the squares that changed since the last image are lit: about 1.6% of the screen on average here.</sub>
</p>

## How it works

A pinball table hardly moves. The ball, two flippers and a few lamps change, and the rest of the picture stays the same. Visual Pinball X still builds a full new picture for every image. **EPX draws again only the parts that change.**

<!-- CARDS -->
<p align="center">
  <picture><source media="(prefers-color-scheme: dark)" srcset="docs/readme/card-less-dark.svg"><img src="docs/readme/card-less-light.svg" width="270" alt="Less to draw. The screen is cut into 64 × 64 cells. EPX works out which ones a ball, a flipper or a lamp can touch, and leaves the others alone. When nothing changes, nothing is drawn."></picture>
  <picture><source media="(prefers-color-scheme: dark)" srcset="docs/readme/card-modes-dark.svg"><img src="docs/readme/card-modes-light.svg" width="270" alt="Two picture modes. Exact aims for the same picture as Visual Pinball X. Performance is for small chips: shorter lamp fades, simpler clear plastics, lighter colours, and a resolution chosen for each table."></picture>
  <picture><source media="(prefers-color-scheme: dark)" srcset="docs/readme/card-ready-dark.svg"><img src="docs/readme/card-ready-light.svg" width="270" alt="Ready before the first ball. What the graphics driver has to compile is compiled behind the loading screen, not in the middle of your game."></picture>
</p>
<!-- /CARDS -->

ROMs, score displays (DMD) and backglasses work as they do in Visual Pinball.

<!-- BENCHMARK -->

## Play

<p align="center">
  <img src="docs/readme/launcher.png" width="760" alt="The EPX launcher: the list of tables on the left, a few settings on the right, and a Play button.">
</p>

1. Download EPX and unzip it.
2. Start `EPX`.
3. Drop a table, or a folder of tables, on the window. Press **Play**.

| Key | |
|---|---|
| <kbd>Left Shift</kbd> <kbd>Right Shift</kbd> | Flippers |
| <kbd>Enter</kbd> | Plunger |
| <kbd>5</kbd> | Coin |
| <kbd>1</kbd> | Start |
| <kbd>F12</kbd> | All the settings |
| <kbd>Esc</kbd> | Menu, quit |

> [!IMPORTANT]
> **EPX 1.0 is based on Visual Pinball X 10.8.1**, as it was on 20 August 2026. Changes made to Visual Pinball X since then are not included. Tables made for 10.9 may not work properly yet.

Tables and ROMs are not included. You need a 64-bit processor with AVX2 (most since 2013) and a graphics chip with Vulkan. The launcher is in English and French.

<details>
<summary><b>Where to put the ROM and the backglass</b></summary>
<br>

Keep the files that came with a table next to it:

```
My Table/
  My Table.vpx
  My Table.directb2s       backglass, optional
  pinmame/roms/rom.zip     ROM, if the table needs one
```

</details>

<details>
<summary><b>Settings in a file</b></summary>
<br>

`EPX.epx` has a `[Settings]` section with plain names: `MaxFPS`, `Backglass`, `DMD`… A file with the table's name next to it (`My Table.epx`) changes one table only.

</details>

## Known limits

- When a large part of the lamps flash at once, much of the screen really does change, and those frames take longer.
- The engine draws with Vulkan.
- On Windows, this version does not play PuP videos, and does not drive ZeDMD panels or DOF feedback hardware.
- EPX does not replace the table editor. Use Visual Pinball X to make tables.

> [!TIP]
> If a table looks wrong or runs badly, please [open an issue](https://github.com/itsbeko/enhanced-pinball-x/issues/new/choose) with the table's name and version, your graphics chip, and `last-game.log` (Windows: `%APPDATA%\EPX`, Linux: `~/.local/share/EPX`). Please do not report EPX problems to the Visual Pinball team. The rules for issues and pull requests are in [CONTRIBUTING.md](CONTRIBUTING.md).

## Build

The engine builds like Visual Pinball X: see [make/README.md](make/README.md). Use the BGFX renderer. On Windows, `platforms/windows-x64/external-epx.sh` builds the libraries without MSYS2; on Linux, use `platforms/linux-x64/external-epx.sh`. Both apply the EPX fixes to bgfx, and the Linux one also fixes PinMAME's timing.

The launcher is in [`launcher/`](launcher) (Rust): `cargo build --release`.

The code of EPX is in `src/renderer/Epx*.h`, `src/renderer/VPin*.h` and `src/core/EpxReglages.h`. Its comments are in French.

## Credits and licence

EPX exists because of [Visual Pinball X](https://github.com/vpinball/vpinball) and the people who have built it since 2000: Randy Davis, the Visual Pinball development team and its contributors. It also uses [PinMAME](https://github.com/vpinball/pinmame), [bgfx](https://github.com/bkaradzic/bgfx), [SDL](https://www.libsdl.org) and the other libraries listed in [docs/license.txt](docs/license.txt). The launcher uses the Liberation Sans font (SIL Open Font License 1.1). EPX is not made or endorsed by the Visual Pinball team.

The code added for EPX is under the GNU GPL v3 or later. Files that come from Visual Pinball X keep their own licence: most are GPL v3 or later, and some are still under an older licence that **forbids selling them or using them in a commercial product**. Because EPX contains both, it is free and must stay free. See [LICENSE](LICENSE).

EPX was written with the help of an AI, then measured and checked on real tables.
