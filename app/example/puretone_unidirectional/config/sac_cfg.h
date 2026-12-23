/** @file  sac_cfg.h
 *  @brief Configuration constants for the SPARK Audio Core.
 *
 *  @copyright Copyright (C) 2026 SPARK Microsystems International Inc. All rights reserved.
 *  @license   This source code is proprietary and subject to the SPARK Microsystems
 *             Software EULA found in this package in file EULA.txt.
 *  @author    SPARK FW Team.
 */
#ifndef SAC_CFG_H_
#define SAC_CFG_H_

#include "sac_compression.h"
#include "sac_utils.h"

/* CONSTANTS ******************************************************************/
/* **** Main Channel Settings. **** */

#define MAIN_CHANNEL_SAMPLE_RATE_HZ 96000
#define MAIN_CHANNEL_SAMPLE_COUNT   40
#define MAIN_CHANNEL_CHANNEL_COUNT  2
#define MAIN_CHANNEL_BIT_DEPTH      24
/* Maximum Latency. */
/* Caps every per-mode latency below, because the consumer endpoint queue is sized from it --
 * a mode asking for more than this wants a target the queue cannot physically hold. */
#define MAIN_CHANNEL_MAX_LATENCY_MS 40
/* Fallback modes Latency.
 *
 * Buffer depth is how long an outage the rung can ride out, and it is a different resource from
 * retransmission: once the consumer queue drains, no number of retries helps, because the retried
 * packet has missed its playback deadline. A hand or a body blocking the path lasts hundreds of
 * ms, against which the 15 ms the bottom rungs used to carry was never going to be enough.
 *
 * Only the bottom two widen. The cost -- 40 ms of audio delay -- is paid on the rung the link has
 * fallen to, never during normal playback, which is why modes 0-2 stay where they are. SPARK's
 * own ladder widens the same way on the way down. */
#define MAIN_CHANNEL_FBK_0_LATENCY_MS 5
#define MAIN_CHANNEL_FBK_1_LATENCY_MS 7
#define MAIN_CHANNEL_FBK_2_LATENCY_MS 10
#define MAIN_CHANNEL_FBK_3_LATENCY_MS 40
#define MAIN_CHANNEL_FBK_4_LATENCY_MS 40
/* Fallback modes sample count. */
#define MAIN_CHANNEL_FBK_0_SAMPLE_COUNT 40
#define MAIN_CHANNEL_FBK_1_SAMPLE_COUNT 34
#define MAIN_CHANNEL_FBK_2_SAMPLE_COUNT 34

/* **** Bottom rungs (modes 3 and 4) knobs **** */
/* Accumulator ratio, as mul/div. This is the retransmission-headroom knob, and the only one: the
 * accumulator sits BEFORE the resampler, so it alone decides how often a packet leaves, and
 * attempts per packet is just the coordinator's slot rate divided by the packet rate. Slots are
 * spent per packet, not per byte -- which is why nothing else on the ladder moved the close-range
 * dropouts. A lower sample rate, more FEC and more ISI all change how likely one transmission is
 * to survive; none of them change how many transmissions a packet gets.
 * Against this app's schedule -- 21 slots of 250 us, of which the coordinator holds 20, so 3810
 * slots/s, shared with the data connection:
 *   23/10 -> 0.96 ms per packet -> 1043 pkt/s -> 3.7 attempts
 *   40/10 -> 1.67 ms per packet ->  600 pkt/s -> 6.4 attempts
 *   46/10 -> 1.92 ms per packet ->  522 pkt/s -> 7.3 attempts
 *
 * The retransmission is bought on mode 4 and NOT on mode 3, because airtime is the other budget
 * in play. Mode 3 at 46/10 was 100 B, which is the configuration ISI level 2 crashed under during
 * sustained long-range obstruction; at 23/10 it is back to the 54 B that ISI 2 had already run
 * against without crashing. Mode 4 carries the retransmission instead, and being at 24 kHz it can:
 * 40/10 gives it 6.4 attempts at 48 B, smaller than mode 3 rather than larger.
 *
 * The ceiling on mode 4's ratio is structural, not a preference. Payload goes as acc/rung_div, so
 * keeping mode 4 below mode 3 requires acc4 < 2 x acc3 -- at exactly 2x the two rungs land on the
 * same size and the SWC thresholds stop descending, which is an assert at init. 46/10 is that 2x
 * boundary. 40/10 sits under it. */
#define MAIN_CHANNEL_FBK_3_ACC_MUL 23
#define MAIN_CHANNEL_FBK_3_ACC_DIV 10
#define MAIN_CHANNEL_FBK_4_ACC_MUL 40
#define MAIN_CHANNEL_FBK_4_ACC_DIV 10
/* Resampler ratio for mode 3: 2 puts it at 48 kHz. */
#define MAIN_CHANNEL_FBK_3_RUNG_DIV 2
/* DERIVED -- never hand-written, for the reason given on mode 4's count below.
 *   40 x 46/10 = 184 @96 kHz, / 2 = 92 @48 kHz. */
#define MAIN_CHANNEL_FBK_3_SAMPLE_COUNT                                                       \
    ((MAIN_CHANNEL_SAMPLE_COUNT * MAIN_CHANNEL_FBK_3_ACC_MUL / MAIN_CHANNEL_FBK_3_ACC_DIV) / \
     MAIN_CHANNEL_FBK_3_RUNG_DIV)
/* Resampler ratio: 4 puts the rung at 24 kHz against the 96 kHz base. It has to be a single 1:4
 * and not two chained 1:2 -- the interpolation path validates its input against
 * pipeline->_internal.current_sample_count, which the fallback stage writes once per packet and
 * never updates between stages, so a second chained stage always sees twice what the check
 * expects and is rejected. */
#define MAIN_CHANNEL_FBK_4_RUNG_DIV 4
/* DERIVED -- never hand-written. The accumulator collects SAMPLE_COUNT x ACC_MUL/ACC_DIV samples
 * per channel at 96 kHz and the resampler divides by the rung ratio:
 *   40 x 46/10 = 184 @96 kHz, / 4 = 46 @24 kHz.
 * 184 / 4 divides exactly, which is required: the fallback stage copies this into
 * current_sample_count once per packet and the node's interpolator rejects any packet that does
 * not match, so a value out of step with the accumulator is not a glitch -- it is every mode 4
 * packet dropped and silence on that rung. */
#define MAIN_CHANNEL_FBK_4_SAMPLE_COUNT                                                       \
    ((MAIN_CHANNEL_SAMPLE_COUNT * MAIN_CHANNEL_FBK_4_ACC_MUL / MAIN_CHANNEL_FBK_4_ACC_DIV) / \
     MAIN_CHANNEL_FBK_4_RUNG_DIV)

/* A header is added to audio samples during fallback. */
#define MAIN_CHANNEL_FALLBACK_HEADER_SIZE sizeof(sac_header_t)
/* A header is added to compressed audio samples during fallback. */
#define MAIN_CHANNEL_FALLBACK_COMPRESSION_HEADER_SIZE \
    (sizeof(sac_header_t) + SAC_COMPRESSION_HEADER_SIZE(MAIN_CHANNEL_CHANNEL_COUNT))

/* Calculated values. */
#define MAIN_CHANNEL_SWC_PAYLOAD_SIZE \
    SAC_CALCULATE_PAYLOAD_SIZE(MAIN_CHANNEL_SAMPLE_COUNT, MAIN_CHANNEL_CHANNEL_COUNT, MAIN_CHANNEL_BIT_DEPTH)
#define MAIN_CHANNEL_I2S_PAYLOAD_SIZE \
    SAC_CALCULATE_PAYLOAD_SIZE(MAIN_CHANNEL_SAMPLE_COUNT, MAIN_CHANNEL_CHANNEL_COUNT, I2S_DMA_BIT_DEPTH)
/* Size of the latency queue used by the Audio Core for the main channel. */
#define MAIN_CHANNEL_LATENCY_QUEUE_SIZE                                                                        \
    SAC_CALCULATE_LATENCY_QUEUE_SIZE(MAIN_CHANNEL_MAX_LATENCY_MS, CODEC_LATENCY_MS, MAIN_CHANNEL_SAMPLE_COUNT, \
                                     MAIN_CHANNEL_SAMPLE_RATE_HZ)
#define MAIN_CHANNEL_FBK_0_LATENCY_QUEUE_SIZE                                                                    \
    SAC_CALCULATE_LATENCY_QUEUE_SIZE(MAIN_CHANNEL_FBK_0_LATENCY_MS, CODEC_LATENCY_MS, MAIN_CHANNEL_SAMPLE_COUNT, \
                                     MAIN_CHANNEL_SAMPLE_RATE_HZ)
#define MAIN_CHANNEL_FBK_1_LATENCY_QUEUE_SIZE                                                                    \
    SAC_CALCULATE_LATENCY_QUEUE_SIZE(MAIN_CHANNEL_FBK_1_LATENCY_MS, CODEC_LATENCY_MS, MAIN_CHANNEL_SAMPLE_COUNT, \
                                     MAIN_CHANNEL_SAMPLE_RATE_HZ)
#define MAIN_CHANNEL_FBK_2_LATENCY_QUEUE_SIZE                                                                    \
    SAC_CALCULATE_LATENCY_QUEUE_SIZE(MAIN_CHANNEL_FBK_2_LATENCY_MS, CODEC_LATENCY_MS, MAIN_CHANNEL_SAMPLE_COUNT, \
                                     MAIN_CHANNEL_SAMPLE_RATE_HZ)
#define MAIN_CHANNEL_FBK_3_LATENCY_QUEUE_SIZE                                                                    \
    SAC_CALCULATE_LATENCY_QUEUE_SIZE(MAIN_CHANNEL_FBK_3_LATENCY_MS, CODEC_LATENCY_MS, MAIN_CHANNEL_SAMPLE_COUNT, \
                                     MAIN_CHANNEL_SAMPLE_RATE_HZ)
#define MAIN_CHANNEL_FBK_4_LATENCY_QUEUE_SIZE                                                                    \
    SAC_CALCULATE_LATENCY_QUEUE_SIZE(MAIN_CHANNEL_FBK_4_LATENCY_MS, CODEC_LATENCY_MS, MAIN_CHANNEL_SAMPLE_COUNT, \
                                     MAIN_CHANNEL_SAMPLE_RATE_HZ)

/* Fallback modes payload size. Named per rung as well as collected into the array, so the
 * descending order that swc_connection_set_fallback_cfg() asserts on can be checked at compile
 * time instead of showing up as a red LED at init. */
#define MAIN_CHANNEL_FBK_1_PAYLOAD_SIZE                                                              \
    (SAC_CALCULATE_PAYLOAD_SIZE(MAIN_CHANNEL_FBK_1_SAMPLE_COUNT, MAIN_CHANNEL_CHANNEL_COUNT, 24) +   \
     MAIN_CHANNEL_FALLBACK_HEADER_SIZE)
#define MAIN_CHANNEL_FBK_2_PAYLOAD_SIZE                                                              \
    (SAC_CALCULATE_PAYLOAD_SIZE(MAIN_CHANNEL_FBK_2_SAMPLE_COUNT, MAIN_CHANNEL_CHANNEL_COUNT, 16) +   \
     MAIN_CHANNEL_FALLBACK_HEADER_SIZE)
#define MAIN_CHANNEL_FBK_3_PAYLOAD_SIZE                                                              \
    (SAC_CALCULATE_PAYLOAD_SIZE(MAIN_CHANNEL_FBK_3_SAMPLE_COUNT, MAIN_CHANNEL_CHANNEL_COUNT,         \
                                SAC_COMPRESSION_SAMPLE_RESOLUTION) +                                 \
     MAIN_CHANNEL_FALLBACK_COMPRESSION_HEADER_SIZE)
#define MAIN_CHANNEL_FBK_4_PAYLOAD_SIZE                                                              \
    (SAC_CALCULATE_PAYLOAD_SIZE(MAIN_CHANNEL_FBK_4_SAMPLE_COUNT, MAIN_CHANNEL_CHANNEL_COUNT,         \
                                SAC_COMPRESSION_SAMPLE_RESOLUTION) +                                 \
     MAIN_CHANNEL_FALLBACK_COMPRESSION_HEADER_SIZE)
#define MAIN_CHANNEL_FALLBACK_PAYLOAD_SIZE \
    {                                      \
        MAIN_CHANNEL_FBK_1_PAYLOAD_SIZE,   \
        MAIN_CHANNEL_FBK_2_PAYLOAD_SIZE,   \
        MAIN_CHANNEL_FBK_3_PAYLOAD_SIZE,   \
        MAIN_CHANNEL_FBK_4_PAYLOAD_SIZE,   \
    }

/* Accumulator settings. Sizes the accumulator buffer and the resampler payload budgets, so it must
 * be the largest ratio any mode asks for -- which is now mode 4's, not mode 3's. Getting this
 * wrong undersizes buffers for the rung that collects the most, so it tracks the knob rather than
 * repeating a number. */
#define MAIN_CHANNEL_MAX_ACC_MUL MAIN_CHANNEL_FBK_4_ACC_MUL
#define MAIN_CHANNEL_MAX_ACC_DIV MAIN_CHANNEL_FBK_4_ACC_DIV

#define MAIN_CHANNEL_ACC_MUL           \
    {                                  \
        1,                             \
        17,                            \
        17,                            \
        MAIN_CHANNEL_FBK_3_ACC_MUL,    \
        MAIN_CHANNEL_FBK_4_ACC_MUL,    \
    }
#define MAIN_CHANNEL_ACC_DIV           \
    {                                  \
        1,                             \
        10,                            \
        10,                            \
        MAIN_CHANNEL_FBK_3_ACC_DIV,    \
        MAIN_CHANNEL_FBK_4_ACC_DIV,    \
    }

/* Fallback latency. */
#define MAIN_CHANNEL_FALLBACK_LATENCY_QUEUE_SIZE \
    {                                            \
        MAIN_CHANNEL_FBK_0_LATENCY_QUEUE_SIZE,   \
        MAIN_CHANNEL_FBK_1_LATENCY_QUEUE_SIZE,   \
        MAIN_CHANNEL_FBK_2_LATENCY_QUEUE_SIZE,   \
        MAIN_CHANNEL_FBK_3_LATENCY_QUEUE_SIZE,   \
        MAIN_CHANNEL_FBK_4_LATENCY_QUEUE_SIZE,   \
    }

/* Fallback latency fifo size. */
#define MAIN_CHANNEL_FALLBACK_LATENCY_FIFO_SIZE                                                        \
    {                                                                                                  \
        (MAIN_CHANNEL_FBK_0_LATENCY_QUEUE_SIZE * ((MAIN_CHANNEL_BIT_DEPTH + 7) / SAC_BYTE_SIZE_BITS)), \
        (MAIN_CHANNEL_FBK_1_LATENCY_QUEUE_SIZE * ((MAIN_CHANNEL_BIT_DEPTH + 7) / SAC_BYTE_SIZE_BITS)), \
        (MAIN_CHANNEL_FBK_2_LATENCY_QUEUE_SIZE * ((MAIN_CHANNEL_BIT_DEPTH + 7) / SAC_BYTE_SIZE_BITS)), \
        (MAIN_CHANNEL_FBK_3_LATENCY_QUEUE_SIZE * ((MAIN_CHANNEL_BIT_DEPTH + 7) / SAC_BYTE_SIZE_BITS)), \
        (MAIN_CHANNEL_FBK_4_LATENCY_QUEUE_SIZE * ((MAIN_CHANNEL_BIT_DEPTH + 7) / SAC_BYTE_SIZE_BITS)), \
    }

/* **** I2S Settings. **** */

/* The I2S sample rate will be shared by all audio streams.
 * SRC Audio processing is required if a stream uses a different sample rate.
 */
#define I2S_SAMPLE_RATE_HZ MAIN_CHANNEL_SAMPLE_RATE_HZ

/** @brief Allow the main channel to climb to mode 0 (96 kHz 24-bit).
 *
 *  Off. 96 kHz drops on this line -- measured again on 2026-08-20 with dual radio at ISI 1,
 *  after the earlier explanation for it turned out to be something else -- and the cause is
 *  still open. See the ceiling itself in the coordinator's app_audio_core_init(). Set to 1
 *  only to test whether that has been fixed.
 *
 *  2026-10-07: the FINAL shipping default is 96 kHz. This flag stays 0 until the u535 dual-radio park
 *  below is closed; flipping it is the last step of that work, not a separate decision, and the
 *  consequence of flipping it today is that a u535 dual-radio HS parks. Both ends must agree.
 *
 *  2026-10-06, branch investigate/u535-96k: booting on mode 0 (this flag at 1, ISI 1, 250 us
 *  slots) was bench-tested on five DG/HS pairings. Four were fine -- u5a5 DG + u5a5 dual HS,
 *  u535 LDO DG + u5a5 single HS, u535 LDO DG + u5a5 dual HS, u5a5 DG + u535 LDO single HS --
 *  and one was not: u5a5 DG + u535 LDO DUAL-radio HS played for 2 to 3 s and then parked, with
 *  the TIM4 ARR = 65533 signature and rx/miss both at 0, while the same HS was fine at 48 kHz.
 *  So the park is real and it follows the node (u535 dual), not "dual radio" in general and not
 *  a matched MCU pair. The fine results are short bench runs with no soak, range or
 *  interference, so they say little about how often the others would park. The default stays 0
 *  -- see MD/radio_stall_wedge_open_issue.md and MD/dualradio_96k_u535_node_HQ_update.md. One
 *  thing that looked like a 96 kHz failure on the way was not: the DG showed tx=0/s with healthy
 *  data traffic because the I2S source was off and no clock reached the slave.
 *
 *  Defined here, in the config both roles include, rather than in one of them. Both ends
 *  have to agree about it: the coordinator decides what goes on the air, but the node holds
 *  its own fallback instance and its own starting mode, and a node that begins at 96 kHz
 *  while the coordinator will never send it is wrong from the first instant -- visibly so,
 *  since that is the mode its console reports until the first packet arrives.
 */
/** @brief Stay on the bottom rung once the ladder reaches it, instead of recovering upward.
 *
 *  Off since 2026-09-17. It was on, and what it bought was real: a link that has already
 *  fallen to 24 kHz tends to climb, fail and fall again, and that oscillation is worse to
 *  listen to than the bottom rung is. What it cost is worse still, because the pin outlives
 *  the condition that earned it. It is released only when the peer has been silent for
 *  NODE_RESTART_SILENCE_MS, so a link that dipped once and then recovered completely sits at
 *  24 kHz for the rest of the session -- and the quality indicator is driven by the rung, so
 *  pinned at the bottom it reports CRITICAL forever and the recovery path in at_cmd_core.c is
 *  unreachable. An indicator that cannot un-degrade tells the host nothing.
 *
 *  The oscillation it was hiding is therefore back, on purpose. It is no longer the listening
 *  problem it was, because the host is told CRITICAL on the way into the bottom rung and has
 *  already switched away by the time the ladder starts hunting; what is left of it is a
 *  QUALITY event that flickers, and AT_UWB_QUALITY_RECOVER_MS damps that at the event layer
 *  where it belongs. See MD/uwb_quality_indicator_decision_spec.md section 4.2, which reached
 *  this conclusion but left the default alone and carried the 0 on the shipping preset; that
 *  was one more thing to remember at build time for no gain, so the default moved instead.
 *
 *  Set it back to 1 for a listening comparison, not for a shipping build. The thing to fix is
 *  the reason for the climbing-and-failing rather than the symptom -- on the u535 most likely
 *  the arrival deficit in MD/u535_ldo_rx_deficit.md; on a board without that deficit this
 *  switch may never do anything at all.
 *
 *  Only the coordinator reads it. The node follows the mode in the received header and has no
 *  say -- see the RX branch of sac_fallback.c.
 *
 *  Pinning is deliberately conditional on the peer being present; see fallback_hold_handler().
 */
#ifndef FALLBACK_PIN_AT_BOTTOM
#define FALLBACK_PIN_AT_BOTTOM 0
#endif

/** @brief Hold the ladder on one rung for the whole run, disabling fallback entirely.
 *
 *  -1, the default, leaves the automatic ladder alone. 0 to 4 selects a mode, puts the fallback
 *  module into manual mode before the link comes up, and never takes it out again.
 *
 *  This exists to make a latency measurement attributable. The configured latency is per rung --
 *  5/7/10/40/40 ms down this ladder -- so a figure measured while the ladder is moving cannot be
 *  assigned to any of them, and this ladder does move: it descends within seconds of connecting.
 *  Pinning is the difference between "the link is 56 ms" and "the link is 56 ms at mode 1", and
 *  only the second one can be compared against anything.
 *
 *  It is an instrument, not a shipping configuration. With fallback disabled, a link that
 *  degrades has nowhere to go: instead of dropping a rung it drops audio. Do not leave it set in
 *  a build that goes anywhere near a range test.
 *
 *  Only the coordinator reads it, as with FALLBACK_PIN_AT_BOTTOM above -- the node follows the
 *  mode carried in the received header and has no say. fallback_hold_handler() compiles out
 *  entirely when this is set, because its thaw path hands the ladder back.
 */
#ifndef FALLBACK_FORCE_MODE
#define FALLBACK_FORCE_MODE (-1)
#endif

#if (FALLBACK_FORCE_MODE) == 0 && !MAIN_CHANNEL_ALLOW_96K
#error "FALLBACK_FORCE_MODE=0 also needs -DMAIN_CHANNEL_ALLOW_96K=1: mode 0 is deactivated by default because 96 kHz once parked a dual-radio node (reproduced on 2026-10-06 on a u535 dual node; see sac_cfg.h)."
#endif

#ifndef MAIN_CHANNEL_ALLOW_96K
#define MAIN_CHANNEL_ALLOW_96K 0
#endif

/** @brief Whether the COORDINATOR drives the I2S clock. 0 (the default) is a slave.
 *
 *  Every preset so far has the coordinator as an I2S slave, fed by an external source, so this
 *  is 0 and nothing sets it. It exists as a separate knob from I2S_MASTER_MODE (which the node
 *  reads) so that one preset can build both ends of a u535 pair, whose roles need opposite
 *  settings. Set it to 1 for a source-less bench: the coordinator then generates the clock
 *  itself, and must not be wired to a source that also drives one. Both ends of a link must
 *  disagree, and a mismatch is silent -- no clock, no audio. */
#ifndef I2S_MASTER_MODE_COORD
#define I2S_MASTER_MODE_COORD 0
#endif

/** @brief The same rate as an SAI enum, for the master clock generator.
 *
 *  Kept next to I2S_SAMPLE_RATE_HZ so the two cannot drift: this one is only read when this
 *  side drives the I2S clock, so a mismatch would be invisible on a slave and fatal on a
 *  master. The SAI can only generate the five rates listed in quasar_sai_frequency_t, so
 *  changing MAIN_CHANNEL_SAMPLE_RATE_HZ to anything else needs a decision here too rather
 *  than a silent zero. */
#if I2S_SAMPLE_RATE_HZ == 96000
#define SAI_FREQUENCY QUASAR_SAI_AUDIO_FREQUENCY_96K
#elif I2S_SAMPLE_RATE_HZ == 48000
#define SAI_FREQUENCY QUASAR_SAI_AUDIO_FREQUENCY_48K
#elif I2S_SAMPLE_RATE_HZ == 32000
#define SAI_FREQUENCY QUASAR_SAI_AUDIO_FREQUENCY_32K
#elif I2S_SAMPLE_RATE_HZ == 16000
#define SAI_FREQUENCY QUASAR_SAI_AUDIO_FREQUENCY_16K
#elif I2S_SAMPLE_RATE_HZ == 8000
#define SAI_FREQUENCY QUASAR_SAI_AUDIO_FREQUENCY_8K
#else
#error "I2S_SAMPLE_RATE_HZ is not a rate the SAI can generate as master"
#endif
/* The I2S bit depth will be shared by all audio streams.
 * Packing Audio processing is required if a stream uses a different bit depth.
 */
#define I2S_BIT_DEPTH MAIN_CHANNEL_BIT_DEPTH
/* I2S DMA bit depth is defined by the capabilities of the DMA transfer.
 * The DMA can transport data on either a byte (8-bit), a half-word (16-bit) or a word (32-bit)
 * Packing Audio processing is required if a stream uses a bit depth smaller than the DMA bit depth.
 */
#define I2S_DMA_BIT_DEPTH (((I2S_BIT_DEPTH) <= 8) ? 8 : (((I2S_BIT_DEPTH) <= 16) ? 16 : (32)))
/* Latency induced by the codec's ADC and DAC. */
#define CODEC_LATENCY_MS 1

/* **** USB Settings. **** */
/* Number of extra packets to buffer when receiving from USB FS. */
#define MAIN_CHANNEL_USB_FS_PRODUCER_BUFFERING (((MAIN_CHANNEL_SAMPLE_RATE_HZ / 1000) / MAIN_CHANNEL_SAMPLE_COUNT))

#endif /* SAC_CFG_H_ */
