# IntelSOFDMIC (`v0.3.1`) — Intel cAVS 2.5 SOF IPC4 原生内置数字麦克风驱动

适用于 **LG gram Style 16 (16Z90RS, Raptor Lake-P, PCI `8086:51CA`)** 的自研 macOS 内核扩展（`IOAudioDevice` / `IOAudioEngine`），通过引导 Intel 官方签名的 **Sound Open Firmware (SOF IPC4)** 固件驱动直连 PCH cAVS 2.5 DSP 的双阵列 PDM 数字麦克风（DMIC），并配合本仓库定制的 `AppleALC.kext`（移除未接线的 ALC298 `0x12` 死麦），以 macOS 原生**唯一「内置麦克风」**形态无缝融合，同时完整保留 4 颗智能功放扬声器、3.5 mm 耳机/耳麦孔及 **S0ix (`S0i3.0`) 现代待机深度睡眠**。

---

## 实机运行截图

<p align="center">
  <img src="../../docs/images/sofdmic-status.png" alt="IntelSOFDMIC v0.3.1 + 定制 AppleALC 1.9.8 实时 DSP/RNNoise 状态与 macOS CoreAudio 实机截图" width="88%" />
  <br />
  <sub>实机验证：<code>sofdmic-ctl status</code>（cAVS 2.5 DSP 136 ms 冷启 + RNNoise 90% 降噪 + 零卡死）+ <code>SPAudioDataType</code>（唯一默认原生 <code>Built-in Microphone</code> / <code>内置麦克风</code> 与 AppleALC 扬声器共存，已彻底去除未接线死麦）</sub>
</p>

---

## 核心特性

- **与 AppleHDA / AppleALC 零冲突共存**：匹配 `IOResources` 而非抢占 `IOPCIDevice`，仅映射 `HDEF@1F,3` 的 BAR0/BAR4 并从高端流描述符分配独立未占用通道（`SD[6]` 采集 / `SD[15]` 固件加载），完全采用零中断轮询（`ioc = 0`），不碰 `GCTL`、`INTCTL`、`CORB/RIRB` 或 AppleHDA 的任何在用流。
- **原生 SOF IPC4 + 动态解析本机 ACPI NHLT**：自动解析 `sof-rpl.ri`（v2.12.0.1）ExtMan4 清单及本机 `NHLT-1.aml` DMIC 48 kHz 2ch 32-bit 配置块，构建双管线 IPC4（DMIC DAI Copier → Host Capture Copier），冷启动仅约 **137 ms**。
- **内置 [RNNoise v0.1.1](https://github.com/xiph/rnnoise) 神经网络实时降噪（BSD-3-Clause）**：
  - 信号链：`+24 dB` 前级电平匹配 → 95 Hz 4 阶 Butterworth 高通滤波（切直流/开机噗声/低频共振）→ RNNoise v0.1.1（480 样本 / 10 ms 帧，仅约 **1.3% 单核 CPU**）→ 可选近场人声门限（Near-Voice Gate）→ `-1 dBFS` 峰值限幅器 + 软削波。
  - 在本机真实底噪样本上的 A/B 实测（相同 `+30 dB` 总增益）：停顿底噪由 `-38.4 dBFS` 降至 **`-69.3 dBFS`（降噪 `-30.9 dB`）**，正常人声损失仅 `-0.3 dB`；开启近场门限后可进一步压至 `-77.8 dBFS`。
  - 系统音量滑块对应 `+6 dB .. +42 dB` 总增益（默认 `24/36` = `+30 dB`），支持多 App 并发采集去重。
- **严格内核浮点/SSE 隔离**：所有内核线程翻译单元（`IntelSOFDMIC.cpp`、`IntelSOFDMICUserClient.cpp`、`kmod_info.c`）均强制使用 `-mno-sse -mno-sse2 -mno-mmx` 编译（反汇编审计 **0 条 SSE/FPU 指令**）；RNNoise 与全部浮点代码严格隔离在 `IntelSOFDMIC_FloatDSP.cpp` + `kext/rnnoise/*.c`，仅由 `coreaudiod` 用户线程经 `IOAudioEngine::convertInputSamples()` 惰性初始化并调用。
- **原生唯一「内置麦克风」融合与 Siri / 听写支持（`v0.3.1`）**：
  - 接入 `IOAudioDeviceLocalizedBundle = "AppleHDA.kext"`、`DevShortNameIMic`、`InternalMic` 与 `IOAudioEngineDeviceDescription = {"num-internal-mics": 1}`，并发布 Apple 原生 `TransportType = 'bltn'` 与 `'imic'` 输入源选择器（`IOAudioSelectorControl`），在中文 / 英文 macOS 系统设置与所有 App 中原生显示为 **`内建麦克风` / `Built-in Microphone`（输入源：`内置麦克风` / `Internal Microphone`，类型：`内建`）**，满足 CoreSpeech / Siri / 听写全部路由校验。
  - 配合本仓库 EFI 内置的定制 `AppleALC.kext`（`patches/AppleALC-1.9.8-lg-gram-16z90rs-no-dead-dmic.patch`），移除 ALC298 layout-id 3 中未接线的死麦引脚 `0x12`，同时保留 4 颗智能功放扬声器与 3.5 mm 耳机/耳麦（`ExtMic` + `MikeyDriverRequired = false`，开机仅 25 ms 无 60 s `AppleMikeyDriver` 等待），让系统输入列表里**仅保留唯一一支真正可用的内置麦克风**。
- **完整 S0ix 睡眠保护与 500 ms 卡死自愈看门狗**：
  - 录音结束后 **5 秒自动断电**并逐位恢复 PCI `PGCTL`、`CGCTL`、`EM2`、`LTRP`、`PPCTL`；系统进入 S0ix 睡眠前通过高优先级 `registerPrioritySleepWakeInterest` 强制下电，唤醒后下次录音自动冷启恢复。
  - 128 KiB（`16384` 帧 / 341.3 ms）大环形缓冲；若录音中 DMA 指针连续 500 ms 无推进，看门狗自动执行「先重启采集流 → 失败再冷重启 DSP」两级恢复并重锚时间戳（每次启动限频最多 5 次、间隔 ≥ 10 s）。

---

## 安装与卸载

> **说明**：`IntelSOFDMIC.kext` 依赖 `IOAudioFamily`，需安装到 `/Library/Extensions/` 并经 `kmutil` 合并进 `AuxiliaryKernelExtensions.kc`（OpenCore `EFI/OC/Kexts` 无法直接预链接 `IOAudioFamily`）。本仓库 `config.plist` 已配置 `csr-active-config = 03080000`（`0x803`），无需修改 EFI。

### 一键安装（需要 Xcode Command Line Tools：`xcode-select --install`）

```bash
sudo ./tools/sofdmic/install.sh
```

安装完成后**重启 macOS**，系统即自动默认使用唯一的 **`Built-in Microphone` / `内置麦克风`**（可在 **系统设置 → 声音 → 输入** 确认，默认输入音量已在 67% / `+30 dB`，无需拉满）。

### 一键卸载

```bash
sudo ./tools/sofdmic/install.sh uninstall
```

卸载后重启即可完全移除。

---

## 日常控制命令（`sofdmic-ctl`，在线即时生效、无需重启）

```bash
# 查看驱动版本、RNNoise 强度、近场门限、实时人声电平、看门狗与 HDEF 硬件状态
sudo sofdmic-ctl status

# 实时调节 RNNoise 神经网络降噪强度（0..100，默认 90；0 = 关闭 RNNoise 仅留 95Hz 高通方便对比）
sudo sofdmic-ctl nr 90
sudo sofdmic-ctl nr 100   # 最强降噪（无频段增益下限）
sudo sofdmic-ctl nr 50    # 轻度降噪（-20 dB 下限）
sudo sofdmic-ctl nr 0     # 关闭 RNNoise 直通对比

# 实时开关近场人声门限（0 = 关闭[默认]；20..70 = 抑制低于 -N dBFS 的远处人声/环境回声）
# 可先说话看 `sofdmic-ctl status` 里的 recentSpeech 电平，再把门限设在比人声低 10-15 dB 处
sudo sofdmic-ctl gate 42
sudo sofdmic-ctl gate 0

# 只读探测 HDEF BAR0/BAR4 寄存器与空闲流
sudo sofdmic-ctl probe
```

### 可选启动参数（`boot-args`）

| 参数 | 作用 |
|---|---|
| `-sofdmic-off` | 紧急禁用 `IntelSOFDMIC.kext`（驱动不初始化硬件） |
| `sofdmic-nr=<0..100>` | 自定义开机默认 RNNoise 强度（默认 `90`） |
| `sofdmic-gate=<0\|20..70>` | 自定义开机默认近场人声门限（默认 `0` 关闭） |

---

## 从源码编译与测试

1. 准备 [MacKernelSDK](https://github.com/acidanthera/MacKernelSDK) 到 `tools/sofdmic/MacKernelSDK`（或通过 `SDK=/path/to/MacKernelSDK` 指定）。
2. 编译 Release kext 与 CLI 工具：

```bash
cd tools/sofdmic
make SDK=/path/to/MacKernelSDK all
```

3. 运行全套 ASan / UBSan 单元测试（IPC4 协议 + 真实 `sof-rpl.ri` / `NHLT-1.aml` 解析 + RNNoise 流水线验证）：

```bash
make test FW=firmware/sof-rpl.ri NHLT=firmware/NHLT-1.aml
```

---

## 许可与致谢

- `IntelSOFDMIC` 驱动与 `sofdmic-ctl` 源码：BSD-3-Clause。
- `firmware/sof-rpl.ri`：Intel 官方签名 SOF IPC4 固件（来源 [thesofproject/sof-bin](https://github.com/thesofproject/sof-bin) `v2026.09.2`），BSD-3-Clause，完整许可见 `firmware/LICENCE.Intel`。
- `kext/rnnoise/`：[Xiph.Org / Mozilla RNNoise v0.1.1](https://github.com/xiph/rnnoise) 内核适配版（参考 [new-green/VoodooHDA-SOF](https://github.com/new-green/VoodooHDA-SOF) 的 freestanding 内核移植），BSD-3-Clause，许可见 `kext/rnnoise/COPYING`。
- 原生 Siri `'imic'` 选择器思路参考 [shubhambanekar/LatSOFAudio](https://github.com/shubhambanekar/LatSOFAudio)；cAVS 2.5 / SOF IPC4 寄存器与序列参考 Linux 内核 `sound/soc/sof/intel/`（BSD-3-Clause / GPL-2.0）。
