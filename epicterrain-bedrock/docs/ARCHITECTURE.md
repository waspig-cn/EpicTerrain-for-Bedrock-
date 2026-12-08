# Architecture & technical notes

## Pipeline

1. **Data ingestion** (`tools/build_manifest.py`)
   - EpicTerrain is a *pure JSON datapack* (0 classes), `pack_format 48` ≈ MC 1.21/1.21.1.
   - Merge EpicTerrain's `density_function` (50) + `noise` (26) over vanilla 1.21.1 (35 DF + 60 noise). EpicTerrain IDs override vanilla.
   - Output `manifest.txt`: `NOISE\t<id>\t<path>` and `DF\t<id>\t<path>` lines.

2. **Noise seeding** (`src/core/namednoise.c`, `md5.c`)
   - World fork: `Xoroshiro128++(seed)` → two `nextLong()` = `(lo, hi)`.
   - Per named noise: `pxr = (lo,hi) XOR md5(name)`; MD5 digest read as **two big-endian longs**.
   - Per octave: `pxr XOR md5("octave_N")`.
   - `NormalNoise` = double Perlin (two octave sets), amplitude `(5/3)·L/(L+1)`.
   - Validated bit-exact against cubiomes (`maxdiff = 0`).

3. **Density functions** (`src/core/df.c`)
   - Recursive evaluator over the JSON graph. Node types include `spline` (Java `CubicSpline.Multipoint` formula), `range_choice`, `shifted_noise`, `shift_a/b`, `y_clamped_gradient`, caches (evaluated as pass-through), `blend_density`.
   - Thread-local recursion-depth guard (BDS generates chunks on multiple threads).

4. **Injection** (`src/inject/etn_gen.c`)
   - MinHook detour of `OverworldGenerator::loadChunk(LevelChunk&, bool)`.
   - Calls the original first (provides block palette + baseline), then overwrites the chunk.
   - Harvests global `Block*` singletons via `getBlock` + reading `BlockType` name; `Biome*` via `BiomeRegistry::lookupByName`.
   - Per chunk: evaluate `final_density` on a 5×5×49 grid (cell 4×8), trilinear-interpolate to blocks, `setBlockSimple`.
   - Surface: `surface_rule` tree per surface layer; clipped tops (y≥319 with solid above) kept as stone.
   - Rivers: second pass fills a flat water table (bank = highest nearby river bed − 1); frozen rivers get ice.
   - Biome IDs: `biome_at` (multi_noise) → `lookupByName` → `_setBiome(fillY)`.
   - `recomputeHeightMap` fixes heightmap/lighting.

## Symbols (BDS 1.26.66.1)

| Function | RVA |
|---|---|
| `OverworldGenerator::loadChunk` | `0x085C8660` |
| `LevelChunk::setBlockSimple` | `0x0311F8C0` |
| `LevelChunk::getBlock` | `0x0311E960` |
| `LevelChunk::_setBiome` | `0x03133A10` |
| `LevelChunk::recomputeHeightMap` | `0x03136230` |
| `LevelChunk::setPreWorldGenHeightMap` | `0x031200D0` |
| `LevelChunk::getBiome` | `0x031335C0` |
| `BiomeRegistry::lookupByName(std::string)` | `0x03AF1A40` |
| `Level::getBiomeRegistry` | `ILevel` vtable slot **85** (virtual; Level from `LevelChunk+80`) |

See `src/inject/symbols666.txt`.

### Porting to another BDS version

1. Decode `bedrock_runtime_data` with PreLoader **in a matching-version host** (it only fills the symbol map there).
2. `pl_resolve_symbol_silent` returns a trampoline; deref (`jmp [rip+disp]` → `*(p+6+disp)`, or `mov rax,imm; ret` → `*(p+2)`) to get the real RVA.
3. `tools/port_signatures.py`: take function bytes, mask relative operands (E8/E9 rel32, 0F8x, RIP-relative modrm disp32), regex-scan the target `.text` for a unique match.

## Key data structures (reverse-engineered)

- `LevelChunk.mPosition` (`ChunkPos{int x,z}`) at offset **120**; `mLevel` (`ILevel&`) at **80**.
- `ChunkBlockPos` = `{uchar x, uchar z, short y_local}` where `y_local = y + 64`.
- `Block.mBlockType` at offset **104**; `BlockType` name (`std::string`) at `BlockType+8` (e.g. `tile.stone.stone`, `tile.grass`).
- MSVC `std::string` (32 bytes): union buf/ptr at 0, size at 16, capacity at 24 (capacity>15 ⇒ heap).
- `HashedString`: FNV-1a variant hash (`0xCBF29CE484222325`, prime `0x100000001B3`), big-endian digest longs.

## Verification

- `tools/assemble_verify.py` reads in-world surface heights (via the DLL's readback dump), runs the offline generator (`test_heightmap`) at the **same world seed**, and reports mean/median absolute error + renders a PNG.
- Result: mean ≈ 4.5 blocks (seed 123456789) / ≈ 5.5 blocks (world seed), dominated by Bedrock's y=319 clip of Java's taller peaks and interpolation-vs-zero-crossing method difference.

## Known bugs fixed during development

- **Static grid race** — the density grid must be stack-local (concurrent chunk generation).
- **`surface_rule` water condition** — must mean "surface above water (dry land)", else all elevated land falls through to the stone catch-all.
- **Clipped mountain tops** — keep stone, not grass.
- **Dry elevated rivers** — river biomes above sea level need a flat water fill.
- **Sloped river water** — fill to a flat bank-derived level, not per-column bed+depth.
- **Client-side chunk generation** — must be disabled or the client overrides EpicTerrain with vanilla noise.