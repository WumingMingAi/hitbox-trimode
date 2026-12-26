# 三模 HitBox 开发指南

## 1. 仓库结构

```
west.yml             NCS v2.9.2 固定版本清单（CI 依据）
boards/nologo/       NOLOGO 板级定义（本模块引脚兼容，直接复用）
common/              双应用共享：ESB（air）、配对（match）、协议编解码（protocol.h）、
                     会话（source/transmitter/uplink）、接收器 USB 复合（match_usb/layout）
hitbox-nrf52840/     手柄本体应用
usb-rx/              2.4G 接收器应用（BRIDGE_STAGE=full 时编译 common 的 air/match/match_usb）
web-configurator/    WebHID 网页配置台（无构建步骤，Pages 直接发布）
tests/ + scripts/    host 测试与固件校验（CI 的 protocol 作业）
```

两个应用用同一个 `boards/nologo/nologo_promicro` 板级定义编译（`-DBOARD_ROOT` 指向仓库根）。板级定义不含 gpio-map，18 个按键引脚硬编码在 `hitbox-nrf52840/src/board.c` 的 `pins[]`（P0.06/P0.08/P0.17/P0.20/P0.22/P0.24/P1.00/P0.11/P1.04/P1.06/P0.09/P0.10/P1.11/P1.13/P1.15/P0.02/P0.29/P0.31，与 NOLOGO 模块一致）。

## 2. 构建

### CI（推荐）

`.github/workflows/build.yml`：
- `protocol`：`scripts/test.sh`（host 测试：协议向量、引擎、SOCD/宏、NVS 迁移、BLE 报告映射、接收器 xinput/多槽/ESB 会话）+ Playwright 网页编辑器测试
- `firmware`：NCS 工具链容器，`west init -l bridge && west update --narrow` 后分别构建两个应用；pad 用 `check_uf2.py`、接收器用 `check_receiver_uf2.py` 校验 UF2 与 zephyr.bin 一致且落在 0x26000–0xe8000
- `release`：tag `v*` 时发布两个 .uf2 + SHA256SUMS

`.github/workflows/pages.yml`：把 `web-configurator/` 发布到 gh-pages 分支（仓库需启用 Pages，Source 选 gh-pages）。

### 本地（可选）

NCS v2.9.2 环境（Windows 建议 WSL2）：

```bash
west init -l . && west update --narrow -o=--depth=1
export ZEPHYR_BASE="$PWD/zephyr"
# 本体
west build --no-sysbuild -b nologo_promicro/nrf52840 -d build-pad hitbox-nrf52840 -- -DBOARD_ROOT="$PWD"
# 接收器
west build --no-sysbuild -b nologo_promicro/nrf52840 -d build-rx usb-rx -- -DBOARD_ROOT="$PWD" -DBRIDGE_STAGE=full
```

产物：`build-*/zephyr/zephyr.uf2`。

## 3. 三模状态机（`hitbox-nrf52840/src/main.c`）

```
enum transport { TRANSPORT_USB=0, TRANSPORT_ESB=1, TRANSPORT_BLE=2 };
```

- 每循环重算目标模式：`wired_active()`（USB 枚举 `USB_DC_CONFIGURED`，非裸 VBUS）→ USB；否则按 NVS 里的 `cfg.transport`（ESB/BLE）
- 切换动作：旧传输 `radio_close()`/`ble_close()`（ESB→USB 会先发 GP_RESET 中立帧防卡键），新传输 `radio_open()`/`ble_open()`，随后 `rescan` 清按键状态
- ESB 与 BLE **互斥**：蓝牙栈懒启动（`ble_open()` 首次调用才 `bt_enable()`），纯 2.4G 开机路径与上游模板逐字节一致；ESB 勘测（survey，直接操作 NRF_RADIO）与配对窗口期间组合键切换被 `air_maintenance_active()` 屏蔽
- 无线偏好切换：AUX+Start 长按 2 秒（`SWITCH_MODE` 手势）→ 改写 `cfg.transport` → `store_save()` 成功后生效
- 休眠：无线 5 分钟无操作 → ESB 模式关闭射频等待输入唤醒（唤醒后重开）；BLE 模式保持广播与连接

## 4. 蓝牙传输（`hitbox-nrf52840/src/ble.{c,h}` + `ble_map.{c,h}`）

- NCS 自带 HIDS 服务（`bluetooth/services/hids.h`），`BT_HIDS_DEF(hids_obj, 0, BLE_REPORT_SIZE)`（0 输出报告）
- 9 字节输入报告，84 字节 Game Pad 描述符（见 `ble_map.c` 顶部注释）；`ble_map_encode()` 为纯函数，host 可测
- 广播名 `HitBox-BT`（prj.conf `CONFIG_BT_DEVICE_NAME`），ONE_TIME 窗口由 adv sent 回调自动续播；`wanted` 标志防止 `ble_close()` 触发的断开回调重启广播
- 连接后请求 7.5–10 ms 连接参数并 `bt_conn_set_security(L2)` 触发 Just Works 配对；CCC 加密（`CONFIG_BT_HIDS_DEFAULT_PERM_RW_ENCRYPT`），绑定存 `bt_settings` 分区
- 发送策略：状态变化才通知；发送中直接返回（连接事件完成后按最新状态续发）；失败置 dirty 重试
- 修改 `ble_report_map` 后，已配对的 Windows 设备需删除重配（HID 描述符缓存）

## 5. NVS 布局（本体）

```
0xe8000–0xea000  hitbox_nvs     配置（记录 3：struct configuration v4）与配对检查点（记录 2）
0xea000–0xec000  bt_settings    蓝牙绑定（zephyr,settings-partition）
0xec000 起       原厂保留区（勿动）
```

配置结构 `struct configuration` 尾部追加 `transport` 字段升级到 **v4**；`store.c` 的迁移梯子：v1（87 字节记录 1）→ v2 → v3 → v4（前缀读 + 补默认值），全部有 host 测试覆盖。新增字段必须追加到结构体**末尾**并保持 `offsetof(fx)==87` 静态断言不变。

## 6. 测试

`scripts/test.sh`（CI protocol 作业）：
- `protocol_test` 线格式向量；`engine_test` SOCD/映射；`effects_test` 连发宏；`store_test` NVS 迁移；`controls_test` 组合键手势（含 SWITCH_MODE）；`ble_map_test` 蓝牙报告向量；`single/full/console` 会话链路；`survey_test` 信道勘测；`web_test.mjs` + `editor_browser.py` 网页配置台
- 接收器：`xinput_test` 玩家灯解析；`multislot_test` 多槽 hub；`esb_test` ESB 会话（发射端复用 `common/transmitter.c`，与 radio-tx 版本一致）

本地跑：`scripts/test.sh`（需要 cc + node）；网页编辑器测试需 Playwright。

## 7. 扩展方向

- **OLED 屏（已可用）**：模块实物引出 P1.01/P1.02/P1.07；`app.overlay` 的 i2c0 默认就是 P1.02/P1.07，接 SSD1306 零固件改动，网页配置台把 accessory 设为 SSD1306 即可。`display.c` 的 `indicators.transport` 已渲染 USB/2G/BT 与电量、按键状态。P1.01 可作屏 RST；P0.13 未引出，RGB 仍需改版
- **网页改蓝牙设置**：`config.c` 的 CMD_READ 扩展能力字节（r[31]=13）与 `web-configurator/model.mjs` 同步扩展，可加 transport/广播名编辑
- **蓝牙省电**：休眠后降为慢速广播（`BT_GAP_ADV_SLOW_INT`）
- **hat+摇杆双输出**：蓝牙报告映射里 hat 与轴并存时同时输出
