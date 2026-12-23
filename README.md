# AIO Graphics Test 中文版

Winlator / 各类 Android Wine 容器下的图形诊断和性能测试工具。一个 exe 丢进容器就能跑，
覆盖 Vulkan、OpenGL、Direct3D 8/9/10/11/12、DirectDraw，自带 HDR 检测、磁盘测速、
GPU 信息查看和基准测试，不需要额外装任何东西。

这是 [The412Banner/AIO-Graphics-Test](https://github.com/The412Banner/AIO-Graphics-Test) 的中文汉化分支，
针对 Winlator 触屏环境做了字体、窗口、UI 适配。

## 下载

到 [Releases](https://github.com/mihsian77/AIO-Graphics-Test-ZH/releases) 页面下载最新的
`AIO-Graphics-Test-CN-64bit.exe`（或 32bit 版本），放进容器直接运行，不用安装。
容器自带的 `vulkan-1.dll` 就能用。NPU 缩放器测试另需把 `amd_fidelityfx_dx12.dll`
放在 64 位 exe 同目录。

## 和原版的区别

本分支以上游某个早期版本为起点，现已并入上游 2.4.0 的功能（全屏、无人值守 `--sweep`、
Vulkan 呈现模式回退、缩放器测试、NPU 缩放器测试、Cursor 测试、窗口缩放期间重绘、
D3D8 在新版 DXVK 下的修复）。当前版本 `v2.4.0`，对应上游 2.4.0 功能集；本仓库按自己的
发布线发版，版本号与上游不保证一一对应。

- 界面、测试名、HDR 诊断面板、磁盘测速页、GPU 信息页汉化（程序内部报告文本仍是英文，界面上不展示）
- 嵌入 Noto Sans CJK 中文字体子集，不依赖容器里有没有中文字体，不会出现问号乱码
- Wine/Winlator 下按 1.5 倍分辨率构建字体图集，减少放大造成的糊边（固定倍数，不是 DPI 自适应）
- 去掉 Wine 下的双重标题栏，单窗口模式
- 窗口顶部区域可拖拽，默认尺寸适配手机容器分辨率
- CPU 信息在 Box64 环境下显示 ARM64，不报一堆无意义的 Cortex 核心名
- GPU 名称自动清理 Turnip/Qualcomm 前缀和 (TM) 等杂字符
- HDR 数值面板的滚动条支持触屏拖拽和点击跳转
- 磁盘测速可取消，缓存清除文件上限 2048 MB，启动时清理上次中断留下的残留
- 技术术语保留英文原名并在括号里加中文说明

## 界面

单窗口设计，右侧是测试列表，左侧是渲染区域：

- 左侧实时渲染选中的测试项，切换不用开新窗口
- HUD 显示当前 API、实时 FPS、帧时间曲线
- 底部信息栏显示分辨率、呈现模式、转换路径（比如 `d3d11 -> DXVK -> Turnip`）、GPU 和 CPU
- 支持列表/网格两种视图，深色/浅色主题
- 搜索框可以快速过滤测试项

## 测试内容

**图形后端**：Vulkan、OpenGL、Direct3D 12/11/10/9/8、DirectDraw (DX7)，
同一个立方体走不同 API，方便定位哪个转换层出了问题。

**D3D11 场景**：旋转立方体、纹理贴图、实例化绘制、曲面细分、计算着色器粒子、
几何着色器爆炸、原子操作、海豚、色带测试、不同压力级别的绘制测试。

**渲染演示**：自由视角、行星飞行、光线步进、海洋、曼德布洛特集、星云、
太空、沙漠、城市景观、卡通着色、材质捕获等。

**缩放测试**：组合测试卡、区域板、分辨率楔形、线条对角线、棋盘格、硬边、色带等。

**NPU 缩放器测试**：缩放测试 → NPU 缩放器测试（或 `--cube dx12 --scene npu`），D3D12 场景先以低于
窗口尺寸的分辨率绘制，带深度、运动矢量和相机抖动，再通过 AMD FidelityFX API 交给 Bannerlator /
DroidDeck 的内置缩放器（如 NPU 上的 FSR 4）放大。未开启或没有缩放器时只做普通拉伸，方便对比
开启前后的画面。支持 `--quality quality|balanced|performance|ultra`（默认 performance）、
`--window`（1280x720 窗口）、`--bench <秒>`；顶部状态行显示缩放器名称、渲染与输出分辨率、FPS 和
放大耗时，空格暂停、Esc 关闭。计时运行会写入 `AIO Results\Benchmark\AIO-Graphics-Test_npu_upscaler.txt`。
完整功能需要 64 位 exe 和同目录的 `amd_fidelityfx_dx12.dll`（自制占位 DLL，不是 AMD 文件）；
32 位 exe 只能显示普通拉伸。

**HDR 测试**：HDR10/scRGB/SDR 三种模式切换，亮度色块、PQ 渐变、色带对比、
色域对比，数值面板里有完整的 DXGI 交换链和 Vulkan 表面诊断信息。

**工具**：GPU 信息（Vulkan + OpenGL 能力查询）、基准测试（多场景跑分记录）、
磁盘测速（顺序/随机读写，支持真实闪存模式绕过缓存）。

## 已知限制

- 测试列表里显示的 fps 是上游带过来的参考值，不是本机实测，选中测试后左上角那个才是真实帧率
- 真实闪存模式为了不把容器的 C: 盘写满，缓存清除文件封顶 2048 MB；设备 RAM 更大时读取数字可能偏高，写入数字始终准确
- 内嵌字体的字符集只覆盖界面用到的文字，驱动或系统返回的字符串里如果有生僻汉字，可能显示成空白
- 字体倍率固定 1.5 倍，不跟随容器 DPI 设置
- NPU 缩放器测试的独立窗口标题和顶部状态条沿用 GDI 英文画法，避免缺少中文字体时显示成问号；主界面里的面板已是中文
- `--classic` 旧版菜单走系统 GDI 字体，容器里没装中文字体时中文会显示成问号；默认界面不受影响（用的是内嵌字体）

## 命令行

也可以命令行直接跑指定测试，参数和原版一致，比如：

```
AIO-Graphics-Test-CN-64bit.exe vulkan
AIO-Graphics-Test-CN-64bit.exe dx11 --scene spin
AIO-Graphics-Test-CN-64bit.exe --force-gl
AIO-Graphics-Test-CN-64bit.exe --cube dx12 --scene npu --quality performance --window
```

## 编译

用 GitHub Actions 自动构建，支持 x86_64 和 i686 双架构。本地编译需要 MinGW-w64，
具体编译参数看 `.github/workflows/build-windows.yml`。

发版走 `release.yml`：上传资产前先在 Wine + Xvfb 里把 64 位和 32 位 exe 各跑一遍，确认能出首帧再发布。
单独的界面检查可以手动触发 `ui-smoke.yml`，同样跑两个架构。

中文字体子集用 `tools/gen_cjk_font.py` 重新生成，需要系统装了 Noto Sans CJK 和 fonttools。
正文用 Regular，标题字重用 Medium，两个文件分开生成：

```bash
python3 tools/gen_cjk_font.py \
  --ttc /usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc \
  --font-number 2 --src src --out src/font_cjk.inc --symbol CJKFont
python3 tools/gen_cjk_font.py \
  --ttc /usr/share/fonts/opentype/noto/NotoSansCJK-Medium.ttc \
  --font-number 2 --src src --out src/font_cjk_med.inc --symbol CJKFontMed
```

## 源码结构

- `src/shell_imgui.cpp` — 主界面（ImGui shell、字体加载、窗口、测试列表、工具页）
- `src/hdr_scene.cpp` — HDR 测试卡和数值诊断面板
- `src/gpuinfo.c` — Vulkan / OpenGL 适配器信息查询
- `src/cube_d3d12_npu.c` — NPU 缩放器测试（D3D12 场景 + FidelityFX API）
- `tools/ffx-standin/` — `amd_fidelityfx_dx12.dll` 占位实现
- `src/cpuinfo.c` — CPU 和内存信息（含 Box64 检测）
- `src/font_cjk.inc`、`src/font_cjk_med.inc` — 嵌入的中文字体子集（正文 Regular / 标题 Medium，base85 + stb 压缩）
- `tools/gen_cjk_font.py` — 字体子集化脚本
- `tools/binary_to_compressed_c.cpp` — ImGui 官方字体编码工具

## 致谢

原版作者 [The412Banner](https://github.com/The412Banner)，
基于 Khronos [Vulkan-Tools vkcube](https://github.com/KhronosGroup/Vulkan-Tools)（Apache-2.0），
UI 用 [Dear ImGui](https://github.com/ocornut/imgui)，
中文字体用 [Noto Sans CJK](https://fonts.google.com/noto/specimen/Noto+Sans+SC)。
NPU 缩放器测试调用 [AMD FidelityFX API](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK)
（结构体声明来自公开 API，不包含 AMD 文件）；应用侧接口参考
[DroidDeck](https://github.com/Droid-Deck/DroidDeck) 的缩放器桥接实现。

## 许可证

Apache-2.0，和原版一致。
