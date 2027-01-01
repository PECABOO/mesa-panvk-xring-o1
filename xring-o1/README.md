# XRING O1 / Mali-G925-Immortalis MC16 (`mali_kbase`) Reuse Kit

[简体中文](#简体中文) | [English](#english)

> **License / 许可证**: MIT (`SPDX-License-Identifier: MIT`), matching Mesa and upstream [`Alhkxsj/mesa`](https://github.com/Alhkxsj/mesa).

---

## 简体中文

本仓库是 [`Alhkxsj/mesa`](https://github.com/Alhkxsj/mesa) 的下游分叉，面向 **Xiaomi Pad 7 Ultra（XRING O1 / Mali-G925-Immortalis MC16，`mali_kbase` UAPI 1.30）**：

- **`main` 分支**：干净镜像 `Alhkxsj/mesa` 上游 `main`（当前基线：`cf5d55b6f4`）。
- **`xring-o1` 分支（默认分支）**：在 `main` 之上叠加 7 个独立 MIT 补丁 + 本目录（补丁副本、一键构建脚本、说明文档），可直接克隆构建 **PanVK + Zink/kopper** 与 **Native Gallium Panfrost** 统一驱动树。
- **历史分支与归档标签**：
  - `archive/kbase-20261206` 标签保存旧版 `xring-o1`（`d8402859d0`）。
  - `archive/xring-o1-31831f0c` 分支保存上一版 `main@31831f0cda` 上的 8 补丁栈。
  - 旧分支 `xring-o1-native-panfrost`（`7e6aeeb847`）已被统一的 `xring-o1` 分支取代，仅作历史对照保留。

> 上游 `Alhkxsj/mesa` 的 `d7d33b99..cf5d55b6f4` 已合入早期 12 个 XRING O1 补丁中的 9 个，以及本仓库先前携带的旧 `0007`（`24c73b23`）和 `0008`（`8a7601d2`）。当前共保留 7 个重基 MIT 补丁（`0001..0006` 及新增的防御性 `0007`，均经 `git am` 与正逆向 `patch -p1 --fuzz=0` 验证）。

### 补丁栈（`xring-o1/patches/`）

| 补丁 | 说明 | 环境变量开关 |
|---|---|---|
| `0001-panfrost-kbase-skip-112-byte-CSG_CREATE-probe-on-16-.patch` | 16 核 G925（`PAN_PROD_ID(13, 8, 0)`）自动跳过 `0xc070803a` 112 字节 `CSG_CREATE` 探测，避免 dmesg 刷屏 | `PANVK_KBASE_CSG_CREATE_1_18=0/1` |
| `0002-xring-o1-export-and-import-kbase-sync_file-fences.patch` | P0：为 Gallium Panfrost on kbase 启用 `sync_file` 原生围栏导入/导出（`EGL_ANDROID_native_fence_sync`） | `PANFROST_KBASE_SYNC_FD=1`（默认开，`=0` 回退） |
| `0003-xring-o1-batch-KCPU-fence-export-widen-non-OOM-fast-.patch` | P1-A：KCPU `[CQS_WAIT, FENCE_SIGNAL]` 单 ioctl 批量入队（不支持时自动回落双次入队）；P1-B：非 OOM 快路径放宽至 4096×4096 | `PANFROST_KBASE_KCPU_BATCH=1`、`PANFROST_KBASE_FAST_BATCH_4K=1`、`PANFROST_KBASE_LOG_FAST_BATCH=1` |
| `0004-panvk-emit-fragment-job-for-resolve-only-empty-rende.patch` | PanVK：`CmdEndRendering2KHR` 对仅含 resolve 的空 render pass 发射 fragment job，修复目标未 resolve | 默认启用 |
| `0005-panvk-kbase-gate-VK_EXT_multisampled_render_to_singl.patch` | PanVK/kbase：在非 Android 主机将 `VK_EXT_multisampled_render_to_single_sampled` 设为 opt-in | `PANVK_KBASE_MSRTSS=0/1`（Linux 默认 `0`） |
| `0006-panvk-kbase-add-PANVK_KBASE_WLS_PAD-guard-for-small-.patch` | PanVK/kbase：对 `0 < wls_size <= 4096` 的小 compute WLS 分配补齐至 `pan_wls_adjust_size(wls_size) * 2` | `PANVK_KBASE_WLS_PAD=0/1`（Linux 默认 `1`） |
| `0007-panfrost-defensive-tile-range-fault-hardening.patch` | Panfrost：面向 release（`NDEBUG`）构建的 `TILE_RANGE_FAULT`（`CS_FAULT 0x59`）防御性加固：`panfrost_batch_union_scissor()` 忽略空/反向矩形；仅当与 `KHR_partial_update` damage 的交集非空时才收窄 `draw_extent`；`emit_fragment_job()` 将空/反向 batch bbox 归一化为 framebuffer 内有效 1×1 区域（无可用区域则提前返回）；`panfrost_draw_fullscreen()` 遵守 `batch->scissor_culls_everything` | 默认启用（无环境变量开关） |

> 上游 `cf5d55b6f4` 已将 `PANFROST_KBASE_GL_DEFAULT` 默认行为切换为原生 Panfrost GL 4.6；如需默认走 PanVK+Zink，请设置 `PANFROST_KBASE_GL_DEFAULT=zink` 或 `MESA_LOADER_DRIVER_OVERRIDE=zink`。旧 `0007`（`24c73b23`）与 `0008`（`8a7601d2`）已合入上游主线并退休；当前补丁栈中的 `0007-panfrost-defensive-tile-range-fault-hardening.patch` 是新增的防御性加固补丁。

### 快速复用

**方式 1：直接克隆默认分支 `xring-o1` 并构建**

```bash
git clone https://github.com/PECABOO/mesa-panvk-xring-o1.git
cd mesa-panvk-xring-o1

# 预览命令（不执行）
./xring-o1/build-xring-o1.sh --both --dry-run

# 构建统一树（PanVK + Native Panfrost + Zink）
./xring-o1/build-xring-o1.sh --both --prefix /opt/u2604-mesa-xring-o1 --install

# 仅构建 PanVK + Zink/kopper
./xring-o1/build-xring-o1.sh --panvk --prefix /opt/u2604-panvk --install

# 仅构建 Native Gallium Panfrost
./xring-o1/build-xring-o1.sh --panfrost --prefix /opt/u2604-panfrost-exp --install

# 交叉编译（无 target LLVM 时追加 --no-llvm）
./xring-o1/build-xring-o1.sh --both --prefix /opt/u2604-mesa-xring-o1 \
  --cross-file /path/to/aarch64-cross.ini --no-llvm
```

**方式 2：将补丁栈应用到未来的 `Alhkxsj/mesa` 检出**

```bash
git clone https://github.com/Alhkxsj/mesa.git mesa-kbase
cd mesa-kbase
git am /path/to/mesa-panvk-xring-o1/xring-o1/patches/*.patch
```

（该目录为标准 `git format-patch` mbox 格式，同时兼容 `git am` 与 `patch -p1`。）

### 手动 Meson 构建命令

> 注意：`Alhkxsj/mesa` 当前基线使用 `-Dpanfrost-kmds=kbase,panthor`（旧版为 `-Dpan-kmod-backends`）。

```bash
# PanVK + Zink/kopper
meson setup build-panvk . \
  -Dprefix=/opt/u2604-panvk -Dlibdir=lib \
  -Dplatforms=wayland,x11 \
  -Dvulkan-drivers=panfrost -Dgallium-drivers=zink \
  -Dpanfrost-kmds=kbase,panthor \
  -Dopengl=true -Dgles1=enabled -Dgles2=enabled -Degl=enabled \
  -Dglx=dri -Dglvnd=enabled -Dglvnd-vendor-name=mesa \
  -Dllvm=enabled -Dgbm=enabled -Dxmlconfig=enabled \
  -Dvalgrind=disabled -Dbuild-tests=true \
  -Dbuildtype=debugoptimized -Doptimization=3 -Db_ndebug=true
ninja -C build-panvk -j"$(nproc)"
meson test -C build-panvk --suite pan-kmod-host --print-errorlogs

# Native Gallium Panfrost + PanVK 统一树
meson setup build-panfrost . \
  -Dprefix=/opt/u2604-panfrost-exp -Dlibdir=lib \
  -Dplatforms=wayland,x11 \
  -Dvulkan-drivers=panfrost -Dgallium-drivers=panfrost,zink \
  -Dpanfrost-kmds=kbase,panthor \
  -Dopengl=true -Dgles1=enabled -Dgles2=enabled -Degl=enabled \
  -Dglx=dri -Dglvnd=enabled -Dglvnd-vendor-name=mesa \
  -Dllvm=enabled -Dgbm=enabled -Dxmlconfig=enabled \
  -Dvalgrind=disabled -Dbuild-tests=true \
  -Dbuildtype=debugoptimized -Doptimization=3 -Db_ndebug=true
ninja -C build-panfrost -j"$(nproc)"
```

### 运行时环境变量

XRING O1 **不是** MediaTek 平台，运行 PanVK 时请务必关闭 MTK 专属探测与 `panvk-kbase-powerd` 仲裁：

```bash
# 必选 / 推荐（PanVK 与 Native Panfrost 通用）
export PANVK_KBASE_MTK_PROFILE=off
export PANVK_KBASE_MTK_BOOST=0
export PANVK_KBASE_DDR_BOOST=0
export PANVK_KBASE_MEM_GROUP=0
export PAN_KMOD_RESTRICT_TO_BACKENDS=kbase
export PANVK_KBASE_DEVICE=/dev/mali0
export PANFROST_KBASE_DEVICE=/dev/mali0

# XWayland 24.x DRI3/Present 推荐
export PANVK_KBASE_DRI3_IDLE_FENCE=1

# 补丁开关（均为默认启用，可设 0 做 A/B 对照）
export PANFROST_KBASE_SYNC_FD=1          # P0 sync_file fence 导入/导出
export PANFROST_KBASE_KCPU_BATCH=1       # P1-A KCPU 单 ioctl 批量入队
export PANFROST_KBASE_FAST_BATCH_4K=1    # P1-B 非 OOM 快路径放宽至 4096×4096
# export PANVK_KBASE_CSG_CREATE_1_18=1   # 可选覆盖：1=跳过112B探测，0=强制探测
# export PANFROST_KBASE_LOG_FAST_BATCH=1 # 可选诊断：打印快路径命中/跳过计数
```

### 致谢

- [`Alhkxsj/mesa`](https://github.com/Alhkxsj/mesa)：`mali_kbase` CSF PanVK / Zink / Native Panfrost 后端上游实现。
- [Mesa 3D](https://www.mesa3d.org/)：开源图形驱动项目。

---

## English

Downstream fork of [`Alhkxsj/mesa`](https://github.com/Alhkxsj/mesa) for **Xiaomi Pad 7 Ultra (XRING O1 / Mali-G925-Immortalis MC16, `mali_kbase` UAPI 1.30)**.

### Branches & Tags

- **`main`**: clean mirror of upstream `Alhkxsj/mesa` `main` (currently `cf5d55b6f4`).
- **`xring-o1` (default branch)**: unified, ready-to-build PanVK + Native Gallium Panfrost + Zink tree carrying the 7 rebased MIT patches plus this reuse kit (`xring-o1/patches/`, `xring-o1/build-xring-o1.sh`, `xring-o1/README.md`).
- **`archive/kbase-20261206`** tag: preserves the previous `xring-o1` tip (`d8402859d0`).
- **`archive/xring-o1-31831f0c`** branch: preserves the previous 8-patch stack on `main@31831f0cda`.
- **`xring-o1-native-panfrost`** (`7e6aeeb847`): superseded by the unified `xring-o1` branch; kept for historical reference.

9 of the earlier 12 XRING O1 patches plus the older `0007` (`24c73b23`) and `0008` (`8a7601d2`) have been merged or superseded in `Alhkxsj/mesa` (`d7d33b99..cf5d55b6f4`). 7 MIT patches remain in `xring-o1/patches/` (`0001..0006` plus the new defensive `0007`).

### Patch Stack (`xring-o1/patches/`)

1. `0001-panfrost-kbase-skip-112-byte-CSG_CREATE-probe-on-16-.patch` — Skip the 112-byte `CSG_CREATE` (`0xc070803a`) probe on 16-core G925 (`PAN_PROD_ID(13, 8, 0)`) to avoid dmesg spam; keeps `PANVK_KBASE_CSG_CREATE_1_18=0/1` override.
2. `0002-xring-o1-export-and-import-kbase-sync_file-fences.patch` — P0: Enable `sync_file` native fence import/export (`EGL_ANDROID_native_fence_sync`) for Gallium Panfrost on kbase (`PANFROST_KBASE_SYNC_FD`, default on).
3. `0003-xring-o1-batch-KCPU-fence-export-widen-non-OOM-fast-.patch` — P1-A: Batch `[CQS_WAIT_OPERATION, FENCE_SIGNAL]` in one KCPU enqueue ioctl with automatic fallback (`PANFROST_KBASE_KCPU_BATCH`, default on). P1-B: Widen the guaranteed non-OOM fast-path FB ceiling to `4096x4096` (`PANFROST_KBASE_FAST_BATCH_4K`, default on; `PANFROST_KBASE_LOG_FAST_BATCH=1` logs hit/skip counts).
4. `0004-panvk-emit-fragment-job-for-resolve-only-empty-rende.patch` — PanVK: Treat active tile-internal resolve targets like clear attachments in `CmdEndRendering2KHR` so resolve-only empty render passes still emit a fragment job.
5. `0005-panvk-kbase-gate-VK_EXT_multisampled_render_to_singl.patch` — PanVK/kbase: Gate `VK_EXT_multisampled_render_to_single_sampled` behind `PANVK_KBASE_MSRTSS` (default off on non-Android Linux, on on Android).
6. `0006-panvk-kbase-add-PANVK_KBASE_WLS_PAD-guard-for-small-.patch` — PanVK/kbase: Guard small (`0 < wls_size <= 4096`) compute WLS allocations by padding to `pan_wls_adjust_size(wls_size) * 2` behind `PANVK_KBASE_WLS_PAD` (default on on non-Android Linux).
7. `0007-panfrost-defensive-tile-range-fault-hardening.patch` — Panfrost: Release-safe (`NDEBUG`) `TILE_RANGE_FAULT` (`CS_FAULT 0x59`) hardening: ignore empty/inverted rectangles in `panfrost_batch_union_scissor()`, only narrow `draw_extent` to the `KHR_partial_update` damage extent when the intersection is non-empty, clamp an empty/inverted batch bbox to a valid 1x1 region inside the framebuffer (returning early if the framebuffer has no drawable area), and return early in `panfrost_draw_fullscreen()` when `batch->scissor_culls_everything` is set. Enabled by default (no environment variable toggle).

> Upstream `cf5d55b6f4` flips the default kbase GL driver to native Panfrost GL 4.6; set `PANFROST_KBASE_GL_DEFAULT=zink` or `MESA_LOADER_DRIVER_OVERRIDE=zink` to keep PanVK+Zink as default. The older `0007` (`24c73b23`) and `0008` (`8a7601d2`) are now upstream and retired; the `0007-panfrost-defensive-tile-range-fault-hardening.patch` in the current patch stack is a separate defensive hardening patch.

### Quickstart

```bash
# Option 1: clone default branch (xring-o1) and build
git clone https://github.com/PECABOO/mesa-panvk-xring-o1.git
cd mesa-panvk-xring-o1
./xring-o1/build-xring-o1.sh --both --prefix /opt/u2604-mesa-xring-o1 --install
# Or build individually:
#   ./xring-o1/build-xring-o1.sh --panvk --prefix /opt/u2604-panvk --install
#   ./xring-o1/build-xring-o1.sh --panfrost --prefix /opt/u2604-panfrost-exp --install
# Add --dry-run to preview commands, or --cross-file <ini> --no-llvm for cross-builds.

# Option 2: replay the patch stack onto a future Alhkxsj/mesa checkout
git clone https://github.com/Alhkxsj/mesa.git mesa-kbase
cd mesa-kbase
git am /path/to/mesa-panvk-xring-o1/xring-o1/patches/*.patch
```

### Runtime Environment Variables

XRING O1 is **not** a MediaTek SoC; disable MTK-specific probing/DVFS when running PanVK:

```bash
export PANVK_KBASE_MTK_PROFILE=off
export PANVK_KBASE_MTK_BOOST=0
export PANVK_KBASE_DDR_BOOST=0
export PANVK_KBASE_MEM_GROUP=0
export PAN_KMOD_RESTRICT_TO_BACKENDS=kbase
export PANVK_KBASE_DEVICE=/dev/mali0
export PANFROST_KBASE_DEVICE=/dev/mali0
export PANVK_KBASE_DRI3_IDLE_FENCE=1

# XRING O1 patch toggles (all default to 1; set 0 for A/B testing)
export PANFROST_KBASE_SYNC_FD=1
export PANFROST_KBASE_KCPU_BATCH=1
export PANFROST_KBASE_FAST_BATCH_4K=1
# export PANVK_KBASE_CSG_CREATE_1_18=1
```

### Credits & License

- Upstream kbase backend: [`Alhkxsj/mesa`](https://github.com/Alhkxsj/mesa)
- Base project: [Mesa 3D](https://www.mesa3d.org/)
- License: MIT (`SPDX-License-Identifier: MIT`)
