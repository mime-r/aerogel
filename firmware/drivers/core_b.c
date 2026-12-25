/*
 * core_b.c — start the second Cortex-M3 with our own heartbeat image.
 *
 * Sequence taken from the reference fw1 core-start (REA 0x0305B93C) and the
 * SDK BBSystemInit: power the "high" domain, clock the core/RAM, de-assert
 * HIGHRAM0_SRST, assert CAL_CORE_SRST, copy the image to HIGHRAM0
 * (0x01000000), release the core, then poll the shared block at 0x01020000
 * for the readiness magic. Non-blocking: a timeout just returns -1.
 *
 * The B blob is linked into the AP image as rodata (objcopy -I binary).
 */
#include <stdint.h>

#include "ao_regs.h"
#include "core_b.h"
#include "rknano_i2s.h"      /* cru_gate(), cru_rst(), dac_delay_ms() */

#define PMU_PWRDN_CN   REG32(0x50020000u + 0x0Cu)
#define PMU_PD_HIGH    (1u << 1)

#define SHARED         ((volatile uint32_t *)0x01020000u)
#define BB_MAGIC       0x42524459u          /* 'BRDY' */

#define HIGHRAM0_BASE  0x01000000u
#define BB_MAX_BYTES   (128u * 1024u)

/* Gate IDs (Hw_cru.h eCLOCK_GATE). */
#define G_HCLK_CAL_CORE     2
#define G_HDRAM0            48          /* 48..55 HDRAM0..7, 56 IFACE */
#define G_HIRAM0            64          /* 64..67 HIRAM0..3, 72 IFACE */
#define G_HCLK_HIGH         73
#define G_HCLK_HIGH_MATRIX  74
#define G_HCLK_ASYNC_BRG    76
#define G_PCLK_MAILBOX      146

/* Soft-reset IDs (Hw_cru.h eSOFT_RST). */
#define R_MAILBOX_SRST      30
#define R_HIGHRAM0_SRST     34
#define R_CAL_CORE_SRST     50

#if AP_BCORE_SD
#include <string.h>
#include "player/ovl_abi.h"          /* ovl_crc32() */
#include "services/fs.h"
#include "services/log.h"

#define BCORE_PATH "/Internal/.rechord/bbcore.bin"

/* Length and CRC of this build's bbcore.bin: ap30/tools/build.sh patches
 * both into aerogel_ap30.bin after the link, so only the matching file runs. */
__attribute__((used)) const volatile uint32_t bcore_expect_len = 0u;
__attribute__((used)) const volatile uint32_t bcore_expect_crc = 0u;

/* Read the decoder image into HIGHRAM0 (the core is held in reset). First
 * straight into the core's RAM; if that does not verify, again through a
 * sector buffer. 0 = loaded and verified. */
static int bcore_load(uint32_t len)
{
    uint8_t *dst = (uint8_t *)HIGHRAM0_BASE;
    int pass;

    for (pass = 0; pass < 2; pass++) {
        fs_file_t *f = fs_open_read(BCORE_PATH);
        uint32_t got = 0;

        if (f == 0) {
            log_printf("bcore: missing %s", BCORE_PATH);
            return -1;
        }
        if (pass == 0) {
            long n = fs_read(f, dst, len);

            got = n > 0 ? (uint32_t)n : 0u;
        } else {
            uint8_t buf[512];

            while (got < len) {
                uint32_t k = len - got < sizeof buf ? len - got
                                                    : (uint32_t)sizeof buf;

                if (fs_read(f, buf, k) != (long)k)
                    break;
                memcpy(dst + got, buf, k);
                got += k;
            }
        }
        fs_close(f);
        if (got == len && ovl_crc32(dst, len) == bcore_expect_crc) {
            log_printf("bcore: loaded %lu bytes (%s)", (unsigned long)len,
                       pass == 0 ? "direct" : "buffered");
            return 0;
        }
        log_printf("bcore: pass %d bad (%lu of %lu bytes)", pass,
                   (unsigned long)got, (unsigned long)len);
    }
    return -1;
}
#else
extern const unsigned char _binary_bb_core_bin_start[];
extern const unsigned char _binary_bb_core_bin_end[];
#endif

static uint32_t s_magic;
static int s_running;

int ap_core_b_start(void)
{
#if AP_BCORE_SD
    unsigned len = (unsigned)bcore_expect_len;
#else
    const unsigned char *src = _binary_bb_core_bin_start;
    unsigned len = (unsigned)(_binary_bb_core_bin_end -
                              _binary_bb_core_bin_start);
    volatile uint32_t *dst = (volatile uint32_t *)HIGHRAM0_BASE;
#endif
    unsigned i;
    int tries;

    s_magic = 0;
    s_running = 0;
    if (len == 0 || len > BB_MAX_BYTES || (len & 3u) != 0u)
        return -1;

    /* 1. Power the high domain and clock the core / high RAM (SDK). */
    PMU_PWRDN_CN &= ~PMU_PD_HIGH;
    cru_gate(G_HCLK_ASYNC_BRG, 1);
    cru_gate(G_HCLK_HIGH_MATRIX, 1);
    cru_gate(G_HCLK_CAL_CORE, 1);
    cru_gate(G_HCLK_HIGH, 1);
    for (i = G_HDRAM0; i <= G_HDRAM0 + 8u; i++)   /* incl. HDRAM_INTERFACE */
        cru_gate((int)i, 1);
    for (i = G_HIRAM0; i <= G_HIRAM0 + 3u; i++)
        cru_gate((int)i, 1);
    cru_gate(G_HIRAM0 + 8u, 1);                   /* HIRAM_INTERFACE = 72 */
    cru_gate(G_PCLK_MAILBOX, 1);

    cru_rst(R_HIGHRAM0_SRST, 0);
    cru_rst(R_MAILBOX_SRST, 0);

    /* 2. Assert the core reset, copy the image, then release it. */
    cru_rst(R_CAL_CORE_SRST, 1);
#if AP_BCORE_SD
    if (bcore_load(len) != 0) {
        ap_core_b_stop();                 /* stays in reset, clock gated */
        return -1;
    }
#else
    for (i = 0; i < len / 4u; i++)
        dst[i] = ((const uint32_t *)src)[i];
#endif
    __asm__ volatile("dsb" ::: "memory");
    dac_delay_ms(5);

    SHARED[0] = 0;
    cru_rst(R_CAL_CORE_SRST, 0);

    /* 3. Poll the heartbeat (bounded, non-blocking). */
    dac_delay_ms(5);
    for (tries = 0; tries < 200; tries++) {       /* ~200 ms */
        s_magic = SHARED[0];
        if (s_magic == BB_MAGIC) {
            s_running = 1;
            return 0;
        }
        dac_delay_ms(1);
    }
    return -1;
}

/* Stop Core B the way the vendor SDK does (BcoreDev_ShutOff): hold the core
 * in reset and gate its clock. Its RAM stays intact, but the AP re-copies the
 * image and resets the IPC block on the next start, so no state is assumed. */
void ap_core_b_stop(void)
{
    cru_rst(R_CAL_CORE_SRST, 1);
    cru_gate(G_HCLK_CAL_CORE, 0);
    SHARED[0] = 0;
    s_magic = 0;
    s_running = 0;
}

int ap_core_b_running(void)
{
    return s_running;
}

uint32_t ap_core_b_magic(void)
{
    return s_magic;
}
