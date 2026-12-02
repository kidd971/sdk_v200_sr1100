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
/* Audio TX power on the MAIN channel -- rung 0, 96 kHz, and only rung 0.
 *
 * The Wireless Core picks main or fallback channels by payload size against
 * MAIN_CHANNEL_FALLBACK_PAYLOAD_SIZE: a payload above the level-1 threshold goes out on these
 * channels, anything at or below it on the TX_AUDIO_FB_BAND_* table further down. Only the 96 kHz
 * rung's payload is above that threshold, so with MAIN_CHANNEL_ALLOW_96K=0 -- the shipping default
 * -- this table is expected never to transmit, and rungs 1 to 4 take their power from the fallback
 * table. That follows from the threshold logic; it has not been confirmed on air.
 *
 * Not the same thing as the node's TX_AUDIO_PULSE_WIDTH, which shares the name and is unused. Note
 * the gains 5 and 4 lie outside the 0..3 that swc_api.h documents -- another sign this table has
 * not been exercised. */
#define TX_AUDIO_PULSE_WIDTH \
    {                        \
        1,                   \
        1,                   \
        1,                   \
        1,                   \
    }

#define TX_AUDIO_PULSE_GAIN \
    {                       \
        5,                  \
        5,                  \
        4,                  \
        2,                  \
    }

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

/* UNUSED in this application -- changing it changes nothing in the binary.
 *
 * An audio-ACK power for a coordinator that receives audio, which this one never does. The ACK
 * the coordinator sends on the node's data connection is TX_DATA_ACK_PULSE_WIDTH / _GAIN above;
 * the audio ACK the range test cares about is sent by the node, from swc_cfg_node.h. */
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
 * four bands at gain 1/1/1/0. Levels 1 to 3 of this table were already identical to theirs, value
 * for value; level 4 was the one entry with no counterpart, because it was filled in by copying
 * level 3 when the 24 kHz rung was added. Copying the reference removes the last place this table
 * diverges from a configuration that is known to work on this hardware.
 *
 * The node's audio ACK power needed no such change -- it is already width 5 gain 1 on every band,
 * which is exactly the demo's ack_power for this mode.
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
 *  Level 4 ONLY. Levels 1 to 3 keep the table they share with SPARK's audio demo, so the
 *  ladder still steps power up as it degrades; this raises the top of that ramp rather than
 *  flattening it. That distinction is the point: a good link does not need the energy, and
 *  energy it does not need goes into near-field reflections, which is the condition the ISI
 *  mitigation work exists to survive. The bottom rung is where the link is already in
 *  trouble and near-field multipath is the least of it.
 *
 *  Widens ONLY. The level-4 gains stay exactly as FBK4_TX_POWER_REF left them -- 1/1/1/0 at
 *  the default -- which is what separates this from FBK4_TX_POWER_REF=2, the lab arm that
 *  takes width to 7 AND gain to 0 on every band.
 *
 *  A product decision, not a measurement. FBK4_TX_POWER_REF=2 is strictly louder than this
 *  and moved the drop-out distance not at all, over two runs, locked to mode 4 and
 *  free-running. Nothing here is expected to change that number; if it does, that arm's
 *  result is what needs re-examining.
 *
 *  Off by default since 2026-09-29, and -DTX_PULSE_WIDTH_MAX=1 brings it back as an arm. It was
 *  a raise that never measured as buying anything (see above), so it does not belong in the
 *  base. It was turned off while chasing a u5a5 single-radio pair at ISI 2 that lost packets at
 *  10 cm unobstructed -- DG tx ~1000/s against HS rx 600/s on level 4 -- and turning it off did
 *  NOT change that loss, so it is not the cause; see NODE_ISI_MITIG in swc_cfg.h. The node's
 *  TX_PULSE_WIDTH_MAX (the audio ACK) follows the same default.
 *
 *  At 0, level 4 takes the widths FBK4_TX_POWER_REF selected.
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

/** @brief Explicit level-4 audio power, one (width, gain) pair applied to all four bands.
 *
 *  A range arm for walking the pulse count / width / PA gain table of the SR1100 datasheet one row
 *  at a time (-DFB4_PWR_WIDTH=6 -DFB4_PWR_GAIN=1 is the "Default" row). The pulse count of that
 *  triple is SR1100_PULSE_COUNT, which is global, so it is passed separately.
 *
 *  Overrides FBK4_TX_POWER_REF and TX_PULSE_WIDTH_MAX for level 4 only. The node reads the same two
 *  macros for its audio ACK (swc_cfg_node.h), so the DG's level-4 audio and the HS's acknowledgment
 *  always move together -- a range number taken with only one of them changed would not say which
 *  direction ran out first. Lab arm; emissions compliance not considered. */
#if defined(FB4_PWR_WIDTH) != defined(FB4_PWR_GAIN)
#error "FB4_PWR_WIDTH and FB4_PWR_GAIN come as a pair: define both or neither."
#endif

#if defined(FB4_PWR_WIDTH)
#undef TX_AUDIO_FB_L4_WIDTH_B1
#undef TX_AUDIO_FB_L4_WIDTH_B2
#undef TX_AUDIO_FB_L4_WIDTH_B3
#undef TX_AUDIO_FB_L4_WIDTH_B4
#undef TX_AUDIO_FB_L4_GAIN_B1
#undef TX_AUDIO_FB_L4_GAIN_B2
#undef TX_AUDIO_FB_L4_GAIN_B3
#undef TX_AUDIO_FB_L4_GAIN_B4
#define TX_AUDIO_FB_L4_WIDTH_B1 FB4_PWR_WIDTH
#define TX_AUDIO_FB_L4_WIDTH_B2 FB4_PWR_WIDTH
#define TX_AUDIO_FB_L4_WIDTH_B3 FB4_PWR_WIDTH
#define TX_AUDIO_FB_L4_WIDTH_B4 FB4_PWR_WIDTH
#define TX_AUDIO_FB_L4_GAIN_B1  FB4_PWR_GAIN
#define TX_AUDIO_FB_L4_GAIN_B2  FB4_PWR_GAIN
#define TX_AUDIO_FB_L4_GAIN_B3  FB4_PWR_GAIN
#define TX_AUDIO_FB_L4_GAIN_B4  FB4_PWR_GAIN
#endif

/* Sets the offsets for output power configuration in fallback mode. One entry per SWC fallback
 * level, so each list carries SWC_FALLBACK_MODE_COUNT values. Levels 1 to 3 are identical to
 * SPARK's own audio demo; level 4 comes from the switch above. */
#define TX_AUDIO_FB_BAND_1_PULSE_WIDTH \
    {                                  \
        2,                             \
        3,                             \
        3,                             \
        TX_AUDIO_FB_L4_WIDTH_B1,\
    }

#define TX_AUDIO_FB_BAND_1_PULSE_GAIN \
    {                                  \
        5,                             \
        4,                             \
        1,                             \
        TX_AUDIO_FB_L4_GAIN_B1,\
    }

#define TX_AUDIO_FB_BAND_2_PULSE_WIDTH \
    {                                  \
        2,                             \
        3,                             \
        3,                             \
        TX_AUDIO_FB_L4_WIDTH_B2,\
    }

#define TX_AUDIO_FB_BAND_2_PULSE_GAIN \
    {                                  \
        5,                             \
        4,                             \
        1,                             \
        TX_AUDIO_FB_L4_GAIN_B2,\
    }

#define TX_AUDIO_FB_BAND_3_PULSE_WIDTH \
    {                                  \
        2,                             \
        3,                             \
        4,                             \
        TX_AUDIO_FB_L4_WIDTH_B3,\
    }

#define TX_AUDIO_FB_BAND_3_PULSE_GAIN \
    {                                  \
        4,                             \
        3,                             \
        0,                             \
        TX_AUDIO_FB_L4_GAIN_B3,\
    }

#define TX_AUDIO_FB_BAND_4_PULSE_WIDTH \
    {                                  \
        2,                             \
        4,                             \
        5,                             \
        TX_AUDIO_FB_L4_WIDTH_B4,\
    }

#define TX_AUDIO_FB_BAND_4_PULSE_GAIN \
    {                                  \
        3,                             \
        3,                             \
        0,                             \
        TX_AUDIO_FB_L4_GAIN_B4,\
    }

/** @brief Every pulse this coordinator transmits at width 7 / gain 0, on every band and every rung.
 *
 *  The ceiling arm for the whole link rather than for one rung. FB4_PWR_WIDTH / FB4_PWR_GAIN take
 *  only level 4 and the node's audio ACK to the rail; everything else -- levels 1 to 3, the main
 *  channel, the data connection and its acknowledgment -- keeps its table. This switch flattens
 *  all of them, here and in swc_cfg_node.h, so that with -DSR1100_PULSE_COUNT=3 beside it every
 *  transmission in both directions is count 3 / width 7 / gain 0: Setting 21, the last row of
 *  SPARK's power table (MD/sr1020_power_tweaking_table.md). The pulse count is not implied; pass
 *  it separately, on both ends.
 *
 *  What it is for: bounding an answer. If the link at the rail in both directions drops out where
 *  the shipping table does, transmit power is not what sets the distance, and no smaller step is
 *  worth building.
 *
 *  What it throws away. The table steps power UP as the ladder steps DOWN, and SPARK's
 *  certification note says why -- the regulatory limit is on average power, so a large payload
 *  has to go out at a lower pulse energy than a small one. Level 1 at the rail is the largest
 *  payload at the highest energy: the worst case for the average-power mask and for the near
 *  field alike. Expect this arm to be over the mask, and do not read a near-field regression on
 *  it as a fault in anything else.
 *
 *  Overrides FBK4_TX_POWER_REF, TX_PULSE_WIDTH_MAX and FB4_PWR_WIDTH / FB4_PWR_GAIN. Lab arm,
 *  never a shipping setting; emissions not measured. */
#ifndef TX_POWER_ALL_MAX
#define TX_POWER_ALL_MAX 0
#endif

#if TX_POWER_ALL_MAX
#undef TX_AUDIO_PULSE_WIDTH
#undef TX_AUDIO_PULSE_GAIN
#undef TX_DATA_PULSE_WIDTH
#undef TX_DATA_PULSE_GAIN
#undef TX_DATA_ACK_PULSE_WIDTH
#undef TX_DATA_ACK_PULSE_GAIN
#undef TX_AUDIO_FB_BAND_1_PULSE_WIDTH
#undef TX_AUDIO_FB_BAND_1_PULSE_GAIN
#undef TX_AUDIO_FB_BAND_2_PULSE_WIDTH
#undef TX_AUDIO_FB_BAND_2_PULSE_GAIN
#undef TX_AUDIO_FB_BAND_3_PULSE_WIDTH
#undef TX_AUDIO_FB_BAND_3_PULSE_GAIN
#undef TX_AUDIO_FB_BAND_4_PULSE_WIDTH
#undef TX_AUDIO_FB_BAND_4_PULSE_GAIN
/* Four entries each: one per channel for the connection tables, one per fallback level for the
 * per-band ones. Both counts are 4 here, so one pair of lists serves all of them. */
#define TX_POWER_ALL_MAX_WIDTH         {7, 7, 7, 7}
#define TX_POWER_ALL_MAX_GAIN          {0, 0, 0, 0}
#define TX_AUDIO_PULSE_WIDTH           TX_POWER_ALL_MAX_WIDTH
#define TX_AUDIO_PULSE_GAIN            TX_POWER_ALL_MAX_GAIN
#define TX_DATA_PULSE_WIDTH            TX_POWER_ALL_MAX_WIDTH
#define TX_DATA_PULSE_GAIN             TX_POWER_ALL_MAX_GAIN
#define TX_DATA_ACK_PULSE_WIDTH        TX_POWER_ALL_MAX_WIDTH
#define TX_DATA_ACK_PULSE_GAIN         TX_POWER_ALL_MAX_GAIN
#define TX_AUDIO_FB_BAND_1_PULSE_WIDTH TX_POWER_ALL_MAX_WIDTH
#define TX_AUDIO_FB_BAND_1_PULSE_GAIN  TX_POWER_ALL_MAX_GAIN
#define TX_AUDIO_FB_BAND_2_PULSE_WIDTH TX_POWER_ALL_MAX_WIDTH
#define TX_AUDIO_FB_BAND_2_PULSE_GAIN  TX_POWER_ALL_MAX_GAIN
#define TX_AUDIO_FB_BAND_3_PULSE_WIDTH TX_POWER_ALL_MAX_WIDTH
#define TX_AUDIO_FB_BAND_3_PULSE_GAIN  TX_POWER_ALL_MAX_GAIN
#define TX_AUDIO_FB_BAND_4_PULSE_WIDTH TX_POWER_ALL_MAX_WIDTH
#define TX_AUDIO_FB_BAND_4_PULSE_GAIN  TX_POWER_ALL_MAX_GAIN
#endif

/* CCA settings. */
#define SWC_CCA_AUDIO_FBK_1_TRY_COUNT 7
#define SWC_CCA_AUDIO_FBK_2_TRY_COUNT 13
#define SWC_CCA_AUDIO_FBK_3_TRY_COUNT 14
#define SWC_CCA_AUDIO_FBK_4_TRY_COUNT 14

#endif /* SWC_CFG_COORD_H_ */
