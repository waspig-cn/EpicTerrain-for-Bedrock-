# EpicTerrain-for-Bedrock-
通过 DLL 注入 + 内联 hook（而非行为包），把 Java 数据 pack EpicTerrain 的地形搬到 基岩版专用服务器（BDS） 上。
[README.md](https://github.com/user-attachments/files/36019186/README.md)
[README_zh.md](https://github.com/user-attachments/files/36019215/README_zh.md)
# EpicTerrain for Bedrock（基岩版服务端）

[English](README.md)

通过 **DLL 注入 + 内联 hook**（而非行为包），把 Java 数据 pack **[EpicTerrain](https://modrinth.com/datapack/epicterrain)** 的地形搬到 **基岩版专用服务器（BDS）** 上。

自研 C++ 生成器重新实现了 Java 的世界生成噪声与密度函数管线，求解 EpicTerrain 的 JSON 世界生成图，并在服务器生成区块时把结果方块写进去——于是基岩版里也能拥有 EpicTerrain 的真实大陆、高山、河流与洞穴。

> **状态**：研究 / 概念验证。已对照 Java 噪声参考验证（地表高度平均误差约 4–5 格）。见[局限](#局限)。

## 特性
- **Java 兼容噪声**：Xoroshiro128++、Java Random、ImprovedNoise/NormalNoise、MD5 命名噪声种子链；与 [cubiomes](https://github.com/Cubitect/cubiomes)（经真实 MC 校验）**位级一致**。
- **密度函数解释器**：约 27 种节点（spline/range_choice/noise/shifted_noise/shift_a/b…），加载 EpicTerrain 图并覆盖 vanilla 1.21.1。
- **洞穴 + 含水层**：final_density 含 spaghetti/noodle/cheese 洞穴；海平面以下空隙填水、深部填岩浆。
- **surface_rule 解释器**：遍历原版 surface_rule JSON 树，按群系生成正确表层。
- **multi_noise 群系查表 + 群系 ID 写入**：经 `BiomeRegistry::lookupByName` 解析群系并逐列 `_setBiome`。
- **河流**：高于海平面的河流群系填平整水位（冻河覆冰）。
- **真实世界种子**：运行时从 `level.dat` 读 `RandomSeed`。
- **已验证**：读回世界方块高度，与离线 Java 噪声渲染对比。

## 工作原理
```
EpicTerrain.jar（纯 JSON 数据 pack，MC 1.21.1）
   │ 解包 data/（用户自备，不随仓库分发）
   ▼[README.md](https://github.com/user-attachments/files/36019237/README.md)

src/core/  版本无关生成器（噪声/密度函数/surface_rule/群系）
   │ manifest.txt = EpicTerrain 覆盖 vanilla 1.21.1
   ▼
src/inject/etn_gen.dll  注入 bedrock_server.exe
   ├─ MinHook detour OverworldGenerator::loadChunk
   ├─ 采集全局 Block/Biome 指针
   ├─ 5×5×49 密度网格 → 三线性插值 → setBlockSimple
   ├─ surface_rule + 河流填水 + 削顶处理
   └─ recomputeHeightMap
```
hook 在服务器生成区块时触发；已生成区块不变，探索新区（或开新世界）即可看到 EpicTerrain。

### 符号获取（关键点）
BDS 的 PDB GUID 是伪造的（尾缀 literally `UPDB.`），符号服务器路线无效。改用：
1. 加密符号库 `bedrock_runtime_data`（LiteLDev）由 **PreLoader** 在**匹配版本宿主**内解码。
2. `pl_resolve_symbol` 返回跳板（`jmp [rip]` 或 `mov rax,imm; ret`），deref 得真实 RVA。
3. 取匹配版本函数字节做通配特征码，在目标 BDS 扫描唯一匹配。

核心符号已全部移植到 **1.26.66.1**（见 `src/inject/symbols666.txt`）。`BiomeRegistry` 经 `ILevel` vtable 槽位 85 获取（getBiomeRegistry 是虚函数）。

## 环境要求
- Windows x64，BDS **1.26.66.1**（其他版本需重新移植符号）。
- [llvm-mingw](https://github.com/mstorsjo/llvm-mingw)（clang）。
- [MinHook](https://github.com/TsudaKageyu/minhook) 源码（放 `third_party/minhook`）。
- Python 3。
- **EpicTerrain jar** 与 **vanilla 1.21.1 世界生成数据**——*需自备，不随仓库分发*（见[许可](#许可与致谢)）。
- 移植符号需 LiteLDev **PreLoader** + 匹配版本的 **bedrock-runtime-data**。

## 配置数据
1. 解包 EpicTerrain jar 得 `data/etn`、`data/minecraft`；从 **1.21.1** 客户端 jar 提取 vanilla `worldgen/{density_function,noise,noise_settings}`。
2. `python tools/build_manifest.py --jar <1.21.1.jar> --etn <epicterrain/data> --out manifest.txt`。
3. 把数据放到服务器 CWD：`etn_data/manifest.txt`、`etn_data/noise_settings.json`、`etn_data/dimension.json`；可选 `etn_config.txt`（`key=path` 覆盖）。
4. 其他 BDS 版本：用 `tools/port_signatures.py` 重新移植并更新 `etn_gen.c` 的 `#define RVA_*`。

## 构建与运行
```powershell
.\scripts\build.ps1 -Clang <clang.exe> -MinHook <minhook目录>
# 生成 build/etn_gen.dll、build/injector.exe

$env:ETN_WAIT='persist'
.\build\injector.exe <BDS>\bedrock_server.exe <BDS> .\build\etn_gen.dll
```
或用一键脚本 [`scripts/start_etn.ps1`](scripts/start_etn.ps1)。客户端连 `127.0.0.1:19132`。

**关键服务器配置**（启动器自动设置）：
- `transport=nethernet`（此 BDS 仅支持 NetherNet）
- `client-side-chunk-generation-enabled=false`（否则客户端用原版噪声覆盖 EpicTerrain）
- `texturepack-required=false`（让客户端 mod/资源包生效）
- `view-distance=32`（把远处雾推远）
- `online-mode=false`（局域网游玩）

## 验证
```powershell
python tools/assemble_verify.py <testbed目录> <core目录>
```
读回世界高度、与同种子离线渲染对比，输出平均/中位误差并渲染 PNG。预期约 4–5 格。

## 局限
- **建筑高度**：基岩版上限 y=319（共 384）。EpicTerrain 更高山峰被削平，削顶保留石头。未改客户端无法突破。
- **含水层**：简化填水（海平面以下水、深部岩浆），非完整 Java 噪声含水层。
- **洞穴**：粗网格插值略平滑高频洞穴。
- **surface_rule**：steep/hole/bandlands 等用合理默认值。
- **自定义群系**：`etn:zenith_lake` 基岩版无对应，回退基岩群系。
- **版本锁定**：RVA 对应 1.26.66.1，其他版本需重新移植。
- 只替换**新**区块。

## 许可与致谢
- **EpicTerrain**（wonderfulAi_Chen）：All-Rights-Reserved，JSON 数据**不随仓库分发**，用户自备。
- **Minecraft vanilla 数据**：© Mojang，不随仓库分发。
- [cubiomes](https://github.com/Cubitect/cubiomes)（噪声）MIT；[MinHook](https://github.com/TsudaKageyu/minhook) BSD-2；[cJSON](https://github.com/DaveGamble/cJSON) MIT；[LiteLDev PreLoader/runtime-data](https://github.com/LiteLDev)（符号解码，不分发）。

本项目自有源码以 MIT 发布（见 [LICENSE](LICENSE)）。这是独立的教学性复现，**与 Mojang/微软/EpicTerrain 作者无关联**。请尊重上游许可与 Minecraft EULA，勿分发受版权保护的游戏数据。

## 免责声明
供研究/个人服务器使用。注入游戏服务器可能违反服务条款，风险自负。无任何担保。
