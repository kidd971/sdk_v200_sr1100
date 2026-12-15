/** @file  swc_cfg.h
 *  @brief Application specific configuration constants for the SPARK Wireless Core.
 *
 *  @copyright Copyright (C) 2026 SPARK Microsystems International Inc. All rights reserved.
 *  @license   This source code is proprietary and subject to the SPARK Microsystems
 *             Software EULA found in this package in file EULA.txt.
 *  @author    SPARK FW Team.
 */
#ifndef SWC_CFG_H_
#define SWC_CFG_H_

#ifdef __cplusplus
extern "C" {
#endif

/* CONSTANTS ******************************************************************/
/* Sets the output power configuration for transmitting data. */
#define TX_DATA_PULSE_COUNT 1
#define TX_DATA_PULSE_WIDTH 6
#define TX_DATA_PULSE_GAIN  1

/* Sets the output power configuration for transmitting acknowledgment. */
#define TX_ACK_PULSE_COUNT 1
#define TX_ACK_PULSE_WIDTH 6
#define TX_ACK_PULSE_GAIN  1

/* Input power configuration. */
#define RX_ACK_PULSE_COUNT  1 /* Pulses configuration of received ACK frames */
#define RX_DATA_PULSE_COUNT 1 /* Pulses configuration of received data frames */

/* SWC queue size. */
#define SWC_QUEUE_SIZE 2

/* Schedule configuration. */
/* -DPROFILER_TIMESLOT_US: a longer slot leaves a slow host MCU room to finish, so the sweep completes
 * and reports a figure where at 1000 us it would overrun and hang on the first payload size.
 */
#ifndef PROFILER_TIMESLOT_US
#define PROFILER_TIMESLOT_US 1000
#endif
#define TIMESLOT_SIZE     PROFILER_TIMESLOT_US
#define SCHEDULE         {TIMESLOT_SIZE}
#define TIMESLOTS         {SWC_MAIN_TIMESLOT(0)}

#define BIDIR_SCHEDULE    {TIMESLOT_SIZE, TIMESLOT_SIZE}
#define BIDIR_TIMESLOTS_0 {SWC_MAIN_TIMESLOT(0)}
#define BIDIR_TIMESLOTS_1 {SWC_MAIN_TIMESLOT(1)}

/* Channels */
#define CHANNEL_FREQ     {163, 171, 179, 187, 195}
#define CHANNEL_SEQUENCE {0, 1, 2, 3, 4}

/* Packet transmission frequency in us over the air, ensuring alignment with the radio's schedules. */
#define PACKET_GENERATION_FEQUENCY_US (TIMESLOT_SIZE / 2)

/* The maximum payload size depends on the radio type. */
/* The sweep doubles from MIN and clamps at MAX: 2, 4, ... 128, 250 is 8 sizes; 2 ... 64 is 6.
 * -DPROFILER_MAX_PAYLOAD and -DPROFILER_PAYLOAD_SIZE_COUNT go together -- the count sizes the stats
 * arrays and picks the last row for the SPI-per-byte fit, so the assert below refuses a pair out of
 * step instead of overrunning the array or fitting against an empty row.
 */
#ifndef PROFILER_MAX_PAYLOAD
#define PROFILER_MAX_PAYLOAD 250
#endif
#ifndef PROFILER_PAYLOAD_SIZE_COUNT
#define PROFILER_PAYLOAD_SIZE_COUNT 8
#endif
#define PAYLOAD_SIZE_COUNT    PROFILER_PAYLOAD_SIZE_COUNT
#define MIN_PAYLOAD_SIZE_BYTE 2
#define MAX_PAYLOAD_SIZE_BYTE PROFILER_MAX_PAYLOAD
_Static_assert((PAYLOAD_SIZE_COUNT >= 2) &&
               ((MIN_PAYLOAD_SIZE_BYTE << (PAYLOAD_SIZE_COUNT - 1)) >= MAX_PAYLOAD_SIZE_BYTE) &&
               ((MIN_PAYLOAD_SIZE_BYTE << (PAYLOAD_SIZE_COUNT - 2)) < MAX_PAYLOAD_SIZE_BYTE),
               "PROFILER_PAYLOAD_SIZE_COUNT must be the number of doublings from 2 bytes to PROFILER_MAX_PAYLOAD");
/* Number of processing time measurements for each payload size. */
#define AVERAGE_LENGTH 1000
/* Maximum consecutive transmission fail on the last packet before considering that the other device disconnected. */
#define MAX_LAST_PKT_FAIL 4

/* Network parameters. */
#define COORDINATOR_ADDRESS 0x34
#define NODE_ADDRESS        0x12
#define PAN_ID              0x66

#ifdef __cplusplus
}
#endif

#endif /* SWC_CFG_H_ */
