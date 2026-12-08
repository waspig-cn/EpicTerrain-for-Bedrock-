# Third-party notices

This project bundles or depends on the following third-party components.
Their binaries/data are **not** all redistributed here; obtain them from the
upstream sources and respect their licenses.

## Bundled source

### cubiomes (noise mathematics)
- Source: https://github.com/Cubitect/cubiomes
- Files: `src/core/vendor/noise.c`, `noise.h`, `rng.h`
- License: MIT
- Copyright (c) Cubitect
- Used for Java-compatible Perlin/NormalNoise and Xoroshiro/Java Random RNG.

### cJSON
- Source: https://github.com/DaveGamble/cJSON
- Files: `src/core/vendor/cJSON.c`, `cJSON.h`
- License: MIT
- Copyright (c) 2009-2017 Dave Gamble and cJSON contributors

## Build-time dependencies (not bundled)

### MinHook
- Source: https://github.com/TsudaKageyu/minhook
- License: BSD-2-Clause
- Copyright (c) 2009-2017 Tsuda Kageyu
- Provide sources under `third_party/minhook` to build.

### llvm-mingw / clang
- Source: https://github.com/mstorsjo/llvm-mingw
- License: Apache-2.0 with LLVM exceptions (toolchain), various (bundled libs)

## Runtime / data dependencies (not redistributed)

### EpicTerrain
- Source: https://modrinth.com/datapack/epicterrain
- Author: wonderfulAi_Chen
- License: LicenseRef-All-Rights-Reserved
- The worldgen JSON data is extracted by the user from their own copy.

### Minecraft vanilla worldgen data
- © Mojang Synergies AB. Extracted by the user from their own client jar.

### LiteLDev PreLoader & bedrock-runtime-data
- Source: https://github.com/LiteLDev/PreLoader , https://github.com/LiteLDev/bedrock-runtime-data
- Used to decode BDS symbols for porting. Binaries/data not redistributed.