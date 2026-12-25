/* SPDX-License-Identifier: MIT */
#include "ble.h"
#include "ble_map.h"
#include "board.h"

#include <zephyr/kernel.h>
#include <zephyr/settings/settings.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/hci_types.h>
#include <zephyr/bluetooth/uuid.h>
#include <bluetooth/services/hids.h>

#define DEVICE_NAME     CONFIG_BT_DEVICE_NAME
#define DEVICE_NAME_LEN (sizeof(DEVICE_NAME) - 1)
enum { INPUT_REP_IDX = 0 };

BT_HIDS_DEF(hids_obj, BLE_REPORT_SIZE);

static struct bt_conn *conn;
static bool booted, services_up, subscribed, sending, dirty;
static uint8_t last_report[BLE_REPORT_SIZE];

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

/* Indefinite connectable advertising: stays discoverable while in BLE mode
   and resumes by itself after a disconnect, so no re-start bookkeeping. */
static int advertising_start(void)
{
    const struct bt_le_adv_param *param = BT_LE_ADV_PARAM(
        BT_LE_ADV_OPT_CONNECTABLE, BT_GAP_ADV_FAST_INT_MIN_2,
        BT_GAP_ADV_FAST_INT_MAX_2, NULL);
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
}

bool ble_connected(void) { return conn && subscribed; }

static void sent_cb(struct bt_conn *c, void *user_data)
{
    ARG_UNUSED(c); ARG_UNUSED(user_data);
    sending = false;
}

void ble_step(const struct gp_input *pad)
{
    uint8_t report[BLE_REPORT_SIZE];
    if (!booted || !ble_connected() || sending) return;
    ble_map_encode(report, pad);
    if (!dirty && !memcmp(report, last_report, BLE_REPORT_SIZE)) return;
    memcpy(last_report, report, BLE_REPORT_SIZE);
    dirty = false;
    if (bt_hids_inp_rep_send(&hids_obj, conn, INPUT_REP_IDX, report,
                             BLE_REPORT_SIZE, sent_cb) != 0)
        dirty = true; /* resend next tick */
    else
        sending = true;
}
