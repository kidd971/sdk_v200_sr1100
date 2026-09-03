/** @file  swc_cfg_node.h
 *  @brief Node application-specific configuration constants for the SPARK Wireless Core.
 *
 *  @copyright Copyright (C) 2026 SPARK Microsystems International Inc. All rights reserved.
 *  @license   This source code is proprietary and subject to the SPARK Microsystems
 *             Software EULA found in this package in file EULA.txt.
 *  @author    SPARK FW Team.
 */
#ifndef SWC_CFG_NODE_H_
#define SWC_CFG_NODE_H_

/* CONSTANTS ******************************************************************/
#define TX_DATA_PULSE_COUNT 1
#define TX_ACK_PULSE_COUNT  1

/* Sets the output power configuration for transmitting audio data. */
#define TX_AUDIO_PULSE_WIDTH \
    {                        \
        3,                   \
        3,                   \
        3,                   \
        3,                   \
    }

#define TX_AUDIO_PULSE_GAIN \
    {                       \
        4,                  \
        4,                  \
        3,                  \
        2,                  \
    }

/* DATA_POWER_DEMO -- see the same switch in swc_cfg_coord.h for why the data connection is part
 * of the drop-out-distance measurement. Both roles must be built with the same value. */
#ifndef DATA_POWER_DEMO
#define DATA_POWER_DEMO 0
#endif

#if DATA_POWER_DEMO
/* demo mode 1 headset_data.tx_power -- width 4, gain 1 on every band. Narrower than what this
 * application ships, which is width 6; the demo does not spend width on the uplink data. */
#define TX_DATA_PULSE_WIDTH     {4, 4, 4, 4}
#define TX_DATA_PULSE_GAIN      {1, 1, 1, 1}
/* demo mode 1 dongle_data.ack_power -- the ACK this side sends for the coordinator's data.
 * Gain 0 is maximum amplitude; the shipped table sits at 3, which is the minimum. */
#define TX_DATA_ACK_PULSE_WIDTH {5, 5, 5, 5}
#define TX_DATA_ACK_PULSE_GAIN  {0, 0, 0, 0}
#else
/* Sets the output power configuration for transmitting data and acknowledgment. */
#define TX_DATA_PULSE_WIDTH \
    {                       \
        6,                  \
        6,                  \
        6,                  \
        6,                  \
    }

#define TX_DATA_PULSE_GAIN \
    {                      \
        2,                 \
        2,                 \
        1,                 \
        0,                 \
    }

/* Sets the output power configuration for transmitting acknowledgment data. */
#define TX_DATA_ACK_PULSE_WIDTH \
    {                           \
        6,                      \
        6,                      \
        6,                      \
        7,                      \
    }

#define TX_DATA_ACK_PULSE_GAIN \
    {                          \
        3,                     \
        3,                     \
        2,                     \
        2,                     \
    }
#endif

/* Output power for the audio connection's acknowledgment -- the node's half of the audio link.
 *
 * This is the one power setting in the app that does not move with the fallback ladder. The
 * coordinator's audio power has four levels and steps up as conditions worsen; this is a single
 * value used at every level. TX_AUDIO_FB_PULSE_WIDTH / TX_AUDIO_FB_PULSE_GAIN are defined below
 * and never referenced by puretone_unidirectional_node.c -- the sibling app uses its pair at
 * puretone_headset.c:930, this one does not -- so there is no per-level ACK power here even in
 * principle.
 *
 * ACK_TX_POWER_MAX=1 takes it to the rail: width 7, the widest the field allows, at gain 0, which
 * swc_api.h defines as maximum amplitude -- the field runs 0 (max, 0 dB) to 3 (min, -1.8 dB), so
 * smaller is more. Default is now the demo's 5 / 0 -- see the table below -- and the arm is a -D.
 * ACK_TX_POWER_MAX=1 is still a raise beyond the demo and so is still outside the alignment
 * series; what changed is that the gap it would close is now one step of width, not two of gain.
 *
 * Why this is a candidate. The drop-out is reported as the link going outright rather than
 * degrading, at the same distance whether the audio ladder is locked to mode 4 or free-running.
 * Free-running sweeps the coordinator's audio power across the whole ladder while locked sits at
 * the bottom of it, so a limit that does not move between those two is a limit that does not move
 * with the ladder -- and this is the only power in the link that answers that description. It is
 * also the right shape for a link that stops rather than fades: lose the acknowledgment and every
 * retransmission of a packet that did arrive is spent for nothing.
 *
 * Raising it is not free. The acknowledgment goes out in the same timeslot the coordinator just
 * used, so a louder ACK is more energy into the same near-field reflections the ISI work is
 * about. If the near field regresses while the distance improves, that is the trade and not a
 * contradiction.
 *
 * Not a shippable setting. Maximum width at maximum amplitude on all four bands is a lab arm for
 * bounding an answer; emissions compliance has not been considered here. */
/** @brief Transmit at the widest pulse the field allows, on every band and every fallback level.
 *
 *  Widens ONLY. The gain fields are left exactly as they were -- that is the whole point of
 *  this switch existing separately from FBK4_TX_POWER_REF=2 and ACK_TX_POWER_MAX=1, both of
 *  which take width to 7 AND gain to 0 and are documented here as lab arms rather than
 *  shippable settings.
 *
 *  This is a product decision, not a measurement. It should not be read as a fix: the two
 *  arms above put width at 7 with gain at 0 -- strictly louder than this -- and moved the
 *  drop-out distance not at all, over two runs each. Nothing here is expected to change that
 *  number, and if it does, the arms' results need re-examining rather than believing.
 *
 *  What it does change, and what to watch. The shipped table steps power UP as the link
 *  degrades: width 2 at level 1, 6 at level 4. That graduation is deliberate -- a good link
 *  does not need the energy, and energy it does not need goes into near-field reflections.
 *  Flattening the table to 7 transmits at full width when the peer is close and the link is
 *  fine, which is the condition the ISI mitigation work exists to survive. If near-field
 *  obstruction regresses after this, this switch is the first thing to turn off.
 *
 *  Emissions compliance has not been assessed for this table.
 */
/* 2026-09-03: DEFAULT IS NOW 0, off. It was 1. Must move together with the copy in
 * swc_cfg_coord.h -- the two are the same switch spelled twice, and half of it is worse than
 * neither half. Reason in full over there; in short, while it is on the node's audio ACK sits at
 * width 7 against the demo's 5 and the coordinator's level 4 sits at 7 against the demo's 6, so
 * the demo-alignment series cannot actually reach the demo's values. */
#ifndef TX_PULSE_WIDTH_MAX
#define TX_PULSE_WIDTH_MAX 0
#endif

#ifndef ACK_TX_POWER_MAX
#define ACK_TX_POWER_MAX 0
#endif

#if ACK_TX_POWER_MAX
#define TX_ACK_PULSE_WIDTH \
    {                      \
        7,                 \
        7,                 \
        7,                 \
        7,                 \
    }

#define TX_ACK_PULSE_GAIN \
    {                     \
        0,                \
        0,                \
        0,                \
        0,                \
    }
#else
#if TX_PULSE_WIDTH_MAX
#define TX_ACK_PULSE_WIDTH \
    {                      \
        7,                 \
        7,                 \
        7,                 \
        7,                 \
    }
#else
#define TX_ACK_PULSE_WIDTH \
    {                      \
        5,                 \
        5,                 \
        5,                 \
        5,                 \
    }
#endif

/* 2026-09-03: gain 0, the demo's mode 1 ack_power, replacing 1 on every band.
 *
 * 0 is maximum amplitude (0 dB) in this field, so this is one step louder. Mode 1 is the only one
 * of the demo's four modes that asks for 0 here -- the Headset modes use 1, which is where the
 * value being replaced came from. Paired with TX_PULSE_WIDTH_MAX going to 0 above, the ACK now
 * reads width 5 gain 0: narrower than what this application was transmitting, and louder. */
#define TX_ACK_PULSE_GAIN \
    {                     \
        0,                \
        0,                \
        0,                \
        0,                \
    }
#endif

/* Sets the offsets for output power configuration in fallback mode. */
#define TX_AUDIO_FB_PULSE_WIDTH \
    {                           \
        4,                      \
        4,                      \
        4,                      \
        4,                      \
    }

#define TX_AUDIO_FB_PULSE_GAIN \
    {                          \
        2,                     \
        2,                     \
        1,                     \
        0,                     \
    }

/* CCA settings. */
#define SWC_CCA_AUDIO_FBK_TRY_COUNT 14

/** @brief CCA try count for this side's data connections.
 *
 *  MAIN_CHANNEL_SWC_CCA_DATA_TRY_COUNT in swc_cfg.h is shared by both roles at 15. The demo
 *  splits them: dongle_data runs 15 and headset_data runs 14, so the node is one lower. This
 *  macro exists so that one cell can be aligned without moving the coordinator's -- ledger item
 *  K. Defaults to the shared value, so an unset build is unchanged. */
#ifndef NODE_SWC_CCA_DATA_TRY_COUNT
#if DATA_POWER_DEMO
#define NODE_SWC_CCA_DATA_TRY_COUNT 14
#else
#define NODE_SWC_CCA_DATA_TRY_COUNT MAIN_CHANNEL_SWC_CCA_DATA_TRY_COUNT
#endif
#endif

#endif /* SWC_CFG_NODE_H_ */
