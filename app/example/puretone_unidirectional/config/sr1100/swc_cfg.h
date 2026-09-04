/** @file  swc_cfg.h
 *  @brief Configuration constants for the SPARK Wireless Core.
 *
 *  @copyright Copyright (C) 2026 SPARK Microsystems International Inc. All rights reserved.
 *  @license   This source code is proprietary and subject to the SPARK Microsystems
 *             Software EULA found in this package in file EULA.txt.
 *  @author    SPARK FW Team.
 */
#ifndef SWC_CFG_H_
#define SWC_CFG_H_

/* CONSTANTS ******************************************************************/
/* Defines the size of the SWC queues. */
#define SWC_QUEUE_SIZE 2
/* Maximum channel number. */
#define MAX_CHANNEL_NUMBER 5
/* Pulse count for SR1100. */
#define SR1100_PULSE_COUNT 1

/* Inter-symbol interference mitigation level, applied to both roles through swc_node_cfg_t.
 *
 * Naming it here makes it a knob instead of an accident: swc_node_cfg_t was zero-initialised,
 * which gave SWC_ISI_MITIG_0 implicitly. Higher levels insert pauses between symbols and
 * lengthen the preamble accordingly, so they cost airtime.
 *
 * Level 1 is what SPARK's shipping demo runs on both roles. Level 2 helped close-range
 * obstruction on the older configuration: obstruction is a non-line-of-sight case, so the direct
 * path is gone and what arrives is reflections, packets landing corrupted rather than missing --
 * rx_rej climbing while rx_ok holds is the signature -- and that is what ISI mitigation is for.
 *
 * Level 1 is the value in force here, and the reason is dual radio: level 2 does not work with
 * two radios at all. Measured on the u5a5 with the headset application, a dual-radio node at
 * level 2 carries no audio -- only fallback mode 3 comes up, and only sometimes -- while the
 * same build at level 1 or level 0 runs normally. The pristine vendor tree at v2.4.0-rc2 runs
 * dual radio fine, and NODE_ISI_MITIG is the single line by which our swc_cfg.h differs from
 * theirs, so this is ours and not a vendor regression.
 *
 * The mechanism is the one described under level 3 below, arriving a level early. ISI
 * mitigation lengthens the preamble, the preamble belongs to the connection, and a dual-radio
 * schedule is tighter than a single-radio one -- so on two radios, level 2 behaves the way
 * level 3 behaves on one. That only mode 3 survives is the tell: it is the rung with the
 * smallest payload.
 *
 * Level 2 was previously in force, and it was the right choice at the time: on a SINGLE radio
 * it is what the near field needs, and level 1 was measured on this ladder with the
 * close-range dropouts coming back. What changed is not the measurement but the mechanism
 * available. Two antennas see different multipath, so dual radio attacks close-range
 * obstruction a different way than lengthening symbols does, and the pair of them at level 1
 * was measured to hold the near field -- 24 kHz stereo, dual radio, no dropouts under
 * obstruction. So the trade-off between near-field performance and dual radio dissolved
 * rather than having to be decided.
 *
 * This is why puretone_headset still defaults to level 2 and this application does not. That
 * line ships single radio, where level 2 is correct and there is nothing to conflict with.
 * The two defaults disagreeing is deliberate; do not "fix" it by aligning them.
 *
 * Level 2 was also briefly set to 1 once before, for an unrelated reason, while the crash
 * under sustained long-range obstruction was being chased -- the theory being that its longer
 * preamble did not fit beside a mode 3 the wider accumulator had grown to 100 B. That was the
 * right diagnosis and the wrong lever: taking mode 3 back to 54 B fixed the crash and let
 * level 2 stay at the time. Mentioned so the history is not mistaken for this decision.
 *
 * Level 3 does not work here, and not by a small margin: it crackles with no obstruction at
 * all. The preamble belongs to the connection, not to a fallback mode, so it has to fit the
 * largest payload on the ladder inside a 250 us slot, and at level 3 it no longer reliably
 * does. Note the failure is audible corruption at the TOP of the ladder, not the red LED at
 * init that an unaffordable setting gives -- it boots and links, then sounds wrong.
 *
 * Level 2 only pays off alongside the wider accumulator on the bottom rungs. Either one alone
 * left the dropouts unchanged: ISI raises the odds of decoding a single attempt through
 * multipath, the accumulator supplies enough attempts for those odds to cash in.
 *
 * Must be identical on the coordinator and the node: it changes the preamble both ends use to
 * find each other. A mismatched pair does not link, and that failure looks exactly like the
 * dual-radio one above, so flash both ends together when changing it. Overridable per build
 * (-DNODE_ISI_MITIG=SWC_ISI_MITIG_2) for an A/B arm. */
#ifndef NODE_ISI_MITIG
#define NODE_ISI_MITIG SWC_ISI_MITIG_1
#endif

/* Forward error correction ratio for every connection, both roles.
 *
 * 2026-09-03. This application has always passed SWC_FEC_1_2_5_0 -- ratio 1.25 -- to
 * swc_connection_set_fec_ratio() on every connection, inherited from the SDK example it was
 * derived from. swc_api.h records that the value used when the function is NOT called is
 * SWC_FEC_1_5_0_0, ratio 1.50. So the application has been running with LESS redundancy than the
 * library's own default for as long as it has existed, and nothing in the tree records that as a
 * decision.
 *
 * It was measured, by accident. The corrected core A/B added modulation and FEC to the vendor's
 * audio_unidirectional example on the belief that the example was missing them; the modulation it
 * was given, SWC_MOD_IOOK, is what the library already defaults to and so changed nothing, but
 * the FEC took the example DOWN from its default 1.50 to 1.25. Both SDK versions then started
 * dropping inside 3 m, against 5 m before the change. That is roughly two metres of range for one
 * step of FEC ratio, on this board, in this room -- the first knob in the whole investigation
 * that has been shown on hardware to move the drop-out distance at all.
 *
 * The SPARK audio demo also runs 1.25 and still reaches 8 m, so 1.25 is not fatal in itself and
 * this is not the difference between the two firmwares. What the measurement says is narrower and
 * still useful: this application is short of margin, and this is the one direction known to
 * produce more of it.
 *
 * Cost. Higher ratios add redundancy, so the on-air frame grows and the preamble has less of the
 * 250 us timeslot to sit in. That budget is set by the connection's max_payload_size, not by what
 * a given rung actually sends, so the headroom is largest when the ladder is pinned and
 * FALLBACK_PIN_SHRINK_PAYLOAD hands the connection the pinned rung's size. Raising this at the
 * top of the ladder with 242 B reserved is where it will run out first, and the failure mode to
 * expect there is audible corruption rather than an error at init -- the same shape ISI level 3
 * produced.
 *
 * Applies to EVERY connection on both roles, and it has to. The first version of this knob moved
 * the audio connection alone, to keep the arm to one variable; that build failed at init with
 * SWC_ERR_NON_MATCHING_SAME_TIMESLOT_CONN_FIELD, error -44. The audio and data connections share
 * the same timeslots -- both are handed the role's whole timeslot array -- and the core requires
 * connections sharing a slot to agree on the frame fields, FEC among them. The SPARK audio demo
 * never meets this because it applies network.fec_ratio to every connection it builds, through
 * wireless_common_init_connection(). So "audio only" is not available here, and the data
 * connection moves with it.
 */
#ifndef CONN_FEC_RATIO
#define CONN_FEC_RATIO SWC_FEC_1_2_5_0
#endif

/* Duration of every timeslot in the schedule, in microseconds.
 *
 * 2026-09-04. Both this application and the SPARK audio demo run 21 slots of 250 us -- verified
 * cell by cell in section 10 of the ledger, along with the rest of the radio and MAC layer -- so
 * this is NOT an alignment item. It is a diagnostic knob, and one of the few remaining ways to
 * change the physical link without changing any value the demo also sets.
 *
 * What a longer slot buys. The preamble has to fit in the slot alongside the frame, and the frame
 * is sized from the connection max_payload_size rather than from what a given rung actually
 * sends. That budget is what makes ISI level 3 fail as audible corruption at the top of the
 * ladder, and it is why the 1.50 FEC arm has a frame that may not fit. 300 us is 20 percent more
 * room for all of it.
 *
 * What it costs. The cycle grows from 21 x 250 = 5250 us to 21 x 300 = 6300 us, so the
 * coordinator 20 slots go from 3810 transmit opportunities a second to 3175 -- the number the
 * [DG] line reports as idle/s. The audio packet rate is set by the SAC producer, not by the
 * schedule, so at rung 4 600 pkt/s there is still ample room; what shrinks is retransmission
 * attempts per packet, from about 6.35 to 5.29. That is a real loss of robustness pulling against
 * the extra preamble room, and the two are not separable in one measurement.
 *
 * BOTH ROLES MUST AGREE. The schedule is the frame both ends count slots against; a mismatched
 * pair does not link at all, and that looks like a pairing failure rather than a timing one.
 */
#ifndef TIMESLOT_US
#define TIMESLOT_US 250
#endif

/* Specifies the schedule configuration. */
// clang-format off
#define SCHEDULE \
    { \
        TIMESLOT_US, TIMESLOT_US, TIMESLOT_US, TIMESLOT_US, TIMESLOT_US, \
        TIMESLOT_US, TIMESLOT_US, TIMESLOT_US, TIMESLOT_US, TIMESLOT_US, \
        TIMESLOT_US, TIMESLOT_US, TIMESLOT_US, TIMESLOT_US, TIMESLOT_US, \
        TIMESLOT_US, TIMESLOT_US, TIMESLOT_US, TIMESLOT_US, TIMESLOT_US, \
        TIMESLOT_US, \
    }
#define COORD_TIMESLOTS                                                                                                       \
    {                                                                                                                         \
        SWC_MAIN_TIMESLOT(0),  SWC_MAIN_TIMESLOT(1),  SWC_MAIN_TIMESLOT(2),  SWC_MAIN_TIMESLOT(3),  SWC_MAIN_TIMESLOT(4),   \
        SWC_MAIN_TIMESLOT(5),  SWC_MAIN_TIMESLOT(6),  SWC_MAIN_TIMESLOT(7),  SWC_MAIN_TIMESLOT(8),  SWC_MAIN_TIMESLOT(9),   \
        SWC_MAIN_TIMESLOT(10), SWC_MAIN_TIMESLOT(11), SWC_MAIN_TIMESLOT(12), SWC_MAIN_TIMESLOT(13), SWC_MAIN_TIMESLOT(14),  \
        SWC_MAIN_TIMESLOT(15), SWC_MAIN_TIMESLOT(16), SWC_MAIN_TIMESLOT(17), SWC_MAIN_TIMESLOT(18), SWC_MAIN_TIMESLOT(19),  \
    }

#define NODE_TIMESLOTS                                                                                                        \
    {                                                                                                                         \
                                                                                          SWC_MAIN_TIMESLOT(20),              \
    }
// clang-format on

/* Channels. */
#define CHANNEL_FREQ     {164, 174, 184, 194}
#define CHANNEL_SEQUENCE {0, 1, 2, 3}

/* CCA settings.
 *
 * try_count is how many times the radio re-checks for a clear channel before giving up, and the
 * give-up action on this connection is SWC_CCA_ABORT_TX -- the packet is dropped, not delayed.
 * At 2 tries the whole assessment lasts about 9 us, so a channel that is busy for longer than
 * that costs an audio packet.
 *
 * MEASURED AND RULED OUT as the cause of the close-range dropouts. Do not re-run that
 * experiment without a reason: raising it was tried precisely because the SDK example's 2 looked
 * out of place beside the fallback levels in swc_cfg_coord.h, and because the demo appeared to
 * use 14. The statistics settled it -- under close-range obstruction the node's rx_rej climbs,
 * not the coordinator's cca_fail.
 *
 * Two numbers in that paragraph were wrong and are corrected below: the demo's 14 and the
 * fallback levels' 7/13/14/14 were both read off mode 0, the bidirectional headset. Neither
 * described this application. The measurement stands regardless -- it was about which counter
 * moves, not about how large the try count is.
 *
 * That distinction is the useful part. CCA is about the channel being occupied and its failure
 * drops the packet before it is sent; a rejected packet was sent, arrived, and could not be
 * decoded through multipath. Close-range obstruction is the second kind by construction -- the
 * direct path is blocked and what reaches the antenna is reflections at different delays, which
 * is inter-symbol interference -- so it is answered by ISI mitigation and by nothing else here.
 * It also explains why every retransmission increase left the near field unchanged: each retry
 * of a smeared packet is smeared the same way.
 *
 * Overridable, so putting 2 or 14 back for a comparison costs no edit.
 *
 * 2026-09-02: now 4, which is the demo's value for the mode this application actually
 * corresponds to. The 14 quoted above is APP_MODE_HEADSET, mode 0, which is bidirectional; the
 * unidirectional counterpart is APP_MODE_HEADPHONE, mode 1, and its main audio connection asks
 * for 4 with the same 96 retry time already set here. So the gap to the reference was two steps,
 * not twelve, and the earlier reading overstated it.
 *
 * Expected to change nothing. cca_fail was measured at 0 at both failure distances, which closes
 * this line before the change is made -- it is being aligned so the difference is ruled out by
 * measurement rather than left as an argument. See MD/demo_align_test_log.md. */
#define MAIN_CHANNEL_SWC_CCA_AUDIO_RETRY_TIME 96 /* 4.688 us CCA intervals. */
#ifndef MAIN_CHANNEL_SWC_CCA_AUDIO_TRY_COUNT
#define MAIN_CHANNEL_SWC_CCA_AUDIO_TRY_COUNT 4
#endif

#define MAIN_CHANNEL_SWC_CCA_DATA_RETRY_TIME  160 /* 7.813 us CCA intervals. */
#define MAIN_CHANNEL_SWC_CCA_DATA_TRY_COUNT   15

#define MAIN_CHANNEL_SWC_CCA_FB_TRY_COUNT     15

#endif /* SWC_CFG_H_ */
