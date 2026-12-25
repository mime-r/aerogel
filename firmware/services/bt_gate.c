/*
 * bt_gate.c -- AP30: the public Bluetooth API in the flashed image.
 *
 * The policy, the store, the UART driver and the Bluetooth screen run from
 * aerogel.apx (services/bt_apx.h). Until that file is loaded from the card
 * every call here behaves like Bluetooth switched off; the first service pass
 * after apx_ok() runs the real init (restores the on/off choice and the saved
 * devices), so a player that boots before the card is mounted catches up.
 *
 * The route flags live here (not in the extension) because the DAC GPIO
 * override (drivers/rknano_i2s.c) and the jack poll read them at any time.
 */
#include <stdint.h>

#include "bt_link.h"
#include "../startup/apx.h"

uint8_t g_bt_routed;
unsigned long g_bt_routed_ms;
static uint8_t s_up;

#define BT_ROUTE_SETTLE_MS 500ul

unsigned long log_now_ms(void);

void btx_link_init(unsigned long now);
void btx_link_service(unsigned long now);
int  btx_link_enabled(void);
void btx_link_set_enabled(int on, unsigned long now);
extern bt_proto_t btx_s_bt;      /* bt_link.c, in aerogel.apx bss */
void btx_link_screen_opened(unsigned long now);
void btx_link_screen_closed(unsigned long now);
void btx_link_set_display(int on, unsigned long now);
void btx_link_scan(unsigned long now);
void btx_link_stop_scan(unsigned long now);
void btx_link_connect(int device, unsigned long now);
void btx_link_disconnect(unsigned long now);
void btx_link_forget(int device, unsigned long now);
void btx_link_power_off(void);
const char *btx_link_status_text(void);

static int up(unsigned long now)
{
    if (!s_up && apx_ok()) {
        s_up = 1;
        btx_link_init(now);
    }
    return s_up;
}

void bt_link_init(unsigned long now)          { (void)up(now); }
void bt_link_service(unsigned long now)       { if (up(now)) btx_link_service(now); }
int  bt_link_enabled(void)                    { return s_up && btx_link_enabled(); }
void bt_link_set_enabled(int on, unsigned long now)
{
    if (up(now))
        btx_link_set_enabled(on, now);
}
/* Only dereference after bt_link_enabled(): before the extension is loaded
 * this points at memory the card has not filled yet. */
const bt_proto_t *bt_link_state(void)         { return &btx_s_bt; }
void bt_link_screen_opened(unsigned long now) { if (up(now)) btx_link_screen_opened(now); }
void bt_link_screen_closed(unsigned long now) { if (s_up) btx_link_screen_closed(now); }
void bt_link_set_display(int on, unsigned long now)
{
    if (s_up)
        btx_link_set_display(on, now);
}
void bt_link_scan(unsigned long now)          { if (s_up) btx_link_scan(now); }
void bt_link_stop_scan(unsigned long now)     { if (s_up) btx_link_stop_scan(now); }
void bt_link_connect(int device, unsigned long now)
{
    if (s_up)
        btx_link_connect(device, now);
}
void bt_link_disconnect(unsigned long now)    { if (s_up) btx_link_disconnect(now); }
void bt_link_forget(int device, unsigned long now)
{
    if (s_up)
        btx_link_forget(device, now);
}
void bt_link_power_off(void)                  { if (s_up) btx_link_power_off(); }

const char *bt_link_status_text(void)
{
    if (!apx_ok())
        return "Needs Aerogel files";
    if (!s_up)
        return "Off";
    return btx_link_status_text();
}

int bt_hw_routed(void)
{
    return g_bt_routed;
}

int bt_hw_settling(void)
{
    return g_bt_routed_ms != 0 &&
           log_now_ms() - g_bt_routed_ms < BT_ROUTE_SETTLE_MS;
}
