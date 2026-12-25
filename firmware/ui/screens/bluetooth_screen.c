/*
 * bluetooth_screen.c — Bluetooth on/off, devices and pairing.
 *
 * Rows: the on/off switch, "Search for devices" (with a countdown while it
 * runs; SELECT stops it), the saved devices (most recent first) and then the
 * devices found nearby in this search. SELECT toggles / connects /
 * disconnects; holding SELECT on a device forgets it. A device that has not
 * reported a name is listed by its address, so a car head unit that answers
 * before its name is known can still be picked.
 *
 * A hint under the list says what to do next (a car only shows up while its
 * own "add device" / pairing screen is open; a first pairing may need to be
 * accepted on the car).
 *
 * The policy (services/bt_link.c) owns every decision; this screen only maps
 * keys to actions and draws the live state. On the AP30 this file runs from
 * aerogel.apx (services/bt_apx.h).
 */
#include <stdio.h>
#include <string.h>

#define BT_APX_IMPL 1
#include "screens.h"
#include "../theme.h"
#include "internal/hal.h"

#include "../../services/bt_link.h"
#define ROW_SWITCH 0
#define ROW_SEARCH 1
#define ROW_FIRST_DEVICE 2

static menu_view_t s_view;

/* Device rows: saved devices first, then the others heard in this search or
 * involved in the current link. Returns the count; order[] gets indices. */
static int device_rows(const bt_proto_t *bt, int8_t *order)
{
    int i, n = 0;

    for (i = 0; i < bt->count; i++)
        if (bt_proto_is_saved(bt, i))
            order[n++] = (int8_t)i;
    for (i = 0; i < bt->count; i++) {
        if (bt_proto_is_saved(bt, i))
            continue;
        if (((bt->found_mask >> i) & 1u) || i == bt->connected ||
            i == bt->target)
            order[n++] = (int8_t)i;
    }
    return n;
}

static int row_count(void)
{
    int8_t order[BT_DEV_MAX];

    if (!bt_link_enabled())
        return 1;
    return ROW_FIRST_DEVICE + device_rows(bt_link_state(), order);
}

/* Device index behind a row, or -1 for the switch/search rows. */
static int row_device(int row)
{
    int8_t order[BT_DEV_MAX];
    int n;

    if (row < ROW_FIRST_DEVICE || !bt_link_enabled())
        return -1;
    n = device_rows(bt_link_state(), order);
    return row - ROW_FIRST_DEVICE < n ? order[row - ROW_FIRST_DEVICE] : -1;
}

static const char *device_value(const bt_proto_t *bt, int i)
{
    if (bt->state == BT_STATE_CONNECTED && bt->connected == i)
        return bt->streaming ? "Playing" : "Connected";
    if (bt->state == BT_STATE_CONNECTING && bt->target == i)
        return "Connecting...";
    if ((bt->found_mask >> i) & 1u)
        return bt_proto_is_saved(bt, i) ? "Nearby" : "New";
    return bt_proto_is_saved(bt, i) ? "Saved" : NULL;
}

static const char *row_value(int row, char *scratch, unsigned cap)
{
    const bt_proto_t *bt = bt_link_state();
    int dev;

    if (row == ROW_SWITCH)
        return bt_link_enabled() ? "On" : "Off";
    if (row == ROW_SEARCH) {
        int left = bt_proto_scan_left(bt, log_now_ms());

        if (bt->state != BT_STATE_SCANNING)
            return NULL;
        snprintf(scratch, cap, "%ds", left);
        return scratch;
    }
    dev = row_device(row);
    return dev >= 0 ? device_value(bt, dev) : NULL;
}

static const char *row_label(int row, char *scratch, unsigned cap)
{
    const bt_proto_t *bt = bt_link_state();
    const bt_device_t *d;

    if (row == ROW_SWITCH)
        return "Bluetooth";
    if (row == ROW_SEARCH)
        return bt->state == BT_STATE_SCANNING ? "Searching (A: stop)"
                                              : "Search for devices";
    d = bt_proto_device(bt, row_device(row));
    if (d == 0)
        return "?";
    if (d->name[0] != '\0')
        return d->name;
    snprintf(scratch, cap, "Unnamed %02X:%02X:%02X:%02X", d->addr[2],
             d->addr[3], d->addr[4], d->addr[5]);
    return scratch;
}

/* One line under the list: what the user should do next. */
static const char *hint(void)
{
    const bt_proto_t *bt = bt_link_state();
    int dev;

    if (!bt_link_enabled())
        return "Turn Bluetooth on to connect";
    switch (bt->state) {
    case BT_STATE_STARTING:
        return "Starting the Bluetooth module...";
    case BT_STATE_NO_REPLY:
        return "Module did not answer: turn off and on";
    case BT_STATE_SCANNING:
        return "Car: open Bluetooth > Add device on it";
    case BT_STATE_CONNECTING:
        if (bt->target >= 0 && !bt_proto_is_saved(bt, bt->target))
            return "Accept the pairing on the device";
        return "Connecting... (car: Bluetooth on?)";
    case BT_STATE_CONNECTED:
        return "Hold A on a device to forget it";
    default:
        break;
    }
    dev = row_device(s_view.cursor);
    if (dev >= 0)
        return "A: connect   Hold A: forget";
    return "Not listed? Put it in pairing mode";
}

static void bt_on_enter(void)
{
    menu_view_init(&s_view);
    bt_link_screen_opened(log_now_ms());
}

static void bt_on_exit(void)
{
    bt_link_screen_closed(log_now_ms());
}

/* Title-bar status: only what the rows do not already say (the switch row
 * shows On/Off, so "Off"/"Not connected" would just repeat it). */
static const char *title_status(void)
{
    const bt_proto_t *bt = bt_link_state();

    if (!bt_link_enabled())
        return NULL;
    switch (bt->state) {
    case BT_STATE_STARTING:
    case BT_STATE_NO_REPLY:
    case BT_STATE_CONNECTING:
    case BT_STATE_CONNECTED:
        return bt_link_status_text();
    default:
        return NULL;
    }
}

static void bt_draw(void)
{
    const char *status = title_status();
    const char *tip;
    int n = row_count();
    int page = menu_page_size();
    int row;

    display_clear(THEME_COLOR_BG);
    display_fill_rect(0, 0, DISPLAY_W - 1, THEME_TITLE_H - 1,
                      THEME_COLOR_TITLE_BG);
    display_draw_text(THEME_TITLE_X("Bluetooth"),
                      THEME_TITLE_TEXT_Y + THEME_TEXT_YOFF,
                      "Bluetooth", THEME_COLOR_ACCENT, THEME_COLOR_TITLE_BG);
    display_fill_rect(0, THEME_TITLE_H - 1, DISPLAY_W - 1, THEME_TITLE_H - 1,
                      THEME_COLOR_FG);
    if (status != 0 && status[0] != '\0') {
        int tx = DISPLAY_W - THEME_TITLE_INSET -
                 THEME_TEXT_W((int)strlen(status));

        if (tx > THEME_PAD + THEME_TEXT_W(10))
            display_draw_text(tx, THEME_TITLE_TEXT_Y + THEME_TEXT_YOFF,
                              status, THEME_COLOR_DIM, THEME_COLOR_TITLE_BG);
    }

    /* Keep the last line for the hint. */
    if (page > 1)
        page--;
    for (row = 0; row < page; row++) {
        int idx = s_view.top + row;
        char label[32], value[8];
        int y = THEME_MENU_TOP + row * THEME_ITEM_H;

        if (idx >= n)
            break;
        menu_draw_item(y, row_label(idx, label, sizeof label),
                       row_value(idx, value, sizeof value),
                       idx == s_view.cursor);
    }

    tip = hint();
    if (tip != 0)
        display_draw_text(THEME_PAD, THEME_MENU_TOP + page * THEME_ITEM_H +
                                     THEME_TEXT_YOFF,
                          tip, THEME_COLOR_DIM, THEME_COLOR_BG);
}

static int list_page(void)
{
    int page = menu_page_size();

    return page > 1 ? page - 1 : page;
}

static void bt_select(void)
{
    unsigned long now = log_now_ms();
    const bt_proto_t *bt = bt_link_state();
    int row = s_view.cursor;
    int dev = row_device(row);

    if (row == ROW_SWITCH) {
        bt_link_set_enabled(!bt_link_enabled(), now);
        menu_view_init(&s_view);
    } else if (row == ROW_SEARCH) {
        if (bt->state == BT_STATE_SCANNING)
            bt_link_stop_scan(now);
        else
            bt_link_scan(now);
    } else if (dev >= 0) {
        if (bt->state == BT_STATE_CONNECTED && bt->connected == dev)
            bt_link_disconnect(now);
        else if (bt->state == BT_STATE_CONNECTING && bt->target == dev)
            bt_link_disconnect(now);          /* cancel this attempt */
        else
            bt_link_connect(dev, now);
    }
    ui_invalidate_all();
}

static void bt_handle_event(const input_event_t *ev)
{
    unsigned long now = log_now_ms();
    int n = row_count();

    if (ev->kind == INPUT_LONG) {
        /* Hold on a device: forget it. */
        int dev = row_device(s_view.cursor);

        if (ev->type == KEY_SELECT && dev >= 0) {
            bt_link_forget(dev, now);
            menu_view_move(&s_view, 0, row_count(), list_page());
            ui_invalidate_all();
        }
        return;
    }
    if (ev->kind == INPUT_RELEASE)
        return;

    switch (ev->type) {
    case KEY_UP:
        menu_view_move(&s_view, -1, n, list_page());
        ui_invalidate_all();
        break;
    case KEY_DOWN:
        menu_view_move(&s_view, +1, n, list_page());
        ui_invalidate_all();
        break;
    case KEY_SELECT:
        bt_select();
        break;
    case KEY_BACK:
        ui_pop_screen();
        break;
    default:
        break;
    }
}

const ui_screen_t bluetooth_screen = {
    "bluetooth",
    bt_on_enter,
    bt_on_exit,
    bt_draw,
    bt_handle_event,
};
