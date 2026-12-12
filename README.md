<div align="center">

# ✨ 截止于 2026 年，全宇宙最好的「MacBook Air」

### LG gram Style 16 (`16Z90RS`) 黑苹果 · macOS Sequoia 15.8.2 · OpenCore 1.0.8

*1.25 kg 超轻极光白炫彩玻璃机身 · 16" 3.2K 120 Hz HDR OLED · 80 Wh 电池 · S0i3.0 97.7% 深度睡眠 · Wi-Fi 6 & 原生 AirDrop · 自研神经降噪内置麦与双维度性能/冷却 HUD*

[![macOS](https://img.shields.io/badge/macOS-Sequoia%2015.8.2%20(24H232)-0071E3?style=flat-square&logo=apple&logoColor=white)](#hardware-status)
[![OpenCore](https://img.shields.io/badge/OpenCore-1.0.8%20RELEASE-1F2937?style=flat-square)](#efi-details)
[![Display](https://img.shields.io/badge/Display-16%22%203.2K%20120Hz%20OLED%20EDR%202.0-7C3AED?style=flat-square)](#hardware-status)
[![Weight](https://img.shields.io/badge/Weight-1.25%20kg%20%7C%2080%20Wh-059669?style=flat-square)](#why-best-air)
[![S0ix](https://img.shields.io/badge/S0ix%20Standby-S0i3.0%2097.7%25-0284C7?style=flat-square)](#hardware-status)
[![AirDrop](https://img.shields.io/badge/Wi--Fi%206%20%2B%20AirDrop-WPA3%20%2F%20AWDL-EA580C?style=flat-square)](#hardware-status)
[![IntelSOFDMIC](https://img.shields.io/badge/IntelSOFDMIC-v0.3.1%20RNNoise-DB2777?style=flat-square)](#sofdmic)
[![LGGramFan](https://img.shields.io/badge/LGGramFan-v0.3.3%20RAPL%20%2B%20HUD-2563EB?style=flat-square)](#lgfan)

[为何是「最强 Air」](#why-best-air) · [自研驱动](#custom-drivers) · [硬件状态](#hardware-status) · [安装指南](#install-guide) · [EFI 说明](#efi-details) · [补丁与上游](#patches-upstream) · [排障与已知问题](#troubleshooting) · [English](#english-summary)

<br />

<img src="docs/images/lg-gram-style-16-hero-macos.jpg" alt="LG gram Style 16 (16Z90RS) 运行 macOS Sequoia 15.8.2 正面展示" width="94%" />

<sub>LG gram Style 16（16Z90RS）极光白机身 + 本机实机截取的 3200×2000 @ 120 Hz macOS Sequoia 15.8.2 桌面合成效果</sub>

<table>
  <tr>
    <td align="center" width="33.3%">
      <img src="docs/images/lg-gram-style-16-angle-macos.jpg" alt="LG gram Style 16 极光白炫彩 C 面与 16 寸 OLED 运行 macOS Sequoia" />
      <br />
      <sub><b>16" 3.2K 120 Hz OLED + 炫彩玻璃 C 面</b><br />随光变色的极光白康宁大猩猩玻璃</sub>
    </td>
    <td align="center" width="33.3%">
      <img src="docs/images/lg-gram-style-16-aurora-lid.jpg" alt="LG gram Style 16 极光白炫彩玻璃 A 面与 1.25 kg 纤薄机身" />
      <br />
      <sub><b>1.25 kg · 15.9 mm 极致轻薄</b><br />比 15" MacBook Air 还轻 260 g</sub>
    </td>
    <td align="center" width="33.3%">
      <img src="docs/images/lg-gram-style-16-haptic-touchpad.jpg" alt="LG gram Style 16 隐藏式微光压感触控板与全尺寸背光键盘" />
      <br />
      <sub><b>无边界隐藏式微光压感触控板</b><br />轻触亮起柔和导光边线 + 完整小键盘</sub>
    </td>
  </tr>
</table>

</div>

---

<a id="why-best-air"></a>
## 🏆 为何称它为「截止于 2026 年，全宇宙最好的『MacBook Air』」

苹果至今尚未推出配备 **16 寸 120 Hz OLED** 的 MacBook Air；而 LG gram Style 16（2023，16Z90RS）在比 15 寸 MacBook Air **更轻 260 g（仅 1.25 kg）** 的机身里塞进了顶级 OLED 屏、80 Wh 大电池与全功能接口——在经本仓库深度适配 macOS Sequoia 15.8.2 后，几乎补齐了黑苹果笔记本的最后一块拼图：

| 体验维度 | LG gram Style 16（16Z90RS · 本仓库 macOS） | 对比亮点 |
|---|---|---|
| **屏幕观感** | **16.0" 3200×2000 (16:10) 120 Hz 防眩光 OLED · EDR 2.0** | 120 Hz 高刷 + 100% DCI-P3 + 真黑 OLED，完整 HiDPI 与 QuickTime HDR |
| **轻薄与续航** | **1.25 kg · 15.9 mm · 80 Wh 电池** + **真 S0ix 深度睡眠（`S0i3.0 97.7%`）** | 比 15" MacBook Air（1.51 kg）轻 **260 g**，合盖电源灯熄灭、开盖零花屏秒醒 |
| **工业设计** | **极光白炫彩大猩猩玻璃机身 + 隐藏式微光压感触控板** | 多角度极光虹彩光泽 + 2× 雷电 4 Type-C + USB-A + 3.5 mm + MicroSD |
| **无线与生态** | **Wi-Fi 6（2401 Mbps）· 仅 WPA3 / Wi-Fi 7 MLO 单链路 + 原生双向 AirDrop** | `ForbiddenItlwm` + `BTLEAdvFixup`（`-btleadvnodupfilter` 1–2 秒极速起传） |
| **音频与麦克风** | **4 颗智能功放扬声器 + 自研 `IntelSOFDMIC` 内置数字麦克风（RNNoise + Siri）** | 啃下 Intel cAVS 2.5 SOF IPC4 硬骨头，实时神经降噪 `-30.9 dB`，支持 Siri/听写 |
| **性能与温控** | **自研 `LGGramFan` 双维度性能/冷却控制 + 原生毛玻璃 HUD** | `Fn+F1` 实时切 Intel RAPL 功耗墙，`Fn+Shift+F1` 独立记忆 EC 冷却曲线 |

> [!IMPORTANT]
> **隐私与安全提示**：本仓库的 EFI 已彻底去除个人信息——`EFI/OC/config.plist` 中 `PlatformInfo > Generic` 的序列号、MLB、SystemUUID、ROM 均为占位值（`W00000000001`），使用前请务必按 [第 4 步：生成 SMBIOS](#4-生成-smbios) 生成你自己的三码。

---

<a id="custom-drivers"></a>
## ✨ 特色自研驱动与实机截图

除显示、外接屏与 S0ix 睡眠补丁外，本仓库从零自研了两套深度适配 LG gram 16Z90RS 的 macOS 原生内核驱动与配套工具，全部通过 **ASan/UBSan 单元测试**与 **`-mno-sse` 零内核浮点/SSE 反汇编审计**，并在 Sequoia 15.8.2 实机上长期验证稳定：

<a id="sofdmic"></a>
### 🎙️ 1. 自研原生内置数字麦克风驱动 — [`IntelSOFDMIC`](tools/sofdmic/README.md) (`v0.3.1`) + 定制 `AppleALC`

现代 12/13 代 Intel 轻薄本的阵列数字麦克风（PDM DMIC）直连 Intel PCH **cAVS 2.5 Audio DSP**（`8086:51CA`）而非 Realtek HDA Codec，传统 `AppleHDA` / `AppleALC` 无法识别——这也是近年黑苹果笔记本最难啃的硬件痛点之一。本仓库自研的 `IntelSOFDMIC.kext` 直接在 macOS 内核中实现了完整的 **Intel SOF IPC4** 固件引导与音频采集栈，并配合定制补丁版 `AppleALC.kext` 实现**唯一真·内置麦克风**原生融合体验：

- **原生唯一「内置麦克风」融合（告别死麦与外挂感）**：
  - `IntelSOFDMIC v0.3.1` 接入 `IOAudioDeviceLocalizedBundle = "AppleHDA.kext"`、`DevShortNameIMic`、`InternalMic` 与 `num-internal-mics = 1`，发布原生 `'bltn'` / `'imic'` 标识，在中文/英文系统设置、微信、会议软件与 Siri / 听写中均原生显示为 **`内建麦克风` / `Built-in Microphone`（输入源：`内置麦克风`，类型：`内建`）**；
  - 本仓库 `EFI/OC/Kexts/AppleALC.kext`（`1.9.8` + `patches/AppleALC-1.9.8-lg-gram-16z90rs-no-dead-dmic.patch`）移除了 ALC298 layout-id 3 中未接线的假内置麦引脚 `0x12`，同时保留 4 颗智能功放扬声器与 3.5 mm 耳机/耳麦（`ExtMic` + `MikeyDriverRequired = false`，25 ms 瞬时加载无 60 s `AppleMikeyDriver` 等待），让系统输入列表中**仅剩唯一一支真正可用的内置麦克风**。
- **与 AppleALC 扬声器零冲突共存**：匹配 `IOResources` 并映射 `HDEF@1F,3` BAR0/BAR4，从高端流描述符动态分配独立未占用通道（`SD[6]` 采集 / `SD[15]` 固件加载），采用纯零中断轮询（`ioc = 0`），完全不触碰 `GCTL`、`INTCTL`、`CORB/RIRB` 或 AppleHDA 在用流，ALC298 扬声器与 3.5 mm 耳机孔不受任何影响。
- **原生 SOF IPC4 + 动态解析本机 ACPI `NHLT`**：通过 CL-DMA 冷启 Intel 官方签名 `sof-rpl.ri`（v2.12.0.1），动态解析本机 `NHLT-1.aml` 构建 48 kHz / 2ch / 32-bit 双管线 IPC4 采集通路，实测 **~136 ms** 完成冷启动。
- **内置 [RNNoise v0.1.1](https://github.com/xiph/rnnoise) 实时神经网络降噪 + 严格内核 SSE 隔离**：
  - 完整信号链：`+24 dB` 前级电平匹配 → 95 Hz 4 阶 Butterworth 高通滤波 → **RNNoise 神经网络实时降噪**（单核 CPU 仅约 **1.3%**）→ 可选近场人声门限 → `-1 dBFS` 峰值限幅与软削波。
  - 实机 A/B 测试（相同 `+30 dB` 总增益）：停顿底噪由 `-38.4 dBFS` 骤降至 **`-69.3 dBFS`（净降噪 `-30.9 dB`）**，正常人声损失仅 `-0.3 dB`；开启近场门限后可进一步压低至 `-77.8 dBFS`。
  - 严格隔离：所有内核线程翻译单元强制 `-mno-sse` 编译（审计 **0 条 SSE/FPU 指令**），RNNoise 与浮点运算仅在 `coreaudiod` 回调线程中隔离执行。
- **S0ix 零功耗损耗 + 500 ms 自愈看门狗**：
  - 录音结束 **5 秒空闲自动断电**并在进入 S0ix 睡眠前强制下电、逐位恢复 `PGCTL`/`CGCTL`/`EM2`/`LTRP`/`PPCTL` 寄存器，丝毫不影响 `S0i3.0 97.7%` 深度睡眠；
  - 128 KiB 大环形缓冲 + 500 ms DMA 卡死两级自动恢复看门狗；配套 `sudo sofdmic-ctl status / nr / gate` 支持在线实时调节降噪强度与人声门限。

<p align="center">
  <img src="docs/images/sofdmic-status.png" alt="IntelSOFDMIC v0.3.1 + 定制 AppleALC 1.9.8 实机状态与 macOS CoreAudio 截图" width="88%" />
  <br />
  <sub>实机截图：<code>sofdmic-ctl status</code>（cAVS 2.5 DSP 136 ms 冷启 + RNNoise 90% 降噪 + 零卡死）与 <code>system_profiler SPAudioDataType</code>（唯一默认原生 <code>Built-in Microphone</code> / <code>内置麦克风</code>，已彻底移除未接线死麦 <code>0x12</code>，与 AppleALC 扬声器完美共存）</sub>
</p>

> 安装与完整调参文档见 [**`tools/sofdmic/README.md`**](tools/sofdmic/README.md)（一键安装：`sudo ./tools/sofdmic/install.sh`）。

---

<a id="lgfan"></a>
### 🌀 2. 自研双维度性能与冷却控制系统 — [`LGGramFan`](tools/lgfan/README.md) (`v0.3.3`)

在 macOS 上完整重构并超越 Windows 原厂 LG Smart Assistant 的性能与散热体验——将 **CPU 性能模式（内核级 Intel RAPL 功耗墙）** 与 **EC 冷却模式（4 档风扇温控曲线）** 解耦为两个独立维度，并支持按性能模式**独立持久化记忆冷却档位**：

- **内核级 Intel RAPL 性能模式（`MSR 0x610` + `MCHBAR 0xFEDC59A0` 双通道）**：实测 16Z90RS 双通道 RAPL 均未锁定（`LOCK=0`），驱动严格检锁且绝不置位 bit 63、S0ix 唤醒自动重施、卸载自动还原 BIOS 出厂寄存器。
- **独立记忆 EC 冷却曲线（`TFN2._FSL` → `DFAN 0xCF`）**：按 16Z90RS 原厂 BIOS（`SSDT-5` `MODE=1..4`）真实风扇曲线排序为 **`无声 (Silent, 0x33, 风扇停转不锁频) → 低噪 (Low, 0x11, 低速风扇 + EC 硬件锁频 400 MHz) → 标准 (Normal, 0x00, 开机默认) → 高性能 (High, 0x22)`**；开机默认 **标准性能 + 标准冷却 (`Normal`, `0x00`)**，避免 `Silent` 停转在持续高载下触及 94–95 °C EC 热保护（轻办公可切 **`节能 + 无声停转`**，持续低噪流畅推荐 **`节能 (12W/18W) + 标准冷却`**）。内置开机 40 s / S0ix 唤醒 12 s 防竞态守卫，任意性能档下微调冷却档位后自动持久化到偏好设置，切换档位或重启后自动恢复。
- **极简双 `Fn` 零冲突快捷键（零 ACPI Rename、零辅助功能权限）**：直接绑定原厂空闲 ACPI 设备 `\XINI (LGEX0820)` 并调用 `OREP(4, 1)`：
  - **`Fn + F1`**：循环切换 **性能模式**（`节能 → 标准 → 高性能`），并自动恢复该性能档记住的冷却模式；
  - **`Fn + Shift + F1`**：按原厂风扇曲线单独循环调整 **当前性能模式下的冷却模式**（`无声 (停转) → 低噪 (400MHz) → 标准 → 高性能`）并自动记住。
- **原生毛玻璃双维度 HUD + VirtualSMC 1.3.8 原生风扇插件**：配套 `lgfan` 命令行与纯原生 AppKit 悬浮弹窗守护进程 `lgfan-hud`（待机 **0.0% CPU / 0 唤醒**，不抢焦点、全屏应用上方可见），内核二进制经 `-mno-sse` 审计 **0 条 FPU/SSE 指令**。

| 性能模式（`Fn+F1`） | Intel RAPL 功耗墙（MSR + MMIO） | 默认绑定冷却档（可由 `Fn+Shift+F1` 独立改写并记忆） | 适用场景 |
|---|---|---|---|
| **节能 (`Eco`)** | `PL1 12W` / `PL2 18W` | **无声 (`Silent`, `DFAN=0x33`)** | 电池续航、风扇停转零风噪轻办公（持续负载追求零热节流可改绑 `标准 Normal`） |
| **标准 (`Balanced`)** *(开机默认)* | **BIOS 出厂 `PL1 28W` / `PL2 43W`** | **标准 (`Normal`, `DFAN=0x00`)** | 日常主力：满血响应、零 EC 热节流 |
| **高性能 (`Performance`)** | `PL1 38W` / `PL2 56W` | **高性能 (`High`, `DFAN=0x22`)** | 编译、剪辑、持续高负载 |

<table>
  <tr>
    <td align="center" width="50%">
      <img src="docs/images/lgfan-hud-perf.png" alt="LGGramFan 性能模式毛玻璃 HUD (Fn+F1)" />
      <br />
      <sub>实机 HUD：按 <code>Fn+F1</code> 切换 CPU 性能模式（联动冷却档 + 实时 PL1/PL2 + CPU/机身温度）</sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/images/lgfan-hud-cool.png" alt="LGGramFan 冷却模式毛玻璃 HUD (Fn+Shift+F1)" />
      <br />
      <sub>实机 HUD：按 <code>Fn+Shift+F1</code> 独立调整冷却模式并提示「已为当前性能档记住」</sub>
    </td>
  </tr>
</table>

<p align="center">
  <img src="docs/images/lgfan-cli-status.png" alt="lgfan status 与 Intel RAPL diag 实机终端截图" width="88%" />
  <br />
  <sub>实机截图：<code>lgfan status</code> 与 <code>lgfan diag</code>（<code>LGGramFan v0.3.3</code>，验证 <code>MSR 0x610</code> &amp; <code>MCHBAR+0x59A0</code> 双通道 <code>LOCK=0</code>、默认标准 <code>28W/43W</code> + 标准冷却与三档独立记忆映射）</sub>
</p>

> `LGGramFan.kext` 已内置于 EFI 开机自动生效；用户态 CLI 与毛玻璃 HUD 一键安装与详解见 [**`tools/lgfan/README.md`**](tools/lgfan/README.md)（`./tools/lgfan/install.sh`）。

---

<a id="hardware-status"></a>
## 📋 机型配置与硬件状态

### 硬件与引导环境

| 部件 | 规格 / 版本 |
|---|---|
| **机型 / 机身** | LG gram Style 16（`16Z90RS`，2023），极光白康宁大猩猩玻璃，1.25 kg，80 Wh 电池 |
| **处理器** | Intel Core i5-1340P（Raptor Lake-P，4P+HT + 8E，16 线程） |
| **核显** | Intel Iris Xe（`8086:A7A0`，rev 04，80 EU） |
| **内屏** | 16.0" OLED 3200×2000 @ 120 Hz（Samsung `ATNA60BX02-0`，eDP，VESA DPCD AUX 背光，EDR 2.0） |
| **内存 / 硬盘** | 16 GB LPDDR5-6400（板载） / SK hynix PC801 512 GB NVMe（`1C5C:1959`） |
| **无线 / 读卡器** | Intel AX211（Wi-Fi `8086:51F1`，蓝牙 `8087:0033`） / Realtek RTS522A PCIe（`10EC:522A`） |
| **声卡 / 麦克风** | Realtek ALC298（`1854:0492`）+ 4 颗智能功放 + Intel cAVS 2.5 DSP（`8086:51CA`）PDM 数字麦克风 |
| **触控板 / 键盘** | TOPS0102（`35CC:0103`，I2C0 `8086:51E8` 隐藏式微光压感触控板） / PS/2 背光全尺寸键盘 |
| **系统与引导** | **macOS Sequoia 15.8.2 (`24H232`)** · **OpenCore 1.0.8 RELEASE**（OpenCanopy / GoldenGate）· SMBIOS **`MacBookPro16,2`** · SIP `03080000` (`0x803`) |

### 硬件工作状态

| 类别 | 硬件项目 | 状态 | 说明 |
|---|---|:---:|---|
| **核心计算** | CPU 拓扑与电源管理 | ✅ | 16 线程 XCPM；`CpuTopologyRebuild` 2.0.2 + `CPUFriend`（`EPP=0x20`, `perf-bias=0x03`）；Ice Lake-U CPUID 伪装解锁 C7–C10；`RestrictEvents` 显示真实 i5-1340P |
| **显示与图形** | 核显加速（Metal / OpenGL） | ✅ | `WhateverXe` 0.8.4 + 本仓库补丁 + `WhateverXe Graphics` 0.4.5 + `AMFIAnchor` 0.1.2；已修 CCS0 ForceWake 下溢、ForceWake 租约、自适应 RPS |
| | 内屏 120 Hz HiDPI & HDR | ✅ | 3200×2000 @ 120.00 Hz（`809.55 MHz`），无色带；CoreDisplay 代数修正开放 **EDR 2.0**（QuickTime PQ 10-bit HEVC 实测 2.0） |
| | 内屏亮度 & HEVC 硬解 | ✅ | DPCD AUX 背光 + Fn 亮度键（S0ix/关屏唤醒后正常）；VideoToolbox 强制硬解 HEVC Main 8-bit & Main10 10-bit（含唤醒后）均通过 |
| | Type-C / HDMI 外接显示 | ✅ | Type-C（DP Alt Mode / 拓展坞）高刷（1080p/1440p @ 120 Hz、4K HiDPI）、镜像/扩展、热插拔零故障；已修 MBUS 2×2、GPU 缩放 `fb+0x4340` 与 2-PPC 水印（超宽 5120×1440@120 Hz 需直连 DP 1.4 线） |
| **电源与睡眠** | **真 S0ix 现代待机深度睡眠** | ✅ | `Deep Idle` 实测 **CC7 99%、PC10 99%、S0i3.0 97.7%**，电源灯熄灭，唤醒零花屏，GPU 四引擎与外设全部恢复（原厂 BIOS 仅支持 S0ix，不含传统 S3） |
| | **物理合盖 / 开盖唤醒** | ✅ | `SSDT-LID-PRW0`（仅 Darwin 生效）通过 EC GPE `0x6E` 唤醒并解除 `_Q6C` 2 Hz 热阈值 SCI 风暴 |
| | 休眠（Hibernate 写盘） | ❌ | `hibernatemode 25` 不可用，请保持 `hibernatemode 0` 使用 S0ix 深度睡眠 |
| **温控与传感** | **CPU 传感 & 性能/冷却控制** | ✅ | `lilucpu=17` 恢复 `SMCProcessor` 封装/核心温度与 RAPL 功耗；自研 [`LGGramFan.kext`](tools/lgfan/README.md) v0.3.3（`Fn+F1` RAPL 性能档 + `Fn+Shift+F1` 独立记忆 EC 冷却，开机默认 **标准 + 标准** + 毛玻璃 HUD + VirtualSMC 风扇接口） |
| **无线与生态** | **Wi-Fi 6 · WPA3 / Wi-Fi 7 MLO** | ✅ | [`ForbiddenItlwm`](https://github.com/retropineaple/ForbiddenItlwm) 0.7.0-beta.2 + 本地补丁（`fix1`，Sequoia）：`802.11ax`（实测 160 MHz / 2401 Mbps）、仅 WPA3 与 Wi-Fi 7 MLO 单链路接入（AX211 为 Wi-Fi 6E 硬件）；修复标准 LAR 45 分钟断网锁定、AWDL 队列代次污染与 TVQM 固件崩溃；`-itlwmlidwake` 开盖即连，S0ix `97.7%` 无损 |
| | **蓝牙 & 隔空投送（AirDrop）** | ✅ | `IntelBluetoothFirmware` 2.5.3 + `BlueToolFixup` 2.7.2 + `BTLEAdvFixup` 0.9.11（`BTLEAdvFixup` 须位于 `BlueToolFixup` 之后加载以保护其 `bluetoothd` 补丁页）+ `ForbiddenItlwm` AWDL（`PowerTimeoutKernelPanic = false` + `-btleadvnodupfilter` 1–2 s 极速起传）；双向 AirDrop 且睡眠唤醒持续可用（**更新 macOS 前务必先移除 `-btleadv` 与 `-btleadvnodupfilter`**） |
| **音频** | **内置麦克风（Intel SST DMIC）** | ✅ | 自研 [`IntelSOFDMIC.kext`](tools/sofdmic/README.md) v0.3.1（SOF IPC4 + NHLT + **RNNoise 神经降噪** + 原生 `AppleHDA.kext` 本地化 + Siri `'imic'` + 500 ms 自愈看门狗）+ 定制 `AppleALC`（移除未接线 `0x12` 死麦），系统唯一默认「内置麦克风」；空闲 5 s 与 S0ix 自动断电恢复 |
| | 扬声器 / 3.5 mm 耳机孔 | ✅ | `lggram-audiod` 自动初始化 4 颗智能功放并开启 0x17 引脚（唤醒重初始化）；耳机孔正常 |
| **外设与存储** | **触控板 / 键盘** | ✅ | `TOPS0102` 隐藏式压感触控板完整原生 MT2 多指手势（定制 `VoodooI2C` + `VoodooI2CHID`：125–500 Hz 无阻塞自适应轮询、`ContactID` 全槽位追踪，彻底消除轻触漏检、点击误弹查询菜单与停顿抬手异地落指光标跳变）；PS/2 背光键盘含亮度、音量、`Fn+F1` / `Fn+Shift+F1` |
| | NVMe / 电池 / 摄像头 / USB | ✅ | `NVMeFix`、`ECEnabler` + `SMCBatteryManager`、FHD 摄像头与 USB 端口均正常 |
| | 自动亮度（环境光传感器） | ❌ | 硬件本身无物理环境光传感器（无 ACPI0008 / ISH / I2C 光感设备） |

---

<a id="install-guide"></a>
## 🚀 安装步骤

### 1. BIOS 设置
开机按 `F2` 进入 BIOS，关闭 **Secure Boot**。

### 2. Windows 端准备（保留双系统）
1. **暂停 BitLocker**（控制面板 → BitLocker → 暂停保护），避免修改启动项后触发恢复密钥提示。
2. 在「磁盘管理」压缩 C 盘留出 macOS 分区（建议 ≥ 200 GB），安装时用「磁盘工具」抹成 APFS。
3. 准备安装介质（二选一）：
   - **U 盘**：用 OpenCore 自带的 `Utilities/macrecovery/macrecovery.py` 下载 Sequoia 恢复镜像放到 FAT32 U 盘的 `com.apple.recovery.boot`，并将本仓库 `EFI/` 复制到 U 盘根目录；
   - **硬盘分区**：新建 2 GB FAT32 分区放 `com.apple.recovery.boot`（可选另建 exFAT 分区放离线 `InstallAssistant.pkg`）。

### 3. 将 EFI 写入 EFI 分区
以管理员身份打开命令提示符（**不要**覆盖 `S:\EFI\Boot` 和 `S:\EFI\Microsoft`；本仓库 `EFI/BOOT/BOOTx64.efi` 仅用于 U 盘引导）：

```bat
mountvol S: /S
xcopy /E /I EFI\OC S:\EFI\OC

bcdedit /copy {bootmgr} /d "OpenCore"
rem 记下上一条命令输出的 {GUID}，替换到下面两条里
bcdedit /set {GUID} path \EFI\OC\OpenCore.efi
bcdedit /set {fwbootmgr} displayorder {GUID} /addfirst
mountvol S: /D
```

<a id="4-生成-smbios"></a>
### 4. 生成 SMBIOS
用 [GenSMBIOS](https://github.com/corpnewt/GenSMBIOS) 生成 **`MacBookPro16,2`** 三码，填入 `EFI/OC/config.plist` 的 `PlatformInfo > Generic`（建议在 [Apple 保修查询](https://checkcoverage.apple.com) 确认序列号为「无法验证」以避免与真机冲突）：

| 键 | 填入内容 |
|---|---|
| `SystemSerialNumber` | 生成的序列号 |
| `MLB` | 生成的主板序列号 |
| `SystemUUID` | 生成的 UUID |
| `ROM` | 网卡 MAC 地址（6 字节） |

### 5. 安装 macOS
重启进入 OpenCore 菜单，选恢复或安装器，将第 2 步预留分区抹成 APFS 后安装 Sequoia 15.8.2（安装阶段核显无加速属正常现象）。

### 6. 安装后配置（按顺序执行）
1. **核显加速**：安装 [WhateverXe Graphics 0.4.5](https://github.com/b00t0x/WhateverXe-Graphics/releases/tag/v0.4.5) 标准 `.pkg` 并重启。EFI 已预置 `AMFIAnchor.kext` 0.1.2、`AMFIAnchorInjector.kext` 与 SIP `0x803`（仅在信任 WhateverXe-Graphics 签名 CA 的前提下使用；切勿与旧版 Graphics 0.4.1 混用）。
2. **扬声器、Wi-Fi 兜底与触控板工具**（需先 `xcode-select --install`）：
   ```bash
   sudo ./tools/install.sh
   ```
   将安装 `lggram-audiod`（4 颗扬声器智能功放服务）、`wifikick`（开机 60 s 无 IP 自动重开 Wi-Fi）与 `vi2ckick`（触控板诊断与修复）。
3. **内置数字麦克风驱动**（Intel cAVS 2.5 SOF IPC4 + RNNoise + Siri `'imic'`，详见 [tools/sofdmic/README.md](tools/sofdmic/README.md)）：
   ```bash
   sudo ./tools/sofdmic/install.sh
   ```
   安装后**重启一次 macOS**，系统即自动默认使用唯一的 **`Built-in Microphone` / `内置麦克风`**（默认 RNNoise 90% 降噪、`+30 dB` 输入增益；支持 `sudo sofdmic-ctl status / nr <0..100> / gate <0|20..70>` 实时调参）。
4. **双维度性能/冷却 CLI 与毛玻璃 HUD**（`LGGramFan.kext` 已随 EFI 自动加载，详见 [tools/lgfan/README.md](tools/lgfan/README.md)）：
   ```bash
   ./tools/lgfan/install.sh
   ```
   > [!TIP]
   > 请以**普通用户**运行（不要直接加 `sudo`），脚本会编译安装 `/usr/local/bin/lgfan`、`/usr/local/libexec/lgfan-hud` 与用户级 LaunchAgent（待机 0% CPU）。之后按 **`Fn+F1`** 切性能档、**`Fn+Shift+F1`** 独立调冷却档并持久化记忆。
5. **配置 S0ix 现代待机睡眠**（启用真 S0ix 睡眠，关闭休眠镜像、Power Nap 与网络唤醒干扰）：
   ```bash
   sudo pmset -a disablesleep 0 hibernatemode 0 standby 0 powernap 0 proximitywake 0 tcpkeepalive 0 lidwake 1
   sudo pmset -c womp 0 networkoversleep 0 displaysleep 10 sleep 30
   sudo pmset -b displaysleep 5 sleep 10
   sudo rm -f /var/vm/sleepimage
   ```
6. **设置默认启动磁盘**：系统设置 → 通用 → 启动磁盘，选中 macOS。

<details>
<summary><b>7. 隐藏 OpenCore 菜单中多余的 Windows / SYSTEM 启动项（可选）</b></summary>

在对应目录放置无换行的 `.contentVisibility` 文件即可隐藏多余条目：

| 文件 | 内容 | 隐藏对象 |
|---|---|---|
| `EFI/OC/.contentVisibility`（本仓库已内置） | `Disabled` | "SYSTEM"（`bcdedit` 启动项重复列出的 OpenCore 自身） |
| EFI 分区 `EFI/Boot/.contentVisibility` | `Disabled` | EFI 分区里 Windows 的备用引导文件 |
| LG 恢复分区（卷标 `LGEFI`）`EFI/Boot/.contentVisibility` | `Auxiliary` | LG 一键恢复（改为辅助项，菜单按空格键才显示） |

macOS 下挂载 LG 恢复分区参考：`sudo mount -t msdos /dev/disk0s9 /tmp/lgefi`（分区号以 `diskutil list` 为准）。

</details>

---

<a id="efi-details"></a>
## ⚙️ EFI 说明

### 关键设计决策
- **CPU 伪装（解锁 PC10 / S0i3.0）**：`Kernel > Emulate` 使用 Ice Lake-U CPUID（`Cpuid1Data = E5060700 00008000 00000000 00000000`，保留 `EBX[23:16]=0x80` 维持 16 逻辑核，`Cpuid1Mask = FFFFFFFF 0000FF00 00000000 00000000`，`ProvideCurrentCpuInfo = true`），突破 Comet Lake-S CPUID 锁死 PC6 的限制，解锁 XCPM C7–C10（实测 `CC7 99%`, `PC10 99%`）；`ProcessorType = 0x0F01`。
- **核显与内屏 EDID**：`framebuffer-patch-enable`、`framebuffer-stolenmem = 0000C003`；注入原厂 256 字节 `AAPL00,override-no-connect` EDID，完整保留 DisplayID 1.3 3200×2000 @ 120 Hz 时序与 HDR 静态元数据。
- **声卡**：`layout-id = 3`。
- **`PowerTimeoutKernelPanic = false`**：开启此 Quirk 会在 Sequoia 下抑制 `netagent` / Skywalk 路径（`net.link.generic.system.enable_netagent = 0`），导致 AirDrop QUIC 传输失败；设为 `false` 后 AirDrop 双向正常，且实测 S0ix 深度睡眠（`S0i3.0 97.7%`）与开盖唤醒完全稳定。

### 启动参数（`boot-args`）

| 参数 | 作用 |
|---|---|
| `-allow3d -disablegfxfirmware -igfxdvmt` | WhateverXe 必需（主机调度器 5、3D 加速、配合 `framebuffer-stolenmem` 修正 60 MB DVMT） |
| `-nodisplaysleepDC6 -nopsr` | 苹果 TGL 驱动开关：关屏时不进 DC6、关闭 PSR |
| `-wex-lg-timing -wex-lg-refresh -wex-hdrleaf2 -wex-hdradapt` | 120 Hz 内屏时序预填、刷新率支持、CoreDisplay 代数修正开放 EDR 2.0 |
| `-wex-ccs-fix -wex-ccs-reset -wex-fw-lease -wex-adaptive-rps -wex-wm-fast` | Gen12/RPL CCS0 复位保护、4 ms Render ForceWake 租约、自适应 GT 调频、120 Hz 水印快路径 |
| `-wex-aux-retry -wex-panel-wake -wex-panel-power-retry -wex-d13-sleep-wells` | Display 13 睡眠电源域释放 / DC9 恢复、唤醒面板上电与 DPCD AUX 重试 |
| `acpi=0x01000000` | AppleACPIPlatform 启用 S0ix Deep Idle 深度空闲路径 |
| `-s0ixd3 -s0ixhdapm s0ixhdapg=0 -s0ixwifipm -s0ixrefclk -s0ixrtsxpm` | S0ixStandby：未绑驱动 PCI D3hot、HDA 时钟门控、Wi-Fi D3、停 PCH refclk、Realtek RTS522A 芯片断电（解锁 S0i3.0） |
| `revcpu=1` / `lilucpu=17` | RestrictEvents 显示真实 CPU 名称；Lilu 显式指定 Raptor Lake 架构（补足 Lilu 1.7.2 缺 `0xBA` 型号表，恢复 `SMCProcessor` 温度与 RAPL 功耗） |
| `alcverbs=1` / `-btlfxallowanyaddr` / `-vi2c-force-polling` | AppleALC 开放 verb 接口（供 `lggram-audiod`）；BlueToolFixup 允许任意蓝牙地址；VoodooI2C 启用定制 125–500 Hz 无阻塞轮询（兼顾跟手响应与 S0ix 97.7% 睡眠） |
| `-itlwmwpa3` / `itlwm_he=1` / `-itlwmlidwake` | ForbiddenItlwm：启用实验性驱动确认开关、AX211 802.11ax（Wi-Fi 6 / 2401 Mbps）、合盖唤醒提前就绪 |
| `-btleadv` | BTLEAdvFixup：启用 Intel BLE 扩展广播与 `bluetoothd` 补丁以支持原生 AirDrop（**更新 macOS 前务必先移除**） |
| `-btleadvnodupfilter` | BTLEAdvFixup：关闭 `bluetoothd` 扫描去重过滤（规避 Intel 蓝牙仅按 MAC 去重吞掉 iPhone AirDrop 建链广播），冷启动从 3–10 s 缩至 1–2 s（本机实测 `bluetoothd` 约 0.1–0.3% CPU；**更新 macOS 前需与 `-btleadv` 一并移除**；高密度 BLE 场所如极致在意续航可删去） |
| *(无需设置)* `itlwm_cc=<CC>` | 本仓库 `fix1` 补丁已改为标准 Intel LAR（由路由器 802.11d / CHUB 自动学习国家码）并禁用会触发 AX211 固件 45 分钟测试锁定的 `MCC_API (source 9)`，无需设置 `itlwm_cc=`（传入亦安全忽略） |

<details>
<summary><b>驱动列表（Kexts，21 项）与 ACPI 表（8 份 SSDT）详情</b></summary>

#### 驱动（`EFI/OC/Kexts/`）

| Kext | 版本 | 来源 | 说明 |
|---|---|---|---|
| Lilu | 1.7.2 | acidanthera | 内核补丁引擎 |
| AMFIAnchor / AMFIAnchorInjector | 0.1.2 / 1.0.0 | [b00t0x/AMFIAnchor](https://github.com/b00t0x/AMFIAnchor) | WhateverXe Graphics 0.4.5+ 信任锚 |
| VirtualSMC / SMCBatteryManager / SMCProcessor | 1.3.8 | acidanthera | 配合 `lilucpu=17` 恢复 Raptor Lake-P CPU 温度/功耗传感 |
| **LGGramFan** | **0.3.3** | 本仓库（[`tools/lgfan/`](tools/lgfan/README.md)） | RAPL 性能档（`Fn+F1`）+ EC 冷却独立记忆（`Fn+Shift+F1`，默认 Normal）+ VirtualSMC 风扇插件 |
| WhateverXe | 0.8.4 + 本地补丁 | [b00t0x/WhateverXe](https://github.com/b00t0x/WhateverXe) | 由 `patches/WhateverXe-0.8.4-lg-gram-120hz-s0ix.patch` 编译 |
| S0ixStandby | 0.6.19 + 本地补丁 | [labrouss/S0ixStandby](https://github.com/labrouss/S0ixStandby) | 由 `patches/S0ixStandby-0.6.19-rts522a-pm.patch` 编译，新增 `-s0ixrtsxpm` |
| CpuTopologyRebuild | 2.0.2 | [b00t0x/CpuTopologyRebuild](https://github.com/b00t0x/CpuTopologyRebuild) | 12/13 代大小核 SMT 拓扑修复 |
| CPUFriend / CPUFriendDataProvider | 1.3.0 / 1.0.1 | acidanthera | MacBookPro16,2 电源向量（`EPP=0x20`, `perf-bias=0x03`） |
| AppleALC | 1.9.8 + 本地补丁 | acidanthera | layout-id 3 + `patches/AppleALC-1.9.8-lg-gram-16z90rs-no-dead-dmic.patch`（移除未接线 `0x12` 死麦，`ExtMic` 设 `MikeyDriverRequired=false`） |
| RestrictEvents | 1.1.6 | acidanthera | 真实 CPU 名称 |
| ECEnabler | 1.0.6 | 1Revenger1 | 电池信息 |
| NVMeFix | 1.1.3 | acidanthera | NVMe 电源管理 |
| VoodooPS2Controller | 2.3.7 | acidanthera | 仅启用键盘 |
| VoodooI2C / VoodooI2CHID | 2.9.1（CI `6be653a`）+ 本地补丁 | [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C) | Raptor Lake I2C `51E8` + `patches/VoodooI2CHID-lg-gram-ptp-fix.patch` + `patches/VoodooI2C-2.9.1-native-engine-ptp-fix.patch`（零盲区 125–500 Hz 轮询、消除点按漏检/误弹菜单与抬手异地落指光标跳变） |
| **ForbiddenItlwm** | **0.7.0-beta.2 + 本地补丁（`fix1`，Sequoia）** | [retropineaple/ForbiddenItlwm](https://github.com/retropineaple/ForbiddenItlwm) | 由 `patches/ForbiddenItlwm-0.7.0-beta.2-lar-awdl-fixes.patch` 编译；Intel AX211 Wi-Fi 6 / WPA3 / Wi-Fi 7 MLO 单链路 + AWDL AirDrop，修复 LAR 测试锁定、AWDL 队列重置与 TVQM 崩溃（`MinKernel 24.2.0` / `MaxKernel 24.99.99`） |
| IntelBluetoothFirmware | 2.5.3 | [lshbluesky/IntelBluetoothFirmware](https://github.com/lshbluesky/IntelBluetoothFirmware) | Intel 蓝牙固件加载 |
| BlueToolFixup | 2.7.2 | acidanthera/BrcmPatchRAM | macOS 蓝牙协议栈适配（**必须排在 `BTLEAdvFixup` 之前加载**） |
| **BTLEAdvFixup** | **0.9.11（Sequoia）** | [retropineaple/ForbiddenItlwm](https://github.com/retropineaple/ForbiddenItlwm) | Intel BLE 扩展广播与 AirDrop 补丁，**替代** `IntelBTPatcher`（不可同开；`MinKernel 24.2.0` / `MaxKernel 24.99.99`；**必须排在 `BlueToolFixup` 之后加载**，使 APFS 完整性与代码签名保护钩子一并覆盖 `BlueToolFixup` 的 `bluetoothd` 补丁页） |
| BrightnessKeys | 1.0.3 | acidanthera | Fn 亮度快捷键 |

#### ACPI（源码在 `ACPI-src/`，编译产物在 `EFI/OC/ACPI/`）

| 文件 | 作用 |
|---|---|
| `SSDT-PLUG-ALT` | CPU 以 `Device` 声明时的 XCPM 兼容表（Dortania） |
| `SSDT-EC-USBX-RTC` | 假 EC 设备（真 EC 名为 `LGEC`）、USBX 供电属性，启用传统 RTC（关闭 AWAC） |
| `SSDT-XOSI` + `_OSI → XOSI` | 向 DSDT 伪装 Windows 2015+，使触控板 `TPD0._CRS` 暴露 I2C 资源 |
| `SSDT-I2C0-PS3` + `_PS3 → XPS3` | 防止 `_PS3` 清零 I2C0 BAR0 导致触控板失灵 |
| `SSDT-PNLF` | AppleBacklight 背光设备 |
| `SSDT-BRTN` + `BRTN → XBTN` | Fn 亮度键通知 `DD1F` |
| `SSDT-LPS0` | 仅在 `_OSI("Darwin")` 下返回 `\_SB.LPS0 = 1`，使 AppleACPIPlatform 走原生 S0ix Deep Idle |
| `SSDT-LID-PRW0` + `_Q6C → XQ6C` + `DPOF → XDPO` | 仅 Darwin 下为 `LID0` 声明 `PRW0 = {0x6E, 0x03}` 开启物理开盖唤醒；解除 2 Hz EC `_Q6C` SCI 风暴（637–845/s → 0/s）；屏蔽 `PEPD._DSM` fn5 对 IOMR `DPOF` 的误锁存 |

</details>

---

<a id="patches-upstream"></a>
## 🩹 本仓库的修复补丁

### 上游贡献
本机排查出的通用 Display 13 / TGL / S0ix / 触控板 / Wi-Fi 修复均已基于各上游最新分支整理为干净提交、通过 CI / 实机测试并回馈给上游：

| 上游仓库 | PR / Issue | 对应分支与修复内容 |
|---|---|---|
| [b00t0x/WhateverXe](https://github.com/b00t0x/WhateverXe) | [#297](https://github.com/b00t0x/WhateverXe/issues/297) | [`fix/display13-external-mbus-hidpi-and-wm`](https://github.com/coolchenK/WhateverXe/compare/main...coolchenK:WhateverXe:fix/display13-external-mbus-hidpi-and-wm)：Display 13 外接屏 MBUS 2×2 成对供电、GPU 缩放 `fb+0x4340`、管线缩放与 2-PPC CDCLK 水印修复 |
| [b00t0x/WhateverXe](https://github.com/b00t0x/WhateverXe) | [#298](https://github.com/b00t0x/WhateverXe/issues/298) | [`fix/tgl-ccs0-forcewake-underflow`](https://github.com/coolchenK/WhateverXe/compare/main...coolchenK:WhateverXe:fix/tgl-ccs0-forcewake-underflow)：修复 `gatherKeyRingData(CCS0)` 的 SafeForceWake domain-4 引用计数下溢 |
| [b00t0x/WhateverXe](https://github.com/b00t0x/WhateverXe) | [#299](https://github.com/b00t0x/WhateverXe/issues/299)（关联 [#286](https://github.com/b00t0x/WhateverXe/issues/286)） | [`fix/display13-s0ix-sleep-wells-and-dbuf`](https://github.com/coolchenK/WhateverXe/compare/main...coolchenK:WhateverXe:fix/display13-s0ix-sleep-wells-and-dbuf) 与 [`fix/tgl-csb-s0ix-wake`](https://github.com/coolchenK/WhateverXe/compare/main...coolchenK:WhateverXe:fix/tgl-csb-s0ix-wake)：Display 13 S0ix 睡眠电源域释放 / DC9 恢复 / 唤醒双 Slice 零竖条，以及 TGL CSB12 唤醒延迟重置 |
| [labrouss/S0ixStandby](https://github.com/labrouss/S0ixStandby) | [PR #23](https://github.com/labrouss/S0ixStandby/pull/23)（已合入 `v0.6.21+`） | Realtek RTS522A 读卡器芯片级断电（`-s0ixrtsxpm`，上游 `0x0402` 已在 `v0.6.23` 实机验证） |
| [VoodooI2C/VoodooI2C](https://github.com/VoodooI2C/VoodooI2C) | [PR #600](https://github.com/VoodooI2C/VoodooI2C/pull/600) | `VoodooI2CNativeEngine` 按 `ContactID` 全槽位追踪与抬手重锚、无压感点击免误触 Force Click / `Thumb`、静止超短轻触补帧及 `start()` 注册竞态修复 |
| [VoodooI2C/VoodooI2CHID](https://github.com/VoodooI2C/VoodooI2CHID) | [PR #87](https://github.com/VoodooI2C/VoodooI2CHID/pull/87) | `getInputReport`/`getReport` I2C 错误安全保护、无阻塞自适应轮询 + FIFO 连读排空、`ContactCount=0` 重置、打字防误触保抬手包与非触控板报告过滤 |
| [retropineaple/ForbiddenItlwm](https://github.com/retropineaple/ForbiddenItlwm) | [PR #150](https://github.com/retropineaple/ForbiddenItlwm/pull/150)（[#147](https://github.com/retropineaple/ForbiddenItlwm/issues/147)，已合入 `v0.7.0-beta.3`） · [#149](https://github.com/retropineaple/ForbiddenItlwm/issues/149)（已修复于 `v0.7.0-beta.3`） · [PR #151](https://github.com/retropineaple/ForbiddenItlwm/pull/151)（[#148](https://github.com/retropineaple/ForbiddenItlwm/issues/148)） | AWDL 队列跨固件重启代次校验与 `iwx_stop` 清零（修 `site 4` 死循环）、回归标准 Intel LAR 消除 AX211 `MCC_API (source 9)` 45 分钟信道锁定，以及 TVQM 失败路径停用队列与 `REMOVE_STA` 前排空 TID（修 `0x0000420b` 断言） |

<details>
<summary><b>展开查看全部 7 项本地补丁与自研驱动技术细节及编译方法</b></summary>

#### 1. WhateverXe 0.8.4 综合修复（`patches/WhateverXe-0.8.4-lg-gram-120hz-s0ix.patch`）
基于上游 [WhateverXe 0.8.4](https://github.com/b00t0x/WhateverXe/releases/tag/0.8.4)（`493972064866030d9442919ee3947c32a23d59a4`）：
1. **内屏 120 Hz 与 HDR（EDR 2.0）**：eDP 面板时序预填（`-wex-lg-timing`）、120 Hz 刷新率支持（`-wex-lg-refresh`）、CoreDisplay 代数修正（`-wex-hdrleaf2 -wex-hdradapt`）。
2. **GPU 稳定性与高负载性能**：修复 `IntelAccelerator::gatherKeyRingData(CCS0)` 漏加 `SafeForceWake(true, 4)` 导致的 domain-4 引用计数下溢（避免 GPU reset 后永久 0% RC6）；集成 `-wex-fw-lease`、`-wex-adaptive-rps`、`-wex-wm-fast`。
3. **S0ix GPU 唤醒不崩溃（`kern_tgl_csb_wake.hpp`）**：延迟 `wrapTGLCSBWake` 中 CSB MMIO 初始化至唤醒后首次提交，并用 `pointerResetWriteAll(11) = 0xFF0FBB0B` 清除 S0ix 残留的 bits 15:12。
4. **S0ix 显示电源域关闭与 DC9 恢复（`kern_display13_sleep_wells.hpp`，`-wex-d13-sleep-wells`）**：睡眠前保存 AON/Combo PHY/PW1 寄存器并允许关闭 `PWR_WELL_CTL1/2`、`DBUF` 与进入 DC9；唤醒时清 `DC_STATE_EN[3]`、等 PG0 fuse 就绪并恢复失电寄存器。
5. **唤醒瞬间 64 px 竖条花屏根因修复（`Display13DBUF::upgradePlanarPrimaryRaw`）**：在 `wrapAlderLakeNPlanarDBUFWrite` 中将 Pipe A 纯 RGB 主平面的单 Slice `0x03FF0028` 自动升级为 Display 13 双 Slice `0x07FF0028`（2008 块）并同步更新 `plane+0x10C`，消除 `DBUF_CTL_S1` 断电引起的 64 像素周期白竖条（30fps 逐帧验证首帧起零花屏）。
6. **唤醒面板上电与 AUX 重试（`kern_display13_panel_wake.hpp`）**：`-wex-panel-wake -wex-panel-power-retry -wex-aux-retry` 修复唤醒黑屏 / `kIOReturnNotReady`。
7. **Type-C / 外接显示全链路修复**：`Display13DBUF::requiredSlices()` 保持 MBUS 2×2 成对供电（S0+S1 / S2+S3）；`Display13FBMemory::nativeLogicalSurface()` 在 GPU 缩放 HiDPI（`(fb+0x4338) & 0x30 != 0`）下承认 `fb+0x4340` 逻辑缓冲；`Display13WM` 放行硬件管线缩放器下采样并修正时钟上限为 `2 pixels/CDCLK`。

```bash
git clone https://github.com/b00t0x/WhateverXe.git
cd WhateverXe && git checkout 493972064866030d9442919ee3947c32a23d59a4
git apply /path/to/patches/WhateverXe-0.8.4-lg-gram-120hz-s0ix.patch
python3 tools/build.py --release
```

#### 2. S0ixStandby：Realtek RTS522A 读卡器芯片级断电（`patches/S0ixStandby-0.6.19-rts522a-pm.patch`）
基于 [labrouss/S0ixStandby](https://github.com/labrouss/S0ixStandby) 0.6.19（`c951df4`，[PR #23](https://github.com/labrouss/S0ixStandby/pull/23)）。新增 `-s0ixrtsxpm`，按 Linux `rts522a_force_power_down` 流程在进 D3hot 前执行时钟门控与芯片级下电（`CLK_PM_EN`、`PETXCFG`、`D3_DELINK_MODE_EN`、`PME_FORCE_CTL`、`FPDCTL ALL_POWER_DOWN`），使真 S0i3.0 驻留率从 0% 跃升至 **97.7%**。

#### 3. IntelSOFDMIC（`v0.3.1`）与定制 AppleALC 唯一内置麦克风融合（`tools/sofdmic/` + `patches/AppleALC-1.9.8-lg-gram-16z90rs-no-dead-dmic.patch`）
- `IntelSOFDMIC.kext` v0.3.1 经 `/Library/Extensions`（AuxKC）加载，零中断轮询与 AppleALC 共存（`SD[6]`/`SD[15]`），CL-DMA 冷启 `sof-rpl.ri` v2.12.0.1 + 动态 `NHLT-1.aml`，内置 RNNoise v0.1.1（严格内核 `-mno-sse` 隔离）、原生 `AppleHDA.kext` 本地化（`DevShortNameIMic` / `InternalMic` / `num-internal-mics=1` / Siri `'imic'`）、500 ms 自愈看门狗与空闲 5 s / S0ix 自动断电恢复。
- `patches/AppleALC-1.9.8-lg-gram-16z90rs-no-dead-dmic.patch` 基于上游 AppleALC 1.9.8，修改 ALC298 `layout-id = 3`（`PinConfigs`、`layout3.xml`、`PlatformsM.xml`）：禁用硬件未接线的 `0x12` 假内置麦引脚（`400000f0`）并移除 `9→34→18` 通路，同时将 3.5 mm 复合孔麦克风 `0x18` 保留为 `ExtMic` 并显式声明 `MikeyDriverRequired = false`（避免 `AppleHDADriver::completeStart` 阻塞 60 秒等待 `AppleMikeyDriver`；实测 25 ms 完成初始化）。

#### 4. LGGramFan 与 VirtualSMC 传感器修复（`EFI/OC/Kexts/LGGramFan.kext` + `tools/lgfan/`）
`lilucpu=17` 补足 Lilu 1.7.2 缺少 Raptor Lake-P (`0xBA`) 型号表的问题，恢复 `SMCProcessor` CPU 封装/核心温度与 RAPL 功耗；`LGGramFan.kext` v0.3.3 实现双通道 Intel RAPL（`MSR 0x610` + `MCHBAR 0x59A0`）三档性能 + 四档 EC 冷却独立记忆（开机默认标准性能 + 标准冷却 `0x00`）+ `\XINI` 原生 `Fn+F1` / `Fn+Shift+F1` + VirtualSMC 1.3.8 零 SSE 风扇插件。

#### 5. ForbiddenItlwm 0.7.0-beta.2：AX211 稳定性根因修复（`patches/ForbiddenItlwm-0.7.0-beta.2-lar-awdl-fixes.patch`）
基于上游 [retropineaple/ForbiddenItlwm](https://github.com/retropineaple/ForbiddenItlwm) `0.7.0-beta.2`（`83ced9a9c0b16468861e4f28232c8d36c6a9978c`），修复 3 处导致 AX211 长期运行断网与固件崩溃的根因（编译标识 `forbidden-0.7.0-beta.2-sequoia-fix1`）：
1. **消除每 45–50 分钟触发一次的 15–20 分钟整卡断网锁定（禁用 `IWX_MCC_SOURCE_MCC_API` / `source 9`）**：原版在设置 `itlwm_cc=` 或收到 macOS `setCOUNTRY_CODE` 时，通过 `source_id = 9` + OEM 测试密钥下发 `MCC_UPDATE_CMD`，触发 AX211 固件 AON 硬件计时器（`0xc0a26c50`）进入 OEM 法规测试模式，运行 ~45–50 分钟后锁死所有信道（`IWX_MCC_RESP_ILLEGAL`，持续 15 分钟固件运行时间且热重启仍保留）；补丁禁用 `iwx_mcc_apply_host_country()`，全程走标准 Intel LAR（`ZZ` / `GET_CURRENT` + `WIFI` CHUB 回调）自动学习路由器国家码。
2. **修复固件重启后 `site 4` 无限看门狗重启循环与 `queue-owned` 冲突**：在 `iwx_stop()` 与 `awdlCoexSync()` 代次切换时清空全部固件侧 AWDL 队列/站点/会话全局状态（`awdlCh6TxQueue`、`awdlCoexQueue`、`awdlCoexOrphanQueue`、`awdlPeers[]` 等），并在全部 9 处 TX/RX/BA/TVQM 匹配点加入 `sc->sc_generation` 代次校验，防止重启后正常 Wi-Fi `qid=2` 完成回报被误判为 AWDL 队列而漏清 `sc_tx_timer`。
3. **修复 `LMAC 0x0000420b` / `UMAC 0x20000070` 固件崩溃**：在 `awdlCoexTxSetup()` / `awdlCh6TxSetup()` 失败退回发送 `IWX_REMOVE_STA` 前，以及 `iwx_tvqm_enable_txq()` 在 `SCD_QUEUE_CFG` 成功后校验失败释放 DMA 环前，先调用 `iwx_flush_sta_tids(sc, sta_id, 0xffff)` 排空固件队列。

```bash
git clone https://github.com/retropineaple/ForbiddenItlwm.git
cd ForbiddenItlwm && git checkout 83ced9a9c0b16468861e4f28232c8d36c6a9978c
git apply /path/to/patches/ForbiddenItlwm-0.7.0-beta.2-lar-awdl-fixes.patch
python3 tools/build.py --target sequoia --out build-sequoia-fix1
```

#### 6. VoodooI2C / VoodooI2CHID 2.9.1：TOPS0102 压感触控板根因修复（`patches/VoodooI2CHID-lg-gram-ptp-fix.patch` + `patches/VoodooI2C-2.9.1-native-engine-ptp-fix.patch`）
基于上游 [VoodooI2C 2.9.1](https://github.com/VoodooI2C/VoodooI2C)（`6be653a`），针对 `TOPS0102`（`0x35CC:0x0103`）压感触控板在 macOS Sequoia 下的采样与状态机缺陷进行全链路修复：
1. **消除滑动停顿抬手再异地落指时的光标跨屏瞬移**：修复 `getInputReport`/`getReport` 在 I2C 读取失败时解析未初始化堆内存的隐患；移除轮询工作循环中的阻塞 `IOSleep(1)`，将原 50 ms（19 Hz）空闲盲区升级为 **2 / 4 / 8 ms（500 / 250 / 125 Hz）自适应无阻塞轮询 + 单次最多 4 包连读排空**（睡眠时随 `stopInterrupt()` 完全停表，零损 S0ix）；修复 `VoodooI2CMultitouchHIDEventDriver` 在 `ContactCount=0` 时漏更计数、打字防误触（`QuietTimeAfterTyping`）吞掉活跃手指抬手包，以及 `0x01`/`0x42`/`0x43` 杂散 ReportID 重放旧坐标的问题；将 `VoodooI2CNativeEngine` 重构为**按 `ContactID` 追踪全 5 槽位触点与 `1→0` 抬手过渡**（新落指强制锚定起点，并带物理不可能跨板跃迁自动抬手重锚保护）。
2. **消除点击时误弹右键/查询菜单闪退**：`TOPS0102` 无硬件压力轴（`TipPressure`），停用 `VoodooI2CNativeEngine` 在无压力传感器压感板上将微动点击伪造为 `pressure=0xff` 的假 Force Touch 逻辑（交由 `VoodooInput` 原生输出物理主键点击 `report[1]=1`），并避免将单指物理点击或并排双指右键误标为休息拇指（`kMT2FingerTypeThumb`）。
3. **消除原地轻触/快速点按偶发漏检与开机竞态**：针对 PTP 触控板原地轻触无中间位移包及 `AppleMultitouchTrackpadHIDEventDriver` 过滤 `<18 ms` 极短轻触的机制，自动补齐 1 帧同坐标 `state=4` 接触帧并通过非阻塞 `IOTimerEventSource` 保底 `24 ms` 轻触驻留窗口；双指与微动同帧按下时相位化先发落指帧；修复开机及唤醒 `0x05`/`0x03` 双字节特性报告重写与 `VoodooI2CNativeEngine::start()` 中 `VoodooInputSupported` 属性晚于 `registerService()` 的竞态。

```bash
git clone --recursive https://github.com/VoodooI2C/VoodooI2C.git
cd VoodooI2C && git checkout 6be653a && git submodule update --init --recursive
git apply /path/to/patches/VoodooI2C-2.9.1-native-engine-ptp-fix.patch
(cd "VoodooI2C Satellites/VoodooI2CHID" && git apply /path/to/patches/VoodooI2CHID-lg-gram-ptp-fix.patch)
/path/to/tools/touchpad/build-voodooi2c.sh "$PWD" /path/to/MacKernelSDK
/path/to/tools/touchpad/build-voodooi2chid.sh "$PWD" /path/to/MacKernelSDK
```

#### 7. 扬声器服务与历史补丁归档
- `patches/IntelBTPatcher-2.5.3-intel-only-filter.patch`：历史参考/备用补丁（当前 EFI 已由 `BTLEAdvFixup.kext` 接管蓝牙 USB Hook 以支持 AirDrop；若停用 `BTLEAdvFixup` 切回 `IntelBTPatcher`，可用该补丁避免 Sequoia 下 USB 外设异常）。
- `tools/audio/lggram-audiod.swift`：开机及唤醒后经 `ALCUserClientProvider`（`alcverbs=1`）初始化 4 颗智能功放并开启 0x17 引脚。
- `patches/WhateverXe-0.7.0-*` / `0.8.0-*` 为早期版本历史归档，当前 EFI 以 `WhateverXe-0.8.4-lg-gram-120hz-s0ix.patch` 为准。

</details>

---

<a id="troubleshooting"></a>
## 🔧 排障与已知问题

> [!WARNING]
> **升级 macOS 系统前必读**：`BTLEAdvFixup.kext` 会在内存中动态修补 `/usr/sbin/bluetoothd`，**升级任何 macOS 小版本/大版本前，务必先从 `boot-args` 删除 `-btleadv` 和 `-btleadvnodupfilter`**，避免增量更新校验失败或新版 `bluetoothd` 补丁失配！

### 常见排障速查

| 现象 / 需求 | 解决方法 |
|---|---|
| 显卡驱动导致开不了机 | 启动参数临时加 `-wexoff`（关闭 WEX）或 `-wex-noaccel`（仅帧缓冲、关闭加速） |
| macOS 起不来需修改 EFI | 进 Windows，管理员命令行执行 `mountvol S: /S`，编辑 `S:\EFI\OC` |
| 触控板偶发无响应 | `vi2ckick diag` 查看状态；手动重置：`vi2ckick set 050300; vi2ckick set 030300` |
| 开机后 Wi-Fi 不自动连 | `wifikick` 会自动重开一次，日志在 `/var/log/wifikick.log` |
| 扬声器没声音 | `sudo launchctl kickstart -k system/com.lggram.audiod`（日志 `/var/log/lggram-audiod.log`） |
| 内置麦克风状态 / 调降噪 | `sudo sofdmic-ctl status`；调 RNNoise `sudo sofdmic-ctl nr 90`（`0` 直通）；紧急禁用加 `-sofdmic-off` |
| 性能/冷却档位与 HUD | `lgfan status`；`lgfan perf eco\|balanced\|performance`；`lgfan cool silent\|low\|normal\|high [--for eco]`；快捷键 `Fn+F1` / `Fn+Shift+F1`；重载 HUD `launchctl kickstart -k gui/$(id -u)/com.lggram.lgfan-hud` |
| 查看 S0ix 睡眠驻留率 | `ioreg -r -c S0ixStandby -l \| grep -E "Last residency\|Last LPM\|Last C-state\|RTS522A"` |
| 升级 macOS 或停用 AirDrop | 升级前从 `boot-args` 删除 **`-btleadv`** 与 **`-btleadvnodupfilter`**；若想彻底关闭 AWDL 仅保留普通 Wi-Fi/蓝牙，追加 `-itlawdloff` 并删去上述两项 |
| 长时间运行后蓝牙打不开 / `bluetoothd` 崩溃卡死 | 确认 `config.plist` → `Kernel > Add` 中 **`BlueToolFixup.kext` 位于 `BTLEAdvFixup.kext` 之前**（否则内存回收回读 `BlueToolFixup` 补丁页时会触发 APFS `error 94` / `SIGBUS`，见 [ForbiddenItlwm#62](https://github.com/retropineaple/ForbiddenItlwm/issues/62)）；调整后重启并用 `ioreg -l -w0 -d1 \| grep -E "BTLEAdv(VerifyHook\|PatchedPages)"` 确认 `BTLEAdvVerifyHook = 1` 且两者的补丁页均已受保护 |
| AirDrop 传输速度偏低（2.4 GHz） | ① 本仓库已默认开启 **`-btleadvnodupfilter`** 实现 1–2 s 极速起传；② `fix1` 已使用标准 Intel LAR 自动从路由器学习国家码，**无需设置 `itlwm_cc=`**；③ Intel LAR 在 `CN` 等区域将 5 GHz 149–161 标为被动信道，若家里 5 GHz 路由器在 36–64 信道，AWDL 会回退 2.4 GHz ch6；将路由器 5 GHz 固定到 **149 信道**（或 153/157/161）即可解锁 5 GHz 80 MHz 高速直传（20–30 MB/s） |
| 重置 NVRAM 后默认进 Windows | 系统设置 → 通用 → 启动磁盘，重新选择 macOS |

### 已知限制与注意事项
- **Wi-Fi 7 MLO 与 AirDrop（`ForbiddenItlwm` / `BTLEAdvFixup`）**：Intel AX211 为 Wi-Fi 6E 硬件，接入 Wi-Fi 7 MLO 仅 WPA3 路由器时以单链路 Wi-Fi 6（`802.11ax` 160 MHz / 2401 Mbps）稳定运行，不支持 802.11be 多链路并发；两个 kext 为 Sequoia 15.2+ 专用（`MinKernel 24.2.0` / `MaxKernel 24.99.99`），**升级 macOS 前先移除 `-btleadv` 与 `-btleadvnodupfilter`**（在极高密度 BLE 公共场所极致在意续航时也可按需删去 `-btleadvnodupfilter`）。
- **超高带宽外接屏**：macOS 原生 Intel TGL 驱动未启用 DSC（`DSCSupport=0`）且不解析 HDMI 2.1 `HF-EEODB` 扩展块覆写；32:9 超宽屏（如 5120×1440 @ 120 Hz）请优先用 Type-C 直连 DP 1.4 线（4-lane HBR3）并在显示器 OSD 选非 DSC 刷新率，或通过 `/Library/Displays/Contents/Resources/Overrides/` 补全 DisplayID 1.3 时序。
- **插电满电短暂暗唤醒**：插着电源且接近满电（`FullyCharged=No`）时 macOS 可能每数分钟暗唤醒一次（电池睡眠不受影响），详见 [S0ixStandby BATTERY-FULL.md](https://github.com/labrouss/S0ixStandby/blob/main/docs/BATTERY-FULL.md)。
- **浏览器 HDR**：Safari 不支持 YouTube VP9/AV1；Chrome 请保持默认 SDR，切勿强加 `--force-color-profile=hdr10`（会触发 GPU 挂起）。内屏 HDR 请用 QuickTime 播放 HEVC PQ/BT.2020 片源。
- **休眠（Hibernate）与触控板**：`hibernatemode 25` 不可用（请用 `hibernatemode 0` 真 S0ix 睡眠）；触控板采用稳定轮询模式（`-vi2c-force-polling`）。
- **内置麦克风安装位置**：`IntelSOFDMIC.kext` 依赖 `IOAudioFamily`，须通过 `sudo ./tools/sofdmic/install.sh` 装入 `/Library/Extensions`（AuxKC）并重启生效，不可放入 `EFI/OC/Kexts`。
- **EC 冷却模式与风扇 RPM 读数**：16Z90RS 原厂 EC 固件（`512100`）不向系统暴露硬件风扇转速计 RPM（HUD 显示「EC 温控」、`iStat Menus` 显示 `0 RPM` 属固件限制，实际切换档位风扇转速正常变化）；EC 在 **`无声 (Silent, 0x33)`** 下风扇停转零风噪（不锁频，持续高载易触 94–95 °C 热保护），**`低噪 (Low, 0x11)`** 下风扇低速运转且硬件锁死 CPU 400 MHz，故 `LGGramFan v0.3.3` 默认采用 **`标准 (Normal, 0x00)`** 冷却。

---

## 📁 目录结构

```text
EFI/BOOT/BOOTx64.efi        OpenCore 引导文件（仅 U 盘启动用）
EFI/OC/                     OpenCore 1.0.8 + 驱动 + ACPI + OpenCanopy 主题
ACPI-src/                   SSDT 源码（含 SSDT-LPS0 / SSDT-LID-PRW0）
docs/images/                LG gram Style 16 实机桌面展示图 + IntelSOFDMIC / LGGramFan 实机截图
patches/                    WhateverXe / S0ixStandby / ForbiddenItlwm / AppleALC / VoodooI2C(HID) / IntelBTPatcher 补丁
resources/display/          原厂 256B EDID 备份
tools/install.sh            安装后工具一键安装（audiod / wifikick / vi2ckick）
tools/audio/                扬声器服务（lggram-audiod）和手动功放脚本
tools/sofdmic/              自研 IntelSOFDMIC.kext v0.3.0（SOF IPC4 内置麦克风 + RNNoise + Siri 'imic'）源码与安装脚本
tools/lgfan/                自研 LGGramFan.kext v0.3.3（RAPL 性能档 + EC 冷却独立记忆 + Fn+F1/Fn+Shift+F1 + HUD）源码与安装脚本
tools/wifikick/             开机 Wi-Fi 自动重连
tools/touchpad/             vi2ckick 及 VoodooI2C / VoodooI2CHID 编译脚本
tools/diagnostics/          显示与 HEVC 硬解检测工具
```

---

## 🙏 致谢与许可

- [acidanthera](https://github.com/acidanthera)：OpenCore、Lilu、VirtualSMC、AppleALC、RestrictEvents、CPUFriend、NVMeFix、VoodooPS2、BrcmPatchRAM、BrightnessKeys
- [b00t0x/WhateverXe](https://github.com/b00t0x/WhateverXe)、[WhateverXe-Graphics](https://github.com/b00t0x/WhateverXe-Graphics)、[AMFIAnchor](https://github.com/b00t0x/AMFIAnchor)、[CpuTopologyRebuild](https://github.com/b00t0x/CpuTopologyRebuild)
- [labrouss/S0ixStandby](https://github.com/labrouss/S0ixStandby)：macOS S0ix 现代待机支持框架
- [thesofproject/sof-bin](https://github.com/thesofproject/sof-bin)（Intel SOF IPC4 签名固件，BSD-3-Clause）、[xiph/rnnoise](https://github.com/xiph/rnnoise)（RNNoise v0.1.1 神经网络降噪，BSD-3-Clause）、[new-green/VoodooHDA-SOF](https://github.com/new-green/VoodooHDA-SOF)（RNNoise 内核适配与看门狗思路）、[shubhambanekar/LatSOFAudio](https://github.com/shubhambanekar/LatSOFAudio)（Siri `'imic'` 选择器经验）
- [retropineaple/ForbiddenItlwm](https://github.com/retropineaple/ForbiddenItlwm)（Intel Wi-Fi 6 / WPA3 / AWDL AirDrop 与 `BTLEAdvFixup`）、[OpenIntelWireless](https://github.com/OpenIntelWireless) 与 [lshbluesky/IntelBluetoothFirmware](https://github.com/lshbluesky/IntelBluetoothFirmware)
- [samranahmad09/WhateverXe-RaptorLakeP](https://github.com/samranahmad09/WhateverXe-RaptorLakeP)、[VoodooI2C](https://github.com/VoodooI2C/VoodooI2C)、[1Revenger1/ECEnabler](https://github.com/1Revenger1/ECEnabler)
- Linux 内核 `sound/hda/codecs/realtek`（LG gram Style 功放初始化）、`sound/soc/sof/intel/`（cAVS 2.5 SOF IPC4 参考）与 `drivers/misc/cardreader/rts5227.c`（RTS522A 断电序列）

EFI 中的二进制与补丁组件版权归原作者所有，按各自许可分发：OpenCore、Lilu、WhateverXe、AMFIAnchor、S0ixStandby、IntelSOFDMIC、LGGramFan、Intel SOF 固件与 RNNoise 为 BSD-3-Clause；VoodooI2C、ForbiddenItlwm / itlwm 等为 GPL-2.0 / GPL-3.0；`patches/` 补丁遵循被修改项目许可；`tools/` 其余自写脚本以 MIT 许可发布。本项目仅供学习研究，请遵守 Apple 软件许可协议。

---

<a id="english-summary"></a>
## 🌐 English Summary

> **The best "MacBook Air" in the universe as of 2026** — a **1.25 kg** Aurora White iridescent Gorilla Glass laptop (260 g lighter than a 15" MacBook Air) with a **16" 3200×2000 @ 120 Hz HDR OLED**, hidden LED haptic glass touchpad, **80 Wh** battery, true **S0i3.0 (97.7%)** Modern Standby, native **Wi-Fi 6 & AirDrop**, custom **RNNoise neural-denoised built-in DMIC**, and custom **dual-dimension RAPL/EC HUD**, running **macOS Sequoia 15.8.2** on **OpenCore 1.0.8** (`MacBookPro16,2`). *SMBIOS values in `EFI/OC/config.plist` are sanitized placeholders — generate your own before booting.*

**Working**:
- **Iris Xe acceleration**: WhateverXe 0.8.4 + `patches/WhateverXe-0.8.4-lg-gram-120hz-s0ix.patch` + WhateverXe Graphics 0.4.5 + AMFIAnchor 0.1.2 (CCS0 ForceWake underflow fix, Render ForceWake lease, Adaptive RPS, WM fast path).
- **Internal 3200×2000 @ 120.00 Hz HiDPI OLED**: DPCD AUX brightness (incl. Fn keys & post-wake), internal HDR/EDR 2.0 (CoreDisplay CPU generation fix), hardware HEVC Main / Main10 decoding (verified pre- and post-wake), Metal compute.
- **True S0ix Modern Standby (`Deep Idle`)**: measured **CC7 99%, PC10 99%, S0i3.0 ~97.7%** (power LED turns off during sleep), physical lid close/open wake via EC GPE `0x6E` (`SSDT-LID-PRW0` + `_Q6C` thermal SCI storm disarm + `DPOF` IOM latch prevention), Ice Lake-U CPUID spoof (`0x000706E5` preserving 16 logical CPUs to unlock XCPM C7–C10), `S0ixStandby` 0.6.19 + `-s0ixrtsxpm` (Realtek RTS522A chip power-down), Display 13 sleep power-well shutdown + DC9 restore (`-wex-d13-sleep-wells`), zero wake stripes (`Display13DBUF::upgradePlanarPrimaryRaw`), and deferred S0ix CSB wake reset (`TGLCSBWake`).
- **CPU topology & power management**: `CpuTopologyRebuild` 2.0.2 + `CPUFriend` 1.3.0 (`EPP=0x20`, `perf-bias=0x03`).
- **External displays (Type-C DP Alt Mode / HDMI hubs)**: verified zero-fault output, HiDPI scaling (GPU-scaled & pipe-scaler downscaled), high refresh (1080p/1440p @ 120 Hz, 4K HiDPI), mirror/extended switching, and hot-unplug/replug (`Display13DBUF::requiredSlices` MBUS 2×2 pairs, `Display13FBMemory::nativeLogicalSurface` `fb+0x4340`, `Display13WM` 2-PPC CDCLK budget).
- **Native Unique Built-in Microphone (custom [`IntelSOFDMIC.kext`](tools/sofdmic/README.md) v0.3.1 + patched `AppleALC` 1.9.8)**: Intel PCH cAVS 2.5 Audio DSP (`8086:51CA`) PDM DMIC driver (installed via `sudo ./tools/sofdmic/install.sh`). Cold-boots Intel-signed `sof-rpl.ri` v2.12.0.1 (~136 ms) + dynamic ACPI `NHLT`, coexists zero-IRQ with AppleALC speakers & S0ix sleep (5 s idle + pre-sleep DSP power-down), integrates **RNNoise v0.1.1** neural noise suppression (~1.3% CPU, −30.9 dB background noise reduction, strictly `-mno-sse` isolated), binds `AppleHDA.kext` native localization (`DevShortNameIMic` / `InternalMic` / `num-internal-mics=1` / `'bltn'` / `'imic'` for Siri & Dictation), and includes a 500 ms stall-recovery watchdog. Paired with `patches/AppleALC-1.9.8-lg-gram-16z90rs-no-dead-dmic.patch` (disabling the unwired ALC298 `0x12` phantom mic and setting `ExtMic` `MikeyDriverRequired=false` for instant 25 ms boot), macOS exposes a single native **Built-in Microphone** alongside the 4-amp speakers and 3.5 mm combo jack.
- **CPU thermal sensors & dual-dimension perf/cooling control (custom [`LGGramFan.kext`](tools/lgfan/README.md) v0.3.3)**: `lilucpu=17` restores `SMCProcessor.kext` CPU package/core temps, voltage, and RAPL power; bundled `LGGramFan.kext` controls unlocked dual-channel Intel RAPL (`MSR 0x610` + `MCHBAR 0x59A0`) across 3 performance modes (**Eco 12W/18W · Balanced 28W/43W · Performance 38W/56W** via **`Fn+F1`**) and independently remembers a 4-tier EC cooling curve (**Silent [0x33 fan off] / Low [0x11 400 MHz EC lock] / Normal / High** via **`Fn+Shift+F1`**; defaults to **Balanced + Normal** at boot with boot/S0ix-wake race guard), exposes a VirtualSMC fan plugin (0 SSE/FPU instructions), and pairs with `./tools/lgfan/install.sh` (`lgfan` CLI + 0% idle-CPU native frosted-glass HUD).
- **Wi-Fi 6 / WPA3 / AirDrop & Peripherals**: Intel AX211 via [`ForbiddenItlwm`](https://github.com/retropineaple/ForbiddenItlwm) 0.7.0-beta.2 + `patches/ForbiddenItlwm-0.7.0-beta.2-lar-awdl-fixes.patch` (`fix1`: standard Intel LAR eliminating the 45-min AX211 OEM test-mode 15-min RF lockout, generation-guarded AWDL queue reset fixing `site 4` watchdog loops & `queue-owned`, and `iwx_flush_sta_tids` before `REMOVE_STA` fixing `LMAC 0x0000420b` firmware crashes; `802.11ax` 160 MHz / 2401 Mbps, WPA3-only & Wi-Fi 7 MLO single-link compatible, `-itlwmlidwake`, AWDL AirDrop) + `IntelBluetoothFirmware` 2.5.3 + `BlueToolFixup` 2.7.2 + `BTLEAdvFixup` 0.9.11 (`-btleadv -btleadvnodupfilter`, replacing `IntelBTPatcher` for fast 1–2 s AirDrop discovery; loaded after `BlueToolFixup` so its APFS/CS verification hook covers `BlueToolFixup`'s `bluetoothd` patches too) + `PowerTimeoutKernelPanic = false` (S0ix `S0i3.0 97.7%` preserved), I2C `TOPS0102` haptic touchpad (125–500 Hz zero-sleep polling + `VoodooI2CHID` / `VoodooI2CNativeEngine` PTP fixes: zero missed taps, zero spurious Force-Click popups, zero re-touch cursor jumps), speakers (`tools/audio`), NVMe, battery, camera, USB.

**Upstream contributions**:
- WhateverXe: [b00t0x/WhateverXe#297](https://github.com/b00t0x/WhateverXe/issues/297), [#298](https://github.com/b00t0x/WhateverXe/issues/298), [#299](https://github.com/b00t0x/WhateverXe/issues/299) (related to [#286](https://github.com/b00t0x/WhateverXe/issues/286)).
- S0ixStandby: [labrouss/S0ixStandby#23](https://github.com/labrouss/S0ixStandby/pull/23) (merged in `v0.6.21`, verified on `v0.6.23`).
- VoodooI2C / VoodooI2CHID: [VoodooI2C/VoodooI2C#600](https://github.com/VoodooI2C/VoodooI2C/pull/600), [VoodooI2C/VoodooI2CHID#87](https://github.com/VoodooI2C/VoodooI2CHID/pull/87).
- ForbiddenItlwm: [retropineaple/ForbiddenItlwm#150](https://github.com/retropineaple/ForbiddenItlwm/pull/150) ([#147](https://github.com/retropineaple/ForbiddenItlwm/issues/147), merged in `v0.7.0-beta.3`), [#149](https://github.com/retropineaple/ForbiddenItlwm/issues/149) (fixed in `v0.7.0-beta.3`), [#151](https://github.com/retropineaple/ForbiddenItlwm/pull/151) ([#148](https://github.com/retropineaple/ForbiddenItlwm/issues/148)).

**Known issues / caveats**:
- **ForbiddenItlwm / BTLEAdvFixup**: AX211 is Wi-Fi 6E hardware (connects single-link `802.11ax` to Wi-Fi 7 MLO WPA3 routers; no 802.11be multi-link concurrency). Remove `-btleadv` and `-btleadvnodupfilter` from `boot-args` before macOS updates; standard Intel LAR learns your country code automatically from the router (`itlwm_cc=` is intentionally ignored in `fix1` to avoid AX211 firmware's `MCC_API` test-mode lockout; add `-itlawdloff` + remove `-btleadv`/`-btleadvnodupfilter` to disable AirDrop).
- **Ultrawide / HDMI 2.1 displays**: Apple's TGL framebuffer disables DSC (`DSCSupport=0`) and ignores `HF-EEODB` overrides; use a direct 4-lane Type-C → DisplayPort 1.4 cable or a DisplayID 1.3 override.
- **Hibernate & ALS**: Disk hibernation (`hibernatemode 25`) is unsupported (use S0ix `hibernatemode 0`); no physical ambient light sensor; avoid `--force-color-profile=hdr10` in Chrome.
