/*
 * workbuf.c — the shared heavy-work region (see workbuf.h).
 *
 * Same single-owner claim model as scratch.c, but a SECOND region on purpose:
 * the media index/query use scratch.c and CAN run during playback, so the
 * codec/update buffers must not share that one.
 *
 * Alignment: 8 bytes, which covers the uint32_t/int32_t/uint16_t buffers the
 * users cast it to (the FLAC pool, fw_update's uint32_t blocks, mp3's int16
 * residual).
 */
#include "workbuf.h"

#include <stddef.h>

static unsigned s_owner;
#ifdef RECHORD_CORE_B
/* Core B: fixed at the start of BB_RAM (bb.ld .workbuf) because codec
 * overlays are linked to run here (player/ovl_abi.h OVL_BASE). */
static unsigned char s_buf[WORKBUF_BYTES]
    __attribute__((aligned(8), section(".workbuf")));
#elif defined(BOARD_AP30) && defined(RECHORD_AP_METADATA_ONLY)
#if defined(BOARD_AP30) && defined(RECHORD_AP_METADATA_ONLY)
/* 16 KB out of the main RAM: in the RAM above the code window, next to the
 * cover buffer (firmware_ap30.ld RAM_HI). Not zeroed at reset; every owner
 * writes its part before reading it. */
unsigned char workbuf_region[WORKBUF_BYTES]
    __attribute__((aligned(8), section(".ram_hi")));
#else
unsigned char workbuf_region[WORKBUF_BYTES] __attribute__((aligned(8)));
#endif
#define s_buf workbuf_region          /* jpeg_small.c addresses the top half */
#else
static unsigned char s_buf[WORKBUF_BYTES] __attribute__((aligned(8)));
#endif

void *workbuf_claim(unsigned owner)
{
    if (owner == WORKBUF_OWNER_NONE ||
        (s_owner != WORKBUF_OWNER_NONE && s_owner != owner))
        return NULL;
    s_owner = owner;
    return s_buf;
}

void workbuf_release(unsigned owner)
{
    if (owner != WORKBUF_OWNER_NONE && s_owner == owner)
        s_owner = WORKBUF_OWNER_NONE;
}

unsigned workbuf_owner(void)
{
    return s_owner;
}

void *workbuf_for(unsigned owner)
{
    if (owner == WORKBUF_OWNER_NONE || s_owner != owner)
        return NULL;
    return s_buf;
}

#if defined(BOARD_AP30) && defined(RECHORD_AP_METADATA_ONLY)
_Static_assert(2560u + 8u + 1152u * 2u * 2u <= WORKBUF_UPPER_OFF,
               "MP3 probe window reaches the upper half (jpeg state)");
#endif
