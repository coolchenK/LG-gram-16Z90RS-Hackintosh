# 截止于2026年，全宇宙最好的MacBook Air ~.~ 
# LG gram Style 16 (16Z90RS) 黑苹果 · macOS Sequoia 15.8.2 · OpenCore 1.0.8

LG gram Style 16（16Z90RS，2023 款，i5-1340P / Iris Xe / 3200×2000 120 Hz OLED）运行 macOS Sequoia 15.8.2 的完整 EFI、补丁源码、ACPI 源码和安装后工具。

核显加速（WhateverXe 0.8.4 + 本仓库补丁 + WhateverXe Graphics 0.4.5）、**3200×2000 @ 120 Hz HiDPI OLED**、内屏 HDR（EDR 2.0）、亮度调节（含睡眠唤醒后）、HEVC Main/Main10 硬解、**Type-C 外接显示（高刷 / HiDPI / 镜像扩展 / 热插拔）**、**真 S0ix 现代待机深度睡眠（PC10 99% / S0i3.0 ~97.7% / 电源灯熄灭 / 物理合盖开盖唤醒 / 唤醒零花屏）**、**自研内置数字麦克风驱动（`IntelSOFDMIC.kext` v0.3.0：Intel cAVS 2.5 SOF IPC4 + RNNoise 神经网络降噪 + Siri `'imic'` + S0ix 自动断电）**、**VirtualSMC 完整 CPU 温度/功耗传感与自研双维度性能/冷却控制系统（`LGGramFan.kext` v0.3.2：`Fn+F1` 切内核 Intel RAPL 性能档 + `Fn+Shift+F1` 独立调各性能档 EC 冷却并持久化记忆 + 原生毛玻璃悬浮 HUD）**、**Wi-Fi 6（`802.11ax` 2401 Mbps · 仅 WPA3 / Wi-Fi 7 MLO 单链路）+ Intel 原生隔空投送 AirDrop（`ForbiddenItlwm 0.7.0-beta.2` + `BTLEAdvFixup 0.9.11`）**、大小核拓扑与电源管理、扬声器、触控板、蓝牙均已可用。

**本仓库的 EFI 已去除个人信息**：`PlatformInfo > Generic` 里的序列号、MLB、SystemUUID、ROM 都是占位值，使用前必须生成自己的（见[第 4 步](#4-生成-smbios)）。

---

## 目录

- [特色自研驱动与实机截图](#-特色自研驱动与实机截图)
- [机型配置](#机型配置)
- [硬件工作状态](#硬件工作状态)
- [安装步骤](#安装步骤)
- [EFI 说明](#efi-说明)
- [本仓库的修复补丁](#本仓库的修复补丁)
- [上游贡献](#上游贡献)
- [排障](#排障)
- [目录结构](#目录结构)
- [致谢与许可](#致谢与许可)
- [English summary](#english-summary)

---

## ✨ 特色自研驱动与实机截图

除显示/睡眠补丁外，本仓库从零自研了两套深度适配 LG gram 16Z90RS 的 macOS 原生内核驱动与配套工具，全部通过 **ASan/UBSan 单元测试**与 **`-mno-sse` 零内核浮点/SSE 反汇编审计**，并在真实 Sequoia 15.8.2 系统上长期验证稳定：

### 🎙️ 1. 自研内置数字麦克风驱动 — [`IntelSOFDMIC`](tools/sofdmic/README.md) (`v0.3.0`)

现代 12/13 代 Intel 轻薄本的阵列数字麦克风（PDM DMIC）直连 Intel PCH **cAVS 2.5 Audio DSP**（`8086:51CA`）而非 Realtek HDA Codec，传统 `AppleHDA` / `AppleALC` 无法识别——这也是近年黑苹果笔记本最难啃的硬件痛点之一。本仓库自研的 `IntelSOFDMIC.kext` 直接在 macOS 内核中实现了完整的 **Intel SOF IPC4** 固件引导与音频采集栈：

- **与 AppleALC 扬声器零冲突共存**：匹配 `IOResources` 并映射 `HDEF@1F,3` BAR0/BAR4，从高端流描述符动态分配独立未占用通道（`SD[6]` 采集 / `SD[15]` 固件加载），采用纯零中断轮询（`ioc = 0`），完全不触碰 `GCTL`、`INTCTL`、`CORB/RIRB` 或 AppleHDA 在用流，ALC298 扬声器与 3.5mm 耳机孔不受任何影响。
- **原生 SOF IPC4 + 动态解析本机 ACPI `NHLT`**：通过 CL-DMA 冷启 Intel 官方签名 `sof-rpl.ri`（v2.12.0.1），动态解析本机 `NHLT-1.aml` 构建 48 kHz / 2ch / 32-bit 双管线 IPC4 采集通路，实测 **~136 ms** 完成冷启动。
- **内置 [RNNoise v0.1.1](https://github.com/xiph/rnnoise) 实时神经网络降噪 + 严格内核 SSE 隔离**：
  - 完整信号链：`+24 dB` 前级电平匹配 → 95 Hz 4 阶 Butterworth 高通滤波 → **RNNoise 神经网络实时降噪**（单核 CPU 仅约 **1.3%**）→ 可选近场人声门限 → `-1 dBFS` 峰值限幅与软削波。
  - 实机 A/B 测试（相同 `+30 dB` 总增益）：停顿底噪由 `-38.4 dBFS` 骤降至 **`-69.3 dBFS`（净降噪 `-30.9 dB`）**，正常人声损失仅 `-0.3 dB`；开启近场门限后可进一步压低至 `-77.8 dBFS`。
  - 严格隔离：所有内核线程翻译单元强制 `-mno-sse` 编译（审计 **0 条 SSE/FPU 指令**），RNNoise 与浮点运算仅在 `coreaudiod` 回调线程中隔离执行。
- **原生 Siri / 听写 + S0ix 零功耗损耗 + 500 ms 自愈看门狗**：
  - 发布 Apple 原生 `'bltn'` / `'imic'` 输入源标识，支持系统听写、Siri 与微信/会议软件开箱即用；
  - 录音结束 **5 秒空闲自动断电**并在进入 S0ix 睡眠前强制下电、逐位恢复 `PGCTL`/`CGCTL`/`EM2`/`LTRP`/`PPCTL` 寄存器，丝毫不影响 `S0i3.0 97.7%` 深度睡眠；
  - 128 KiB 大环形缓冲 + 500 ms DMA 卡死两级自动恢复看门狗；配套 `sudo sofdmic-ctl status / nr / gate` 支持在线实时调节降噪强度与人声门限。

<p align="center">
  <img src="docs/images/sofdmic-status.png" alt="IntelSOFDMIC v0.3.0 实机状态与 macOS CoreAudio 截图" width="88%" />
  <br />
  <sub>实机截图：<code>sofdmic-ctl status</code>（cAVS 2.5 DSP 136 ms 冷启 + RNNoise 90% 降噪 + 零卡死）与 <code>system_profiler SPAudioDataType</code>（<code>Built-in Digital Microphone</code> / <code>Intel cAVS SOF</code> 48 kHz 默认输入，与 AppleALC 扬声器完美共存）</sub>
</p>

> 安装与完整调参文档见 [**`tools/sofdmic/README.md`**](tools/sofdmic/README.md)（一键安装：`sudo ./tools/sofdmic/install.sh`）。

---

### 🌀 2. 自研双维度性能与冷却控制系统 — [`LGGramFan`](tools/lgfan/README.md) (`v0.3.2`)

在 macOS 上完整重构并超越 Windows 原厂 LG Smart Assistant 的性能与散热体验——将 **CPU 性能模式（内核级 Intel RAPL 功耗墙）** 与 **EC 冷却模式（4 档风扇温控曲线）** 解耦为两个独立维度，并支持按性能模式**独立持久化记忆冷却档位**：

- **内核级 Intel RAPL 性能模式（`MSR 0x610` + `MCHBAR 0xFEDC59A0` 双通道）**：实测 16Z90RS 双通道 RAPL 均未锁定（`LOCK=0`），驱动严格检锁且绝不置位 bit 63、S0ix 唤醒自动重施、卸载自动还原 BIOS 出厂寄存器。
- **独立记忆 EC 冷却曲线（`TFN2._FSL` → `DFAN 0xCF`）**：按真实硬件散热强度排序为 **`无声 (Silent, 0x11, EC 硬件锁频 400 MHz) → 低噪 (Low, 0x33) → 标准 (Normal, 0x00, 开机默认) → 高性能 (High, 0x22)`**；开机默认 **标准性能 + 标准冷却 (`Normal`, `0x00`)**，避免 `Low` 在持续轻中载下触及 94–95 °C EC 热节流（如需极致安静又不降单核响应，推荐切到 **`节能 (12W/18W) + 标准冷却`**）。内置开机 40 s / S0ix 唤醒 12 s 防竞态守卫，任意性能档下微调冷却档位后自动持久化到偏好设置，切换档位或重启后自动恢复。
- **极简双 `Fn` 零冲突快捷键（零 ACPI Rename、零辅助功能权限）**：直接绑定原厂空闲 ACPI 设备 `\XINI (LGEX0820)` 并调用 `OREP(4, 1)`：
  - **`Fn + F1`**：循环切换 **性能模式**（`节能 → 标准 → 高性能`），并自动恢复该性能档记住的冷却模式；
  - **`Fn + Shift + F1`**：按真实散热强度单独循环调整 **当前性能模式下的冷却模式**（`无声 (400MHz) → 低噪 → 标准 → 高性能`）并自动记住。
- **原生毛玻璃双维度 HUD + VirtualSMC 1.3.8 原生风扇插件**：配套 `lgfan` 命令行与纯原生 AppKit 悬浮弹窗守护进程 `lgfan-hud`（待机 **0.0% CPU / 0 唤醒**，不抢焦点、全屏应用上方可见），内核二进制经 `-mno-sse` 审计 **0 条 FPU/SSE 指令**。

| 性能模式（`Fn+F1`） | Intel RAPL 功耗墙（MSR + MMIO） | 默认绑定冷却档（可由 `Fn+Shift+F1` 独立改写并记忆） | 适用场景 |
|---|---|---|---|
| **节能 (`Eco`)** | `PL1 12W` / `PL2 18W` | **低噪 (`Low`, `DFAN=0x33`)** | 电池续航、静谧办公（追求零热节流低噪可改为绑定 `标准 Normal`） |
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
  <sub>实机截图：<code>lgfan status</code> 与 <code>lgfan diag</code>（<code>LGGramFan v0.3.2</code>，验证 <code>MSR 0x610</code> &amp; <code>MCHBAR+0x59A0</code> 双通道 <code>LOCK=0</code>、默认标准 <code>28W/43W</code> + 标准冷却与三档独立记忆映射）</sub>
</p>

> `LGGramFan.kext` 已内置于 EFI 开机自动生效；用户态 CLI 与毛玻璃 HUD 一键安装与详解见 [**`tools/lgfan/README.md`**](tools/lgfan/README.md)（`./tools/lgfan/install.sh`）。

---

## 机型配置

| 部件 | 型号 |
|---|---|
| 机型 | LG gram Style 16（16Z90RS），2023 |
| CPU | Intel Core i5-1340P（Raptor Lake-P，4P+HT + 8E，16 线程） |
| 核显 | Intel Iris Xe（`8086:A7A0`，rev 04，80 EU） |
| 屏幕 | 16" OLED 3200×2000 120 Hz（Samsung ATNA60BX02-0，eDP，VESA DPCD AUX 背光） |
| 内存 | 16 GB LPDDR5-6400（板载） |
| 硬盘 | SK hynix PC801 512 GB NVMe（`1C5C:1959`） |
| 无线 | Intel AX211（Wi-Fi `8086:51F1`，蓝牙 `8087:0033`） |
| 读卡器 | Realtek RTS522A PCIe Card Reader（`10EC:522A`） |
| 声卡 | Realtek ALC298（`1854:0492`）+ 4 颗智能功放 + Intel cAVS 2.5 DSP（`8086:51CA`）双阵列 PDM 数字麦克风 |
| 触控板 | TOPS0102（`35CC:0103`），I2C HID，挂在 I2C0（`8086:51E8`） |
| 键盘 | PS/2 |

| 软件 | 版本 |
|---|---|
| macOS | Sequoia 15.8.2（24H232） |
| OpenCore | 1.0.8 RELEASE（GUI：OpenCanopy / GoldenGate） |
| SMBIOS | MacBookPro16,2 |
| SIP | `csr-active-config = 03080000`（0x803，WhateverXe Graphics 要求） |

## 硬件工作状态

| 硬件 | 状态 | 说明 |
|---|---|---|
| CPU 拓扑与电源管理 | ✅ | 16 线程，XCPM；`CpuTopologyRebuild` 2.0.2 + `CPUFriend` (`EPP=0x20`, `perf-bias=0x03`)；Ice Lake-U CPUID 伪装解锁 C7–C10；"关于本机"显示 i5-1340P（RestrictEvents） |
| 核显加速 | ✅ | Metal 2 / OpenGL，WhateverXe 0.8.4 + 本仓库补丁 + WhateverXe Graphics 0.4.5 + AMFIAnchor 0.1.2；已修 CCS0 ForceWake 下溢、ForceWake 租约、自适应 RPS |
| 内屏 120 Hz HiDPI | ✅ | 3200×2000 @ 120.00 Hz（`pixelClock=809.55 MHz`），无色带 |
| 内屏亮度 | ✅ | DPCD AUX 背光；Fn 亮度键可用；S0ix 睡眠/关屏唤醒后仍可正常读写 |
| HEVC Main / Main10 硬解 | ✅ | VideoToolbox 强制硬解测试（含 S0ix 睡眠唤醒后）：Main 8-bit 与 Main10 10-bit 均通过硬件解码 |
| 内屏 HDR（EDR） | ✅ | 修正 CoreDisplay 代数判断，potential / live QuickTime PQ 10-bit HEVC EDR 均为 2.0（内屏 HDR 走 EDR 路径，系统设置无外接 HDR10 开关属正常） |
| **睡眠（S0ix 现代待机）** | ✅ | `Deep Idle` 实测 **CC7 99%、PC10 99%、S0i3.0 97.7%**，睡眠期间电源灯熄灭，唤醒零花屏，GPU 四引擎与外设全部恢复（本机 BIOS 原厂仅支持 S0ix，不含传统 S3） |
| **物理合盖 / 开盖唤醒** | ✅ | `SSDT-LID-PRW0`（仅 Darwin 生效）通过 EC GPE `0x6E` 唤醒并解除 `_Q6C` 2 Hz 热阈值 SCI 风暴 |
| 休眠（Hibernate 写盘） | ❌ | `hibernatemode 25` 休眠镜像写入磁盘不可用，请保持 `hibernatemode 0` 使用 S0ix 深度睡眠 |
| 键盘 | ✅ | VoodooPS2；Fn 亮度键、声音键、`Fn+F1` 性能档 / `Fn+Shift+F1` 冷却档快捷键可用 |
| **温度与双维度性能/冷却控制** | ✅ | `lilucpu=17` 恢复 `SMCProcessor`（CPU 封装/核心温度 `TC0P`/`TC1C`–`TC4C`、电压、RAPL 功耗）；自研 [`LGGramFan.kext`](tools/lgfan/README.md) v0.3.2 支持 **`Fn+F1`** 切 3 档 Intel RAPL 性能（节能 12W / 标准 28W / 高性能 38W）与 **`Fn+Shift+F1`** 单独调各性能档下的 4 档 EC 冷却并持久化记忆（开机默认 **标准性能 + 标准冷却**；`无声 0x11` 为 EC 硬件锁频 400 MHz）+ 仿 LG Smart Assistant 悬浮 HUD + VirtualSMC 风扇接口（注：16Z90RS EC 固件不回传硬件转速计 RPM） |
| 触控板 | ✅ | 多指手势；轮询模式；本仓库补丁修复"开机后不响应" |
| 扬声器 | ✅ | 需安装 `lggram-audiod`（初始化 4 颗功放、打开 0x17 引脚，唤醒后自动重新初始化） |
| 耳机孔 | ✅ | 正常 |
| **内置麦克风（Intel SST DMIC）** | ✅ | 自研 [`IntelSOFDMIC.kext`](tools/sofdmic/README.md) v0.3.0（SOF IPC4 + 本机 NHLT + **RNNoise 神经网络降噪** + Siri `'imic'` + 500 ms 卡死自愈看门狗），与 AppleALC 扬声器共存；空闲 5 s 与 S0ix 睡眠自动断电恢复 |
| **Wi-Fi 6（2.4G/5G · 仅 WPA3 / Wi-Fi 7 MLO 单链路）** | ✅ | [`ForbiddenItlwm`](https://github.com/retropineaple/ForbiddenItlwm) 0.7.0-beta.2（Sequoia 15.8.2）：支持 `802.11ax`（实测 160 MHz / 2401 Mbps）、WPA3 Personal 与 Wi-Fi 7 MLO 路由器单链路接入（AX211 为 Wi-Fi 6E 硬件，不含 802.11be 多链路并发）；含 `-itlwmlidwake` 合盖唤醒提前就绪，S0ix `S0i3.0 97.7%` 无损，`wifikick` 兜底开机重连 |
| **蓝牙 / 隔空投送（AirDrop）** | ✅ | `IntelBluetoothFirmware` 2.5.3 + `BTLEAdvFixup` 0.9.11 + `BlueToolFixup` 2.7.2 + `ForbiddenItlwm` AWDL（配合 `PowerTimeoutKernelPanic = false` 与 `-btleadvnodupfilter` 极速发现）；支持双向隔空投送且睡眠唤醒后持续可用（更新 macOS 前务必先移除 `-btleadv` 与 `-btleadvnodupfilter`，详见下方排障） |
| NVMe 硬盘 | ✅ | NVMeFix |
| 电池 | ✅ | ECEnabler + SMCBatteryManager |
| 摄像头 / USB | ✅ | 可用 |
| Type-C / HDMI 外接显示 | ✅ | 经 Type-C（DP Alt Mode / 拓展坞）实测正常输出、切分辨率/高刷（1080p/1440p @ 120 Hz、4K HiDPI）、镜像/扩展与热插拔均零故障；已修 MBUS 2×2 半组断电竖条、GPU 缩放 `fb+0x4340` 报错与管线缩放/2-PPC 水印限制（高带宽超宽屏如 5120×1440 @ 120 Hz 需 Type-C 直连 DP 1.4 线走 4-lane HBR3） |
| 自动亮度 / 环境光传感器 | ❌ | 硬件本身无物理环境光传感器（无 ACPI0008 / ISH / I2C 光感设备） |

## 安装步骤

### 1. BIOS

开机按 F2 进入 BIOS，关闭 **Secure Boot**。

### 2. Windows 端准备（保留 Windows 双系统）

1. **暂停 BitLocker**（控制面板 → BitLocker → 暂停保护），否则改动分区或启动项后 Windows 会要求输入恢复密钥。
2. 在"磁盘管理"里压缩 C 盘，给 macOS 留出空间（建议 200 GB 以上），新建一个分区，安装时再用"磁盘工具"抹成 APFS。
3. 准备安装介质，二选一：
   - **U 盘**：用 OpenCore 自带的 `Utilities/macrecovery/macrecovery.py` 下载 Sequoia 恢复镜像，放到 FAT32 U 盘的 `com.apple.recovery.boot` 目录，再把本仓库的 `EFI` 文件夹复制到 U 盘根目录；
   - **硬盘分区**：再分一个 2 GB 的 FAT32 分区放 `com.apple.recovery.boot`；也可以另建一个 exFAT 分区放离线安装包 `InstallAssistant.pkg`。

### 3. 把 EFI 放进 EFI 分区

以管理员身份打开命令提示符：

```bat
mountvol S: /S
xcopy /E /I EFI\OC S:\EFI\OC
```

- **不要**覆盖 `S:\EFI\Boot` 和 `S:\EFI\Microsoft`（Windows 的引导文件）。本仓库的 `EFI/BOOT/BOOTx64.efi` 只给 U 盘启动用。
- 添加 OpenCore 的固件启动项，并排到第一位：

```bat
bcdedit /copy {bootmgr} /d "OpenCore"
rem 记下上一条命令输出的 {GUID}，替换到下面两条里
bcdedit /set {GUID} path \EFI\OC\OpenCore.efi
bcdedit /set {fwbootmgr} displayorder {GUID} /addfirst
mountvol S: /D
```

### 4. 生成 SMBIOS

用 [GenSMBIOS](https://github.com/corpnewt/GenSMBIOS) 生成 **MacBookPro16,2** 的序列号，填进 `EFI/OC/config.plist` 的 `PlatformInfo > Generic`：

| 键 | 填什么 |
|---|---|
| `SystemSerialNumber` | 生成的序列号 |
| `MLB` | 生成的主板序列号 |
| `SystemUUID` | 生成的 UUID |
| `ROM` | 网卡 MAC 地址（6 字节） |

可以在 [Apple 保修查询](https://checkcoverage.apple.com) 里确认序列号"无法验证"，避免和真机冲突。

### 5. 安装 macOS

重启，在 OpenCore 菜单里选恢复或安装器，用"磁盘工具"把第 2 步留出的分区抹成 APFS，然后安装 Sequoia。安装阶段内屏没有加速是正常的。

### 6. 安装后

1. **核显加速**：安装 [WhateverXe Graphics 0.4.5](https://github.com/b00t0x/WhateverXe-Graphics/releases/tag/v0.4.5) 的标准 pkg，重启。EFI 里已自带它要求的 `AMFIAnchor.kext` 0.1.2 与 `AMFIAnchorInjector.kext`（仅在信任 WhateverXe-Graphics 签名 CA 的前提下使用该注入器）以及 SIP 设置。不要将 0.8.4 与旧版 Graphics 0.4.1 混用。
2. **辅助工具**（需要 Xcode Command Line Tools，`xcode-select --install`）：

   ```bash
   sudo ./tools/install.sh
   ```

   会安装三个工具：
   - `lggram-audiod`：扬声器后台服务；
   - `wifikick`：开机 60 秒内没拿到 IP，就自动重开一次 Wi-Fi；
   - `vi2ckick`：触控板诊断和手动修复。

3. **内置数字麦克风驱动**（Intel cAVS 2.5 SOF IPC4 + RNNoise 降噪 + Siri `'imic'`，详见 [tools/sofdmic/README.md](tools/sofdmic/README.md)）：

   ```bash
   sudo ./tools/sofdmic/install.sh
   ```

   安装后**重启一次 macOS**，在 **系统设置 → 声音 → 输入** 中选择 **`Built-in Digital Microphone`** 即可（默认 RNNoise 90% 降噪、输入音量 `+30 dB`；终端可用 `sudo sofdmic-ctl status` / `nr <0..100>` / `gate <0|20..70>` 实时调节）。

4. **冷却档位命令行与仿 LG Smart Assistant 悬浮 HUD**（可选，需 Xcode Command Line Tools，详见 [tools/lgfan/README.md](tools/lgfan/README.md)；`LGGramFan.kext` 已内置在 EFI 中开机自动生效）：

   ```bash
   ./tools/lgfan/install.sh
   ```

   > 以普通用户运行即可（不要直接加 `sudo`），脚本会编译安装 `/usr/local/bin/lgfan`、`/usr/local/libexec/lgfan-hud` 与用户级 LaunchAgent（待机 0% CPU）；之后按 **`Fn+F1`** 切换性能模式（节能/标准/高性能），按 **`Fn+Shift+F1`** 单独调整当前性能模式下的冷却档位并永久记住，切换时自动弹出双维度毛玻璃 HUD。

5. **配置 S0ix 现代待机睡眠**（启用正常睡眠，关闭休眠、Power Nap、网络唤醒等干扰项）：

   ```bash
   sudo pmset -a disablesleep 0 hibernatemode 0 standby 0 powernap 0 proximitywake 0 tcpkeepalive 0 lidwake 1
   sudo pmset -c womp 0 networkoversleep 0 displaysleep 10 sleep 30
   sudo pmset -b displaysleep 5 sleep 10
   sudo rm -f /var/vm/sleepimage
   ```

6. **默认启动 macOS**：系统设置 → 通用 → 启动磁盘，选 macOS。

### 7. 隐藏 OpenCore 菜单里多余的条目（可选）

OpenCore 会把固件启动项和扫描到的引导文件都列出来，这台机器上会出现两个 Windows 和一个 "SYSTEM"。在对应目录放一个 `.contentVisibility` 文件即可隐藏（文件内容不要带换行）：

| 文件 | 内容 | 隐藏的是 |
|---|---|---|
| `EFI/OC/.contentVisibility`（本仓库已带） | `Disabled` | "SYSTEM"：bcdedit 建的 OpenCore 启动项把 OpenCore 自己也列了出来 |
| EFI 分区 `EFI/Boot/.contentVisibility` | `Disabled` | EFI 分区里 Windows 的备用引导文件 |
| LG 恢复分区（卷标 `LGEFI`）`EFI/Boot/.contentVisibility` | `Auxiliary` | LG 一键恢复；改成辅助项，菜单里按空格才显示 |

macOS 下挂载 LG 恢复分区：`sudo mount -t msdos /dev/disk0s9 /tmp/lgefi`（分区号以 `diskutil list` 为准）。

## EFI 说明

### 启动参数

| 参数 | 作用 |
|---|---|
| `-allow3d -disablegfxfirmware` | WhateverXe 必需（启用主机调度器 5 与 3D 加速） |
| `-igfxdvmt` | 配合 `framebuffer-stolenmem`，修正 BIOS 固定的 60 MB DVMT |
| `-nodisplaysleepDC6 -nopsr` | 苹果 TGL 驱动开关：关屏时不进 DC6、关闭 PSR |
| `-wex-lg-timing -wex-lg-refresh` | 内屏时序预填与 3200×2000 @ 120 Hz 刷新率支持 |
| `-wex-hdrleaf2 -wex-hdradapt` | CoreDisplay CPU 代数修正，开放内屏 EDR 2.0 |
| `-wex-ccs-fix -wex-ccs-reset` | Gen12/RPL CCS0/渲染异常与复位保护 |
| `-wex-fw-lease -wex-adaptive-rps -wex-wm-fast` | Render ForceWake 4 ms 延迟释放租约、自适应 GT 调频、Display 13 水印快速路径 |
| `-wex-aux-retry -wex-panel-wake -wex-panel-power-retry` | Display 13 睡眠唤醒面板上电与 DPCD AUX 重试，修复唤醒黑屏 |
| `-wex-d13-sleep-wells` | 睡眠时释放 Display 13 电源域与 DBUF 并允许 DC9，唤醒时清 DC9 并恢复 AON/Combo PHY/PW1 寄存器 |
| `acpi=0x01000000` | AppleACPIPlatform 启用 S0ix 深度空闲路径所需标志 |
| `-s0ixd3 -s0ixhdapm s0ixhdapg=0 -s0ixwifipm -s0ixrefclk -s0ixrtsxpm` | S0ixStandby：未绑驱动 PCI 设备进 D3hot、HDA 时钟门控、Wi-Fi 进 D3、停 PCH refclk、Realtek RTS522A 芯片级断电（解锁 S0i3.0） |
| `revcpu=1` | RestrictEvents：显示真实 CPU 名称（配合 NVRAM `revcpuname`） |
| `lilucpu=17` | Lilu：显式指定 Raptor Lake 架构代号（补足 Lilu 1.7.2 缺少 `0xBA` 型号表的问题，恢复 `SMCProcessor` CPU 温度与 RAPL 传感器） |
| `alcverbs=1` | AppleALC：开放 verb 接口，`lggram-audiod` 需要 |
| `-btlfxallowanyaddr` | BlueToolFixup：允许任意蓝牙地址 |
| `-vi2c-force-polling` | VoodooI2C：触控板用轮询模式（GPIO 中断模式不稳定） |
| `-itlwmwpa3` | ForbiddenItlwm：启用实验性 Intel Wi-Fi / AWDL 驱动加载所需的确认开关 |
| `itlwm_he=1` | ForbiddenItlwm：启用 AX211 的 802.11ax（Wi-Fi 6，160 MHz / 2401 Mbps）支持 |
| `-itlwmlidwake` | ForbiddenItlwm：合盖/S0ix 唤醒时提前恢复 Wi-Fi 射频并就绪 |
| `-btleadv` | BTLEAdvFixup：启用 Intel 蓝牙 BLE 扩展广播与 `bluetoothd` 补丁以支持原生 AirDrop（**更新 macOS 前务必先移除**） |
| `-btleadvnodupfilter` | BTLEAdvFixup：关闭 `bluetoothd` 扫描去重过滤（规避 Intel 蓝牙芯片仅按 MAC 去重吞掉 iPhone AirDrop 建链广播的问题），将冷启动等待从 3–10 s 缩短至 1–2 s（本机实测 `bluetoothd` 约 0.1–0.3% CPU；**更新 macOS 前需与 `-btleadv` 一并移除**；高密度 BLE 场所如极致在意续航可删去此项） |
| *(可选)* `itlwm_cc=<CC>` | ForbiddenItlwm：按**实际所在国家/地区**设置两位 ISO 国家码（如中国大陆 `itlwm_cc=CN`），避免默认 `US` 区域码影响本地合规信道；本仓库 `config.plist` 默认未硬编码 |

### 驱动

| Kext | 版本 | 来源 | 说明 |
|---|---|---|---|
| Lilu | 1.7.2 | acidanthera | |
| AMFIAnchor / AMFIAnchorInjector | 0.1.2 / 1.0.0 | [b00t0x/AMFIAnchor](https://github.com/b00t0x/AMFIAnchor) | WhateverXe Graphics 0.4.5+ 信任锚 |
| VirtualSMC / SMCBatteryManager / SMCProcessor | 1.3.8 | acidanthera | 需配合 `lilucpu=17` 恢复 Raptor Lake-P CPU 温度/功耗传感器 |
| LGGramFan | 0.3.2 | 本仓库（[`tools/lgfan/`](tools/lgfan/README.md)） | RAPL 性能档（`Fn+F1`）+ EC 冷却档独立记忆（`Fn+Shift+F1`，开机默认 Normal）+ VirtualSMC 风扇插件 |
| WhateverXe | 0.8.4 + 本地补丁 | [b00t0x/WhateverXe](https://github.com/b00t0x/WhateverXe) | 由 `patches/WhateverXe-0.8.4-lg-gram-120hz-s0ix.patch` 编译 |
| S0ixStandby | 0.6.19 + 本地补丁 | [labrouss/S0ixStandby](https://github.com/labrouss/S0ixStandby) | 由 `patches/S0ixStandby-0.6.19-rts522a-pm.patch` 编译，新增 `-s0ixrtsxpm` |
| CpuTopologyRebuild | 2.0.2 | [b00t0x/CpuTopologyRebuild](https://github.com/b00t0x/CpuTopologyRebuild) | 12/13 代大小核 SMT 拓扑修复 |
| CPUFriend / CPUFriendDataProvider | 1.3.0 / 1.0.1 | acidanthera | MacBookPro16,2 电源向量（`EPP=0x20`, `perf-bias=0x03`） |
| AppleALC | 1.9.8 | acidanthera | layout-id 3 |
| RestrictEvents | 1.1.6 | acidanthera | CPU 名称 |
| ECEnabler | 1.0.6 | 1Revenger1 | 电池信息 |
| NVMeFix | 1.1.3 | acidanthera | |
| VoodooPS2Controller | 2.3.7 | acidanthera | 只启用键盘 |
| VoodooI2C | 2.9.1（CI `6be653a`） | [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C) | 支持 Raptor Lake I2C `51E8` |
| VoodooI2CHID | 同上 + 本地补丁 | 同上 | `patches/VoodooI2CHID-lg-gram-ptp-fix.patch` |
| ForbiddenItlwm | 0.7.0-beta.2（Sequoia） | [retropineaple/ForbiddenItlwm](https://github.com/retropineaple/ForbiddenItlwm) | Intel AX211 Wi-Fi 6 / WPA3 / Wi-Fi 7 MLO 单链路 + AWDL AirDrop（`MinKernel 24.2.0` / `MaxKernel 24.99.99`） |
| IntelBluetoothFirmware | 2.5.3 | [lshbluesky/IntelBluetoothFirmware](https://github.com/lshbluesky/IntelBluetoothFirmware) | |
| BTLEAdvFixup | 0.9.11（Sequoia） | [retropineaple/ForbiddenItlwm](https://github.com/retropineaple/ForbiddenItlwm) | Intel BLE 扩展广播与 AirDrop 补丁，**替代** `IntelBTPatcher`（两者不可同开，否则 Lilu Hook 冲突；`MinKernel 24.2.0` / `MaxKernel 24.99.99`） |
| BlueToolFixup | 2.7.2 | acidanthera/BrcmPatchRAM | |
| BrightnessKeys | 1.0.3 | acidanthera | |

### ACPI

| 文件 | 作用 |
|---|---|
| `SSDT-PLUG-ALT` | CPU 以 `Device` 声明时的 XCPM 兼容表（Dortania） |
| `SSDT-EC-USBX-RTC` | 假 EC 设备（真 EC 名为 `LGEC`）、USBX 供电属性，并启用传统 RTC（关掉 AWAC） |
| `SSDT-XOSI` + 补丁 `_OSI → XOSI` | 让 DSDT 认为系统是 Windows 2015+，触控板 `TPD0._CRS` 才会提供 I2C 资源 |
| `SSDT-I2C0-PS3` + 补丁 `_PS3 → XPS3` | 避免 `_PS3` 清零 I2C0 BAR0 导致触控板失灵 |
| `SSDT-PNLF` | 背光设备，给 AppleBacklight 用 |
| `SSDT-BRTN` + 补丁 `BRTN → XBTN` | Fn 亮度键通知 `DD1F` |
| `SSDT-LPS0` | 仅在 `_OSI("Darwin")` 下返回 `\_SB.LPS0 = 1`，让 AppleACPIPlatform 走原生 S0ix Deep Idle 而不是降级到 S3 |
| `SSDT-LID-PRW0` + 补丁 `_Q6C → XQ6C` + 补丁 `DPOF → XDPO` | 仅在 Darwin 下为 `LID0` 声明 `PRW0 = {0x6E, 0x03}` 开启物理开盖唤醒；解除未装 Windows DPTF 驱动时 2 Hz EC `_Q6C` SCI 风暴（637–845/s → 0/s）；屏蔽 `PEPD._DSM` fn5 对 IOMR `DPOF` 的误锁存 |

源码全部在 `ACPI-src/`，编译后的 `.aml` 在 `EFI/OC/ACPI/`。

### 其他关键配置

- **CPU 伪装**：`Kernel > Emulate`，`Cpuid1Data = E5060700 00008000 00000000 00000000`（Ice Lake-U `0x706E5`，保留 `EBX[23:16]=0x80` 以维持 16 逻辑核），`Cpuid1Mask = FFFFFFFF 0000FF00 00000000 00000000`；`ProvideCurrentCpuInfo = true`。此前使用 Comet Lake-S CPUID 时，XNU XCPM C-state 表会禁用 C7–C10 将 Deep Idle 锁死在 PC6；改用 Ice Lake-U CPUID 后解锁 C7–C10（实测 `CC7 99%`, `PC10 99%`）。
- **处理器类型**：`ProcessorType = 0x0F01`。
- **核显**：`framebuffer-patch-enable`、`framebuffer-stolenmem = 0000C003`；`AAPL00,override-no-connect` 为 256 字节 120 Hz EDID，保留原厂 DisplayID 1.3 3200×2000 @ 120 Hz 时序与 HDR 静态元数据。
- **声卡**：`layout-id = 3`。
- **`PowerTimeoutKernelPanic = false`**：开启此 Quirk 会在 Sequoia 下抑制 `netagent` / Skywalk 路径（`net.link.generic.system.enable_netagent = 0`），导致 AirDrop QUIC 传输失败；设为 `false` 后 AirDrop 双向正常，且实测 S0ix 深度睡眠（`S0i3.0 97.7%`）与开盖唤醒完全稳定。

## 本仓库的修复补丁

### 1. WhateverXe 0.8.4 综合修复（`patches/WhateverXe-0.8.4-lg-gram-120hz-s0ix.patch`）

基于上游 [WhateverXe 0.8.4](https://github.com/b00t0x/WhateverXe/releases/tag/0.8.4)（`493972064866030d9442919ee3947c32a23d59a4`），包含以下已实机验证修复：

1. **内屏 120 Hz 与 HDR（EDR 2.0）**：eDP 面板时序预填（`-wex-lg-timing`）、120 Hz 刷新率支持（`-wex-lg-refresh`）、CoreDisplay 代数修正（`-wex-hdrleaf2 -wex-hdradapt`）。
2. **GPU 稳定性与高负载性能**：
   - 修复 `IntelAccelerator::gatherKeyRingData(CCS0)` 漏加 `SafeForceWake(true, 4)` 却落入 `SafeForceWake(false, 4)` 的引用计数下溢 bug，避免任意 GPU reset 后永久锁死 ForceWake（0% RC6）。
   - `-wex-fw-lease`（4 ms 延迟释放 Render ForceWake 租约）、`-wex-adaptive-rps`（基于 RC6 驻留与提交频率的自适应调频）、`-wex-wm-fast`（120 Hz 翻页水印快路径）。
3. **S0ix GPU 唤醒不崩溃（`kern_tgl_csb_wake.hpp`）**：延迟 `wrapTGLCSBWake` 中的 CSB MMIO 初始化至唤醒后首次提交，并使用 `pointerResetWriteAll(11) = 0xFF0FBB0B` 清除 S0ix 残留的 bits 15:12，消除唤醒后 CSB 指针错位导致的内核 panic。
4. **S0ix 显示电源域关闭与 DC9 恢复（`kern_display13_sleep_wells.hpp`，`-wex-d13-sleep-wells`）**：睡眠前记录 AON/Combo PHY/PW1 寄存器并允许关闭 `PWR_WELL_CTL1/2`、`DBUF` 并进入 DC9；唤醒时清除 `DC_STATE_EN[3]`（DC9）、等待 PG0 fuse 就绪并恢复失电寄存器。
5. **唤醒瞬间 64 px 竖条花屏根因修复（`Display13DBUF::upgradePlanarPrimaryRaw`）**：DC9 唤醒后，苹果 TGL 驱动的 `setupPlanarSurfaceDBUF` 会向 `PLANE_BUF_CFG_1_A (0x7027C)` 写入单 Slice 的 `0x03FF0028`，导致 `Display13DBUF::retire()` 关闭 `DBUF_CTL_S1 (0x44FE8)`，在 3200×2000 @ 120 Hz 下形成 64 像素周期纯白竖条。在 `wrapAlderLakeNPlanarDBUFWrite` 中对 Pipe A 纯 RGB 主平面自动升级为 Display 13 双 Slice `0x07FF0028`（2008 块）并同步更新 `plane+0x10C`，实测 30fps 逐帧拍摄首帧起零花屏。
6. **唤醒面板上电与 AUX 重试（`kern_display13_panel_wake.hpp`，`-wex-panel-wake -wex-panel-power-retry -wex-aux-retry`）**：修复睡眠唤醒后的黑屏 / `kIOReturnNotReady`。
7. **Type-C / 外接显示全链路修复（MBUS 2×2、HiDPI 与管线缩放水印）**：
   - `Display13DBUF::requiredSlices()`：按 Intel BSpec 49255 / Linux `i915` `adlp_allowed_dbufs`，在 `MBUS_HASHING_MODE_2x2` 下保持 MBUS0（S0+S1）与 MBUS1（S2+S3）成对供电，消除外接 Pipe B 仅占 S2 时 S3 断电导致的 64 px 白色竖条。
   - `Display13FBMemory::nativeLogicalSurface()`：当 macOS 启用 GPU 缩放 HiDPI（`AppleIntelFramebuffer::isGPUScaled()`，`(fb+0x4338) & 0x30 != 0`）时承认 `fb+0x4340` 逻辑缓冲指针，避免触发 `Status::Association` 与永久水印/DBUF 故障锁死（含由此引发的热拔出卡死）。
   - `Display13WM`（`linearLevel` / `yTiledLevel` / `latch` / `clockFits`）：放行硬件管线缩放器下采样（HiDPI / 镜像中 `width > htotal`、`height > vtotal`），并将 `clockFits()` 时钟上限按 Display 10+/13 真实硬件能力修正为 2 pixels/CDCLK（`nativeHz = 2 × CDCLK`），消除从高刷切回 4K HiDPI 时的黑屏与 `0xe00002d8`。

编译方法：
```bash
git clone https://github.com/b00t0x/WhateverXe.git
cd WhateverXe && git checkout 493972064866030d9442919ee3947c32a23d59a4
git apply /path/to/patches/WhateverXe-0.8.4-lg-gram-120hz-s0ix.patch
# 按上游文档放置 Lilu.kext 与 MacKernelSDK 后执行：
python3 tools/build.py --release
```

### 2. S0ixStandby：Realtek RTS522A 读卡器芯片级断电（`patches/S0ixStandby-0.6.19-rts522a-pm.patch`）

基于上游 [labrouss/S0ixStandby](https://github.com/labrouss/S0ixStandby) 0.6.19（`c951df4`，已向上游提交 [PR #23](https://github.com/labrouss/S0ixStandby/pull/23)）。LG gram 16Z90RS 上未绑驱动的 Realtek RTS522A 读卡器（`10EC:522A`，位于根端口 `00:1c.0` / PMC `SPA`）即使被置于 D3hot 仍会阻止 PMC 进入 S0i3.0（`PC10=99%` 但 `SLP_S0=0`）。新增 opt-in 参数 `-s0ixrtsxpm`，按 Linux `rts522a_force_power_down` 流程在进 D3hot 前执行芯片级时钟门控与下电（`CLK_PM_EN`、`PETXCFG`、`D3_DELINK_MODE_EN`、`PME_FORCE_CTL`、`FPDCTL ALL_POWER_DOWN`），使真 S0i3.0 驻留率从 0% 提升至 **97.7%**。

### 3. IntelSOFDMIC：自研 Intel cAVS 2.5 SOF IPC4 内置麦克风驱动（`tools/sofdmic/`）

LG gram 16Z90RS 的双阵列数字麦克风（PDM DMIC）直连 Intel PCH cAVS 2.5 DSP（`8086:51CA`）而非 Realtek ALC298，AppleHDA / AppleALC 无法识别。自研驱动 [`IntelSOFDMIC.kext`](tools/sofdmic/README.md) v0.3.0 通过 `/Library/Extensions`（AuxKC）加载，在不影响 AppleALC 扬声器与 S0ix 睡眠的前提下提供完整内置麦克风支持：
- **零冲突共存**：匹配 `IOResources` 并映射 `HDEF@1F,3` BAR0/BAR4，从高端流描述符分配独立未占用通道（`SD[6]`/`SD[15]`），全零中断轮询，不触碰 `GCTL`/`INTCTL`/`CORB`/`RIRB` 与 AppleHDA 活动流。
- **SOF IPC4 + 动态 NHLT**：通过 CL-DMA 引导 Intel 官方签名 `sof-rpl.ri`（v2.12.0.1，冷启 ~137 ms），动态解析本机 `NHLT-1.aml` 构建双管线 IPC4 采集通路（48 kHz / 2ch / 32-bit，128 KiB 环形缓冲）。
- **RNNoise v0.1.1 实时神经降噪 + 严格浮点隔离**：前级 `+24 dB` 电平匹配 + 95 Hz 4 阶高通 + RNNoise 神经网络降噪（实测停顿底噪降低 `-30.9 dB`、人声仅 `-0.3 dB`、约 1.3% 单核 CPU）+ 可选近场人声门限 + `-1 dBFS` 峰值限幅器；所有内核线程翻译单元强制 `-mno-sse` 编译（0 条 SSE/FPU 指令），仅 `convertInputSamples` 在 `coreaudiod` 线程中隔离执行浮点降噪。
- **Siri `'imic'` + 看门狗 + S0ix 断电**：发布 `'bltn'` + `'imic'` 输入源（支持 Siri/听写），500 ms DMA 卡死两级自动恢复看门狗，录音结束 5 秒及系统 S0ix 睡眠前自动断电并逐位恢复 HDEF/PCI 寄存器。

### 4. LGGramFan 与 VirtualSMC 传感器修复（`EFI/OC/Kexts/LGGramFan.kext` + `tools/lgfan/`）

- **恢复 `SMCProcessor.kext` CPU 温度与 RAPL 功耗**：`Lilu 1.7.2` 的 `CPUInfo::init()` 型号表未覆盖 Raptor Lake-P（i5-1340P，CPUID 型号 `0xBA`），会返回 `CpuGeneration::Unknown` 导致 `SMCProcessor` 直接退出卸载。在 `boot-args` 追加 `lilucpu=17` 后，`SMCProcessor` 正常挂载到 `CP00@0`，`AppleSMC` 导出完整封装/核心温度（`TC0P`/`TC0D`/`TC1C`–`TC4C`）、核心电压与 RAPL 功耗。
- **自研双维度性能与 EC 冷却驱动（[`LGGramFan.kext`](tools/lgfan/README.md) v0.3.2）**：
  - **内核级 Intel RAPL 性能模式（`MSR 0x610` + `MCHBAR 0x59A0`）**：实测 16Z90RS 的 MSR 与 MMIO RAPL 均未锁定（`LOCK=0`）；支持 **节能（12W/18W）→ 标准（出厂默认 28W/43W）→ 高性能（38W/56W）** 三档实时切换（严格检锁、S0ix 唤醒重施、卸载还原出厂值）。
  - **独立记忆 EC 冷却档位（`TFN2._FSL` → `DFAN 0xCF`）**：按真实硬件散热强度排序为 **`无声 (Silent, 0x11, EC 锁 400 MHz) → 低噪 (Low, 0x33) → 标准 (Normal, 0x00) → 高性能 (High, 0x22)`**；每个性能模式各自记住对应的冷却档（默认：节能→低噪、标准→标准、高性能→高性能），开机默认 **标准性能 + 标准冷却 (`Normal`, `0x00`)**（内置开机 40 s / S0ix 唤醒 12 s 防竞态守卫，可用 `lgperfmode` / `lgfanmode` 覆盖），用户调整后自动持久化至偏好设置并在重启后恢复。
  - **极简双 `Fn` 零冲突快捷键**：绑定空闲原厂设备 `\XINI (LGEX0820)` 并调用 `OREP(4, 1)`，零 ACPI Rename 补丁、零辅助功能权限：**`Fn+F1`（`0x0F070002`）** 切性能模式，**`Fn+Shift+F1`** 单独调整当前性能模式下的冷却模式。
  - 内置 VirtualSMC 1.3.8 原生风扇插件（全内核 `-mno-sse` 审计 0 条 SSE/FPU 指令、无锁 `_Atomic` 缓存），配套用户态命令行 `lgfan` 与 0% 待机 CPU 的双维度仿 LG Smart Assistant 毛玻璃 HUD 守护进程 `lgfan-hud`。

### 5. VoodooI2CHID / 扬声器服务 / 历史补丁归档

- `patches/VoodooI2CHID-lg-gram-ptp-fix.patch`：修复 TOPS0102 触控板 Precision Touchpad Input Mode 与 Selective Reporting 写入长度，解决开机偶发无响应。
- `patches/IntelBTPatcher-2.5.3-intel-only-filter.patch`：历史参考/备用补丁（当前 EFI 已由 `BTLEAdvFixup.kext` 接管蓝牙 USB Hook 以支持 AirDrop；若未来停用 `BTLEAdvFixup` 并切回 `IntelBTPatcher`，可使用该补丁避免 Sequoia 下 USB 外设异常）。
- `tools/audio/lggram-audiod.swift`：开机及唤醒后自动通过 `ALCUserClientProvider`（`alcverbs=1`）初始化 4 颗智能功放并打开 0x17 引脚。
- *说明*：`patches/` 目录中的 `WhateverXe-0.7.0-*` / `0.8.0-*` 补丁为早期版本历史归档，当前 EFI 以 `WhateverXe-0.8.4-lg-gram-120hz-s0ix.patch` 为准。

## 上游贡献

本机排查出的通用 Display 13 / TGL / S0ix 修复均已基于上游最新版本（WhateverXe 0.8.7 `9092eb4` 与 S0ixStandby 0.6.19）整理为独立干净分支、补齐单元测试并提交给上游仓库：

| 上游仓库 | PR / Issue | 对应分支与内容 |
|---|---|---|
| [b00t0x/WhateverXe](https://github.com/b00t0x/WhateverXe) | [#297](https://github.com/b00t0x/WhateverXe/issues/297) | [`fix/display13-external-mbus-hidpi-and-wm`](https://github.com/coolchenK/WhateverXe/compare/main...coolchenK:WhateverXe:fix/display13-external-mbus-hidpi-and-wm)：Display 13 外接屏 MBUS 2×2 成对供电、GPU 缩放 `fb+0x4340`、管线缩放与 2-PPC CDCLK 水印修复 |
| [b00t0x/WhateverXe](https://github.com/b00t0x/WhateverXe) | [#298](https://github.com/b00t0x/WhateverXe/issues/298) | [`fix/tgl-ccs0-forcewake-underflow`](https://github.com/coolchenK/WhateverXe/compare/main...coolchenK:WhateverXe:fix/tgl-ccs0-forcewake-underflow)：修复 `gatherKeyRingData(CCS0)` 的 SafeForceWake domain-4 引用计数下溢 |
| [b00t0x/WhateverXe](https://github.com/b00t0x/WhateverXe) | [#299](https://github.com/b00t0x/WhateverXe/issues/299)（关联 [#286](https://github.com/b00t0x/WhateverXe/issues/286)） | [`fix/display13-s0ix-sleep-wells-and-dbuf`](https://github.com/coolchenK/WhateverXe/compare/main...coolchenK:WhateverXe:fix/display13-s0ix-sleep-wells-and-dbuf) 与 [`fix/tgl-csb-s0ix-wake`](https://github.com/coolchenK/WhateverXe/compare/main...coolchenK:WhateverXe:fix/tgl-csb-s0ix-wake)：Display 13 S0ix 睡眠电源域释放 / DC9 恢复 / 唤醒双 Slice 零竖条，以及 TGL CSB12 唤醒延迟重置 |
| [labrouss/S0ixStandby](https://github.com/labrouss/S0ixStandby) | [PR #23](https://github.com/labrouss/S0ixStandby/pull/23) | Realtek RTS522A 读卡器芯片级断电（`-s0ixrtsxpm`） |

## 排障

| 情况 | 办法 |
|---|---|
| 显卡驱动导致开不了机 | 启动参数临时加 `-wexoff`（关闭 WEX）或 `-wex-noaccel`（只要帧缓冲、不要加速） |
| macOS 起不来，需要改 EFI | 进 Windows，管理员命令提示符执行 `mountvol S: /S`，修改 `S:\EFI\OC` |
| 触控板没反应 | `vi2ckick diag` 看计数；手动修复：`vi2ckick set 050300; vi2ckick set 030300` |
| 开机后 Wi-Fi 不自动连 | `wifikick` 会自动处理，日志在 `/var/log/wifikick.log` |
| 没声音 | `sudo launchctl kickstart -k system/com.lggram.audiod`，日志在 `/var/log/lggram-audiod.log` |
| 内置麦克风状态/调降噪 | `sudo sofdmic-ctl status`；调 RNNoise 强度 `sudo sofdmic-ctl nr 90`（`0` 为直通）；紧急禁用加 boot-arg `-sofdmic-off` |
| 性能/冷却档位与 HUD 状态 | `lgfan status`；切性能 `lgfan perf eco\|balanced\|performance`；调冷却 `lgfan cool silent\|low\|normal\|high [--for eco]`；快捷键 `Fn+F1`（性能）/ `Fn+Shift+F1`（冷却）；重载 HUD `launchctl kickstart -k gui/$(id -u)/com.lggram.lgfan-hud` |
| 查看 S0ix 睡眠驻留率 | `ioreg -r -c S0ixStandby -l \| grep -E "Last residency|Last LPM|Last C-state|RTS522A"` |
| 升级 macOS 前或停用 AirDrop | **升级 macOS 前务必先从 `boot-args` 删除 `-btleadv` 和 `-btleadvnodupfilter`**（避免新版 `bluetoothd` 补丁失配）；若只需 Wi-Fi/蓝牙并彻底关闭 AWDL，可在 `boot-args` 加 `-itlawdloff` 并删除上述两项 |
| AirDrop 发现慢或传输速度偏低 | ① 本仓库已默认启用 **`-btleadvnodupfilter`** 解决发现/起传慢（冷启动约 1–2 s）；② 如需合规高带宽，请设置实际所在地的 `itlwm_cc=<CC>`（如中国大陆 `itlwm_cc=CN`）；③ Intel LAR 在 `CN` 等区域将 5 GHz 149–161 标为被动信道，若家里 5 GHz 路由器在 36–64 信道，AWDL 会合法回退到 2.4 GHz ch6（20 MHz）；将路由器 5 GHz 固定到 **149 信道**（或 153/157/161）即可解锁 5 GHz 80 MHz 高速直传（实测 20–30 MB/s） |
| 重置 NVRAM 后默认进了 Windows | 系统设置 → 启动磁盘，重新选 macOS |

### 已知问题

- **Wi-Fi 7 MLO 与 AirDrop（`ForbiddenItlwm` / `BTLEAdvFixup`）注意事项**：Intel AX211 硬件为 Wi-Fi 6E，接入 Wi-Fi 7 MLO 仅 WPA3 路由器时以单链路 Wi-Fi 6（`802.11ax` 160 MHz / 2401 Mbps）稳定工作，不支持 802.11be 多链路并发；两个 kext 均为 Sequoia 15.2+ 专用版本（`MinKernel 24.2.0` / `MaxKernel 24.99.99`），**升级 macOS 前请先移除 `-btleadv` 与 `-btleadvnodupfilter`** 并关注上游新版（如在极高密度 BLE 公共场所极致在意电池续航，也可按需删去 `-btleadvnodupfilter`）。
- **外接超高带宽显示器注意事项**：macOS 原生 Intel TGL 驱动未启用 DSC（`DSCSupport=0`），且不解析 HDMI 2.1 `HF-EEODB` 扩展块覆写（部分 32:9 HDMI 2.1 显示器如 5120×1440 走 HDMI 拓展坞时会被漏读高宽时序）；建议高刷/超宽屏优先使用 Type-C 直连 DP 1.4 线（4-lane HBR3）并在显示器 OSD 选择无 DSC 模式（如 120 Hz），或在 macOS 下通过 `/Library/Displays/Contents/Resources/Overrides/` 补全 DisplayID 1.3 时序。
- **插电满电时的短暂暗唤醒**：插着电源且电池处于接近满电（`FullyCharged=No`）状态时，macOS 可能每隔几分钟做一次短暂暗唤醒（拔电电池睡眠不受影响），可参考 [S0ixStandby BATTERY-FULL.md](https://github.com/labrouss/S0ixStandby/blob/main/docs/BATTERY-FULL.md)。
- **浏览器 HDR**：Safari WebKit 不支持 YouTube 的 VP9/AV1 编码；Chrome 请保持默认 SDR 配置，不要强加 `--force-color-profile=hdr10`（强开 HDR 会触发 GPU 挂起）。内屏 HDR 请用 QuickTime 播放 HEVC PQ/BT.2020 片源。
- **休眠（Hibernate）**：`hibernatemode 25` 镜像写入在当前固件下仍不可用，建议使用真 S0ix 深度睡眠（`hibernatemode 0`）。
- **触控板**：使用轮询模式（`-vi2c-force-polling`），GPIO 中断模式在开机阶段偶发超时。
- **内置麦克风首次安装**：`IntelSOFDMIC.kext` 依赖 `IOAudioFamily`，需通过 `sudo ./tools/sofdmic/install.sh` 装入 `/Library/Extensions`（AuxKC）并重启一次生效，不能直接放入 `EFI/OC/Kexts`。
- **EC 冷却模式与风扇转速 RPM 读数**：经实机 512 字节 EC RAM 差值抓取与 Linux 同款 16Z90RS 验证，16Z90RS 原厂 EC 固件（`512100`）仅支持 `DFAN` 冷却档位控制、不向系统回传硬件转速计 RPM，因此 HUD 与 `lgfan` 显示「EC 温控」、`iStat Menus` 中 `Main Fan` 保持 `0 RPM` 属原厂固件限制；同时 EC 固件在 **`无声 (Silent, 0x11)`** 下会硬件锁死 CPU 400 MHz，**`低噪 (Low, 0x33)`** 在持续负载下易触发 94–95 °C 热节流，故 `LGGramFan v0.3.2` 默认采用 **`标准 (Normal, 0x00)`** 冷却。

## 目录结构

```
EFI/BOOT/BOOTx64.efi        OpenCore 引导文件（仅 U 盘启动用）
EFI/OC/                     OpenCore 1.0.8 + 驱动 + ACPI + OpenCanopy 主题
ACPI-src/                   SSDT 源码（含 SSDT-LPS0 / SSDT-LID-PRW0）
docs/images/                自研 IntelSOFDMIC 与 LGGramFan（双维度毛玻璃 HUD / CLI）实机运行截图
patches/                    WhateverXe / S0ixStandby / VoodooI2CHID / IntelBTPatcher 补丁
resources/display/          原厂 256B EDID 备份
tools/install.sh            安装后工具一键安装
tools/audio/                扬声器服务（lggram-audiod）和手动功放脚本
tools/sofdmic/              自研 IntelSOFDMIC.kext v0.3.0（SOF IPC4 内置麦克风 + RNNoise + Siri 'imic'）源码、预编译驱动与安装脚本
tools/lgfan/                自研 LGGramFan.kext v0.3.2（RAPL 性能档 + EC 冷却独立记忆 + Fn+F1/Fn+Shift+F1 快捷键 + VirtualSMC 风扇插件）源码、lgfan CLI 与双维度 lgfan-hud 弹窗
tools/wifikick/             开机 Wi-Fi 自动重连
tools/touchpad/             vi2ckick 和 VoodooI2CHID 编译脚本
tools/diagnostics/          显示与 HEVC 硬解检测工具
```

## 致谢与许可

- [acidanthera](https://github.com/acidanthera)：OpenCore、Lilu、VirtualSMC、AppleALC、RestrictEvents、CPUFriend、NVMeFix、VoodooPS2、BrcmPatchRAM、BrightnessKeys
- [b00t0x/WhateverXe](https://github.com/b00t0x/WhateverXe)、[WhateverXe-Graphics](https://github.com/b00t0x/WhateverXe-Graphics)、[AMFIAnchor](https://github.com/b00t0x/AMFIAnchor)、[CpuTopologyRebuild](https://github.com/b00t0x/CpuTopologyRebuild)
- [labrouss/S0ixStandby](https://github.com/labrouss/S0ixStandby)：macOS S0ix 现代待机支持框架
- [thesofproject/sof-bin](https://github.com/thesofproject/sof-bin)（Intel SOF IPC4 签名固件，BSD-3-Clause）、[xiph/rnnoise](https://github.com/xiph/rnnoise)（RNNoise v0.1.1 神经网络降噪，BSD-3-Clause）、[new-green/VoodooHDA-SOF](https://github.com/new-green/VoodooHDA-SOF)（RNNoise 内核适配与看门狗思路）、[shubhambanekar/LatSOFAudio](https://github.com/shubhambanekar/LatSOFAudio)（Siri `'imic'` 选择器经验）
- [samranahmad09/WhateverXe-RaptorLakeP](https://github.com/samranahmad09/WhateverXe-RaptorLakeP)：Raptor Lake-P 硬件调研
- [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C)
- [retropineaple/ForbiddenItlwm](https://github.com/retropineaple/ForbiddenItlwm)（Intel Wi-Fi 6 / WPA3 / AWDL AirDrop 与 `BTLEAdvFixup`）、[OpenIntelWireless](https://github.com/OpenIntelWireless) 与 [lshbluesky/IntelBluetoothFirmware](https://github.com/lshbluesky/IntelBluetoothFirmware)
- [1Revenger1/ECEnabler](https://github.com/1Revenger1/ECEnabler)
- Linux 内核 `sound/hda/codecs/realtek`（LG gram Style 功放初始化）、`sound/soc/sof/intel/`（cAVS 2.5 SOF IPC4 参考）与 `drivers/misc/cardreader/rts5227.c`（RTS522A 断电序列）

EFI 里的二进制和补丁过的组件，版权都归原作者，按各自的许可证分发：OpenCore、Lilu、WhateverXe、AMFIAnchor、S0ixStandby、IntelSOFDMIC、LGGramFan、Intel SOF 固件与 RNNoise 为 BSD-3-Clause，VoodooI2C、ForbiddenItlwm / itlwm 等为 GPL-2.0。`patches/` 下的补丁遵循被修改项目的许可证。`tools/` 下的其余自写脚本以 MIT 许可发布。

本项目仅供学习研究。请遵守 Apple 的软件许可协议。

---

## English summary

OpenCore 1.0.8 EFI for the **LG gram Style 16 (16Z90RS, i5-1340P, Iris Xe A7A0, 3200×2000 120 Hz OLED)** running **macOS Sequoia 15.8.2**, SMBIOS `MacBookPro16,2`. SMBIOS identifiers in `EFI/OC/config.plist` are placeholders: generate your own before booting.

**Working**:
- **Iris Xe acceleration**: WhateverXe 0.8.4 + `patches/WhateverXe-0.8.4-lg-gram-120hz-s0ix.patch` + WhateverXe Graphics 0.4.5 + AMFIAnchor 0.1.2 (includes CCS0 ForceWake underflow fix, Render ForceWake lease, Adaptive RPS, and WM fast path).
- **Internal 3200×2000 @ 120.00 Hz HiDPI OLED**: DPCD AUX brightness (incl. Fn keys & post-wake), internal HDR/EDR 2.0 (CoreDisplay CPU generation fix), hardware HEVC Main / Main10 decoding (verified before and after sleep/wake), Metal compute.
- **True S0ix Modern Standby (`Deep Idle`)**: measured **CC7 99%, PC10 99%, S0i3.0 ~97.7%** (power LED turns off during sleep), physical lid close/open wake via EC GPE `0x6E` (`SSDT-LID-PRW0` + `_Q6C` thermal SCI storm disarm + `DPOF` IOM latch prevention), Ice Lake-U CPUID spoof (`0x000706E5` preserving 16 logical CPUs to unlock XCPM C7–C10), `S0ixStandby` 0.6.19 + `-s0ixrtsxpm` (Realtek RTS522A chip power-down), Display 13 sleep power-well shutdown + DC9 exit/restore (`-wex-d13-sleep-wells`), zero wake stripes (`Display13DBUF::upgradePlanarPrimaryRaw`), and deferred S0ix CSB wake reset (`TGLCSBWake`).
- **CPU topology & power management**: `CpuTopologyRebuild` 2.0.2 + `CPUFriend` 1.3.0 (`EPP=0x20`, `perf-bias=0x03`).
- **External displays (Type-C DP Alt Mode / HDMI hubs)**: verified zero-fault output, HiDPI scaling (both GPU-scaled and pipe-scaler downscaled), high refresh (1080p/1440p @ 120 Hz, 4K HiDPI), mirror/extended switching, and hot-unplug/replug (fixes Display 13 MBUS 2×2 slice-pair power in `Display13DBUF::requiredSlices`, GPU-scaled `fb+0x4340` logical surfaces in `Display13FBMemory::nativeLogicalSurface`, and pipe-scaler downscaling + 2 pixels/CDCLK budget in `Display13WM`).
- **Built-in Digital Microphone (custom [`IntelSOFDMIC.kext`](tools/sofdmic/README.md) v0.3.0)**: custom-built macOS driver for Intel PCH cAVS 2.5 Audio DSP (`8086:51CA`) PDM DMIC array (installed to `/Library/Extensions` via `sudo ./tools/sofdmic/install.sh`). Cold-boots Intel-signed SOF IPC4 firmware (`sof-rpl.ri` v2.12.0.1, ~136 ms) + dynamic ACPI `NHLT`, coexists zero-IRQ with AppleALC speakers & S0ix sleep (5 s idle + pre-sleep DSP power-down), integrates **RNNoise v0.1.1** neural noise suppression (~1.3% CPU, −30.9 dB background noise reduction, strictly SSE-isolated from kernel threads) with optional near-voice gate and `sofdmic-ctl` live tuning, publishes native `'bltn'`/`'imic'` for Siri & Dictation, and includes a 500 ms stall-recovery watchdog.
- **CPU thermal sensors & dual-dimension perf/cooling control (custom [`LGGramFan.kext`](tools/lgfan/README.md) v0.3.2)**: `lilucpu=17` fixes `Lilu 1.7.2` missing Raptor Lake-P (`0xBA`) so `SMCProcessor.kext` attaches to `CP00@0` and reports full CPU package/core temperatures (`TC0P`/`TC1C`–`TC4C`), voltage, and RAPL power; custom `LGGramFan.kext` (bundled in `EFI/OC/Kexts/`) controls unlocked dual-channel Intel RAPL `MSR 0x610` + `MCHBAR 0x59A0` across 3 performance modes (**Eco 12W/18W · Balanced 28W/43W · Performance 38W/56W** via **`Fn+F1`**) and independently remembers a 4-tier EC cooling curve (**Silent [400 MHz EC lock] / Low / Normal / High** via **`Fn+Shift+F1`**; defaults to **Balanced + Normal** at boot with boot/S0ix-wake race guard), exposes a VirtualSMC fan plugin (audited 0 SSE/FPU instructions), and pairs with `./tools/lgfan/install.sh` (`lgfan` CLI + 0% idle-CPU native frosted-glass dual-dimension HUD). *(Note: 16Z90RS EC firmware `512100` does not expose a live tachometer RPM to ACPI/OS.)*
- **Wi-Fi 6 / WPA3 / AirDrop & Peripherals**: Intel AX211 via [`ForbiddenItlwm`](https://github.com/retropineaple/ForbiddenItlwm) 0.7.0-beta.2 (`802.11ax` 160 MHz / 2401 Mbps, WPA3-only & Wi-Fi 7 MLO single-link compatible, `-itlwmlidwake`, AWDL AirDrop) + `IntelBluetoothFirmware` 2.5.3 + `BTLEAdvFixup` 0.9.11 (`-btleadv -btleadvnodupfilter`, replacing `IntelBTPatcher` for fast 1–2 s AirDrop discovery) + `BlueToolFixup` 2.7.2 + `PowerTimeoutKernelPanic = false` (S0ix `S0i3.0 97.7%` preserved), I2C touchpad (polling mode + PTP fix), speakers (`tools/audio`), NVMe, battery, camera, USB.

**Upstream contributions**:
- WhateverXe (clean `0.8.7`-based branches with CPU tests): [b00t0x/WhateverXe#297](https://github.com/b00t0x/WhateverXe/issues/297) (external display MBUS 2×2 / GPU-scaled HiDPI / pipe-scaler & 2-PPC WM), [#298](https://github.com/b00t0x/WhateverXe/issues/298) (`gatherKeyRingData(CCS0)` SafeForceWake underflow), [#299](https://github.com/b00t0x/WhateverXe/issues/299) (Display 13 S0ix sleep wells / DC9 restore / 2-slice Planar wake + TGL CSB wake, related to [#286](https://github.com/b00t0x/WhateverXe/issues/286)).
- S0ixStandby: [labrouss/S0ixStandby#23](https://github.com/labrouss/S0ixStandby/pull/23) (`-s0ixrtsxpm` Realtek RTS522A power-down).

**Known issues / caveats**:
- **ForbiddenItlwm / BTLEAdvFixup**: AX211 is Wi-Fi 6E hardware (connects single-link `802.11ax` to Wi-Fi 7 MLO WPA3 routers; no 802.11be multi-link concurrency). Remove `-btleadv` and `-btleadvnodupfilter` from `boot-args` before macOS updates; optionally add `itlwm_cc=<CC>` for your physical country (or `-itlawdloff` + remove `-btleadv`/`-btleadvnodupfilter` to disable AirDrop).
- Apple's Intel TGL framebuffer disables DSC (`DSCSupport=0`) and does not parse HDMI 2.1 `HF-EEODB` extension-block overrides: for 5120×1440 @ 120 Hz ultrawide monitors, use a direct 4-lane Type-C → DisplayPort 1.4 cable (with monitor OSD set to a non-DSC refresh rate) or a standard `/Library/Displays/Contents/Resources/Overrides/` DisplayID 1.3 override over HDMI 2.0.
- Disk hibernation (`hibernatemode 25`) is unsupported (use S0ix Modern Standby sleep with `hibernatemode 0`; OEM firmware has no legacy S3).
- Hardware ALS (no physical ambient light sensor present), forced Chrome HDR (`--force-color-profile=hdr10`).
