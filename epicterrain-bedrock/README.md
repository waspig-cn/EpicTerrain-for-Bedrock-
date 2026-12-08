# EpicTerrain for Bedrock (BDS)

[中文文档](README_zh.md)

Engine‑level world‑generation replacement that brings the Java datapack **[EpicTerrain](https://modrinth.com/datapack/epicterrain)** terrain to a **Minecraft Bedrock Dedicated Server (BDS)** — via DLL injection + inline hooking, not a behavior pack.

A self‑contained C++ generator re‑implements Java's worldgen noise and density‑function pipeline, evaluates EpicTerrain's JSON worldgen graph, and writes the resulting blocks into chunks as the server generates them. The overworld you get is EpicTerrain's realistic continents, mountains, rivers and caves — running on Bedrock.

> **Status:** research / proof‑of‑concept. Verified against a Java‑noise reference (mean surface‑height error ≈ 4–5 blocks). See [Limitations](#limitations).

---

## Features

- **Java‑compatible noise** — Xoroshiro128++, Java `Random`, `ImprovedNoise` / `NormalNoise` (double Perlin), and the MD5‑based named‑noise seeding chain. Bit‑exact against [cubiomes](https://github.com/Cubitect/cubiomes) (which is validated against real Minecraft).
- **Density‑function interpreter** — ~27 node types (`add`, `mul`, `min`, `max`, `spline`, `range_choice`, `noise`, `shifted_noise`, `shift_a/b`, `y_clamped_gradient`, `interpolated`, caches, …). Loads EpicTerrain's graph merged over vanilla 1.21.1.
- **Caves + aquifer** — `final_density` includes spaghetti/noodle/cheese caves; voids below sea level flood with water, deep voids with lava.
- **`surface_rule` interpreter** — walks the vanilla surface‑rule JSON tree (`biome`, `stone_depth`, `water`, `y_above`, `noise_threshold`, `sequence`, `condition`, …) for biome‑correct surfaces.
- **Multi‑noise biome lookup + biome IDs** — resolves biomes through `BiomeRegistry::lookupByName` and writes them per column with `_setBiome`.
- **Rivers** — river biomes above sea level are filled with a flat water table (frozen rivers get ice).
- **Real world seed** — read from `level.dat` (`RandomSeed`) at runtime.
- **Verified** — in‑world block heights read back and compared to an offline Java‑noise render.

## How it works

```
EpicTerrain.jar (pure JSON datapack, MC 1.21.1)
        │  extract data/  (user-provided, not redistributed)
        ▼
src/core/  ── version-independent generator
   ├─ namednoise.c / md5.c   Java noise + seeding (bit-exact vs cubiomes)
   ├─ df.c                   density-function interpreter
   ├─ surface.c              surface_rule tree interpreter
   ├─ biome.c                multi_noise biome selection
   └─ wg_load.c              manifest + noise_settings loader
        │  manifest.txt = EpicTerrain DFs/noises overriding vanilla 1.21.1
        ▼
src/inject/etn_gen.dll  ── injected into bedrock_server.exe
   ├─ MinHook detour  OverworldGenerator::loadChunk
   ├─ harvest global Block/Biome pointers (getBlock + registry)
   ├─ 5×5×49 density grid → trilinear interpolation → setBlockSimple
   ├─ surface_rule + river fill + clipped-top handling
   └─ recomputeHeightMap
```

The hook fires whenever the server generates a chunk. Already‑generated chunks are untouched; explore new area (or start a fresh world) to see EpicTerrain.

### Symbol acquisition (the interesting part)

BDS ships a **fake PDB GUID** (the tail literally reads `UPDB.`), so the Microsoft symbol server route is dead. Instead:

1. The encrypted symbol blob `bedrock_runtime_data` (LiteLDev) is decoded by **PreLoader** *inside a matching‑version BDS host*.
2. `pl_resolve_symbol` returns a **trampoline** (`jmp [rip]` or `mov rax,imm; ret`); dereferencing it yields the real RVA.
3. Function bytes from the matched version are turned into wildcard signatures (relative operands masked) and **scanned into the target BDS** for a unique match.

All core symbols ported cleanly to **1.26.66.1** (see [`src/inject/symbols666.txt`](src/inject/symbols666.txt)). `BiomeRegistry` is reached through the `ILevel` vtable (slot 85), since `getBiomeRegistry` is virtual with no standalone symbol.

## Requirements

- **Windows x64**, BDS **1.26.66.1** (other versions need symbol re‑porting).
- [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (clang) — or any clang targeting `x86_64-w64-windows-gnu`.
- [MinHook](https://github.com/TsudaKageyu/minhook) sources (place under `third_party/minhook`).
- Python 3 (for the data/manifest/verification tools).
- **EpicTerrain jar** and **vanilla 1.21.1 worldgen data** — *you must supply these; they are not redistributed here* (see [Licenses](#licenses--credits)).
- For symbol re‑porting: LiteLDev **PreLoader** + **bedrock-runtime-data** matching your BDS version.

## Setup

1. **Extract worldgen data**
   - Unzip EpicTerrain jar → get `data/etn/...` and `data/minecraft/...`.
   - Extract vanilla `worldgen/{density_function,noise,noise_settings}` from a **1.21.1** client jar (`data/minecraft/worldgen/...`).
2. **Build the manifest** (EpicTerrain overrides vanilla):
   ```powershell
   python tools/build_manifest.py   # edit paths at top, or pass your dirs
   ```
   Produces `manifest.txt` listing every noise/DF JSON.
3. **Place data + config** next to the server (CWD):
   ```
   etn_data/manifest.txt
   etn_data/noise_settings.json   (EpicTerrain overworld noise_settings)
   etn_data/dimension.json        (EpicTerrain overworld dimension)
   etn_config.txt                 (optional; key=path overrides)
   ```
   `etn_config.txt` example:
   ```
   manifest=etn_data/manifest.txt
   noise_settings=etn_data/noise_settings.json
   dimension=etn_data/dimension.json
   ```
4. **Symbols** — `src/inject/etn_gen.c` has RVAs for 1.26.66.1. For another version, run `tools/port_signatures.py` against your matched‑version symbol dump and update the `#define RVA_*` constants.

## Build

```powershell
.\scripts\build.ps1 -Clang <path\to\clang.exe> -MinHook <path\to\minhook>
# → build/etn_gen.dll , build/injector.exe
```

## Run

```powershell
# inject into a fresh server and keep it running (persistent mode)
$env:ETN_WAIT = 'persist'
.\build\injector.exe <BDS>\bedrock_server.exe <BDS> .\build\etn_gen.dll
```

Or use the convenience launcher [`scripts/start_etn.ps1`](scripts/start_etn.ps1) (compiles, fixes server config, injects, keeps running). Connect a Bedrock client to `127.0.0.1:19132`.

**Server config that matters** (the launcher sets these):
- `transport=nethernet` — this BDS release only supports NetherNet.
- `client-side-chunk-generation-enabled=false` — otherwise the client regenerates nearby chunks with vanilla noise and overrides EpicTerrain.
- `texturepack-required=false` — lets client‑side mods/resource packs apply.
- `view-distance=32` — pushes the distance fog far out.
- `online-mode=false` for LAN play.

## Verify

```powershell
python tools/assemble_verify.py   # reads world heights back, compares to offline render, writes PNG
```
Reports mean/median absolute height error and renders `world_terrain.png`. Expected ≈ 4–5 blocks (interpolation vs zero‑crossing method difference).

## Limitations

- **Build height** — Bedrock caps at y=319 (384 total). EpicTerrain peaks above that are clipped flat; clipped tops are kept as stone (not grass). Cannot be raised with an unmodified client.
- **Aquifer** — simplified flood fill (water below sea, lava deep), not the full Java noise‑driven aquifer.
- **Caves** — coarse‑grid interpolation slightly smooths high‑frequency caves (per‑block evaluation is too slow).
- **`surface_rule`** — `steep`/`hole`/`bandlands`/`above_preliminary_surface` use reasonable defaults rather than full context.
- **Custom biomes** — EpicTerrain's `etn:zenith_lake` has no Bedrock equivalent; falls back to a Bedrock biome.
- **Version‑locked** — RVAs are for BDS 1.26.66.1; other versions require re‑porting.
- Only **new** chunks are replaced; existing chunks stay vanilla.

## Project structure

```
src/core/        version-independent generator (noise, DF, surface, biome)
src/core/vendor/ cubiomes noise + cJSON (third-party, see notices)
src/inject/      etn_gen.c (hook DLL), injector.c, symbols666.txt
tools/           data/manifest/signature/verification Python tools
scripts/         build.ps1, start_etn.ps1
docs/            ARCHITECTURE.md (technical deep-dive)
```

## Licenses & credits

- **EpicTerrain** by *wonderfulAi_Chen* — `LicenseRef-All-Rights-Reserved`. Its JSON data is **not** included; you extract it from your own copy.
- **Minecraft vanilla worldgen data** — © Mojang. Not redistributed; extract from your own client jar.
- [**cubiomes**](https://github.com/Cubitect/cubiomes) (noise math) — MIT.
- [**MinHook**](https://github.com/TsudaKageyu/minhook) — BSD‑2‑Clause.
- [**cJSON**](https://github.com/DaveGamble/cJSON) — MIT.
- [**LiteLDev PreLoader / bedrock-runtime-data**](https://github.com/LiteLDev) — symbol decoding; binaries/data not redistributed.

This project's own source is released under the MIT License (see [LICENSE](LICENSE)). It is an independent, educational reimplementation and is **not affiliated with Mojang, Microsoft, or the EpicTerrain author**. Respect the upstream licenses and Minecraft's EULA; do not redistribute copyrighted game data.

## Disclaimer

For research and personal/server use. Injecting into a game server may violate terms of service; use at your own risk. No warranty.