/* SPDX-License-Identifier: MIT */
#include "ble.h"
#include "airchunk.h"
#include "ble_map.h"
#include "board.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/settings/settings.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/hci_types.h>
#include <zephyr/bluetooth/uuid.h>
#include <bluetooth/services/hids.h>

#define DEVICE_NAME     CONFIG_BT_DEVICE_NAME
#define DEVICE_NAME_LEN (sizeof(DEVICE_NAME) - 1)
#define CFG_NAME "HitBox-CFG"
enum { INPUT_REP_IDX = 0, LIVE_MS = 60, CFG_IDLE_MS = 60000 };

BT_HIDS_DEF(hids_obj, BLE_REPORT_SIZE);

static struct bt_conn *conn;
static bool booted, services_up, subscribed, sending, dirty;
static uint8_t last_report[BLE_REPORT_SIZE];

/* BLE config mode (chord AUX+Start+LS, BLE transport only). The pad advertises
   only the config service, so Windows never auto-connects it as a gamepad; the
   web connects via Web Bluetooth, exchanges 64-byte HX config messages on
   0xffa1 and receives the live key report on 0xffa2. Open permissions: config
   connections never pair, so the gamepad bond stays untouched. */
static bool config_mode, live_ccc, config_exit_requested;
static struct editor cfg_edit;
static uint8_t cfg_req[CFG_MSG], cfg_reply[CFG_MSG];
static atomic_t cfg_req_pending;
static struct k_spinlock cfg_lock;
static uint32_t cfg_entered, last_live;

static const struct bt_data ad[] = {
    BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
    BT_DATA_BYTES(BT_DATA_UUID16_ALL, BT_UUID_16_ENCODE(BT_UUID_HIDS_VAL)),
    BT_DATA_BYTES(BT_DATA_GAP_APPEARANCE,
                  (CONFIG_BT_DEVICE_APPEARANCE >> 0) & 0xff,
                  (CONFIG_BT_DEVICE_APPEARANCE >> 8) & 0xff),
};
static const struct bt_data sd[] = {
    BT_DATA(BT_DATA_NAME_COMPLETE, DEVICE_NAME, DEVICE_NAME_LEN),
};
static const struct bt_data ad_cfg[] = {
    BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
    BT_DATA_BYTES(BT_DATA_UUID16_ALL, BT_UUID_16_ENCODE(0xffa0)),
    /* Name in the AD itself so passive scanners match it too. */
    BT_DATA(BT_DATA_NAME_COMPLETE, CFG_NAME, sizeof(CFG_NAME) - 1),
};

static ssize_t cfg_read(struct bt_conn *c, const struct bt_gatt_attr *attr,
                        void *buf, uint16_t len, uint16_t offset)
{
    k_spinlock_key_t key = k_spin_lock(&cfg_lock);
    ssize_t rc = bt_gatt_attr_read(c, attr, buf, len, offset, cfg_reply, CFG_MSG);
    k_spin_unlock(&cfg_lock, key);
    return rc;
}
/* Long writes arrive as Prepare segments and one Execute with the assembled
   buffer; a plain Write (MTU permitting) carries all 64 bytes at once. */
static ssize_t cfg_write(struct bt_conn *c, const struct bt_gatt_attr *attr,
                         const void *buf, uint16_t len, uint16_t offset,
                         uint8_t flags)
{
    ARG_UNUSED(c); ARG_UNUSED(attr);
    if (flags & BT_GATT_WRITE_FLAG_PREPARE)
        return offset + len > CFG_MSG ? BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET)
                                      : len;
    if (flags & BT_GATT_WRITE_FLAG_EXECUTE) {
        if (len != CFG_MSG || offset != 0)
            return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
    } else if (len != CFG_MSG || offset != 0)
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
    memcpy(cfg_req, buf, CFG_MSG);
    atomic_set(&cfg_req_pending, 1);
    wake_input();
    return flags & BT_GATT_WRITE_FLAG_EXECUTE ? 0 : len;
}
static void live_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
    ARG_UNUSED(attr);
    live_ccc = value == BT_GATT_CCC_NOTIFY;
}
static struct bt_gatt_attr cfg_attrs[] = {
    BT_GATT_PRIMARY_SERVICE(BT_UUID_DECLARE_16(0xffa0)),
    BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_16(0xffa1),
        BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
        BT_GATT_PERM_READ | BT_GATT_PERM_WRITE, cfg_read, cfg_write, NULL),
    BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_16(0xffa2),
        BT_GATT_CHRC_NOTIFY, BT_GATT_PERM_NONE, NULL, NULL, NULL),
    /* NCS 2.9.2 形式：BT_GATT_CCC(回调, 权限)，CCC 存储由栈托管 */
    BT_GATT_CCC(live_ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
};
static struct bt_gatt_service cfg_svc = BT_GATT_SERVICE(cfg_attrs);

/* Indefinite connectable advertising: stays discoverable while in BLE mode
   and resumes by itself after a disconnect, so no re-start bookkeeping. */
static int advertising_start(void)
{
    const struct bt_le_adv_param *param = BT_LE_ADV_PARAM(
        BT_LE_ADV_OPT_CONNECTABLE, BT_GAP_ADV_FAST_INT_MIN_2,
        BT_GAP_ADV_FAST_INT_MAX_2, NULL);
    if (config_mode)
        return bt_le_adv_start(param, ad_cfg, ARRAY_SIZE(ad_cfg), NULL, 0);
    return bt_le_adv_start(param, ad, ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));
}

static void notify_handler(enum bt_hids_notify_evt evt)
{
    subscribed = evt == BT_HIDS_CCCD_EVT_NOTIFY_ENABLED;
    dirty = subscribed; /* push the current state as soon as possible */
}

static int hids_init(void)
{
    static struct bt_hids_init_param init;
    init = (struct bt_hids_init_param){0};
    init.rep_map.data = ble_report_map;
    init.rep_map.size = ble_report_map_size;
    init.info.bcd_hid = 0x0111;
    init.info.b_country_code = 0;
    init.info.flags = BT_HIDS_NORMALLY_CONNECTABLE;
    struct bt_hids_inp_rep *inp = &init.inp_rep_group_init.reports[INPUT_REP_IDX];
    inp->size = BLE_REPORT_SIZE;
    inp->id = 0;
    inp->handler = notify_handler;
    init.inp_rep_group_init.cnt++;
    return bt_hids_init(&hids_obj, &init);
}

static void bt_ready(int err)
{
    if (err) return;
    if (!services_up) {
        /* GATT 服务与设置只需注册一次；bt_disable/bt_enable 循环后
           直接恢复广播即可（服务注册在 bt_dev 中跨启停保留）。 */
        if (hids_init()) return;
        if (bt_gatt_service_register(&cfg_svc)) return;
        settings_load();
        services_up = true;
    }
    advertising_start();
}

static void connected(struct bt_conn *c, uint8_t err)
{
    if (err || conn) return;
    conn = bt_conn_ref(c);
    subscribed = sending = dirty = false;
    if (config_mode) {
        /* Config connections: no HIDS, no link tuning, no pairing. */
        live_ccc = false;
        wake_input();
        return;
    }
    bt_hids_connected(&hids_obj, c);
    /* Gamepad-style link: 7.5-10 ms interval, no slave latency. */
    bt_conn_le_param_update(c, BT_LE_CONN_PARAM(6, 8, 0, 500));
    /* Encrypted CCC: Windows subscribes after Just Works pairing. */
    bt_conn_set_security(c, BT_SECURITY_L2);
    wake_input();
}

static void disconnected(struct bt_conn *c, uint8_t reason)
{
    ARG_UNUSED(reason);
    if (conn != c) return;
    bt_hids_disconnected(&hids_obj, c);
    bt_conn_unref(conn);
    conn = NULL;
    subscribed = sending = false;
    if (config_mode)
        config_exit_requested = true; /* back to gamepad advertising */
    wake_input();
}

static void security_changed(struct bt_conn *c, bt_security_t level,
                             enum bt_security_err err)
{
    ARG_UNUSED(c); ARG_UNUSED(level); ARG_UNUSED(err);
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
    .connected = connected,
    .disconnected = disconnected,
    .security_changed = security_changed,
};

int ble_open(void)
{
    if (booted) { /* 栈已启用：只需恢复广播 */
        int rc = advertising_start();
        return rc == -EALREADY ? 0 : rc;
    }
    booted = true;
    int rc = bt_enable(bt_ready);
    if (rc) booted = false;
    return rc;
}

void ble_close(void)
{
    bt_le_adv_stop();
    if (booted) {
        booted = false;
        /* bt_disable 同步清理连接（会回调 disconnected）并关闭 HCI 驱动；
           BT_UNINIT_MPSL_ON_DISABLE 使 MPSL 释放外设，把 RADIO 交还 ESB。 */
        bt_disable();
    }
    conn = NULL;
    subscribed = sending = dirty = false;
    config_mode = false; /* transport switch leaves config mode behind */
    config_exit_requested = false;
    live_ccc = false;
}

bool ble_connected(void) { return conn && subscribed; }

bool ble_config_enter(void)
{
    if (!booted || config_mode)
        return false;
    config_mode = true;
    live_ccc = false;
    config_exit_requested = false;
    atomic_clear(&cfg_req_pending);
    cfg_edit = (struct editor){0};
    cfg_entered = k_uptime_get_32();
    if (conn)
        bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
    bt_le_adv_stop();
    advertising_start();
    return true;
}

bool ble_config_active(void) { return config_mode; }

static void config_exit(void)
{
    config_mode = false;
    live_ccc = false;
    config_exit_requested = false;
    atomic_clear(&cfg_req_pending);
    bt_le_adv_stop();
    advertising_start();
}

static void sent_cb(struct bt_conn *c, void *user_data)
{
    ARG_UNUSED(c); ARG_UNUSED(user_data);
    sending = false;
}

bool ble_step(const struct gp_input *pad, const struct engine *keys,
              const struct battery *bat, struct configuration *cfg, uint32_t ms)
{
    if (!booted)
        return;
    if (config_mode) {
        bool changed = false;
        if (config_exit_requested) {
            config_exit();
            return;
        }
        if (!conn && ms - cfg_entered >= CFG_IDLE_MS) {
            config_exit();
            return;
        }
        if (atomic_get(&cfg_req_pending)) {
            atomic_clear(&cfg_req_pending);
            uint8_t reply[CFG_MSG];
            config_command(&cfg_edit, cfg, cfg_req, reply, store_save);
            k_spinlock_key_t key = k_spin_lock(&cfg_lock);
            memcpy(cfg_reply, reply, CFG_MSG);
            k_spin_unlock(&cfg_lock, key);
            changed = cfg_req[3] == CMD_COMMIT && reply[6] == 0;
        }
        if (live_ccc && conn && ms - last_live >= LIVE_MS) {
            /* The wired 40-byte live report minus the XInput stretch, split
               across two 20-byte notifications (23-byte ATT MTU). */
            uint8_t content[38] = {'H', 'L', 1};
            content[3] = cfg->active;
            sys_put_le32(keys->raw, content + 4);
            sys_put_le32(keys->stable, content + 8);
            sys_put_le16(bat->mv, content + 12);
            content[14] = bat->source;
            sys_put_le16(bat->pin_mv, content + 15);
            content[17] = cfg->locked;
            uint8_t part[2][20];
            part[0][0] = 0;
            memcpy(part[0] + 1, content, 19);
            part[1][0] = 1;
            memcpy(part[1] + 1, content + 19, 19);
            if (bt_gatt_notify(conn, &cfg_attrs[2], part[0], sizeof part[0]) == 0 &&
                bt_gatt_notify(conn, &cfg_attrs[2], part[1], sizeof part[1]) == 0)
                last_live = ms;
        }
        return changed;
    }
    uint8_t report[BLE_REPORT_SIZE];
    if (!ble_connected() || sending)
        return false;
    ble_map_encode(report, pad);
    if (!dirty && !memcmp(report, last_report, BLE_REPORT_SIZE)) return false;
    memcpy(last_report, report, BLE_REPORT_SIZE);
    dirty = false;
    if (bt_hids_inp_rep_send(&hids_obj, conn, INPUT_REP_IDX, report,
                             BLE_REPORT_SIZE, sent_cb) != 0)
        dirty = true; /* resend next tick */
    else
        sending = true;
    return false;
}
