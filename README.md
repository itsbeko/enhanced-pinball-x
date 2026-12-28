<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="launcher/logo/epx-logo.png">
    <img src="launcher/logo/epx-logo-dark.png" width="560" alt="Enhanced Pinball X">
  </picture>
</p>

Enhanced Pinball X (EPX) plays Visual Pinball X tables (`.vpx`) smoothly on small graphics chips. It is a fork of [Visual Pinball X](https://github.com/vpinball/vpinball) with a different way of drawing: **only what changes on screen is drawn again**.

You do not have to convert or edit your tables. ROMs, score displays (DMD) and backglasses work as they do in Visual Pinball.

<!-- BENCHMARK -->

## Play

1. Download EPX for Windows or Linux and unzip it.
2. Start `EPX`.
3. Drop a table, or a folder of tables, on the window. Press **Play**.

Keep the files that came with a table next to it:

```
My Table/
  My Table.vpx
  My Table.directb2s       backglass, optional
  pinmame/roms/rom.zip     ROM, if the table needs one
```

Tables and ROMs are not included.

| Key | |
|---|---|
| Left / right Shift | Flippers |
| Enter | Plunger |
| 5 | Coin |
| 1 | Start |
| F12 | All the settings |
| Esc | Menu, quit |

You need a 64-bit processor with AVX2 (most since 2013) and a graphics chip with Vulkan. On Linux, you need glibc 2.38 or newer (Debian 13, Ubuntu 24.04, Fedora 39).

## What is different from Visual Pinball X

- **Only the changes are drawn.** The screen is cut into 64 × 64 cells. EPX works out which cells a moving ball, a flipper or a lamp can touch, and leaves the others alone. When nothing changes, nothing is drawn.
- **Two picture modes.** *Exact* aims for the same picture as Visual Pinball X. *Performance* is for small graphics chips: shorter lamp fades, simpler clear plastics, lighter colours, and a resolution the engine chooses for each table from its own measurements.
- **Graphics are prepared before the game.** What the graphics driver has to compile is compiled behind the loading screen, not in the middle of your first ball.
- **One page of settings.** `EPX.epx` has a `[Settings]` section with plain names: `MaxFPS`, `Backglass`, `DMD`… A file with the table's name next to it (`My Table.epx`) changes one table only.
- **A launcher** in English and French.

## Known limits

- When a large part of the lamps flash at once, much of the screen really does change, and those frames take longer.
- The engine draws with Vulkan.
- On Windows, this version does not play PuP videos, and does not drive ZeDMD panels or DOF feedback hardware.
- EPX does not replace the table editor. Use Visual Pinball X to make tables.

If a table looks wrong or runs badly, please open an issue with the table's name and version, your graphics chip, and `last-game.log` (Windows: `%APPDATA%\EPX`, Linux: `~/.local/share/EPX`). Please do not report EPX problems to the Visual Pinball team. The rules for issues and pull requests are in [CONTRIBUTING.md](CONTRIBUTING.md).

## Build

The engine builds like Visual Pinball X: see [make/README.md](make/README.md). Use the BGFX renderer. On Windows, `platforms/windows-x64/external-epx.sh` builds the libraries without MSYS2; on Linux, use `platforms/linux-x64/external-epx.sh`. Both apply the EPX fixes to bgfx, and the Linux one also fixes PinMAME's timing.

The launcher is in [`launcher/`](launcher) (Rust): `cargo build --release`.

The code of EPX is in `src/renderer/Epx*.h`, `src/renderer/VPin*.h` and `src/core/EpxReglages.h`. Its comments are in French.

## Credits and licence

EPX exists because of [Visual Pinball X](https://github.com/vpinball/vpinball) and the people who have built it since 2000: Randy Davis, the Visual Pinball development team and its contributors. It also uses [PinMAME](https://github.com/vpinball/pinmame), [bgfx](https://github.com/bkaradzic/bgfx), [SDL](https://www.libsdl.org) and the other libraries listed in [docs/license.txt](docs/license.txt). The launcher uses the Liberation Sans font (SIL Open Font License 1.1). EPX is not made or endorsed by the Visual Pinball team.

The code added for EPX is under the GNU GPL v3 or later. Files that come from Visual Pinball X keep their own licence: most are GPL v3 or later, and some are still under an older licence that **forbids selling them or using them in a commercial product**. Because EPX contains both, it is free and must stay free. See [LICENSE](LICENSE).

EPX was written with the help of an AI, then measured and checked on real tables.
