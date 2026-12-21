# msictl — MSI GS65 Stealth Thin 8RF 风扇与键盘灯控制

面向 MSI GS65 Stealth Thin 8RF（MS-16Q2，EC 固件 `16Q2EMS1.107`）的 Linux 控制工具：

- 风扇：读取 CPU/GPU 温度与转速，切换 `auto / silent / advanced`，Cooler Boost，
  Shift 模式（`eco / comfort / sport / turbo`），读写 6 温度点 + 7 速度档风扇曲线，
  定速模式，配置档位保存/加载，温度安全看门狗。
- 键盘：SteelSeries KLC（USB `1038:1122`）单键 RGB，整键盘纯色、逐键颜色、
  亮度、关闭背光。只使用安全的 `0x0e` + `0x09` 协议，不发 `0x0b` 动效包。
- 前端：`msictl` CLI、`msictl-gui` Qt6 Widgets 图形界面（含 SNI 托盘）、
  `msictl-daemon` root 系统服务（D-Bus `org.msictl.Control`）。

## 发行版安装包

GitHub Releases 提供以下二进制包和源码包（[v0.1.0](https://github.com/flykhan/msictl/releases/tag/v0.1.0)）：

| 发行版 | 安装包 | 安装命令 |
|---|---|---|
| Arch Linux | `msictl-0.1.0-1-x86_64.pkg.tar.zst` | `sudo pacman -U ./msictl-0.1.0-1-x86_64.pkg.tar.zst` |
| Ubuntu 24.04 | `msictl_0.1.0-1_ubuntu24.04_amd64.deb` | `sudo apt install ./msictl_0.1.0-1_ubuntu24.04_amd64.deb` |
| Debian 13 | `msictl_0.1.0-1_debian13_amd64.deb` | `sudo apt install ./msictl_0.1.0-1_debian13_amd64.deb` |
| Fedora 43 | `msictl-0.1.0-1.fc43.x86_64.rpm` | `sudo dnf install ./msictl-0.1.0-1.fc43.x86_64.rpm` |
| openSUSE Tumbleweed | `msictl-0.1.0-0.x86_64.rpm` | `sudo zypper install --allow-unsigned-rpm ./msictl-0.1.0-0.x86_64.rpm` |

安装后启用 daemon：

```sh
sudo systemctl enable --now msictl-daemon.service
msictl status
```

### 配套 `msi-ec-dkms` 驱动包

风扇控制需要社区 `msi-ec` DKMS 驱动。Release 同时提供它的 DKMS 源码包
（上游版本 0.19，commit `92102fc`，GPL-2.0-or-later），安装时由 DKMS 按当前内核
自动编译，需要匹配的 kernel headers：

| 发行版 | 安装包 | 安装命令 |
|---|---|---|
| Arch Linux | `msi-ec-dkms-0.19-1-any.pkg.tar.zst` | `sudo pacman -U ./msi-ec-dkms-0.19-1-any.pkg.tar.zst` |
| Debian / Ubuntu | `msi-ec-dkms_0.19-1_all.deb` | `sudo apt install ./msi-ec-dkms_0.19-1_all.deb` |
| Fedora 43 | `msi-ec-dkms-0.19-1.fc43.noarch.rpm` | `sudo dnf install ./msi-ec-dkms-0.19-1.fc43.noarch.rpm` |
| openSUSE Tumbleweed | `msi-ec-dkms-0.19-0.noarch.rpm` | `sudo zypper install --allow-unsigned-rpm ./msi-ec-dkms-0.19-0.noarch.rpm` |

也可以使用 Arch AUR 的 `msi-ec-dkms-git`，或从
<https://github.com/MControlSuite/msi-ec> 自行构建。键盘 RGB 控制不依赖该驱动。
各发行版打包说明见 [`packaging/README.md`](packaging/README.md) 和
[`packaging/msi-ec/README.md`](packaging/msi-ec/README.md)。

### 签名与校验

Release 资产使用项目 GPG 密钥签名（指纹
`A78A 908D 3C26 B6FA 582A  A1A4 DF6D 426E A141 F172`），公钥见
[`packaging/msictl-signing-key.asc`](packaging/msictl-signing-key.asc)：

```sh
gpg --import msictl-signing-key.asc
gpg --verify SHA256SUMS.asc SHA256SUMS
sha256sum -c SHA256SUMS
gpg --verify msictl-0.1.0.tar.gz.asc msictl-0.1.0.tar.gz
```

RPM 包还带有嵌入签名（导入公钥后 `rpmkeys --checksig *.rpm`）；Arch 包提供
pacman 使用的 `.sig` 分离签名。

## 依赖

Arch Linux：

```sh
sudo pacman -S --needed base-devel cmake pkgconf qt6-base qt6-declarative hidapi dkms linux-cachyos-headers
# 社区 EC 驱动（本机 GS65 16Q2 必需；内核自带 msi-ec 不支持 16Q2EMS1.107）
yay -S --needed msi-ec-dkms-git
```

安装后确认 DKMS 模块已加载：

```sh
modinfo -n msi_ec          # 应为 /lib/modules/.../updates/dkms/msi-ec.ko.zst
sudo modprobe msi_ec
cat /sys/devices/platform/msi-ec/fw_version
```

## 构建与安装

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
sudo ./packaging/install.sh
```

安装脚本会安装二进制、systemd 服务、D-Bus 策略、`ec_sys write_support=1` 配置、
hidraw udev 规则，并启动 `msictl-daemon`。

## 使用

### 帮助与手册

```sh
msictl --help          # 或 msictl help
msictl-gui --help
man msictl             # CLI 手册
man msictl-gui         # GUI 手册
man msictl-daemon      # daemon / D-Bus / 配置说明
```

### CLI

```sh
msictl status
msictl status --json
msictl monitor

msictl fan mode auto
msictl fan mode silent
msictl fan mode advanced
msictl fan boost on
msictl fan boost off
msictl shift turbo

msictl fan curve get
msictl fan curve set \
  --cpu "55,64,70,76,82,88;45,50,60,75,75,75,75" \
  --gpu "55,61,65,71,77,87;0,50,55,60,65,68,78"
msictl fan curve apply balanced
msictl fan speed 60

msictl kbd color "#00aaff"
msictl kbd color off
msictl kbd brightness 60
msictl kbd map "A=#ff0000,W=#00ff00,SPACE=#0000ff"
msictl kbd apply colors.json

msictl profile save gaming
msictl profile list
msictl profile load gaming
msictl profile delete gaming
```

风扇曲线格式：`温度1,...,温度6;速度1,...,速度7`。6 个温度点（30–100°C，严格递增），
7 个速度档（0–100%）：`speed[0]` 适用于低于 `temps[0]` 的区间，`speed[i]` 适用于
`temps[i-1]..temps[i]`，`speed[6]` 适用于高于 `temps[5]` 的区间。

### 键盘颜色 JSON

```json
{
  "keys": {
    "ESC": "#ff0000",
    "F1": "#ff8800",
    "W": "#00ff00",
    "A": "#00ff00",
    "S": "#00ff00",
    "D": "#00ff00",
    "SPACE": "#0000ff"
  }
}
```

也支持 `{"all": "#00aaff"}`。键名为 evdev 大写名（`ESC`、`F1`、`A`、`SPACE`、
`LEFTCTRL`、`FN` 等）。

### GUI

```sh
msictl-gui
```

- 风扇页：实时温度/转速、模式、Cooler Boost、Shift、曲线编辑与预览、预设、定速。
- 键盘页：整键盘颜色、预设色、亮度、单键颜色设置、关闭背光。
- 托盘：显示窗口、自动模式、Cooler Boost、关闭背光、退出。

## 安全说明

- 写 EC 需要 `ec_sys` 的 `write_support=1`；daemon 以 root 运行，CLI/GUI 通过
  system D-Bus 调用，普通用户不需要 root。
- daemon 每秒检查温度；CPU ≥ 92°C 或 GPU ≥ 87°C（或高温时风扇转速为 0）会自动
  打开 Cooler Boost，温度回落 5°C 后恢复原状态。阈值可在 `/etc/msictl/config.json`
  修改。
- daemon 正常退出时默认把风扇模式恢复为 `auto` 并关闭 Cooler Boost
  （`restore_on_exit: true`）。
- 风扇转速变化有惯性，写入曲线后需要几秒才能观察到效果；首次写曲线前建议备份
  `/sys/kernel/debug/ec/ec0/io`。
- 键盘动态效果（`0x0b` 包）可能导致 RGB 控制器锁死，本项目不提供。

## 配置文件

- `/etc/msictl/config.json`：安全阈值与退出恢复策略。
- `/etc/msictl/profiles/*.json`：保存的风扇/键盘配置档位。

## 架构

```
msictl-daemon (root, systemd)
  ├─ EC (/sys/kernel/debug/ec/ec0/io) / msi-ec sysfs
  ├─ hidraw hidapi (SteelSeries 1038:1122)
  └─ D-Bus org.msictl.Control
        ├─ msictl (CLI)
        └─ msictl-gui (Qt6)
```

## 本机已验证（2026-12-22）

- 社区 `msi-ec` DKMS 驱动加载成功，`/sys/devices/platform/msi-ec` 可读
  `16Q2EMS1.107` 的温度、转速与模式。
- 风扇：`auto/silent/advanced` 切换、Cooler Boost（转速约 5500 RPM）、
  曲线读写/预设/定速、配置档位保存/加载/删除。
- 安全看门狗：CPU 负载升温到 89°C 时自动开启 Cooler Boost，降温后自动恢复。
- daemon 停止时恢复 `auto` 并关闭 Cooler Boost。
- 键盘：整键盘颜色、亮度、逐键映射、关闭背光均生效（测试后设为白色 100%）。
- GUI 在 niri（Wayland）下正常显示，托盘图标出现在 `inir-shell` 状态栏。

## 致谢与许可

- 风扇寄存器布局参考 [MControlSuite/msi-ec](https://github.com/MControlSuite/msi-ec)
  与 [MControlSuite/MControlCenter](https://github.com/MControlSuite/MControlCenter)。
- SteelSeries 单键 RGB 协议与 GS65 键位表参考
  [Askannz/msi-perkeyrgb](https://github.com/Askannz/msi-perkeyrgb)（MIT）。
- 本项目代码采用 MIT 许可，见 `LICENSE`。
