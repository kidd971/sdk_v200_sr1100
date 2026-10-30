/** @file  pairing_diag.h
 *  @brief Pairing bench diagnostic: which state the pairing state machine died in.
 *
 *  A pairing timeout says nothing about direction -- the coordinator sends first and both
 *  sides need the other's frames for three round trips, so a dead TX, a deaf RX and a
 *  mismatched app code all end in the same PAIRING_EVENT_TIMEOUT after 10 s. The pairing
 *  module keeps its state private and resets it to EXIT before returning, so the app samples
 *  it from the application callback (called once per pairing loop iteration, after the state
 *  executed and after the timeout check) and reports the last state plus every state visited.
 *
 *  Reading the report, DG and HS together:
 *    DG last=AUTH_WAIT_ACK, HS never left AUTH_WAIT_MSG  -> DG's frames do not reach the HS.
 *    DG last=AUTH_WAIT_ACK, HS reached AUTH_SEND_RESP+   -> HS hears the DG, DG cannot hear
 *                                                           the HS (its ACK never arrives).
 *    DG last=AUTH_WAIT_RESP, HS last=AUTH_WAIT_ACK        -> auth frame was ACKed, the HS's
 *                                                           response (a full frame) is lost:
 *                                                           HS->DG margin is the weak one.
 *    both reach ADDRESSING but no SUCCESS                 -> app code / address bookkeeping,
 *                                                           not RF.
 *
 *  Header-only so both roles share one copy without a CMake edit; the `static` state is
 *  per translation unit and each role has exactly one.
 *
 *  @copyright Copyright (C) 2026 SPARK Microsystems International Inc. All rights reserved.
 *  @license   This source code is proprietary and subject to the SPARK Microsystems
 *             Software EULA found in this package in file EULA.txt.
 *  @author    SPARK FW Team.
 */
#ifndef PAIRING_DIAG_H_
#define PAIRING_DIAG_H_

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "pairing_api.h"
#include "pairing_state.h"

/* Bit i of the visited mask is pairing_state_t value i. The enum has 20 members. */
static uint32_t pairing_diag_visited;
static pairing_state_t pairing_diag_last;
static uint32_t pairing_diag_polls;

/* Indexed by pairing_state_t, in declaration order. */
static const char *const pairing_diag_state_names[] = {
    "ENTER",          "EXIT",          "AUTH_SEND_MSG", "AUTH_WAIT_RESP", "AUTH_WAIT_MSG",
    "AUTH_SEND_RESP", "AUTH_WAIT_ACK", "AUTH_ACTION",   "ID_SEND_MSG",    "ID_WAIT_RESP",
    "ID_WAIT_MSG",    "ID_SEND_RESP",  "ID_WAIT_ACK",   "ID_ACTION",      "ADDR_SEND_MSG",
    "ADDR_WAIT_RESP", "ADDR_WAIT_MSG", "ADDR_SEND_RESP", "ADDR_WAIT_ACK", "ADDR_ACTION",
};

static inline const char *pairing_diag_state_name(unsigned s)
{
    return (s < (sizeof(pairing_diag_state_names) / sizeof(pairing_diag_state_names[0]))) ?
               pairing_diag_state_names[s] : "?";
}

static inline const char *pairing_diag_event_name(pairing_event_t ev)
{
    switch (ev) {
    case PAIRING_EVENT_SUCCESS:
        return "SUCCESS";
    case PAIRING_EVENT_TIMEOUT:
        return "TIMEOUT";
    case PAIRING_EVENT_INVALID_APP_CODE:
        return "INVALID_APP_CODE";
    case PAIRING_EVENT_ABORT:
        return "ABORT";
    default:
        return "NONE";
    }
}

/** @brief Forget the previous attempt. Call right before pairing_*_start(). */
static inline void pairing_diag_reset(void)
{
    pairing_diag_visited = 0;
    pairing_diag_last = PAIRING_STATE_ENTER;
    pairing_diag_polls = 0;
}

/** @brief Sample the state machine. Call from the pairing application callback. */
static inline void pairing_diag_poll(void)
{
    pairing_state_t s = pairing_state_get_current_state();

    pairing_diag_visited |= (1u << (unsigned)s);
    pairing_diag_last = s;
    pairing_diag_polls++;
}

/** @brief Format one report line. Call after pairing_*_start() returned, whatever the event.
 *
 *  Example: "PAIR DIAG: ev=TIMEOUT last=AUTH_WAIT_ACK polls=812345 swc_err=0
 *            visited=ENTER,AUTH_SEND_MSG,AUTH_WAIT_ACK"
 */
static inline void pairing_diag_format(pairing_event_t ev, char *buf, size_t size)
{
    int n = snprintf(buf, size, "\r\nPAIR DIAG: ev=%s last=%s polls=%lu swc_err=%d visited=",
                     pairing_diag_event_name(ev), pairing_diag_state_name((unsigned)pairing_diag_last),
                     (unsigned long)pairing_diag_polls, (int)pairing_get_swc_error());
    const char *sep = "";

    for (unsigned i = 0; i < 32 && n >= 0 && (size_t)n < size; i++) {
        if (pairing_diag_visited & (1u << i)) {
            n += snprintf(buf + n, size - (size_t)n, "%s%s", sep, pairing_diag_state_name(i));
            sep = ",";
        }
    }
    if (n >= 0 && (size_t)n < size) {
        snprintf(buf + n, size - (size_t)n, "\r\n");
    }
}

#endif /* PAIRING_DIAG_H_ */
