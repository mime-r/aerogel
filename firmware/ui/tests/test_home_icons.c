/*
 * test_home_icons.c -- host test for the AP30 home icon set (home_icons.h).
 * Standalone: cc -Wall -Werror -I.. -o t test_home_icons.c && ./t
 */
#include <stdio.h>
#include <string.h>

#include "screens/home_icons.h"

static int fails;
#define CHECK(e) do { if (!(e)) { fails++; printf("FAIL %d: %s\n", __LINE__, #e); } } while (0)

int main(void)
{
    static uint8_t b[HOME_ICONS_BYTES];

    memcpy(b, "AGI1", 4);
    b[4] = HOME_ICONS_COUNT;
    b[5] = HOME_ICONS_W;
    b[6] = HOME_ICONS_H;
    b[8 + 2 * 3] = 0x8C;                       /* palette[3] = 0xFE8C */
    b[8 + 2 * 3 + 1] = 0xFE;
    b[HOME_ICONS_HDR] = 0x3A;                  /* icon 0: (0,0)=3 (1,0)=10 */
    b[HOME_ICONS_BYTES - 1] = 0x05;            /* last icon, last pixel = 5 */

    CHECK(home_icons_valid(b, sizeof b));
    CHECK(!home_icons_valid(b, sizeof b - 1)); /* truncated file */
    CHECK(!home_icons_valid(b, -1));           /* read error */
    CHECK(!home_icons_valid(0, sizeof b));
    b[5] = 16;                                 /* another icon size */
    CHECK(!home_icons_valid(b, sizeof b));
    b[5] = HOME_ICONS_W;
    b[0] = 'X';                                /* not an icon file */
    CHECK(!home_icons_valid(b, sizeof b));
    b[0] = 'A';

    CHECK(home_icons_color(b, 3) == 0xFE8C);
    CHECK(home_icons_px(b, 0, 0, 0) == 3);
    CHECK(home_icons_px(b, 0, 1, 0) == 10);
    CHECK(home_icons_px(b, 0, 2, 0) == 0);
    CHECK(home_icons_px(b, HOME_ICONS_COUNT - 1, HOME_ICONS_W - 1,
                        HOME_ICONS_H - 1) == 5);
    CHECK(home_icons_px(b, HOME_ICONS_COUNT, 0, 0) == 0);   /* out of range */
    CHECK(home_icons_px(b, 0, -1, 0) == 0);
    CHECK(home_icons_px(b, 0, 0, HOME_ICONS_H) == 0);

    printf("test_home_icons: %s\n", fails ? "FAIL" : "OK");
    return fails ? 1 : 0;
}
