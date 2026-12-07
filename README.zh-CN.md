# 细胞分裂5：断罪 — Nintendo Switch

[English](README.md) | **中文** · [逆向记录](docs/RE_NOTES.md) · [移植状态](docs/PORT_STATUS.md)

Gameloft《汤姆·克兰西之细胞分裂5：断罪》**Android 3.2.2 版**
（`com.gameloft.android.GAND.GloftSCHP`）的非官方 Switch 移植。游戏自带的
32 位 ARM 引擎（`libschp.so`）以 **AArch32 原生**运行在大气层上，底下是
libnx32，图形走 Mesa 的 nouveau 驱动。没有模拟器，也没有 Java 虚拟机——
跑的就是游戏自己的代码。

```
64 位启动器 NRO  ──安装──▶  32 位游戏程序（ExeFS override）
      (libnx)                    libnx32 + 32 位 Mesa（nouveau）
```

引擎是 Gameloft 自研的 Irrlicht 分支，和《近地联盟先遣队》《现代战争：沙漠风暴》
同一家族。它是**纯 OpenGL ES 1.1 固定管线**：95 个 `gl*` 导入，一个着色器调用都没有。
引擎期待的 Java 层由 C 实现应答：所有 JNI 回调都由一张方法表接住，资源读取、
音频、设备查询都靠它。

## 状态

版本 **0.0.1**。已经验证的与还没验证的，都在这里：

| | |
|---|---|
| 32 位游戏程序（NSO + NPDM + NSP） | 构建通过；`check_nso.py` / `check_npdm.py` 通过 |
| 64 位启动器 NRO | 构建通过，图标已嵌入 |
| 导入表绑定 | 187 个导入，**187 全部绑定，0 缺失**（95 个 `gl*` 交给 GL 层） |
| 引擎符号 / Java 方法 | **20/20 个 native、50/50 个 Java 方法**全部找到（`tools/check_port.py`） |
| 启动序列 | **从 classes.dex 逐条还原**，见 `docs/analysis/B_java_layer.md` |
| 实机运行 | **尚未**——本次移植没有使用真机验证 |

报问题前请先看 [docs/PORT_STATUS.md](docs/PORT_STATUS.md)：那里写清楚了哪些是从游戏里
读出来的、哪些是移植层的决定。

## 需要准备

* 游戏 APK —— **armeabi-v7a** 版，内含
  `lib/armeabi-v7a/libschp.so`（3.2.2 版为 4 371 571 字节）。
* 游戏数据，约 **420 MB**，目录名保持手机上的原名：`gameloft/games/SCHP/`。
* 一台支持 32 位自制程序的大气层 Switch，以及能安装 forwarder 的启动器
  （sphaira 或等价物）。

本仓库不含任何游戏文件：没有 APK、没有数据、没有贴图。

## 安装

1. 把发布压缩包解到 SD 卡根目录，使 `sdmc:/switch/SplinterCellConviction_nx/` 下有
   NRO。
2. 把**你自己的**游戏文件放到 NRO 旁边：
   - APK（文件名随意，只要内含 `lib/armeabi-v7a/libschp.so`）；
   - 数据目录，保持手机上的结构：
     `gameloft/games/SCHP/data/{entities.pack, sprites.pack, menus.pack,
     strings.pack, particles.pack, location_01_malta.pack, …, sound/, igp/,
     intro/}`。
3. 从 Homebrew Menu 启动 `SplinterCellConviction_nx.nro`。首次启动会把它自己
   装成 HOME 菜单图标（大气层 ExeFS override）并直接启动，之后点图标即可。

```
sdmc:/switch/SplinterCellConviction_nx/
    SplinterCellConviction_nx.nro
    <你的游戏>.apk
    gameloft/games/SCHP/
        data/entities.pack  data/sprites.pack  data/menus.pack
        data/strings.pack   data/particles.pack  data/editor.pack
        data/location_01_malta.pack  … location_06_Whitehouse_interior.pack
        data/sound/raw_000.ogg … raw_680.ogg     （681 个）
        data/igp/  data/intro/  data/_save.dat  data/_settings.dat
```

引擎按手机上的原路径读取数据（`/sdcard/gameloft/games/SCHP/data/...`），运行时
把这个前缀映射进游戏目录，`source/schp_path.c` 再补上两条规则都不匹配的写法。

## 语言：默认简体中文

这份数据自带**简体中文**文本（`strings.pack` 里的 `*_CH.bin` / `*_CH.off`，外加
`font_message_ch.bsprite` 和 `font_3D_ch_SPACE_PVRTC` 字库），而引擎的字符串加载器
有八个语言槽：

```
0 英  1 法  2 德  3 西  4 意  5 日  6 韩  7 中
```

安卓的 Java 层只能给出 0–5，所以真机上永远到不了中文。移植层直接传 **7**，游戏
一启动就是中文；其余七个槽在 `config.ini` 的 `[game] language` 里一行就能换，
`auto` 跟随主机语言。这里没有任何翻译或补丁——用的是游戏自带的中文文本。

## 操作

游戏的交互全部在屏幕上的 **HUD** 上，因此每个 Switch 按键都是一次"控件位置的触摸"
（或按键），坐标系用引擎自己的 854×480（Xperia Play 的分辨率）——和手机 `onTouchEvent` 转发的东西完全一致
（`nativeOnTouch(source, type, x, 540-y, pointerId)`）。

| Switch | 动作 | 对应控件 |
|---|---|---|
| **左摇杆** | 移动 | 左下移动摇杆，中心 (110, 370) |
| **右摇杆** | 视角 | 空白处拖动，中心 (427, 240) |
| **ZR** | 开火 | (742, 380) |
| **ZL** | 瞄准 | (800, 300) |
| **B** | 下蹲 / 贴掩体 | (700, 430) |
| **A** | 互动 / 动作 | (790, 430) |
| **X** | 跳跃 / 攀爬 | (640, 440) |
| **Y** | 换弹 | 右上武器图标 (795, 24) |
| **+** | 暂停 | (30, 24) |
| **−** | Android BACK | 键码 4 |
| **十字键** | Android 十字键 | 键码 19/20/21/22 |
| **触摸屏** | 菜单 | 直接透传 |

这些 HUD 坐标是按同族引擎的布局给的初值，没有在真机上量过。全部可在 `config.ini`
的 `[controls]` 里改，哪个控件偏几个像素改配置即可，不用重新编译。

## 图标

启动器 NRO 的图标取自游戏自己的 APK —— Sam Fisher 的头像加
"Tom Clancy's / HD / Splinter Cell Conviction" 字样，即
`res/drawable/icon.png`（170×170 RGBA，四角是透明的）。透明角按黑色合成
（和隔壁各移植在 HOME 菜单上的样子一致），放大到 512×512 时做了一次轻微锐化，
因为 170 px 直接放大偏软。

```sh
python3 tools/make_icon.py          # 需要 Pillow；读 work/apk 里的 APK
./launcher/build.sh                 # 把图标打进 launcher/SplinterCellConviction_nx.nro
```

`launcher/icon.jpg` 已提交进仓库，所以没有 Pillow 也能构建；只有重新生成才需要
（`--apk`、`--size`、`--background`、`--quality`）。
## config.ini

首次启动时写在 NRO 旁边。

| 选项 | |
|---|---|
| `[display] resolution` | `720`、`1080` 或 `auto` |
| `[display] fps` | `60` 或 `30` |
| `[display] engine_width` / `engine_height` | 告诉引擎的表面尺寸（854×480，Xperia Play 的分辨率） |
| `[game] language` | `ch`（默认）、`en fr de es it jp kr`，或 `auto` |
| `[game] device_profile` | `GameRenderer.isMotoPhone()` 的返回值：**14** = Xperia Play R800 |
| `[controls]` | 各 HUD 坐标、`look_sensitivity`、`invert_y`、`deadzone` |
| `[debug] log_java_calls`、`show_buttons`、`boot_log_on_screen` | 诊断开关 |

## 构建

需要 devkitPro（devkitARM + devkitA64）、MSYS2、`$(DEVKITPRO)/libnx32`，以及
`portlibs32/` 里的 32 位 Mesa 20.1（隔壁移植项目的 `deps/`、`portlibs32/` 里都有）。

```sh
./build.sh              # 32 位游戏程序 → SplinterCellConviction_nx.nsp
./launcher/build.sh     # 64 位启动器 NRO → launcher/SplinterCellConviction_nx.nro
./package.sh            # 两者 + dist/SplinterCellConviction_nx_sd_v<版本>.zip
```

`build.sh` 最后自动跑产物检查（`tools/check_nso.py`、`tools/check_npdm.py`），
APK 已解到 `work/apk` 时还会跑 `tools/check_port.py`：NSO 有问题或引擎符号拼错，
构建直接失败，而不是等到机器上。

导入表是生成的：`tools/gen_needed.py` 从 APK 的库刷新 `tools/imports_needed.txt`，
`tools/gen_imports_local.py` 生成 `source/imports.c`。

## 实现要点

| 目录 | |
|---|---|
| `source/` | 移植层：启动序列、JNI 应答、GL、PVRTC、音频、输入、配置 |
| `launcher/` | 64 位 NRO，负责安装并启动 32 位程序 |
| `runtime/` | 本移植所基于的 android32/dcr32 运行时（vendored） |
| `portlibs32/` | 为 AArch32 交叉编译的 Mesa 20.1（nouveau） |
| `tools/` | 构建、打包、校验与分析小工具 |
| `docs/` | 从 APK 和引擎里读出来的东西，以及移植状态 |

引擎被告知屏幕是 Xperia Play 的 854×480（这份数据就是按它做的），移植层把窗口帧缓冲上的
`glViewport`/`glScissor` 放大 1.333 倍填满 1280×720（两者都是 16:9）。

**贴图。** `.pack` 就是普通 ZIP，由引擎自己的 `CZipReader` 读取。里面两种格式：

* 普通 TGA（菜单、精灵、粒子）：18 字节头，24 或 32 bpp，走 `glTexImage2D`，
  `GL_RGBA`/`GL_UNSIGNED_BYTE`；
* **PVRTC 4 bpp**（`location_*.pack` 里的全部 589 张贴图），外层是 `BTEXpvr`
  包装：Switch 的 GPU 采不了 PVRTC，Mesa 也没有
  `GL_IMG_texture_compression_pvrtc`，所以由 `source/schp_pvrtc.c` 解码成 RGBA8
  再上传（`source/schp_gl.c`）。

**视频。** 分两层，按顺序：

* 移植层在引擎第一帧之前播放 **`Intro.mjpeg`**（`source/schp_intro.c`），
  用你自己的视频生成：

  ```sh
  python3 tools/make_intro.py Intro.mp4 Intro.mjpeg
  ```

  按任意键或触摸跳过；`[video] skip_intro = true` 完全跳过。没有这个文件就直接
  进引擎。
* 之后引擎播放**它自己的 LOGO 序列**——`sprites.pack` 里的 `logo_splash` /
  `ubisoft` 精灵，由 GameIntro 状态绘制，所以 Gameloft/Ubisoft 的标志紧跟在影片
  之后。引擎另外会询问的两段 MP4（`loadMovie` / `isVideoCompleted`）需要手机上
  的 MediaPlayer，本机没有，因此一律回答"已结束"。

**音频。** Java 层用 SoundPool + 每个 id 一个 MediaPlayer 播放
`data/sound/raw_%03d.ogg`；移植层按需解码这些 Ogg（`stb_vorbis`），放进 LRU 缓存，
以 48 kHz 立体声混到 audout（`source/schp_audio.c`）。Java 的音量模型保留：
`playSoundBig` 的音量大于 512 时取 0.8，否则取 0.1，再乘分组音量
（1 = 音乐，2 = 音效）。`config.ini` 的 `[audio] master` 可以整体提音量。

其余细节在 `docs/RE_NOTES.md`：从 `classes.dex` 还原的启动序列、从反汇编里找到的
JNI 方法表、pack 与贴图格式、操作映射。

## 致谢

* [android32 / dcr32](https://github.com/aks796/android32) —— 本移植所基于的 32 位运行时。
* 参照的兄弟项目：`RainbowSixVanguard_nx`（移植层的结构、GL/输入/配置约定）、
  `nova_nx` 与 `MC2BP_NX`（MJPEG 片头播放器、PVRTC 解码器，以及同族引擎的
  GLES 1.1 处理）。
* Mesa（nouveau）、libnx32、libnx、devkitPro。
* `stb_vorbis`、`stb_image`（public domain）。

《汤姆·克兰西之细胞分裂5：断罪》及其素材版权归 Gameloft / Ubisoft 所有。本仓库
不含任何游戏文件；移植层自身代码为 MIT，见 [LICENSE](LICENSE)。
