# OpenWMMT-PSP

An open-source, **asset-free native PSP engine** (`sceGu` / `sceGum`) aiming to run *Wangan Midnight Maximum Tune (1)* (2004, Sega Chihiro) content natively on PSP hardware (~24 MB RAM budget, 480×272) — inspired by the **Super3DX+** and **OpenUG2-PSP** "bring your own game files" workflow.

**Zero copyrighted game data is included in this repository.** Users generate their own PSP `data/` folder locally from their own legally obtained copy of the game.

## Folder Structure

```text
OpenWMMT-PSP/
├── engine/                 # Clean, asset-free native PSP C engine
│   ├── main.c              # Loads data/cars/*.bzm at runtime via sceIoOpen
│   └── Makefile
├── tools/
│   ├── bzm_format.py       # Converts .obj / .glb meshes -> PSP .bzm format
│   └── inspect_chihiro.py  # Scans an extracted WMMT1 folder -> manifest.json
├── Generate-game.bat       # Windows one-click data generator
├── Generate-game.sh        # Linux / macOS generator
├── .github/workflows/
│   └── build.yml           # Builds clean EBOOT.PBP with pspdev/pspdev:latest
└── LICENSE                 # MIT
```

## Quick Start

| Step | Action |
| :--- | :--- |
| **1. Build `EBOOT.PBP`** | Push this repo to GitHub and download `OpenWMMT-PSP-EBOOT` from the **Actions** tab. |
| **2. Generate `data/`** | On Windows, double-click `Generate-game.bat` (or run `./Generate-game.sh` on macOS/Linux) and point it at your extracted WMMT1 / mesh folder. |
| **3. Install on PSP / PPSSPP** | Place `EBOOT.PBP` and the generated `data/` folder inside `PSP/GAME/OpenWMMT/`. |

Final Memory Stick / PPSSPP layout:

```text
PSP/GAME/OpenWMMT/
├── EBOOT.PBP
└── data/
    ├── cars/
    │   ├── s30.bzm
    │   ├── fd3s.bzm
    │   ├── bnr32.bzm
    │   ├── z33.bzm
    │   └── traffic.bzm
    └── tracks/
```

## `.bzm` Binary Mesh Format (`BZM1`)

Little-endian layout designed for direct `sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, ...)` rendering:

- Bytes `0..3`: Magic `BZM1` (`0x314D5A42`)
- Bytes `4..7`: `uint32 vert_count` (multiple of 3, up to `18000`)
- Bytes `8..`: `vert_count` × `{ uint32 abgr; float x; float y; float z; }`

## Current Status (v0.1 Foundation)

- [x] Asset-free `EBOOT.PBP` with GitHub Actions build (`pspdev:latest`)
- [x] Runtime `.bzm` binary mesh loader with clean placeholder fallback
- [x] `.obj` / `.glb` → `.bzm` converter with decimation and baked two-sided lighting
- [x] Chihiro game folder scanner (`inspect_chihiro.py`) -> `manifest.json`
- [ ] Reverse-engineer WMMT1 (Chihiro) model/texture archive extractor
- [ ] Track geometry streaming for C1 Inner Loop & New Belt Line
- [ ] ADPCM engine audio & original HUD/menu textures

## Legal Disclosure

No content from *Wangan Midnight Maximum Tune* is contained in this repository, and nothing generated from it: only MIT-licensed engine source code and conversion tools that operate on your own legally obtained copy. *Wangan Midnight Maximum Tune* is a trademark of Bandai Namco Entertainment Inc. This is an unofficial, non-commercial fan project, not affiliated with or endorsed by Bandai Namco.
