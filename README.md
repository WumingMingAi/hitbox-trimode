# 三模 HitBox 固件（2.4G ESB + 蓝牙 + 有线 XInput）

18 键无冲 HitBox 格斗摇杆固件，基于 nRF52840（NOLOGO 兼容 Pro Micro 模块）与 nRF Connect SDK v2.9.2。按键按 Xbox 手柄映射，**有线与 2.4G 接收器模式在 Windows 上识别为 Xbox 360 手柄（XInput）**；蓝牙模式识别为通用 HID 游戏手柄（Windows 蓝牙协议限制，详见下文）。

- **有线**：USB 数据线直连电脑，XInput + WebHID 网页改键
- **2.4G**：Nordic ESB 私有协议（2 Mbps，~1 ms 延迟），经 USB 接收器出 XInput，支持 1–4 玩家槽位
- **蓝牙**：BLE HOGP 游戏手柄，配对后手机 / 平板 / PC（Steam 等）直接可用
- **SOCD 清洗**：中立 / 上优先 / 后输入优先 / 先输入优先，4 配置档，连发与宏，全部网页可调
- **模式切换**：硬件总电源开关决定有线/无线；无线内 **AUX+Start 长按 2 秒**在 2.4G ↔ 蓝牙间切换（断电记忆）
- **可选 OLED 屏**：SSD1306 接模块 P1.02/P1.07（供电接 VDD），实时显示当前模式（USB / 2G / BT）、电池电量与 18 键按下状态，网页开启、闲置自动熄屏（接线与排障见[用户手册第 9 节](docs/USER_GUIDE.md)）。**v1.2.0 起支持自定义图案**：网页效果页像素画布自由绘制、布局预设与元素开关、64/32 行面板高度，预览与实体屏逐像素一致
- **无线改键 / 按键测试（与有线一致）**：2.4G 网页连接收器即可读取本体配置、实时显示 18 键；蓝牙按 AUX+Start+LS 进入配置模式后网页蓝牙直连（协议见 [PROTOCOL_SPEC v1.2](docs/PROTOCOL_SPEC.md)）

固件源自 [SkyWithClouds/nrf52840-wireless-hitbox](https://github.com/SkyWithClouds/nrf52840-wireless-hitbox) 与 [SkyWithClouds/gp2040-wireless](https://github.com/SkyWithClouds/gp2040-wireless)（MIT），本仓库在其上新增蓝牙传输与三模状态机。详细使用说明见 [docs/USER_GUIDE.md](docs/USER_GUIDE.md)，开发说明见 [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md)，无线协议见 [docs/PROTOCOL_SPEC.md](docs/PROTOCOL_SPEC.md)。

## 三种模式

| 模式 | 电源开关 | 连接方式 | 电脑识别 | 适用场景 |
|---|---|---|---|---|
| 有线 | **关** | USB 数据线直连 | **Xbox 360 手柄**（XInput） | 比赛 / 最低延迟 / 顺带充电（开关开时） |
| 2.4G | **开** | 接收器插电脑 | **Xbox 360 手柄**（XInput） | 桌面无线低延迟（默认无线方式） |
| 蓝牙 | **开** | 直接配对本机 | 通用 HID 游戏手柄 | 手机 / 平板 / Steam Deck / Steam 映射 |

> **为什么蓝牙不是 Xbox 手柄**：Windows 的 `xinputhid.sys` 只认微软 045E VID 白名单，自制设备无法在蓝牙上注册为 XInput（需签名驱动）。蓝牙模式下需要 XInput 的游戏请通过 Steam 的「通用手柄支持」映射，或改用有线 / 2.4G。

## 硬件接线

每个按键：一端接下表 GPIO 焊盘，另一端接**任意 GND 焊盘**（按下为低电平，芯片内部上拉，无需二极管）。RST 轻触开关接 RST ↔ GND（快速双击进入 UF2 刷机盘）。

| 按键 | GPIO | 模块焊盘 | | 按键 | GPIO | 模块焊盘 |
|---|---|---|---|---|---|---|
| 左 | P0.06 | 左列 #10 | | RT | P0.09 | 右列 #8 |
| 下 | P0.08 | 左列 #9 | | LT | P0.10 | 右列 #7 |
| 右 | P0.17 | 左列 #8 | | Back | P1.11 | 右列 #6 |
| 上 | P0.20 | 左列 #7 | | Start | P1.13 | 右列 #5 |
| X | P0.22 | 左列 #6 | | LS 点击 | P1.15 | 右列 #4 |
| Y | P0.24 | 左列 #5 | | RS 点击 | P0.02 | 右列 #3 |
| RB | P1.00 | 左列 #4 | | Guide | P0.29 | 右列 #2 |
| LB | P0.11 | 左列 #3 | | AUX（Fn） | P0.31 | 右列 #1 |
| A | P1.04 | 左列 #2 | | | | |
| B | P1.06 | 左列 #1 | | | | |

**电源**：单节 3.7 V 锂电池 → 正极接**总开关** → 开关另一侧接 **B+**，负极接 **B−**。开关开 = 电池供电（无线 / 充电），开关关 = USB 供电（有线）。**严禁把 USB 5 V 接到 B+/B− 或任何 GPIO**。板载充电电路只在开关打开时工作。

**建议**：PCB 上加一个电源指示灯（VCC → 330 Ω → LED → GND）。

**可选 OLED 屏（SSD1306 128×64 / 128×32，地址 0x3C）**：模块除 18 个按键引脚外还引出 **P1.01 / P1.02 / P1.07** 三个脚。接线：SDA → P1.02，SCL → P1.07，VCC → **VDD**（板上 3.3V 稳压输出，注意不是 USB 5V 的 VCC），GND → GND（屏模块一般自带 4.7k 上拉，裸屏需外加）；P1.01 空闲，可接屏的 RST 或留作他用。网页配置台效果页「共享引脚输出」选 **SSD1306 OLED** 开启后，屏上实时显示当前模式（USB / 2G / BT）、电池电量与 18 键按下状态，闲置 30/60 秒自动熄屏。RGB 引脚（P0.13）本模块未引出；未接屏时，蓝牙模式会出现「HitBox-BT」广播名供电脑端确认。

## 构建与刷机

固件由 GitHub Actions 云端编译（nRF Connect SDK v2.9.2），本地无需任何工具链：

1. 推送本仓库到 GitHub，打开 Actions → **Tri-Mode CI**，等待绿色通过
2. 下载两个 Artifact：
   - `hitbox-trimode-pad-26000.uf2` → 刷**手柄本体**
   - `hitbox-trimode-receiver-full-26000.uf2` → 刷**2.4G 接收器**（第二块 nRF52840 模块）
3. 刷机：模块接 USB，RST 与 GND 快速短接两次进入 UF2 盘，拖入对应 .uf2 即可

打 tag `v1.0.0` 会自动发布 Release（两个 .uf2 + SHA256SUMS）。WebHID 改键页面由 Pages 工作流自动发布到仓库的 GitHub Pages（仓库设置中启用 Pages，Source 选 `gh-pages` 分支）。

## 日常使用

- **模式切换**：插上数据线（且电脑完成枚举）自动进有线；拔线回无线。无线状态下 **AUX+Start 按住 2 秒再松开**切换 2.4G ↔ 蓝牙，选择断电记忆
- **无线改键 / 验键**：2.4G——接收器插电脑，网页连接接收器即可（界面与有线相同）；蓝牙——**AUX+Start+LS 按住 2 秒**进配置模式（广播名变 HitBox-CFG，手柄连接会断开），网页「蓝牙配置连接」，断开后自动恢复手柄
- **2.4G 配对**：接收器与本体出厂参数即可互连（网络 ID `B74632DA`、信道 40）；换 ID/信道/槽位用网页「无线匹配与接收器管理」；本体近场配对用 AUX+LS+RS 按住 2 秒
- **改键 / SOCD / 连发 / 宏**：有线连接本体，桌面 Chrome/Edge 打开网页配置台，连接设备后修改，保存即写入 NVS
- **锁键**：AUX+Start+Back 长按 2 秒；**进刷机盘**：有线状态下 AUX+Back+Guide 长按 5 秒
- **休眠**：无线 5 分钟无操作进入休眠，按键唤醒后自动重连

## 目录结构

```
hitbox-nrf52840/   手柄本体固件（三模状态机 + ESB + BLE + XInput）
usb-rx/            2.4G 接收器固件（ESB → USB XInput，多槽位，零改动）
wipe/              恢复出厂固件（清空设置区后自动重启进 UF2）
common/            两应用共享的协议 / ESB / 配对代码
boards/            NOLOGO 板级定义（本模块直接兼容）
web-configurator/  WebHID 网页配置台（GitHub Pages 发布）
tests/ + scripts/  host 侧测试与 UF2 校验（CI 运行）
docs/              用户手册 / 开发指南 / 无线协议
```

## 许可

MIT © 2026 [SkyWithClouds](https://github.com/SkyWithClouds) and contributors，© 2026 本仓库作者。蓝牙传输、三模状态机为本仓库新增；其余源自上游两个模板仓库，保留其署名。
