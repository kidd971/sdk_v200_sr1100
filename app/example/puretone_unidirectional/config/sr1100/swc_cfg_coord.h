/** @file  swc_cfg_coord.h
 *  @brief Coordinator application-specific configuration constants for the SPARK Wireless Core.
 *
 *  @copyright Copyright (C) 2026 SPARK Microsystems International Inc. All rights reserved.
 *  @license   This source code is proprietary and subject to the SPARK Microsystems
 *             Software EULA found in this package in file EULA.txt.
 *  @author    SPARK FW Team.
 */
#ifndef SWC_CFG_COORD_H_
#define SWC_CFG_COORD_H_

/* CONSTANTS ******************************************************************/
/* Sets the output power configuration for transmitting audio data -- the top rung, mode 0.
 *
 * 2026-09-03: the demo's mode 1, replacing width 1/1/1/1 gain 5/5/4/2. That old pair is the demo's
 * mode 0 -- Headset 24-bit, a bidirectional mode on a 9-slot schedule -- and the alignment ledger
 * had it filed under "already matching" on the strength of a reading taken before the comparand
 * was corrected to mode 1. It never matched mode 1.
 *
 * Bands 1 and 2 gain 5 -> 4, one step louder, since the field runs 0 (max, 0 dB) to 3 (min).
 * Band 3 is unchanged. Band 4 widens 1 -> 2 at the same gain. */
#define TX_AUDIO_PULSE_WIDTH \
    {                        \
        1,                   \
        1,                   \
        1,                   \
        2,                   \
    }

#define TX_AUDIO_PULSE_GAIN \
    {                       \
        4,                  \
        4,                  \
        4,                  \
        2,                  \
    }

/** @brief Use the demo's mode 1 values for the DATA connection's power and CCA.
 *
 *  The data connection is not the audio path, but it is what decides when the link is declared
 *  down: link_is_up() watches for a node packet inside NODE_RX_TIMEOUT_MS, and the node's report
 *  rides on this connection. A range walk therefore ends when the DATA link fails, which may be
 *  before or after the audio link would have. That makes these four tables part of the
 *  drop-out-distance measurement whether or not they carry audio.
 *
 *  Off by default so the shipped configuration is unchanged. Ledger items J and K.
 */
#ifndef DATA_POWER_DEMO
#define DATA_POWER_DEMO 0
#endif

#if DATA_POWER_DEMO
/* demo mode 1 dongle_data.tx_power -- width 6, gain 0 on every band. */
#define TX_DATA_PULSE_WIDTH     {6, 6, 6, 6}
#define TX_DATA_PULSE_GAIN      {0, 0, 0, 0}
/* demo mode 1 headset_data.ack_power -- the ACK this side sends for the node's data. */
#define TX_DATA_ACK_PULSE_WIDTH {6, 6, 6, 6}
#define TX_DATA_ACK_PULSE_GAIN  {1, 1, 1, 1}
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
        6,                      \
    }

#define TX_DATA_ACK_PULSE_GAIN \
    {                          \
        2,                     \
        2,                     \
        1,                     \
        0,                     \
    }
#endif

/* Sets the output power configuration for transmitting acknowledgment data. */
#define TX_ACK_PULSE_WIDTH \
    {                      \
        5,                 \
        5,                 \
        5,                 \
        5,                 \
    }

#define TX_ACK_PULSE_GAIN \
    {                     \
        2,                \
        2,                \
        1,                \
        1,                \
    }

/* Level 4 output power -- the 24 kHz rung's.
 *
 * Now defaults to what SPARK's own audio demo runs at its bottom rung: pulse width 6 across all
 * four bands at gain 1/1/1/0. Level 4 was the one entry with no counterpart, because it was filled
 * in by copying level 3 when the 24 kHz rung was added. Copying the reference removes the last
 * place this table diverges from a configuration that is known to work on this hardware.
 *
 * 2026-09-03: this is the one rung where the demo's mode 0 and mode 1 agree, so correcting the
 * comparand to mode 1 left the value here alone. Levels 1 to 3, which this comment used to claim
 * were "already identical", were mode 0's and have been replaced -- see the fallback tables below.
 *
 * The node's audio ACK power is NOT covered by this switch and did need a change of its own:
 * mode 1 asks for width 5 gain 0, against the width 5 gain 1 this application shipped -- and
 * against the width 7 that TX_PULSE_WIDTH_MAX was forcing. See swc_cfg_node.h.
 *
 * Note the gain field runs backwards: swc_api.h defines 0 as maximum amplitude (0 dB) and 3 as
 * minimum (-1.8 dB), so smaller is louder. That is why the demo's level 4 is not uniformly louder
 * than the old values -- it widens every band but moves band 3's gain from 0 to 1, trading a
 * little amplitude on the band that had the most for width everywhere.
 *
 * Selecting it is not a fix for anything measured. It was tried as an arm and moved the drop-out
 * distance not at all, over two runs, with the ladder locked to mode 4 and free-running. It is the
 * default because matching the reference is worth more than an unmeasured value of our own, not
 * because it changed a result.
 *
 *   0  the value this rung shipped with -- a copy of level 3, width 3/3/4/5, gain 1/1/0/0.
 *      Kept so the comparison can be run in reverse without archaeology.
 *   1  SPARK's demo level 4. The default.
 *   2  the rail: width 7, the widest the field allows, at gain 0 on every band.
 *
 * 2 exists because 1 changed nothing, and one more step of width would have been worth a few
 * tenths of a dB against three steps that did nothing -- so the useful experiment was the ceiling
 * rather than another step. If the loudest this radio can transmit at level 4 leaves the distance
 * where it is, level-4 output power is not what sets it, and the remaining candidates are the ones
 * that do not move with the ladder: SR1100_PULSE_COUNT, still at 1 of a possible 3, and the ACK
 * power above.
 *
 * 2 is a lab arm and not shippable -- maximum width at maximum amplitude on all four bands, with
 * emissions compliance not considered. */
#ifndef FBK4_TX_POWER_REF
#define FBK4_TX_POWER_REF 1
#endif

#if FBK4_TX_POWER_REF == 2
#define TX_AUDIO_FB_L4_WIDTH_B1 7
#define TX_AUDIO_FB_L4_WIDTH_B2 7
#define TX_AUDIO_FB_L4_WIDTH_B3 7
#define TX_AUDIO_FB_L4_WIDTH_B4 7
#define TX_AUDIO_FB_L4_GAIN_B1  0
#define TX_AUDIO_FB_L4_GAIN_B2  0
#define TX_AUDIO_FB_L4_GAIN_B3  0
#define TX_AUDIO_FB_L4_GAIN_B4  0
#elif FBK4_TX_POWER_REF
#define TX_AUDIO_FB_L4_WIDTH_B1 6
#define TX_AUDIO_FB_L4_WIDTH_B2 6
#define TX_AUDIO_FB_L4_WIDTH_B3 6
#define TX_AUDIO_FB_L4_WIDTH_B4 6
#define TX_AUDIO_FB_L4_GAIN_B1  1
#define TX_AUDIO_FB_L4_GAIN_B2  1
#define TX_AUDIO_FB_L4_GAIN_B3  1
#define TX_AUDIO_FB_L4_GAIN_B4  0
#else
#define TX_AUDIO_FB_L4_WIDTH_B1 3
#define TX_AUDIO_FB_L4_WIDTH_B2 3
#define TX_AUDIO_FB_L4_WIDTH_B3 4
#define TX_AUDIO_FB_L4_WIDTH_B4 5
#define TX_AUDIO_FB_L4_GAIN_B1  1
#define TX_AUDIO_FB_L4_GAIN_B2  1
#define TX_AUDIO_FB_L4_GAIN_B3  0
#define TX_AUDIO_FB_L4_GAIN_B4  0
#endif

/** @brief Widen level 4 -- the 24 kHz rung -- to the maximum pulse width on all four bands.
 *
 *  2026-09-03: DEFAULT IS NOW 0, off. It was 1.
 *
 *  The demo-alignment series (MD/demo_align_test_log.md) fills every power cell with the demo's
 *  mode 1 value, including the cells that come down. This switch is a raise, and while it is on,
 *  two cells can never hold the demo's value: level 4's width sits at 7 against the demo's 6, and
 *  -- through the twin of this switch in swc_cfg_node.h -- the node's audio ACK sits at 7 against
 *  the demo's 5. A configuration that is aligned everywhere except where it is louder is not an
 *  aligned configuration, and a difference measured against it cannot be attributed.
 *
 *  Turning it off costs little on the evidence: FBK4_TX_POWER_REF=2 is strictly louder than this
 *  switch -- width 7 AND gain 0 on every band -- and moved the drop-out distance not at all, over
 *  two runs, locked to mode 4 and free-running. If the distance regresses when this goes to 0,
 *  that arm's result is what needs re-examining rather than this line.
 *
 *  What it does when set to 1, unchanged: widens level 4 ONLY, to width 7 on all four bands,
 *  leaving the level-4 gains exactly as FBK4_TX_POWER_REF left them. Levels 1 to 3 are never
 *  touched by it. That distinction is why it existed: a good link does not need the energy, and
 *  energy it does not need goes into near-field reflections, which is the condition the ISI
 *  mitigation work exists to survive -- so the raise was confined to the rung where the link is
 *  already in trouble and near-field multipath is the least of it.
 *
 *  Set TX_PULSE_WIDTH_MAX to 1 to put it back; the node header's copy has to move with it.
 */
#ifndef TX_PULSE_WIDTH_MAX
#define TX_PULSE_WIDTH_MAX 0
#endif

#if TX_PULSE_WIDTH_MAX
#undef TX_AUDIO_FB_L4_WIDTH_B1
#undef TX_AUDIO_FB_L4_WIDTH_B2
#undef TX_AUDIO_FB_L4_WIDTH_B3
#undef TX_AUDIO_FB_L4_WIDTH_B4
#define TX_AUDIO_FB_L4_WIDTH_B1 7
#define TX_AUDIO_FB_L4_WIDTH_B2 7
#define TX_AUDIO_FB_L4_WIDTH_B3 7
#define TX_AUDIO_FB_L4_WIDTH_B4 7
#endif

/* Sets the offsets for output power configuration in fallback mode. One entry per SWC fallback
 * level, so each list carries SWC_FALLBACK_MODE_COUNT values.
 *
 * 2026-09-03: levels 1 to 3 are now the demo's MODE 1 -- Headphone 24-bit, the single-directional
 * mode this application actually corresponds to. They used to be the demo's mode 0, which is
 * bidirectional and runs a 9-slot schedule; matching it value for value was how the ladder came
 * to look aligned when it was not. Level 4 still comes from the switch above, and mode 0 and
 * mode 1 agree there, so that rung is the same either way.
 *
 * Read down a column for one level across the four bands:
 *
 *   level 1   3/5 · 3/5 · 3/4 · 3/2      was  2/5 · 2/5 · 2/4 · 2/3
 *   level 2   5/5 · 5/5 · 5/4 · 5/2      was  3/4 · 3/4 · 3/3 · 4/3
 *   level 3   6/2 · 6/2 · 6/1 · 6/0      was  3/1 · 3/1 · 4/0 · 5/0
 *
 * The middle of the ladder is where the two tables diverge most: the demo takes level 2 to width 5
 * and level 3 to width 6, while this table was still at 3 to 5. It ramps power up earlier and
 * harder as the link degrades, which is the shape a range problem has.
 *
 * Note the gains do NOT all follow the widths up. Bands 1 to 3 at levels 2 and 3 are one step
 * QUIETER here than what they replace -- gain 4 -> 5, 1 -> 2, 0 -> 1 -- because the demo buys its
 * margin with pulse width rather than amplitude on those rungs. Those cells were copied down
 * anyway, per the ledger's rule: taking only the increases produces a configuration that is
 * louder than the demo rather than equal to it, and then no measured difference can be
 * attributed. */
#define TX_AUDIO_FB_BAND_1_PULSE_WIDTH \
    {                                  \
        3,                             \
        5,                             \
        6,                             \
        TX_AUDIO_FB_L4_WIDTH_B1,\
    }

#define TX_AUDIO_FB_BAND_1_PULSE_GAIN \
    {                                  \
        5,                             \
        5,                             \
        2,                             \
        TX_AUDIO_FB_L4_GAIN_B1,\
    }

#define TX_AUDIO_FB_BAND_2_PULSE_WIDTH \
    {                                  \
        3,                             \
        5,                             \
        6,                             \
        TX_AUDIO_FB_L4_WIDTH_B2,\
    }

#define TX_AUDIO_FB_BAND_2_PULSE_GAIN \
    {                                  \
        5,                             \
        5,                             \
        2,                             \
        TX_AUDIO_FB_L4_GAIN_B2,\
    }

#define TX_AUDIO_FB_BAND_3_PULSE_WIDTH \
    {                                  \
        3,                             \
        5,                             \
        6,                             \
        TX_AUDIO_FB_L4_WIDTH_B3,\
    }

#define TX_AUDIO_FB_BAND_3_PULSE_GAIN \
    {                                  \
        4,                             \
        4,                             \
        1,                             \
        TX_AUDIO_FB_L4_GAIN_B3,\
    }

#define TX_AUDIO_FB_BAND_4_PULSE_WIDTH \
    {                                  \
        3,                             \
        5,                             \
        6,                             \
        TX_AUDIO_FB_L4_WIDTH_B4,\
    }

#define TX_AUDIO_FB_BAND_4_PULSE_GAIN \
    {                                  \
        2,                             \
        2,                             \
        0,                             \
        TX_AUDIO_FB_L4_GAIN_B4,\
    }

/* CCA settings, per fallback rung.
 *
 * 2026-09-02: aligned to the demo's APP_MODE_HEADPHONE (mode 1), the unidirectional counterpart
 * to this application. Was 7/13/14/14, which was read off mode 0 -- the bidirectional headset --
 * and so never described this configuration. Mode 1 asks 8/11/13/15.
 *
 * Note rung 2 goes DOWN, from 13 to 11. Aligning is not the same as raising, and this is the one
 * entry where the reference is less aggressive than what was here.
 *
 * Expected to change nothing, for the reason in swc_cfg.h beside the main audio try count: the
 * channel was never measured busy at either failure distance. See MD/demo_align_test_log.md. */
#define SWC_CCA_AUDIO_FBK_1_TRY_COUNT 8
#define SWC_CCA_AUDIO_FBK_2_TRY_COUNT 11
#define SWC_CCA_AUDIO_FBK_3_TRY_COUNT 13
#define SWC_CCA_AUDIO_FBK_4_TRY_COUNT 15

#endif /* SWC_CFG_COORD_H_ */
