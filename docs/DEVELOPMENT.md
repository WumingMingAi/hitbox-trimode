# 三模 HitBox 开发指南

## 1. 仓库结构

```
west.yml             NCS v2.9.2 固定版本清单（CI 依据）
boards/nologo/       NOLOGO 板级定义（本模块引脚兼容，直接复用）
common/              双应用共享：ESB（air）、配对（match）、协议编解码（protocol.h）、
                     无线配置分块（airchunk.h，header-only）、会话（source/transmitter/uplink）、
                     接收器 USB 复合（match_usb/layout）
hitbox-nrf52840/     手柄本体应用（aircfg.c = 2.4G 配置隧道 pad 侧）
usb-rx/              2.4G 接收器应用（tunnel.c = 配置隧道接收器侧；BRIDGE_STAGE=full
                     时编译 common 的 air/match/match_usb）
wipe/                恢复出厂固件（清 0xe8000–0xec000 设置区后自动重启进 UF2）
web-configurator/    WebHID + Web Bluetooth 网页配置台（无构建步骤，Pages 直接发布）
tests/ + scripts/    host 测试与固件校验（CI 的 protocol 作业）
```

两个应用用同一个 `boards/nologo/nologo_promicro` 板级定义编译（`-DBOARD_ROOT` 指向仓库根）。板级定义不含 gpio-map，18 个按键引脚硬编码在 `hitbox-nrf52840/src/board.c` 的 `pins[]`（P0.06/P0.08/P0.17/P0.20/P0.22/P0.24/P1.00/P0.11/P1.04/P1.06/P0.09/P0.10/P1.11/P1.13/P1.15/P0.02/P0.29/P0.31，与 NOLOGO 模块一致）。

## 2. 构建

### CI（推荐）

`.github/workflows/build.yml`：
- `protocol`：`scripts/test.sh`（host 测试：协议向量、引擎、SOCD/宏、NVS 迁移、BLE 报告映射、接收器 xinput/多槽/ESB 会话）+ Playwright 网页编辑器测试
- `firmware`：NCS 工具链容器，`west init -l bridge && west update --narrow` 后分别构建三个应用（pad、receiver、wipe）；pad/wipe 用 `check_uf2.py`、接收器用 `check_receiver_uf2.py` 校验 UF2 与 zephyr.bin 一致且落在 0x26000–0xe8000
- `release`：tag `v*` 时发布三个 .uf2 + SHA256SUMS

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
# 恢复出厂（格式化）
west build --no-sysbuild -b nologo_promicro/nrf52840 -d build-wipe wipe -- -DBOARD_ROOT="$PWD"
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

- NCS 自带 HIDS 服务（`bluetooth/services/hids.h`），`BT_HIDS_DEF(hids_obj, BLE_REPORT_SIZE)`——NCS 2.9.2 的变参形式，参数为各输入报告长度（0 输出报告）
- 9 字节输入报告，84 字节 Game Pad 描述符（见 `ble_map.c` 顶部注释）；`ble_map_encode()` 为纯函数，host 可测
- 广播名 `HitBox-BT`（prj.conf `CONFIG_BT_DEVICE_NAME`），无限期可连接广播，断开后自动续播；GATT 服务注册在 `services_up` 一次性块内跨启停保留
- 连接后请求 7.5–10 ms 连接参数并 `bt_conn_set_security(L2)` 触发 Just Works 配对；CCC 加密（`CONFIG_BT_HIDS_DEFAULT_PERM_RW_ENCRYPT`），绑定存 `bt_settings` 分区
- 发送策略：状态变化才通知；发送中直接返回（连接事件完成后按最新状态续发）；失败置 dirty 重试
- 修改 `ble_report_map` 后，已配对的 Windows 设备需删除重配（HID 描述符缓存）
- **BLE 配置模式**（本仓库新增）：AUX+Start+LS 2 秒（`ENTER_CFG` 手势，仅 BLE 传输）→ `ble_config_enter()` 切换广告（名 `HitBox-CFG` + 仅 0xFFA0 UUID）。自定义 GATT 服务 0xFFA0（0xFFA1 = 64B HX 配置读写、0xFFA2 = live notify，开放权限不配对）注册在 `bt_ready` 的 `services_up` 一次性块内，跨 `bt_disable`/`bt_enable` 存活。断开或 60s 无连接退出；配置模式下主循环禁用 5 分钟休眠（GATT 请求在 `ble_step` 里处理，`idle_wait()` 会阻塞它）。`CONFIG_BT_GATT_UUID16_POOL_SIZE=44`、`CHRC_POOL_SIZE=24` 为 0xFFA0/0xFFA1/0xFFA2 三个 UUID16 + 两特性预留；配置连接不配对，Windows 重配对仅涉及 HIDS 描述符变更

## 4.5 无线配置通道（v1.2）

- 空中：`GP_CFG_REQ/DATA/ACK/LIVE` 四帧（protocol.h 0x18–0x1B），64B HX 消息 6 块分装，SOF/EOF 由 ctrl 自证；分块/重组共用 `common/airchunk.h`（header-only，host 可测）
- 本体：`aircfg.c` 在 `uplink_step` 之前用过滤式 receive 回调截获配置帧（radio.c `radio_receive`），重组后走同一个 `config_command()` 事务；块重发 100ms/放弃 2s，GP_LIVE 60ms（配置分块期间暂停）
- 接收器：`tunnel.c` 单事务状态机——HX op 1–9 经 `match_usb_config_request` 钩子进入（match_usb_service 对 1–9 **延迟回复**，不立即写 last_feature），ACK Payload 发块、`GP_CFG_DATA` 重组后 `match_usb_reply()`；未收到回包块时每 100ms 整轮重发请求（丢块恢复，host 测试见 `tests/tunnel_test.c`），1500ms 超时发布 r[6]=4；`match_usb_live()` 把 GP_LIVE 镜像为 'H','L' 输入报告（EP 0x85，与 'R','S' 交替）
- 网页：`HxLink` 基类共享事务引擎；role 2（接收器）与 role 1 一样打开工作区；`BleLink` 走 Web Bluetooth

## 5. NVS 布局（本体）

```
0xe8000–0xea000  hitbox_nvs     配置（记录 3：struct configuration v5）与配对网络（记录 2）/检查点（记录 4）
0xea000–0xec000  bt_settings    蓝牙绑定（zephyr,settings-partition）
0xec000 起       原厂保留区（勿动）
```

接收器同样在 0xe8000 起有一个 16 KiB 的 `hitbox_nvs`（配对网络记录 2）。**刷固件不清 NVS**——UF2 只写 0x26000 起的应用区。`wipe/` 恢复出厂固件抹掉整个 0xe8000–0xec000（本体两个 8 KiB 分区 + 接收器一个 16 KiB 分区都在此范围内，一个镜像双端通用），随后 GPREGRET=0x57 重启进 UF2 盘符。

配置结构 `struct configuration` 尾部追加 `transport` 字段升级到 **v4**，追加 `oled`（layout/flags/height）+ `canvas[1024]` 升级到 **v5**（`offsetof(canvas)==418` 静态断言），追加 `key_pos[18][2]`（GP2040 布局按键网格位置，默认=出厂网格）升级到 **v6**（`offsetof(key_pos)==1442`）；`store.c` 的迁移梯子：v1（87 字节记录 1）→ v2 → v3 → v4 → v5 → v6（前缀读 + 补默认值），全部有 host 测试覆盖。新增字段必须追加到结构体**末尾**并保持 `offsetof(fx)==87` 静态断言不变——**settings 长在 effects 中间，禁止在 settings 里加字段**（会破坏旧记录字节对齐），配置级新字段一律走尾部追加。

## 6. 测试

`scripts/test.sh`（CI protocol 作业）：
- `protocol_test` 线格式向量（含四个配置帧）；`aircfg_test` 配置分块/重组；`engine_test` SOCD/映射；`effects_test` 连发宏；`store_test` NVS 迁移；`controls_test` 组合键手势（含 SWITCH_MODE/ENTER_CFG）；`ble_map_test` 蓝牙报告向量；`single/full/console` 会话链路；`survey_test` 信道勘测；`oled_golden | oled_parity` OLED 渲染黄金向量（固件 vs 网页逐像素）；`web_test.mjs`（接收器隧道语义 + BLE link/live 重组 + canvas 分页往返）+ `editor_browser.py`（含接收器角色全流程与 OLED 编辑器绘制/回读）网页配置台
- 接收器：`xinput_test` 玩家灯解析；`multislot_test` 多槽 hub；`esb_test` ESB 会话（发射端复用 `common/transmitter.c`，与 radio-tx 版本一致）；`tunnel_test` 配置隧道丢块重传

本地跑：`scripts/test.sh`（需要 cc + node）；网页编辑器测试需 Playwright。

## 7. 扩展方向

- **OLED 屏（已可用，v1.3.0 起支持自定义图案）**：模块实物引出 P1.01/P1.02/P1.07；`app.overlay` 的 i2c0 默认就是 P1.02/P1.07，接 SSD1306 零固件改动，网页配置台把 accessory 设为 SSD1306 即可。`display.c` 的 `oled_frame()` 是数据驱动渲染：用户 canvas 位图（configuration.canvas[1024]）铺底 + 布局预设（GP2040/极简/状态/纯自定义）× 元素开关（flags 反置位）× 面板高度 64/32（accessories.c 按高度重初始化 mux）；`web-configurator/oled.mjs` 是逐像素 JS 镜像，CI 用 `tests/oled_golden.c | tests/oled_parity.mjs` 黄金向量保证两端一致。P1.01 可作屏 RST；RGB 仍需改版
- **无线改键/验键（已完成）**：2.4G 经接收器隧道、蓝牙经配置模式，见 §4.5 与 PROTOCOL_SPEC v1.2
- **网页改蓝牙设置**：`config.c` 的 CMD_READ 扩展能力字节与 `web-configurator/model.mjs` 同步扩展，可加 transport/广播名编辑（配置通道已通，只差字段）。**能力字节规则：r[31] 永不递增**（旧网页严格相等 `r[31]===12`，递增会把新固件误判为旧版），新能力占用新字节——r[32]=赛事、r[36]=OLED canvas，下一个从 r[40] 起
- **蓝牙省电**：休眠后降为慢速广播（`BT_GAP_ADV_SLOW_INT`）
- **hat+摇杆双输出**：蓝牙报告映射里 hat 与轴并存时同时输出
