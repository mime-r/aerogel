/*
 * apx.c -- loader for /.rechord/aerogel.apx (see apx.h). Lives in the main
 * image; everything it loads lives in the FW_EXT RAM window.
 */
#include <string.h>

#include "apx.h"
#include "drivers/display.h"
#include "drivers/panel_io.h"
#include "services/fs.h"
#include "services/log.h"
#include "player/ovl_abi.h"

extern uint8_t _apx_start[], _apx_load_end[], _apx_bss_end[];

/* CRC of this build's aerogel.apx body: ap30/tools/build.sh patches the
 * value into aerogel_ap30.bin after the link. */
__attribute__((used)) const volatile uint32_t apx_expect_crc = 0u;

unsigned char g_apx_ok;

int apx_image_load(const char *path, uint8_t *base, uint32_t want,
                   uint32_t magic, uint32_t crc)
{
    const apx_hdr_t *h = (const apx_hdr_t *)base;
    fs_file_t *f = fs_open_read(path);
    long got;

    if (f == 0) {
        log_printf("apx: missing %s", path);
        return -1;
    }
    got = fs_read(f, base, (long)want);
    fs_close(f);
    if (got != (long)want || h->magic != magic ||
        h->load_end != (uint32_t)base + want || h->crc != crc ||
        ovl_crc32(base + sizeof *h, want - (uint32_t)sizeof *h) != crc) {
        log_printf("apx: wrong %s (%ld of %lu bytes)", path, got,
                   (unsigned long)want);
        return -2;
    }
    return 0;
}

int apx_load(void)
{
    uint32_t want = (uint32_t)(_apx_load_end - _apx_start);
    int r;

    if (g_apx_ok)
        return 0;
    r = apx_image_load(APX_PATH, (uint8_t *)APX_BASE, want, APX_MAGIC,
                       apx_expect_crc);
    if (r != 0)
        return r;
    if (((const apx_hdr_t *)APX_BASE)->bss_end != (uint32_t)_apx_bss_end)
        return -2;
    memset(_apx_load_end, 0, (size_t)(_apx_bss_end - _apx_load_end));
    g_apx_ok = 1;
    log_printf("apx: loaded %lu bytes", (unsigned long)want);
    return 0;
}

void apx_missing(void)
{
    display_clear(0x0000u);
    display_draw_text(16, 80, "Aerogel files missing", 0xFFFFu, 0x0000u);
    display_draw_text(16, 104, "Run the installer to", 0x8410u, 0x0000u);
    display_draw_text(16, 124, "copy them again", 0x8410u, 0x0000u);
    display_flush_rows(0, DISPLAY_H - 1);
    while (keys_power() || keys_adc() < 950)
        panel_io_delay_ms(5);
    while (!keys_power() && keys_adc() >= 950)
        panel_io_delay_ms(5);
    while (keys_power() || keys_adc() < 950)
        panel_io_delay_ms(5);
}
