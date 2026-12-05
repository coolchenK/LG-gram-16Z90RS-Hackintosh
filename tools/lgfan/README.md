# LGGramFan (`v0.2.0`) — LG gram Style 16 EC 冷却档位、快捷键与仿 LG Smart Assistant HUD

适用于 **LG gram Style 16 (16Z90RS)** 的轻量自研 macOS 内核扩展（已预置在 `EFI/OC/Kexts/LGGramFan.kext`）及配套用户态命令行工具 `lgfan` 与悬浮弹窗守护进程 `lgfan-hud`。

---

## 核心特性

- **开机自动进入「极静 (Low)」档 + S0ix 睡眠无缝恢复**：
  - 直接通过 `IOACPIPlane` 定位 `LGEC` / `TFN1` / `TFN2` 并仅调用 4 字符原生方法（`TFN2._FSL` 写入 `DFAN`、`LGEC.ECRX` 读取状态），不触发 Windows DPTF 的 `\APPL()` / `Notify(IETM, 0x88)`，不影响 macOS CPU 性能调度与 S0ix 深度睡眠。
  - 内置开机 40 秒 / S0ix 唤醒 12 秒自动校验守卫，防止 `AppleACPIEC` 延迟执行 `LGEC._REG -> EREG() -> N00V()` 把 `DFAN` 重置回 `0x00`；一旦用户手动切换档位立即撤防。
  - 开机默认 `Low (DFAN=0x33)`，可通过 OpenCore 启动参数 `lgfanmode=<0|1|2|3>` 自定义（`0=Normal`, `1=Silent`, `2=High`, `3=Low`）。
- **零权限、零 ACPI 补丁硬件快捷键（`Fn+F1` 与 `Fn+Q`）**：
  - 直接绑定原厂空闲设备 `\XINI (LGEX0820)` 并调用 `OREP(4, 1)`，纯中断捕获 EC 上报的 **`Fn+F1`（`FNKN=0x70` → `0x0F070002`）** 与 LG 原生风扇快捷键 **`Fn+Q`（`0x30010051`）**，250 ms 防抖，无需任何 ACPI Rename 补丁或辅助功能/输入监控权限。
  - 循环顺序：**`极静 (Low)` → `安静 (Silent)` → `标准 (Normal)` → `高性能 (High)` → `极静 (Low)`**。
  - 若开启了 EC Fn-Lock（`0x73 bit 2`），`lgfan-hud` 亦可自动注册零权限 Carbon `F1` 热键（可用 `lgfan hotkey-f1 auto|on|off|status` 实时切换）。
- **仿 LG Smart Assistant 醒目悬浮 HUD（`lgfan-hud`）**：
  - 纯原生 Objective-C++ AppKit 事件驱动守护进程（通过 `IOConnectCallAsyncScalarMethod` 接收内核实时推送，待机 **0.0% CPU / 0 唤醒**）。
  - 居中偏下暗色毛玻璃卡片（不抢占焦点、全屏应用上方可见），含 4 种主题色、旋转四叶风扇矢量图标、中英模式徽章、触发来源胶囊、实时温度与底部 4 段档位指示条，2.4 秒后平滑淡出。
- **VirtualSMC 1.3.8 原生风扇插件 + 严格零 SSE/FPU 审计**：
  - 全内核二进制经 `-mno-sse -mno-sse2 -mno-mmx` 编译与 `objdump -d` 审计（**0 条 FPU/SSE 指令**），以无锁 `_Atomic` 缓存向 VirtualSMC 导出 `FNum=1`、`F0Ac`、`F0ID="Main Fan"`、`F0Mn`、`F0Mx`、`F0Tg`、`F0Md`、`FS! `。
  - 配合 `config.plist` 中新增的 **`lilucpu=17`**，修复 `Lilu 1.7.2` 缺少 Raptor Lake-P `0xBA` 型号表导致 `SMCProcessor.kext` 卸载的问题，恢复 `iStat Menus` / `AppleSMC` 完整 CPU 温度（`TC0P`/`TC0D`/`TC1C`–`TC4C`）、电压与 RAPL 功耗读数。

> **关于 16Z90RS 风扇转速读数的硬件说明**：经本机 512 字节 EC RAM（`0x000..0x1FF`）高负载差值抓取与 Linux 同款 16Z90RS 实测（`LRob/lgctl`）共同证实，16Z90RS EC 固件（`512100`）仅接受 `DFAN` 冷却档位控制，不向操作系统/ACPI 暴露硬件风扇转速计 RPM（`FSPD`/`FRPM`/`CFSP` 恒为 0）。因此当检测不到有效转速计时，HUD 与 `lgfan` 会诚实显示 **`EC 温控`** 而非误导性的 `0 RPM`；若后续 BIOS 或其他 LG gram 机型上报了有效 RPM，将自动切换显示实时 `xxxx RPM`。

---

## 安装与卸载

> **前置条件**：`LGGramFan.kext` 已集成在本仓库 `EFI/OC/Kexts/` 与 `config.plist` 中，随 OpenCore 自动加载；以下脚本安装的是用户态命令行 `lgfan` 与开机自启 HUD 守护进程 `lgfan-hud`（需先安装 Xcode Command Line Tools：`xcode-select --install`）。

### 一键编译并安装（以普通用户执行，不要直接 `sudo`）

```bash
./tools/lgfan/install.sh
```

脚本会编译并安装：
- `/usr/local/bin/lgfan`（CLI 工具）
- `/usr/local/libexec/lgfan-hud`（HUD 守护进程）
- `~/Library/LaunchAgents/com.lggram.lgfan-hud.plist`（登录自启）

### 一键卸载

```bash
./tools/lgfan/install.sh --uninstall
```

---

## 常用命令（`lgfan`）

```bash
# 查看当前冷却模式、EC 温度与驱动/快捷键状态
lgfan status

# 直接指定冷却档位（均会触发 HUD 提示，加 --no-hud 可静默切换）
lgfan low          # 极静 (DFAN=0x33，开机默认)
lgfan silent       # 安静 (DFAN=0x11)
lgfan normal       # 标准 (DFAN=0x00)
lgfan high         # 高性能 (DFAN=0x22)
lgfan cycle        # 按 Low -> Silent -> Normal -> High 循环切换

# 持续刷新监控面板（每 2 秒）
lgfan watch

# 预览 HUD 弹窗样式
lgfan osd-test high --trigger fn_f1

# 诊断与只读 EC 寄存器检查
lgfan diag
lgfan ec-dump
lgfan hotkey-f1 status
```

> **提示**：在 macOS 下，EC 的 `DFAN` 仅控制硬件风扇温控曲线，不会改变 macOS 的性能/低电量模式设置（`lowpowermode`）。如果你希望保持 macOS 正常性能同时获得安静风扇，直接设为 `lgfan silent` 或 `lgfan low` 即可。

---

## 从源码编译与单元测试

1. **用户态工具测试（ASan + UBSan，235 项断言）**：

```bash
cd tools/lgfan
make -f tools/Makefile.tools all test
```

2. **内核驱动单元测试（ASan + UBSan，11 组测试）**：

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
