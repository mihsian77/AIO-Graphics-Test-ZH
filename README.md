# AIO Graphics Test 中文版

Winlator / 各类 Android Wine 容器下的图形诊断和性能测试工具。一个 exe 放进容器就能跑，
覆盖 Vulkan、OpenGL、Direct3D 8/9/10/11/12、DirectDraw，自带 HDR 检测、磁盘测速、
GPU 信息查看和基准测试，不需要额外安装运行库。

这是 [The412Banner/AIO-Graphics-Test](https://github.com/The412Banner/AIO-Graphics-Test) 的中文分支，
针对 Winlator 触屏环境做了界面汉化、字体和窗口适配。

![AIO 图形测试中文版 v2.5.0 主界面](docs/images/main-ui.png)

*v2.5.0 主界面：Direct3D 11 旋转立方体与右侧测试列表（Wine 11 验证环境）*

## 下载

到 [Releases](https://github.com/mihsian77/AIO-Graphics-Test-ZH/releases) 页面下载最新的整合包
`AIO-Graphics-Test-CN-v2.5.1.zip`，解压后把整个 `AIO图形测试中文版` 目录放进容器即可。
Releases 页面只提供整合包这一个下载文件；旧版本 Release 仅作历史保留。

## 快速开始

1. 到 [Releases](https://github.com/mihsian77/AIO-Graphics-Test-ZH/releases) 下载最新整合包并解压。
2. 把 `AIO图形测试中文版` 目录复制到 Winlator 或其他 Android Wine 容器。
3. 64 位容器运行 `AIO-Graphics-Test-CN-64bit.exe`，32 位容器运行 `AIO-Graphics-Test-CN-32bit.exe`。
4. NPU 缩放器测试需要 64 位主程序和同目录的 `amd_fidelityfx_dx12.dll`；没有缩放器时退回普通拉伸。
5. `CursorTest.exe` 可单独运行，也可在主界面打开“光标测试”。

容器自带的 `vulkan-1.dll` 即可运行，不需要额外安装运行库或中文字体。

## 文件用途

| 文件 | 用途 |
| --- | --- |
| `AIO-Graphics-Test-CN-64bit.exe` | 64 位主程序，64 位 Wine 容器使用；支持全部测试和 NPU 缩放器测试 |
| `AIO-Graphics-Test-CN-32bit.exe` | 32 位主程序，32 位 Wine 容器使用；界面和测试项与 64 位版相同，不支持 NPU 缩放器测试 |
| `amd_fidelityfx_dx12.dll` | NPU 缩放器测试用的占位文件，需与 64 位 exe 同目录；缩放器本体由容器侧的 Bannerlator / DroidDeck 提供，不是 AMD 官方文件 |
| `CursorTest.exe` | 鼠标光标、GDI 文字、渐变、AlphaBlend 和 StretchBlt 绘制测试工具 |
| `使用说明.txt` | 包内简明使用说明 |

## 和原版区别

当前版本 `v2.5.1`，已并入上游 2.5.1 的功能：真实 GPU/驱动名称与渲染路径、DirectX 启动失败
错误码、磁盘测速取消与重复运行、基准测试 `最低 / 最高 / 1% 低` 结果行等。上游 2.5.1 修正了
基准测试统计：平均 FPS 计入每一帧（短帧不再被丢弃），`最高` FPS 改为连续 0.1 秒内的最高帧率，
`最低` FPS 仍为最慢单帧；同设备 DirectX 8–12 平均 FPS 可能高于 v2.5.0，对比时请使用同一版本。

- 界面、测试名、HDR 诊断面板、磁盘测速页、GPU 信息页汉化
- `CursorTest.exe`、`--classic` 旧版菜单、嵌入视口 HUD 与 NPU 独立窗口标题/状态条同样使用
  内嵌中文字体，不依赖容器是否安装中文字体
- 嵌入 Noto Sans CJK 中文字体子集，固定 1.5 倍字体图集，减少放大造成的糊边
- 去掉 Wine 下的双重标题栏，单窗口模式；窗口顶部区域可拖拽，默认尺寸适配手机容器
- CPU 信息在 Box64 环境下显示 ARM64，不显示无意义的 Cortex 核心名
- GPU 名称自动清理 Turnip/Qualcomm 前缀和 (TM) 等杂字符
- HDR 数值面板的滚动条支持触屏拖拽和点击跳转
- 磁盘测速可取消，缓存清除文件上限 2048 MB，启动时清理上次中断留下的残留
- 技术术语保留英文原名并在括号里加中文说明

## 界面

单窗口设计，右侧是测试列表，左侧是渲染区域：

- 左侧实时渲染选中的测试项，切换不用开新窗口；HUD 显示当前 API、实时 FPS 和帧时间曲线
- 底部信息栏显示分辨率、呈现模式、实际渲染路径（如 `Direct3D 11 -> DXVK -> Vulkan`）、
  GPU 和 CPU
- 支持列表/网格两种视图、深色/浅色主题和搜索过滤
- 全屏按钮或 F11 将当前测试切到无边框全屏，菜单和工具栏收起，HUD 保留
- 拖动窗口边缘时按比例重新适配画面，不拉伸
- 每个测试项都能用对应的命令行参数直接启动

`--classic` 保留经典 GDI 菜单，测试项与主界面一致：

![经典 GDI 菜单](docs/images/classic-menu.png)

*`--classic` 经典 GDI 性能测试页（v2.5.0 / Wine 11 验证环境）*

经典图形测试后端使用独立窗口与中文 HUD：

![Vulkan Phong 光照](docs/images/vulkan-phong.png)

*Vulkan Phong 光照经典后端与中文 HUD（v2.5.0 / Wine 11 验证环境）*

## 测试内容

**图形后端**：Vulkan、OpenGL、Direct3D 12/11/10/9/8、DirectDraw (DX7)。同一个立方体走
不同 API，方便定位哪个转换层出了问题；DirectX 测试启动失败时会显示具体错误码。

**D3D11 场景**：旋转立方体、纹理贴图、实例化绘制、曲面细分、计算着色器粒子、
几何着色器爆炸、原子操作、海豚、色带测试，以及 128 到 2048 不同压力级别的绘制测试。

**渲染演示**：自由视角、行星飞行、光线步进、海洋、曼德布洛特集、星云、太空、沙漠、
城市景观、卡通着色、材质捕获等。

**缩放测试**：组合测试卡、区域板、分辨率楔形、线条对角线、棋盘格、硬边、色带等。

**NPU 缩放器测试**：缩放测试 → NPU 缩放器测试（或 `--cube dx12 --scene npu`），D3D12 场景先以
低于窗口尺寸的分辨率绘制，带深度、运动矢量和相机抖动，再通过 AMD FidelityFX API 交给
Bannerlator / DroidDeck 的内置缩放器放大。未开启或没有缩放器时只做普通拉伸。支持
`--quality quality|balanced|performance|ultra`（默认 performance）、`--window`（1280x720 窗口）、
`--bench <秒>`；顶部状态行显示缩放器名称、渲染与输出分辨率、FPS 和放大耗时，空格暂停、
Esc 关闭。计时运行会写入 `AIO Results\Benchmark\AIO-Graphics-Test_npu_upscaler.txt`。

![D3D12 NPU 缩放器测试回退普通拉伸](docs/images/d3d12-npu.png)

*D3D12 场景在无缩放器响应时回退普通拉伸的实测画面（640x400 -> 1280x800，v2.5.0 / Wine 11 验证环境；不是 NPU 硬件缩放成功路径）*

**HDR 测试**：HDR10/scRGB/SDR 三种模式切换，亮度色块、PQ 渐变、色带对比、色域对比，
数值面板里有完整的 DXGI 交换链和 Vulkan 表面诊断信息。

**光标测试**：`CursorTest.exe` / `--cursortest`，显示彩色鼠标指针、阴影、尺寸、动画、标准
箭头和隐藏光标，并附带 GDI 文字、渐变、AlphaBlend、StretchBlt 绘制检查。

**工具**：GPU 信息（Vulkan + OpenGL 能力查询）、基准测试（多场景跑分记录，结果为
`最低 / 最高 / 1% 低` fps；平均 FPS 计入每一帧，`最高` 取连续 0.1 秒内的最高帧率）、
磁盘测速（顺序/随机读写，支持取消、真实闪存模式绕过缓存）。

## 已知限制

- 内嵌字体的字符集只覆盖界面用到的文字，驱动或系统返回的字符串里如果有生僻汉字，可能显示成空白
- 字体倍率固定 1.5 倍，不跟随容器 DPI 设置
- 真实闪存模式为了不把容器的 C: 盘写满，缓存清除文件封顶 2048 MB；设备 RAM 更大时读取数字可能偏高，写入数字始终准确
- 32 位 exe 的 NPU 缩放器测试只能显示普通拉伸，完整功能需要 64 位 exe 和同目录 DLL

## 外部验证与反馈

以下为第三方公开记录，不是本仓的测试结论，仅作参考。

- 正向反馈：[everettjf/PocketNT#362](https://github.com/everettjf/PocketNT/issues/362)（2026-12-28）报告在 Samsung Galaxy A15 4G（Helio G99 / Mali-G57 MC2，Android 17，PocketNT 0.2.6）上运行上游 AIO Graphics Test v2.5.1：OpenGL、Direct3D 10、Direct3D 11 旋转立方体均可运行，Direct3D 11 Instanced 512x 约 69 FPS，Compute Particles 约 48 FPS，其余场景约 40–70 FPS。该记录测的是上游原版，不是本仓中文构建。
- 待定位反馈：[nanofuxion/hyperwin#9](https://github.com/nanofuxion/hyperwin/issues/9)（2026-12-25 起，open）中，Pixel 11 Pro XL 用户报告 AIO 黑屏或海豚画面不刷新，后续给出 36,072 FPS 的异常读数；讨论认为可能是新帧没有显示到屏幕上，原因尚未确认。本仓暂无同环境复现证据。

## 命令行

参数与上游一致，例如：

```bash
AIO-Graphics-Test-CN-64bit.exe --cube dx11
AIO-Graphics-Test-CN-64bit.exe --cube dx11 --scene dolphin
AIO-Graphics-Test-CN-64bit.exe --sweep
AIO-Graphics-Test-CN-64bit.exe --classic
AIO-Graphics-Test-CN-64bit.exe --cursortest
```

完整参数表见上游 README 或 `--help` 输出。

## 编译

GitHub Actions 工作流 `.github/workflows/build-windows.yml` 使用 mingw-w64 交叉编译 64 位和
32 位 exe，并构建 `CursorTest.exe` 和 FidelityFX 占位 DLL。工作流与外部依赖固定到具体
commit SHA，构建产物由 `ui-smoke.yml` / `release.yml` 在 Wine + Xvfb 下跑冒烟测试。

## 源码结构

- `src/shell_imgui.cpp`：ImGui 单窗口外壳、测试菜单、HUD、信息栏
- `src/cube*.c`、`src/cube_gl.c`：各图形后端与嵌入渲染
- `src/disk.c`、`src/bench.c`、`src/gpuinfo.c`、`src/cpuinfo.c`：磁盘测速、基准测试、GPU/CPU 信息
- `src/menu.c`、`src/hud.c`：`--classic` 旧版菜单、独立窗口 HUD
- `tools/cursor-test/`：光标测试
- `tools/ffx-standin/`：FidelityFX 占位 DLL
- `tools/ui-smoke/`：Wine 冒烟测试
- `tools/gen_cjk_font.py`：中文字体子集生成

## 致谢与许可证

见 `CREDITS.md` 与 `LICENSE`。
