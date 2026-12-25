/*
 * emmc.h -- eMMC block access (DW-MMC at 0x60030000).
 * Sector = 512 bytes; buffers must be 4-byte aligned.
 * AP30: the device on this host is an SD NAND (SD 2.0 protocol, byte
 * addressed, 4-bit max), not eMMC, so emmc_init() does not bring it up.
 */
#ifndef RECHORD_EMMC_H
#define RECHORD_EMMC_H

#include <stdint.h>

/* 0 on success, negative = failing init step (see emmc_rknanoc.c). */
int emmc_init(void);
uint32_t emmc_sectors(void);
int emmc_read(uint32_t lba, uint32_t count, void *buf);
/* Only LBAs >= the user volume start found by emmc_layout(); -30 otherwise. */
int emmc_write(uint32_t lba, uint32_t count, const void *buf);
/* emmc_write() for the crash handler: resets the controller first. */
int emmc_panic_write(uint32_t lba, uint32_t count, const void *buf);

/* Loader layout from the IDB: firmware area = [0x2000, user_start),
 * user volume = [user_start, emmc_sectors()). 0 on success. */
int emmc_layout(uint32_t *user_start);

/* Firmware area (IDB system size; 0 before emmc_layout() succeeded), two
 * slots of emmc_fw_sectors()/2. Writes are bounded to the area; -30 else. */
#define EMMC_FW_BASE 0x2000u

#if AP_ISD_PROBE
/* AP30 internal SD NAND, read-only test (emmc_rknanoc.c). 0 = ok. */
int isd_init(uint32_t *sectors);
int isd_read(uint32_t lba, uint32_t count, void *buf);
#if AP_ISD_PROBE >= 2
/* Writes: refused until isd_allow_writes(first user-volume sector) accepts. */
int isd_allow_writes(uint32_t first);
int isd_write(uint32_t lba, uint32_t count, const void *buf);
int isd_panic_write(uint32_t lba, uint32_t count, const void *buf);
#endif
#endif
uint32_t emmc_fw_sectors(void);
int emmc_fw_write(uint32_t rel, uint32_t count, const void *buf);

/* microSD slot (second DW-MMC instance), read-only. sd_init(): 0 = ready,
 * -1 = no card, other negative = failing step. */
int sd_present(void);
int sd_init(void);
uint32_t sd_sectors(void);           /* 0 = not initialized */
int sd_is_hc(void);
int sd_bus_width(void);
int sd_read(uint32_t lba, uint32_t count, void *buf);
#ifdef BOARD_AP30
/* AP30 only: the card holds Aerogel's files (no internal storage driver yet). */
int sd_write(uint32_t lba, uint32_t count, const void *buf);
#endif

#endif
