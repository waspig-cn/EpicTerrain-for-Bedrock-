# EpicTerrain 注入式地形生成器 · 运维说明（AI 必读）

> **给接手的 AI / 维护者：本文件描述一个正在运行的 DLL 注入式世界生成替换系统。改动前务必读完「严禁修改项」。多数"地形变回原版"的故障都是误改配置或重启后没重新注入造成的。**

---

## 1. 这是什么

自研 C++ 生成器（`etn_gen.dll`）通过 **MinHook 内联 hook** BDS 的 `OverworldGenerator::loadChunk`，在服务器生成区块时用 **EpicTerrain**（Java 数据 pack）的密度函数替换原版主世界地形。

- **不是行为包/材质包**，是进程级 DLL 注入。
- 生成器只影响**新生成的区块**；已生成区块不变。
- **注入是进程级的：服务器每次重启后必须重新注入**，否则地形退回原版。

## 2. 关键路径（勿改）

| 项 | 路径 |
|---|---|
| 生成器 DLL | `E:\mc GC\epicterrain-bds\inject\etn_gen.dll` |
| 生成器源码 | `E:\mc GC\epicterrain-bds\inject\etn_gen.c` |
| 核心引擎源码 | `E:\mc GC\epicterrain-bds\core\`（df.c / namednoise.c / md5.c / biome.c / surface.c / wg_load.c + vendor/） |
| 目标服务器 | `D:\bedrock-server-1.26.65.1\`（BDS **1.26.65.1**） |
| 世界 | `D:\bedrock-server-1.26.65.1\worlds\EpicNew`（level-name=EpicNew） |
| 编译器 | `E:\mc GC\epicterrain-bds\vendor\llvm-mingw-20261202-ucrt-x86_64\bin\clang.exe` |
| MinHook | `E:\mc GC\epicterrain-bds\vendor\minhook-master` |
| 注入器 | `E:\mc GC\epicterrain-bds\inject\injector.exe`（启动+注入）/ `inject_pid.exe`（注入运行中进程） |

**生成器读取的数据（硬编码绝对路径，在 etn_gen.c init 中）：**
- manifest：`E:\mc GC\epicterrain-bds\core\manifest.txt`
- noise_settings：`E:\mc GC\data\epicterrain\data\minecraft\worldgen\noise_settings\overworld.json`
- dimension：`E:\mc GC\data\epicterrain\data\minecraft\dimension\overworld.json`
- 世界种子：运行时从 `<服务器CWD>\worlds\<level-name>\level.dat` 的 `RandomSeed` 读取。

## 3. 版本与 RVA（版本锁定！）

RVA 写死在 `etn_gen.c` 顶部，对应 **BDS 1.26.65.1 / 1.26.66.1**（两版二进制几乎相同，RVA 通用）：

```
RVA_LOADCHUNK     0x085C8660   OverworldGenerator::loadChunk
RVA_GETBLOCK      0x0311E960   LevelChunk::getBlock
RVA_SETBLOCK      0x0311F8C0   LevelChunk::setBlockSimple
RVA_RECOMPUTE_HM  0x03136230   LevelChunk::recomputeHeightMap
RVA_GETBIOME      0x031335C0   LevelChunk::getBiome
RVA_SETBIOME      0x03133A10   LevelChunk::_setBiome
RVA_LOOKUPBIOME   0x03AF1A40   BiomeRegistry::lookupByName
```
`Level::getBiomeRegistry` 经 **ILevel vtable 槽位 85**（虚函数，Level 指针取自 LevelChunk+80）。

> **换 BDS 版本 = RVA 失效 = 地形退回原版或崩溃。** 必须用 `tools/port_651.py`（特征码移植）重新定位 RVA 后再改 `etn_gen.c` 重编译。切勿凭空改 RVA。

## 4. 正确启动 / 注入流程

**一键（推荐）：** 双击 `E:\mc GC\epicterrain-bds\inject\run_epicnew.bat` → 点 UAC「是」。
脚本自动：提权 → 启动 EpicNew 服务器 → 注入生成器。日志写 `inject\run_result.log` 和 `D:\bedrock-server-1.26.65.1\etn_gen.log`。

**仅注入（服务器已在跑）：** 右键管理员运行 `inject_etn.bat`（或双击 `注入生成器.bat` 点 UAC）。

**成功标志：** `etn_gen.log` 出现 `hook installed` 和 `gen #...`，`seed: level=EpicNew seed=...`。

> **D 盘服务器目录需管理员权限写入。** 非提权启动会 LevelDB「Permission denied」且注入「VirtualAllocEx fail 5」。务必提权。

## 5. 严禁修改项（改了就会坏）

| 配置 / 文件 | 必须保持 | 改了会怎样 |
|---|---|---|
| `server.properties` → `client-side-chunk-generation-enabled` | **false** | 设 true 会让客户端用原版噪声自生成附近区块，**覆盖 EpicTerrain**（表现为"靠近大陆变海洋/原版"） |
| `etn_gen.c` 的 `#define RVA_*` | 与当前 BDS 版本匹配 | 乱改 → hook 挂错 → 地形原版或崩溃 |
| `etn_gen.c` init 的数据路径 | 指向存在的 manifest/noise_settings/dimension | 路径错 → 生成器加载失败 → 无地形替换 |
| `core\manifest.txt` 及 `data\epicterrain\` 数据 | 完整保留 | 缺失 → DF 图加载失败 |
| `server.properties` → `level-name` | 改动需知种子从该世界 level.dat 读 | 随意改名 → 读到错误种子或新世界 |
| `transport` | 当前 BDS 默认即可 | 1.26.66+ 强制 nethernet；乱设 raknet 会报 TRANSPORT ERROR |
| 生成器 DLL 注入状态 | 服务器运行期间保持注入 | 重启后未注入 → 地形原版 |

**其它注意：**
- `online-mode=false`、`texturepack-required=false`、`view-distance=32` 是为联机/观感调的，非必需但建议保留。
- 不要删除 `inject\` 下的 `.bat/.ps1`（启动/注入入口）。
- `inject\` 里的 `diagmod/dumpmod/enum/harvest/regtest/resolve*.dll`、`etn_hook.dll` 是**调试残留**，可忽略，勿当作主 DLL。主 DLL 只有 **etn_gen.dll**。

## 6. 常见故障速查

| 现象 | 原因 | 处理 |
|---|---|---|
| 地形变回原版 | 重启后没注入 / RVA 与版本不符 / 数据路径错 | 重新注入；核对版本与 RVA；查 etn_gen.log |
| 靠近大陆变海洋 | client-side-chunk-generation=true | 改 false 重启 |
| 注入 VirtualAllocEx fail 5 | 权限不足 | 提权运行注入脚本 |
| LevelDB Permission denied | 非提权启动 D 盘服务器 | 提权启动 |
| 客户端 InitialConnection-149 | 穿透/传输协议问题（NetherNet） | 见穿透说明，与生成器无关 |
| etn_gen.log 无 hook installed | DLL 没注入或加载失败 | 查 inject 日志、数据路径 |

## 7. 重新编译（仅源码改动后）

```powershell
$cc='E:\mc GC\epicterrain-bds\vendor\llvm-mingw-20261202-ucrt-x86_64\bin\clang.exe'
$core='E:\mc GC\epicterrain-bds\core'; $mh='E:\mc GC\epicterrain-bds\vendor\minhook-master'
$env:TMP='E:\mc GC\epicterrain-bds\tmp'; $env:TEMP=$env:TMP
cd 'E:\mc GC\epicterrain-bds\inject'
& $cc -O2 -shared -o etn_gen.dll etn_gen.c "$core\df.c" "$core\namednoise.c" "$core\md5.c" `
  "$core\biome.c" "$core\surface.c" "$core\wg_load.c" "$core\vendor\noise.c" "$core\vendor\cJSON.c" `
  "$mh\src\hook.c" "$mh\src\buffer.c" "$mh\src\trampoline.c" "$mh\src\hde\hde64.c" `
  -I"$core" -I"$mh\include" -I"$mh\src"
```
编译后需重新注入运行中的服务器（或重启）。

## 8. 移植到新 BDS 版本

1. 用 `tools/port_651.py`（改 SRC/DST 路径与源 RVA）做特征码移植，得新版本 RVA。
2. 核对 `getBiomeRegistry` vtable 槽位（可能变）。
3. 更新 `etn_gen.c` 的 `#define RVA_*`，重编译，注入验证。

---

**一句话总结：保持 client-side-chunk-generation=false、RVA 匹配 BDS 版本、数据路径有效、每次重启后提权重新注入。其余别乱动。**