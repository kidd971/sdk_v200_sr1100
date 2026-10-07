/** @file  puretone_boot_info.h
 *  @brief One-line build summary for the boot console, shared by the coordinator and the node.
 *
 *  @copyright Copyright (C) 2026 SPARK Microsystems International Inc. All rights reserved.
 *  @license   This source code is proprietary and subject to the SPARK Microsystems
 *             Software EULA found in this package in file EULA.txt.
 *  @author    SPARK FW Team.
 */
#ifndef PURETONE_BOOT_INFO_H_
#define PURETONE_BOOT_INFO_H_

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "fw_version.h"
#include "sac_cfg.h"
#include "swc_cfg.h"

/* CONSTANTS ******************************************************************/
/** @brief How long after boot the summary is printed, in ms. It never delays anything.
 *
 *  The very first banner goes out before a serial terminal has had any chance to attach: on a
 *  board that enumerates a VCP (the u535 LDO's ST-Link) the host opens the port a moment
 *  after power-up, and whatever was printed earlier is lost. The summary exists to say which
 *  image is on the board, so it is printed again once this much time has passed -- from the
 *  loops that are already running (boot reconnect, pairing, the main loop), not from a wait of
 *  its own, because a wait here pushed the start of boot reconnect back by the same amount. 0
 *  prints it at the first opportunity. */
#ifndef BOOT_INFO_DELAY_MS
#define BOOT_INFO_DELAY_MS 2000
#endif

/* The power variant only exists on the u535; the u5a5 has a single supply. */
#if defined(U535_PWR_LDO) && U535_PWR_LDO
#define BOOT_INFO_POWER "ldo"
#elif defined(U535_PWR_LDO)
#define BOOT_INFO_POWER "smps"
#else
#define BOOT_INFO_POWER "-"
#endif

#ifdef NO_CODEC
#define BOOT_INFO_CODEC "nocodec"
#else
#define BOOT_INFO_CODEC "codec"
#endif

#if defined(I2S_MASTER_MODE) && I2S_MASTER_MODE
#define BOOT_INFO_I2S_NODE "i2s-master"
#else
#define BOOT_INFO_I2S_NODE "i2s-slave"
#endif

#if I2S_MASTER_MODE_COORD
#define BOOT_INFO_I2S_COORD "i2s-master"
#else
#define BOOT_INFO_I2S_COORD "i2s-slave"
#endif

/* PUBLIC FUNCTIONS ***********************************************************/
/** @brief Print the build summary line.
 *
 *  Everything here is fixed at compile time, which is the point: it reads back what the
 *  flashed image was built with, not what the preset was meant to build. RADIO_TAG says single
 *  or dual (rN = single, radio N).
 *
 *  @param[in] role   "coordinator" or "node".
 *  @param[in] print  Console print function, taking a NUL-terminated string (facade_print_string).
 */
static inline void puretone_boot_info_print(const char *role, void (*print)(char *))
{
    char line[200];

    snprintf(line, sizeof(line),
             "[BOOT] info: %s " BOARD_NAME " pwr=%s radio=%s isi=%d 96k=%d force=%d %s %s " FW_VERSION_STRING " "
             __DATE__ " " __TIME__ "\r\n",
             role, BOOT_INFO_POWER, RADIO_TAG, (int)NODE_ISI_MITIG, (int)MAIN_CHANNEL_ALLOW_96K,
             (int)FALLBACK_FORCE_MODE, (role[0] == 'c') ? BOOT_INFO_I2S_COORD : BOOT_INFO_I2S_NODE, BOOT_INFO_CODEC);
    print(line);
}

/** @brief Print the summary once, the first time it is called at or after BOOT_INFO_DELAY_MS.
 *
 *  Cheap enough to call from every loop that runs during boot.
 *
 *  @param[in] role    "coordinator" or "node".
 *  @param[in] now_ms  Current tick, in ms since boot.
 *  @param[in] print   Console print function.
 */
static inline void puretone_boot_info_service(const char *role, uint32_t now_ms, void (*print)(char *))
{
    static bool printed;

    if (!printed && now_ms >= BOOT_INFO_DELAY_MS) {
        printed = true;
        puretone_boot_info_print(role, print);
    }
}

#endif /* PURETONE_BOOT_INFO_H_ */
