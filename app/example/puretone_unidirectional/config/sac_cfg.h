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
/* Overridable together with the five per-mode values below: the cap and the values it caps have
 * to move as a set, or a mode asks for more than the consumer queue was sized to hold. The
 * demo's mode 1 runs 15 ms here. */
#ifndef MAIN_CHANNEL_MAX_LATENCY_MS
#define MAIN_CHANNEL_MAX_LATENCY_MS 40
#endif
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
/* All five are overridable so the demo's ladder (4 / 6 / 8 / 10 / 15 ms) can be copied as a set.
 * Copying only the bottom rung's would leave rung 3 asking for 40 ms against a 15 ms cap. */
#ifndef MAIN_CHANNEL_FBK_0_LATENCY_MS
#define MAIN_CHANNEL_FBK_0_LATENCY_MS 5
#endif
#ifndef MAIN_CHANNEL_FBK_1_LATENCY_MS
#define MAIN_CHANNEL_FBK_1_LATENCY_MS 7
#endif
#ifndef MAIN_CHANNEL_FBK_2_LATENCY_MS
#define MAIN_CHANNEL_FBK_2_LATENCY_MS 10
#endif
#ifndef MAIN_CHANNEL_FBK_3_LATENCY_MS
#define MAIN_CHANNEL_FBK_3_LATENCY_MS 40
#endif
/* Overridable so the demo's value (15 ms) can be tried without touching the shipped one.
 * demo mode 1 runs 4 / 6 / 8 / 10 / 15 across the five rungs; this is the last of those. */
#ifndef MAIN_CHANNEL_FBK_4_LATENCY_MS
#define MAIN_CHANNEL_FBK_4_LATENCY_MS 40
#endif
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
 *  Defined here, in the config both roles include, rather than in one of them. Both ends
 *  have to agree about it: the coordinator decides what goes on the air, but the node holds
 *  its own fallback instance and its own starting mode, and a node that begins at 96 kHz
 *  while the coordinator will never send it is wrong from the first instant -- visibly so,
 *  since that is the mode its console reports until the first packet arrives.
 */
/** @brief Stay on the bottom rung once the ladder reaches it, instead of recovering upward.
 *
 *  TEMPORARY. Wanted now because a link that has already fallen to 24 kHz tends to climb,
 *  fail and fall again, and the oscillation is worse to listen to than the bottom rung is.
 *
 *  Remove this when the reason for the climbing-and-failing is fixed rather than when it
 *  stops being noticed -- that is the condition, and it is written here so the switch has an
 *  exit and not just a birthday. On the u535 the underlying reason is most likely the arrival
 *  deficit in MD/u535_ldo_rx_deficit.md; on a board without that deficit this switch may never
 *  do anything at all.
 *
 *  Only the coordinator reads it. The node follows the mode in the received header and has no
 *  say -- see the RX branch of sac_fallback.c.
 *
 *  Pinning is deliberately conditional on the peer being present; see fallback_hold_handler().
 */
#ifndef FALLBACK_PIN_AT_BOTTOM
#define FALLBACK_PIN_AT_BOTTOM 1
#endif

#ifndef MAIN_CHANNEL_ALLOW_96K
#define MAIN_CHANNEL_ALLOW_96K 0
#endif

/** @brief Pin the ladder to one rung at startup and leave it there. -1 is off.
 *
 *  Values are SAC fallback mode indices: 0 = 96k 24-bit, 1 = 48k 24-bit, 2 = 48k 16-bit,
 *  3 = 48k ADPCM, 4 = 24k ADPCM. -1 leaves the automatic algorithm alone, which is the default
 *  and the shipping behaviour.
 *
 *  Only the coordinator reads it. The node follows the mode carried in the transmitted header,
 *  so pinning this side pins the whole main-channel path -- the same property SINE_INJECT_DG
 *  relies on.
 *
 *  Why this exists rather than pressing the button five times: change_fallback_state() cycles
 *  and does not survive a reset, and a range walk that has to be re-armed after every power
 *  cycle is a range walk that will eventually be measured un-armed. It also has to be set
 *  before the first packet, because the interesting question is what the link does on the way
 *  out, not after a person notices and intervenes.
 *
 *  What pinning buys, beyond the measurement: it collapses the alignment surface. With only one
 *  rung ever in use, every per-rung value on the rungs above stops mattering -- their payload
 *  sizes, accumulator ratios, latencies, and the SAC thresholds that decide when to move
 *  between them, since manual mode never evaluates those. It also bypasses the ladder freeze
 *  and the bottom-rung pin in fallback_hold_handler(), which return early when the state is not
 *  FALLBACK_AUTO.
 *
 *  And it dissolves the one item this application could not align at all. The demo runs its
 *  bottom two rungs on PHY preset 1, which swc_api.c defines as preset 0 plus SWC_ISI_MITIG_2,
 *  and v2.4.0's swc_connection_fallback_cfg_t has no presets[] field to copy that with. But
 *  per-rung ISI only matters when there is more than one rung: pinned to rung 4, a global
 *  -DNODE_ISI_MITIG=SWC_ISI_MITIG_2 is exactly what the demo runs there.
 */
/** @brief Extra packets of producer-queue buffering on the I2S path.
 *
 *  The demo's dongle.c uses PRODUCER_QUEUE_BUFFERING = 3 and applies it unconditionally; this
 *  application adds buffering only on the USB path and runs the I2S producer at
 *  SAC_MIN_PRODUCER_QUEUE_SIZE. Overridable so the demo's depth can be tried on its own.
 */
#ifndef MAIN_CHANNEL_I2S_PRODUCER_BUFFERING
#define MAIN_CHANNEL_I2S_PRODUCER_BUFFERING 0
#endif

/** @brief Use the demo's mode 1 thresholds for rung 4's entry and recovery.
 *
 *  Ledger item M. Note what the demo does NOT set: it leaves
 *  cca_good_fail_count_threshold_perc at sac_fallback_mode_get_defaults() on this rung, where
 *  this application sets 60. Copying the three values it does set while leaving the fourth in
 *  place would not be copying its configuration, so the switch skips that line entirely.
 *
 *  Dead while the ladder is pinned -- manual mode never evaluates entry or recovery -- so this
 *  only matters to a build that is measured free-running.
 */
#ifndef FBK4_THRESHOLDS_DEMO
#define FBK4_THRESHOLDS_DEMO 0
#endif

#ifndef FALLBACK_PIN_MODE
#define FALLBACK_PIN_MODE -1
#endif

/** @brief Shrink the audio connection's max payload to the pinned rung's size.
 *
 *  Only meaningful with FALLBACK_PIN_MODE set; ignored otherwise.
 *
 *  swc_connection_cfg_t.max_payload_size is normally the TOP rung's size, because the
 *  connection has to be able to carry any rung. The preamble belongs to the connection rather
 *  than to a fallback mode, so it is sized to fit that largest payload inside a 250 us slot --
 *  which is why ISI level 3 fails as audible corruption at the top of the ladder rather than as
 *  an error at init.
 *
 *  Pinned to one rung, mode 0's reservation is for a packet that will never be sent. Handing the
 *  connection the largest FALLBACK payload instead gives the preamble the difference back, which
 *  is the headroom a higher ISI level needs.
 *
 *  It cannot go lower than that. The four-rung ladder is registered on the same connection with
 *  thresholds of 206 / 138 / 54 / 48, and a connection declaring a maximum below its own largest
 *  rung is rejected -- SWC_ERR_PAYLOAD_TOO_BIG. Handing it the pinned rung's 48 B stopped the
 *  coordinator from coming up at all, which the node reported as "stored pair did not answer".
 *  fallback_thresholds[0] is the floor, and it happens to sit under the demo's 218 B, so it is
 *  still enough to answer the question.
 *
 *  Set to 0 to keep the full-size connection while still pinning, if a build stops linking or
 *  the init assert fires -- that isolates the payload change from the pin.
 */
#ifndef FALLBACK_PIN_SHRINK_PAYLOAD
#define FALLBACK_PIN_SHRINK_PAYLOAD 1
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
