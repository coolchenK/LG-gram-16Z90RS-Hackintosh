# LGGramFan (`v0.3.3`) — LG gram Style 16 双维度性能/冷却控制、Fn 快捷键与仿 LG Smart Assistant HUD

适用于 **LG gram Style 16 (16Z90RS)** 的轻量自研 macOS 内核扩展（已预置在 `EFI/OC/Kexts/LGGramFan.kext`）及配套用户态命令行工具 `lgfan` 与悬浮弹窗守护进程 `lgfan-hud`。

---

## 实机展示

<table>
  <tr>
    <td align="center" width="50%">
      <img src="../../docs/images/lgfan-hud-perf.png" alt="LGGramFan 性能模式 HUD (Fn+F1)" />
      <br />
      <sub><code>Fn+F1</code> 切换 CPU 性能模式（原生毛玻璃 HUD + 联动冷却档 + RAPL PL1/PL2）</sub>
    </td>
    <td align="center" width="50%">
      <img src="../../docs/images/lgfan-hud-cool.png" alt="LGGramFan 冷却模式 HUD (Fn+Shift+F1)" />
      <br />
      <sub><code>Fn+Shift+F1</code> 独立调整当前性能档冷却模式并自动持久化记忆</sub>
    </td>
  </tr>
</table>

<p align="center">
  <img src="../../docs/images/lgfan-cli-status.png" alt="lgfan status 与 Intel RAPL MSR/MCHBAR 诊断实机截图" width="88%" />
  <br />
  <sub>实机终端：<code>lgfan status</code> 与 <code>lgfan diag</code>（MSR 0x610 &amp; MCHBAR+0x59A0 双通道未锁定实时调节）</sub>
</p>

---

## 核心特性

- **性能模式 × 冷却模式双维度独立控制 + 独立持久化记忆**：
  - **CPU 性能模式（内核级 Intel RAPL `MSR 0x610` + `MCHBAR 0x59A0` 功耗墙）**：
    - 严格检测 bit 63 锁定位（绝不置 LOCK 位），启动保存出厂寄存器、S0ix 唤醒自动重施、驱动卸载自动还原。
    - **`节能 (Eco)`**：`PL1 12W / PL2 18W`（默认绑定冷却：**`无声 Silent`**，`DFAN=0x33`，风扇停转不锁频）
    - **`标准 (Balanced)`**（开机默认）：完整恢复 BIOS 出厂默认功耗墙（本机实测 `PL1 28W / PL2 43W`）（默认绑定冷却：**`标准 Normal`**，日常流畅不触发 EC 热节流）
    - **`高性能 (Performance)`**：`PL1 38W / PL2 56W`（默认绑定冷却：`高性能 High`）
  - **EC 冷却模式（`TFN2._FSL` 安全写 `DFAN 0xCF`，4 档温控曲线，严格按 16Z90RS BIOS `SSDT-5` `MODE=1..4` 顺序）**：
    - **`无声 (Silent, 0x33, _FSL=10)`** → **`低噪 (Low, 0x11, _FSL=30)`** → **`标准 (Normal, 0x00, _FSL=50)`** *(开机默认)* → **`高性能 (High, 0x22, _FSL=70)`**。
    - **16Z90RS EC 固件 (`512100`) 实测行为提示**：
      - **`无声 (Silent, 0x33, _FSL=10, MODE=1 / BIOS noNoise)`**：风扇立即停转零风噪，**不锁 400 MHz**；但因无主动散热气流，在持续中高载下机温升至 94–95 °C 时会触发 EC 热保护（`TMOD=0x03` 短暂回落频率），最适合与 **`节能 (Eco, 12W/18W)`** 搭配用于静谧阅读与轻办公。
      - **`低噪 (Low, 0x11, _FSL=30, MODE=2)`**：风扇低速运转，同时 EC 固件**强制把全核 CPU 锁定在 400 MHz（约 5–7 W，忽略 RAPL 设置）**，仅适合极致低功耗待机；HUD 与 CLI 均已标注 `LOW · 400MHz` 锁频提示。
      - **静音兼顾跟手度推荐**：如果想尽量压低风扇转速又不希望触碰热墙或降频，推荐设为 **`节能 (Eco, 12W/18W) + 标准冷却 (Normal, 0x00)`**（实测单核响应与标准档一致，多核保留约 83%，发热量低、风扇维持低速且不触发 EC 硬件降频）；轻载极静需求则直接用 **`节能 + 无声停转 (0x33)`**。
    - 内置开机 40 秒 / S0ix 唤醒 12 秒自动校验守卫，避免 `AppleACPIEC` 延迟执行 `LGEC._REG -> EREG()` 冲回 `0x00`；支持启动参数 `lgperfmode=<0|1|2>`、`lgfanmode=<0|1|2|3>` 覆盖开机默认值。
  - **按性能模式独立记忆**：在任意性能模式下单独调整冷却档位（例如在「节能」性能下把冷却设为「标准」），内核与 `~/Library/Preferences/com.lggram.lgfan-hud.plist` 会自动持久化记住该搭配；切换到其他性能模式再切回（甚至重启后）都会自动恢复对应冷却档位。
- **极简双 `Fn` 零冲突、零权限硬件快捷键**：
  - 绑定空闲的原厂 ACPI 设备 `\XINI (LGEX0820)` 并调用 `OREP(4, 1)`，无需任何 ACPI Rename 补丁、无需辅助功能/输入监控权限：
    - **`Fn + F1`**（`0x0F070002`）：循环切换 **性能模式**（`节能 → 标准 → 高性能`），并自动联动该性能模式记住的冷却档位。
    - **`Fn + Shift + F1`**：按 16Z90RS 原厂风扇曲线循环调整 **当前性能模式下的冷却模式**（`无声 (停转) → 低噪 (400MHz) → 标准 → 高性能`）并自动持久化记忆。
- **双维度仿 LG Smart Assistant 醒目悬浮 HUD（`lgfan-hud`）**：
  - 纯原生 Objective-C++ AppKit 事件驱动守护进程（待机 **0.0% CPU / 0 唤醒**，不抢占焦点、全屏应用上方可见）。
  - 切换性能模式时显示 **`性能模式 · PERFORMANCE`**（3 段指示条、联动冷却档、实时 `PL1`/`PL2` 瓦数与 CPU/机身温度）；切换冷却模式时显示 **`冷却模式 · COOLING`**（4 段指示条、四叶风扇图标——`无声` 档扇叶静止配 `SILENT · NO NOISE`、`低噪` 档标注 `LOW · 400MHz` 及底部锁频提醒，以及 `已为「xx」记住此冷却档` 确认提示）。
- **VirtualSMC 1.3.8 原生风扇插件 + 严格零 SSE/FPU 审计**：
  - 全内核二进制经 `-mno-sse -mno-sse2 -mno-mmx` 编译与 `objdump -d` 审计（**0 条 FPU/SSE 指令**），无锁 `_Atomic` 缓存导出 `FNum=1`、`F0Ac`、`F0ID="Main Fan"` 等 SMC 键；配合 `config.plist` 中的 **`lilucpu=17`** 恢复 `SMCProcessor.kext` 的全部 CPU 温度与 RAPL 功耗传感器。

> **关于 16Z90RS 风扇转速读数的硬件说明**：经本机 512 字节 EC RAM（`0x000..0x1FF`）高负载差值抓取与 Linux 同款 16Z90RS 实测（`LRob/lgctl`）共同证实，16Z90RS EC 固件（`512100`）仅接受 `DFAN` 冷却档位控制，不向操作系统/ACPI 暴露硬件风扇转速计 RPM（`FSPD`/`FRPM`/`CFSP` 恒为 0）。当检测不到有效转速计时，HUD 与 `lgfan` 会显示 **`EC 温控`**；若未来 BIOS 或其他 LG gram 机型上报了有效 RPM，将自动显示实时 `xxxx RPM`。

---

## 安装与卸载

> **前置条件**：`LGGramFan.kext` 已集成在本仓库 `EFI/OC/Kexts/` 与 `config.plist` 中随 OpenCore 自动加载；以下脚本编译并安装用户态命令行 `lgfan` 与开机自启 HUD 守护进程 `lgfan-hud`（需先安装 Xcode Command Line Tools：`xcode-select --install`）。

### 一键编译并安装（以普通用户执行，不要直接 `sudo`）

```bash
./tools/lgfan/install.sh
```

### 一键卸载

```bash
./tools/lgfan/install.sh --uninstall
```

---

## 常用命令（`lgfan`）

```bash
# 查看当前性能模式、RAPL PL1/PL2、冷却模式、三档记忆映射与温度
lgfan status

# 切换或指定性能模式（自动联动该性能模式记住的冷却档）
lgfan perf eco          # 节能 (PL1 12W / PL2 18W)
lgfan perf balanced     # 标准 (出厂默认 PL1 28W / PL2 43W)
lgfan perf performance  # 高性能 (PL1 38W / PL2 56W)
lgfan perf cycle

# 单独指定或循环当前性能模式下的冷却模式（并自动持久化记忆）
lgfan cool silent       # 无声 (DFAN=0x33，风扇停转零风噪 · 不锁频)
lgfan cool low          # 低噪 (DFAN=0x11，低速风扇 · EC 硬件锁频 400MHz)
lgfan cool normal       # 标准 (DFAN=0x00，开机默认)
lgfan cool high         # 高性能 (DFAN=0x22)
lgfan cool cycle

# 预设指定性能模式的冷却绑定（例如给「节能」性能绑定「标准」冷却以兼顾静音与流畅）
lgfan cool normal --for eco

# 兼容旧版快捷写法（等同于 lgfan cool <mode>）
lgfan silent | low | normal | high | cycle

# 持续监控 / 诊断 RAPL 寄存器与只读 EC 快照 / 预览双维度 HUD
lgfan watch
lgfan diag
lgfan ec-dump
lgfan osd-test perf balanced --trigger fn_f1
lgfan osd-test cool silent --trigger fn_shift_f1
```

---

## 从源码编译与单元测试

1. **用户态工具测试（ASan + UBSan，278 项断言）**：

```bash
cd tools/lgfan
make -f tools/Makefile.tools all test
```

2. **内核驱动单元测试（ASan + UBSan，13 组测试）**：

```bash
cd tools/lgfan
make test
```

3. **重新编译 `LGGramFan.kext`**（需准备 [MacKernelSDK](https://github.com/acidanthera/MacKernelSDK) 与 `Lilu.kext`）：

```bash
cd tools/lgfan
make SDK=/path/to/MacKernelSDK LILU=/path/to/Lilu.kext kext
```

---

## 许可

- `LGGramFan.kext`、`lgfan`、`lgfan-hud` 与测试代码：BSD-3-Clause。
- `VirtualSMCSDK/` 头文件源自 [acidanthera/VirtualSMC](https://github.com/acidanthera/VirtualSMC)（BSD-3-Clause）。
