/** @file  puretone_unidirectional_node.c
 *  @brief This application creates a puretone unidirectional audio stream at 96kHz/24-bit depth from the audio
 *         interface of the Coordinator to the audio interface of the Node. It utilizes multiple fallback modes to
 *         reduce audio quality down to 48 kHz ADPCM to preserve link quality under varying conditions. Additionally,
 *         there is a bidirectional link for user data and link margin, which supports dynamic fallback updates.
 *
 *  @copyright Copyright (C) 2026 SPARK Microsystems International Inc. All rights reserved.
 *  @license   This source code is proprietary and subject to the SPARK Microsystems
 *             Software EULA found in this package in file EULA.txt.
 *  @author    SPARK FW Team.
 */

/* INCLUDES ******************************************************************/
#include <stdio.h>

#include "pairing_api.h"
#include "pairing_cfg.h"
#include "puretone_unidirectional_facade.h"
#include "sac_api.h"
#include "sac_cdc.h"
#include "sac_cfg.h"
#include "sac_compression.h"
#include "sac_dummy_endpoint.h"
#include "sac_endpoint_swc.h"
#include "sac_fallback.h"
#include "sac_fallback_gate.h"
#include "sac_hal_facade.h"
#include "sac_mute_on_underflow.h"
#include "sac_mute_packet.h"
#include "sac_packing.h"
#include "sac_sample_accumulator.h"
#include "sac_src_cmsis.h"
#include "sac_stats.h"
#include "sac_utils.h"
#include "sac_volume.h"
#include "swc_api.h"
#include "fw_version.h"
#include "at_cmd_core.h"
#include "at_cmd_core_facade.h"
#include "puretone_link_data.h"  /* user_data_t: the wire format, shared with the coordinator */
#include "reconnect_store.h"
#include "swc_cfg.h"
#include "swc_cfg_node.h"
#include "swc_stats.h"
#include "swc_utils.h"

/* CONSTANTS ******************************************************************/
/* Total memory needed for the Audio Core.
 *
 * Raised with the bottom rungs' latency. The queues are sized in packets --
 * (sample_rate * (target_ms - codec_ms)) / (sample_count * 1000) -- so 15 -> 40 ms takes the
 * deepest queue from ~33 packets to ~93, and every one of them is a buffer out of this pool.
 * Deliberately generous: the pool is a fixed array, so running short is not a degradation but an
 * init failure, and print_stats() now reports what is actually allocated -- trim this to the
 * measured figure rather than to a calculation. */
#define SAC_MEM_POOL_SIZE 110000
/* Clock drift compensation by resampling instead of by trimming PLL2.
 *
 * The stock CDC (sac_cdc_pll, behind sac_facade_cdc_processing_init()) corrects drift by moving
 * PLL2's FRACN, and PLL2 is the SAI kernel clock and the MCLK we output. That only reaches the
 * playback rate when whoever generates BCLK/LRCLK is clocked from that PLL: true for an HS that is
 * I2S master, and for the u5a5 HS whose MAX98091 runs off our MCLK. It is not true for an HS that
 * is I2S slave to a host running its own crystal -- setting H, whose BT SoC does not derive I2S
 * from our MCLK (confirmed 2026-10-20). There the trim moves nothing, the queue walks at the ppm
 * difference between the two hosts' crystals, and every sample presents as periodic crackle,
 * stutter or silence of a severity that differs from pair to pair.
 *
 * Default: on for a codec-less HS that is I2S slave, which is exactly that topology. A u5a5 whose
 * I2S is muxed to an external host has the same problem and can take -DHS_CDC_RESAMPLE=1. Only
 * the HS reads this, so a pair need not agree on it. */
#ifndef HS_CDC_RESAMPLE
#if NO_CODEC && !(defined(I2S_MASTER_MODE) && (I2S_MASTER_MODE) == 1)
#define HS_CDC_RESAMPLE 1
#else
#define HS_CDC_RESAMPLE 0
#endif
#endif
#if HS_CDC_RESAMPLE
/* Worst-case drift to absorb: two independent hosts, each a few tens of ppm, with margin. Sets the
 * averaging window via sac_cdc_calculate_queue_average_size(); too low and the CDC corrects more
 * slowly than the queue drains. Same figure as audio_bidirectional, which also resamples. */
#ifndef HS_CDC_MAX_DRIFT_PPM
#define HS_CDC_MAX_DRIFT_PPM 100
#endif
#endif
/* Total memory needed for the Wireless Core. */
#define SWC_MEM_POOL_SIZE 10500
/* The data connection supports up to 16 bytes. */
/* MAX_DATA_PAYLOAD_SIZE comes from puretone_link_data.h, next to the struct it has to hold. */

/** @brief How long to wait for the stored peer before giving up on a silent reconnect, ms.
 *         Same value as the coordinator's, on purpose. */
#ifndef RECONNECT_TIMEOUT_MS
#define RECONNECT_TIMEOUT_MS 3000
#endif

/** @brief Answer a failed reconnect, or any spell of being unpaired, by pairing again, ms.
 *
 *  0, the default from 2026-12-10, is the wait-forever behaviour rc7 shipped; 3000 was the
 *  default from v2.4.1_rc8 to v2.4.2_rt03. Keep it equal to the coordinator's -- both ends or
 *  neither -- and change it here, not per preset. The full account is at the same macro in
 *  puretone_unidirectional_coord.c.
 */
#ifndef BOOT_RECONNECT_REPAIR_MS
#define BOOT_RECONNECT_REPAIR_MS 0
#endif

/** @brief Extra time the restored link is kept open after RECONNECT_TIMEOUT_MS, before pairing, ms.
 *         The full account is at the same macro in puretone_unidirectional_coord.c. */
#ifndef BOOT_RECONNECT_GRACE_MS
#define BOOT_RECONNECT_GRACE_MS 0
#endif

/** @brief Attempt the stored pairing at boot (1), or ignore it and pair on every boot (0).
 *
 *  1: reconnect the stored peer, pair only when there is no record. Keep it equal to the coordinator's -- both ends or neither. The full
 *  account is at the same macro in puretone_unidirectional_coord.c.
 */
#ifndef BOOT_RECONNECT_ENABLE
#define BOOT_RECONNECT_ENABLE 1
#endif

/** @brief Who starts the link: this firmware by itself (0), or the host over AT (1).
 *
 *  The full account is at the same macro in puretone_unidirectional_coord.c. 1 forces
 *  BOOT_RECONNECT_REPAIR_MS to 0: nothing is automatic once the host is in charge.
 */
#ifndef HOST_LINK_CONTROL
#define HOST_LINK_CONTROL 0
#endif
#if HOST_LINK_CONTROL
#undef BOOT_RECONNECT_REPAIR_MS
#define BOOT_RECONNECT_REPAIR_MS 0
#endif

/** @brief Start pairing again this long after a pairing attempt ends without a peer, ms.
 *         The full account is at the same macro in puretone_unidirectional_coord.c. */
#ifndef PAIR_RETRY_MS
#define PAIR_RETRY_MS 2000
#endif
#if HOST_LINK_CONTROL
#undef PAIR_RETRY_MS
#define PAIR_RETRY_MS 0
#endif
/* The delay auto_repair_tick() waits; 0 compiles it out. */
#define AUTO_REPAIR_MS (BOOT_RECONNECT_REPAIR_MS ? BOOT_RECONNECT_REPAIR_MS : PAIR_RETRY_MS)

/** @brief How long without a packet from the coordinator before the link counts as down.
 *
 *  The coordinator's data_callback() sends one every DATA_TX_PERIOD_MS unconditionally, so
 *  this is 20 consecutive misses.
 */
#define COORD_RX_TIMEOUT_MS 200
/* Length of the statistics array used for terminal display. */
#define STATS_ARRAY_LENGTH 3000
/* Period for data transmission timer in ms. */
#define DATA_TX_PERIOD_MS 10
/* Size of the buffer used to print errors. */
/* Certification-mode heartbeat: the status LED toggles this often, so ~2 Hz blink. */
#define CERTIF_LED_TOGGLE_MS 250
#define ERROR_MESSAGE_BUFFER_SIZE 120
/* Interval to print statistics in ms. */
/* Bring the receiver up on the calibration saved in the radio's NVM as well as the fresh one.
 * SPARK's audio demo does; the SDK example this app came from does not. */
/** @brief DIAGNOSTIC: pin multi-radio selection instead of letting the algorithm choose.
 *
 *  0 = leave it alone (SWC_MULTI_RADIO_SELECT_MODE_ALGO, the default), 1 = always radio 1,
 *  2 = always radio 2. Only has any effect on a dual-radio build; the call is not even
 *  compiled otherwise, so the default costs nothing and changes nothing.
 *
 *  It exists to cut one question in half. A dual-radio node receives almost nothing on this
 *  board while either radio ALONE works, and both radios are demonstrably alive -- the
 *  liveness counters run within 1% of each other. That leaves two candidates: the dual-radio
 *  schedule and initialisation, or the algorithm that picks which radio to believe. Pinning
 *  the selection keeps everything about the dual build except the choosing:
 *
 *    pinned and it works   -> the schedule and init are fine, the selection algorithm is not
 *    pinned and it fails   -> the fault is earlier than selection
 *
 *  Neither answer is available from a single-radio build, because that one also drops the
 *  second radio's initialisation, its timeslot behaviour and the multi-radio timer.
 */
#ifndef MULTI_RADIO_FORCE
#define MULTI_RADIO_FORCE 0
#endif

#ifndef RADIO_USE_SAVED_CALIB
#define RADIO_USE_SAVED_CALIB false
#endif
#define PRINT_INTERVAL_MS 1000
/* The stock statistics block is about thirty lines a second, which is unreadable while listening
 * for a dropout that lasts a few tens of milliseconds. Set to 1 to get it back; the compact line
 * carries the counters that separate the failure modes and nothing else. */
#ifndef STATS_VERBOSE
#define STATS_VERBOSE 0
#endif

/* HEARTBEAT_DOT=1: the console carries one "." a second and nothing else -- the statistics line is
 * replaced, not joined, so a stopped dot is unmistakable.
 *
 * For telling WHICH end hung. The dot is printed from the main loop whether or not the device is
 * paired, so it stopping means this MCU is no longer running its loop (a fault handler, a blocked
 * call, an interrupt that never returns); it continuing while the link stays down means this end
 * is alive and the wedge is in the radio or on the other side. The statistics line cannot answer
 * that: it stops by design the moment the device is not paired. Lab arm, off by default; on the
 * u535 setting-H presets it also needs -DCONSOLE_SILENT=0 or there is no console to print on. */
#ifndef HEARTBEAT_DOT
#define HEARTBEAT_DOT 0
#endif

/* RESET_CAUSE_REPORT=1: this headset's reset cause, uptime and last recorded fault go to the DG in
 * user_data_t.battery_pct, a nibble a packet; the fatal handlers below record and restart instead
 * of halting; and the watchdog runs. The full account is at the same macro in
 * puretone_unidirectional_coord.c. */
#ifndef RESET_CAUSE_REPORT
#define RESET_CAUSE_REPORT 0
#endif
#if RESET_CAUSE_REPORT && HEARTBEAT_DOT
#error "RESET_CAUSE_REPORT and HEARTBEAT_DOT both carry their value in user_data_t.battery_pct; build one or the other"
#endif

#if HEARTBEAT_DOT
/* The main loop's heartbeat as the DG sees it: 1..100, stepped twice a second by the loop and
 * carried in user_data_t.battery_pct, which nothing in this application reads or writes. The
 * headset's UART is not reachable on the bench that needs this, so the DG prints for both ends.
 * The packet itself goes out from the data timer's interrupt, which is the point: a headset whose
 * loop has stopped but whose interrupts still run keeps sending the SAME number, and the DG can
 * tell that apart from a headset it cannot hear at all. No layout change -- the field is in its
 * usual place, so a build without this flag just sees a battery level it ignores. */
static volatile uint8_t s_loop_beat;
#endif

/* **** Fallback **** */
/* Fallback channel index. */
#define FALLBACK_INDEX_0 0

/* TYPES **********************************************************************/
/** @brief Enumeration representing device pairing states.
 */
typedef enum device_pairing_state {
    /*! The device is unpaired with the Coordinator. */
    DEVICE_UNPAIRED,
    /*! The device pairing is active. */
    DEVICE_PAIRING,
    /*! The device is paired with the Coordinator. */
    DEVICE_PAIRED,
} device_pairing_state_t;

/** @brief Enumeration representing the connection priorities.
 */
typedef enum connection_priority {
    /*! Audio connection priority allows prioritizing audio transfers. */
    AUDIO_CONNECTION_PRIORITY = 0,
    /*! Data connection priority allows data transfers without compromising audio transfers. */
    DATA_CONNECTION_PRIORITY = 1,
} connection_priority_t;

/* user_data_t now lives in puretone_link_data.h, shared with the other role and with the
 * puretone_headset line. Both ends of a link must agree byte for byte, and this file and
 * its peer each used to carry their own copy of the definition -- editing one and not the
 * other compiles and links cleanly, then misreads every field past the divergence. */

/* PRIVATE GLOBALS ************************************************************/
/* **** Audio Core **** */
/** Sample format of audio samples produced or received by the codec of the Node. */
static const sac_sample_format_t I2S_SAC_SAMPLE_FORMAT = {
    .bit_depth = SAC_24BITS,
    .sample_encoding = SAC_SAMPLE_UNPACKED,
};

/* Sample format of audio samples received by the SWC from the Coordinator. */
static const sac_sample_format_t MAIN_CHANNEL_SAC_SAMPLE_FORMAT = {
    .bit_depth = SAC_24BITS,
    .sample_encoding = SAC_SAMPLE_PACKED,
};

#define MAIN_CHANNEL_CONSUMER_SAC_SAMPLE_FORMAT \
    (USB_AUDIO_ENABLED ? MAIN_CHANNEL_SAC_SAMPLE_FORMAT : I2S_SAC_SAMPLE_FORMAT)

static uint8_t audio_memory_pool[SAC_MEM_POOL_SIZE];
static sac_pipeline_t *main_channel_sac_pipeline;
static sac_pipeline_t *main_channel_accumulator_pipeline;

/* **** Main Channel Processing Stages **** */
static sac_fallback_instance_t main_channel_fallback_instance;
static sac_processing_t *main_channel_fallback_processing;
static sac_packing_instance_t main_channel_unpacking_instance;
static sac_processing_t *main_channel_unpacking_processing;
static sac_packing_instance_t main_channel_fbk_unpacking_instance;
static sac_processing_t *main_channel_fbk_unpacking_processing;
static sac_compression_instance_t main_channel_decompression_instance;
static sac_processing_t *main_channel_decompression_processing;
static sac_processing_t *main_channel_cdc_processing;
#if HS_CDC_RESAMPLE
static sac_cdc_instance_t main_channel_cdc_instance;
#endif
static sac_mute_on_underflow_instance_t main_channel_mute_on_underflow_instance;
static sac_processing_t *main_channel_mute_on_underflow_processing;
static src_cmsis_instance_t main_channel_upsampling_instance;
static sac_processing_t *main_channel_upsampling_processing;
/* Second, independent SRC for the 24 kHz rung, mirroring the coordinator's 1:4 decimator. A ratio
 * is fixed at init, so the 48->96 kHz instance above cannot be reused, and the two have to mirror:
 * on the packet that ends a discard the decimator appends (FIR_NUMTAPS / ratio * channel_count) / 2
 * samples and this side expects exactly that many, which only agrees when multiply_ratio here
 * equals divide_ratio there. */
static src_cmsis_instance_t main_channel_upsampling4_instance;
static sac_processing_t *main_channel_upsampling4_processing;
static sac_mute_packet_instance_t main_channel_mute_packet_instance;
static sac_processing_t *main_channel_mute_packet_processing;
static sac_sample_accumulator_instance_t main_channel_sample_accumulator_instance;
static sac_processing_t *main_channel_sample_accumulator_processing;
static sac_volume_instance_t main_channel_volume_instance;
static sac_processing_t *main_channel_volume_processing;

/* **** Endpoints **** */
static sac_endpoint_t *main_channel_consumer_endpoint;
static ep_swc_instance_t main_channel_swc_producer_instance;
static sac_endpoint_t *main_channel_swc_producer_endpoint;
static sac_endpoint_t *dummy_audio_consumer;
static sac_endpoint_t *dummy_audio_producer;

/* **** Wireless Core **** */
static uint8_t swc_memory_pool[SWC_MEM_POOL_SIZE];

/* ** RX Connections ** */
static swc_connection_t *rx_audio_conn;
static swc_connection_t *rx_data_conn;

/* ** TX Connections ** */
static swc_connection_t *tx_data_conn;

static const uint32_t timeslot_us[] = SCHEDULE;
static const uint32_t channel_sequence[] = CHANNEL_SEQUENCE;
static const uint32_t channel_frequency[] = CHANNEL_FREQ;

static const int32_t tx_timeslots[] = NODE_TIMESLOTS;
static const int32_t rx_timeslots[] = COORD_TIMESLOTS;

/* **** Application Specific **** */
static facade_certification_mode_t certification_mode;
/* Last toggle of the certification heartbeat LED, ms. */
static uint32_t cert_led_tick;
/* Variables supporting pairing between the two devices. */
static device_pairing_state_t device_pairing_state;
static pairing_cfg_t app_pairing_cfg;
static pairing_assigned_address_t pairing_assigned_address;

/* When the coordinator's data packet last arrived, and whether one ever has since the
 * connections were built. Written from the RX callback, read from the main loop. */
static volatile uint32_t s_coord_rx_tick;
static volatile bool s_coord_rx_seen;
/* Longest wait between two of those packets since the last stats line -- dgap in [HS]. */
static volatile uint32_t s_coord_rx_gap_max;

/* Media key waiting to be sent to the coordinator, an at_cmd_code_t. Edge triggered: set from
 * the AT handler in the main loop, read and cleared in data_callback() from the TIM16 ISR, so
 * volatile. See the note on cmd_type in puretone_link_data.h for why losing one to a dropped
 * packet is acceptable here and would not be for an alarm. */
static volatile uint8_t s_pending_cmd;

/* True while try_boot_reconnect() owns a half-open link and is polling it; the button
 * handler defers through s_boot_reconnect_abort so the loop unwinds before teardown. */
static bool s_boot_reconnect_active;
static bool s_boot_reconnect_abort;
#if AUTO_REPAIR_MS
/* Set once the host has asked for the link to be down (AT+LE_UWB_DISCONNECT / SHUTDOWN), and
 * never cleared: auto_repair_tick() must not answer that request by pairing, and after a
 * shutdown the radios are unpowered. Main-loop context only. */
static bool s_auto_repair_inhibit;
#endif
#if HOST_LINK_CONTROL
/* The radios were powered off by AT+LE_UWB_SHUTDOWN. Only a reset powers them again, so
 * at_start_connect() has to know not to build a wireless core on top of them. */
static bool s_radio_shut_down;
#endif

#if !HOST_LINK_CONTROL
/** @brief Outcome of a boot auto-reconnect attempt. */
typedef enum {
    BOOT_RECONNECT_OK,   /* The stored link was re-established. */
    BOOT_RECONNECT_PAIR, /* No usable record, or the user asked to pair mid-attempt. */
    BOOT_RECONNECT_IDLE, /* Had a record but the coordinator was not up yet: keep the core
                            running and let it sync whenever the peer appears. */
} boot_reconnect_result_t;
#endif

/* Fallback latency.
 *
 * uint16_t, not uint8_t: the fifo figure is the queue depth times the bytes per sample, so it
 * passes 255 once the bottom rungs carry 40 ms -- 90 packets x 3 bytes = 270, which as a uint8_t
 * wrapped to 14 and would have set a two-packet target instead of a deep one. Both consumers take
 * a wider type already (facade_app_audio_usb_set_epin_target_fifo_size is uint16_t, the queue size
 * goes into a uint32_t), so nothing downstream had to change. The assertions keep the next
 * latency increase from repeating it silently. */
uint16_t main_channel_fbk_latency_queue_size[] = MAIN_CHANNEL_FALLBACK_LATENCY_QUEUE_SIZE;
uint16_t main_channel_fbk_latency_fifo_size[] = MAIN_CHANNEL_FALLBACK_LATENCY_FIFO_SIZE;

_Static_assert(MAIN_CHANNEL_FBK_3_LATENCY_QUEUE_SIZE * ((MAIN_CHANNEL_BIT_DEPTH + 7) / SAC_BYTE_SIZE_BITS) <=
                   UINT16_MAX,
               "fallback latency fifo size no longer fits its type");
_Static_assert(MAIN_CHANNEL_FBK_4_LATENCY_QUEUE_SIZE * ((MAIN_CHANNEL_BIT_DEPTH + 7) / SAC_BYTE_SIZE_BITS) <=
                   UINT16_MAX,
               "fallback latency fifo size no longer fits its type");

static volatile uint32_t main_channel_trigger_count;

#if SINE_INJECT_HS
/* SINE_INJECT_HS (HS local test): free-running 1 kHz sine straight to SAI TX, bypassing both
 * the pipeline and the radio. The external I2S clock keeps completing the TX DMA; each
 * completion refills this buffer and re-arms the write, so a tone comes out with no link.
 * Sized to one local I2S payload -- NOT a fallback rung payload, which is the over-the-air
 * size and carries a SAC header that has no business in a SAI DMA buffer. */
static int32_t main_channel_tx_sine_buf[MAIN_CHANNEL_I2S_PAYLOAD_SIZE / sizeof(int32_t)];
#endif

/* PRIVATE FUNCTION PROTOTYPE *************************************************/
static void app_init(void);
static void app_swc_core_init(pairing_assigned_address_t *app_pairing, swc_error_t *swc_err);
static void app_audio_core_init(void);

/* **** Callbacks **** */
/* Callbacks that are used for the main channel. */
static void conn_rx_audio_success_callback(void *conn, void *arg);
static void conn_tx_data_success_callback(void *conn, void *arg);
static void audio_tx_complete_callback(void);
static void audio_process_callback(void);
/* Callbacks that are used for data and pairing processes. */
static void conn_rx_data_success_callback(void *conn, void *arg);
static void data_callback(void);
static void pairing_process_callback(void);
static void pairing_button_callback(void);
static void i2s_mux_button_callback(void);
static void i2s_mux_apply(bool use_ext);
static void volume_up(void);
static void volume_down(void);

/* **** Processing Stages **** */
static void app_audio_core_fallback_interface_init(sac_processing_interface_t *iface);
static void app_audio_core_upsampling_interface_init(sac_processing_interface_t *iface);
static void app_audio_core_mute_packet_interface_init(sac_processing_interface_t *iface);
static void app_audio_core_unpacking_interface_init(sac_processing_interface_t *iface);
static void app_audio_core_decompressing_interface_init(sac_processing_interface_t *iface);
static void app_audio_core_volume_interface_init(sac_processing_interface_t *iface);
static void app_audio_core_mute_on_underflow_interface_init(sac_processing_interface_t *iface);

/* **** Button Actions **** */
static void enter_pairing_mode(void);
static bool link_is_up(void);
static bool restore_stored_link(void);
#if !HOST_LINK_CONTROL
static boot_reconnect_result_t try_boot_reconnect(void);
#endif
static void unpair_device(bool forget_peer);
#if BOOT_RECONNECT_REPAIR_MS
static bool boot_reconnect_idle_wait(uint32_t duration_ms);
#endif
#if AUTO_REPAIR_MS
static void auto_repair_tick(void);
#endif
static void abort_pairing_procedure(void);

/* **** Fallback LED and Terminal Display **** */
static bool should_print_stats(void);
static void print_stats(void);
static void print_diagnostics(void);
#if !STATS_VERBOSE
static void print_stats_compact(void);
static const char *fallback_mode_name(uint8_t mode);
#endif

/* **** AT command core callbacks **** */
static void at_start_pairing(void);
static void at_start_connect(void);
static void at_start_disconnect(void);
static void at_start_shutdown(void);
static bool at_get_link_status(void);
static int32_t at_get_link_margin(void);
static uint8_t at_get_fb_rung(void);
static uint32_t at_get_dropout_count(void);
static void at_set_vol(uint8_t vol);
static void at_cmd_tx(uint8_t cmd_type, uint8_t value);

static void wireless_send_data(const void *transmitted_data, uint8_t size, swc_error_t *swc_err);
static uint16_t wireless_read_data(void *received_data, uint8_t size, swc_error_t *swc_err);

/* PUBLIC FUNCTIONS ***********************************************************/
int main(void)
{
#if USB_AUDIO_ENABLED
    /* Configure usb audio before board initialization. */
    facade_configure_node_usb_audio();
#endif
    /* Initialize the board and all GPIOs and peripherals for minimal operations. */
    facade_board_init();

    /* AT command channel, first, because on some boards it IS the console: u5a5 has no
     * other output at all, so a banner printed before this runs is a banner nobody sees.
     * Everything it needs is already up -- facade_board_init() has configured the clocks
     * and GPIO -- and putting it here also means a failure anywhere later, including in
     * audio setup, is still reportable. */
    at_cmd_core_init();
    at_cmd_core_set_device_role(AT_DEVICE_ROLE_NODE);
    at_cmd_core_register_pair_cb(at_start_pairing);
    at_cmd_core_register_connect_cb(at_start_connect);
    at_cmd_core_register_disconnect_cb(at_start_disconnect);
    at_cmd_core_register_shutdown_cb(at_start_shutdown);
    at_cmd_core_register_link_status_cb(at_get_link_status);
    at_cmd_core_register_link_edge_cb(facade_link_status);
    at_cmd_core_register_link_margin_cb(at_get_link_margin);
    at_cmd_core_register_fb_rung_cb(at_get_fb_rung);
    at_cmd_core_register_dropout_count_cb(at_get_dropout_count);
    at_cmd_core_register_vol_cb(at_set_vol);
    at_cmd_core_register_cmd_tx_cb(at_cmd_tx);
    at_cmd_core_register_i2s_mux_cb(i2s_mux_apply);
    at_cmd_core_notify_build(AT_CMD_CORE_BUILD_ID);
    at_cmd_core_notify_uwb_ready();

    /* First thing on the console, before anything can fail. Without it "nothing came out of
     * the serial port" has two meanings that cannot be told apart: the console is broken, or
     * the console is fine and the application died before printing anything. On a board whose
     * only failure indication is a blinking LED, establishing that distinction costs a whole
     * test cycle, every time.
     *
     * __DATE__ / __TIME__ expand HERE, in the application translation unit, so an incremental
     * build that recompiles only this file still reports its own timestamp -- which is the
     * point of printing them. Naming the role matters too: the two binaries come from
     * different presets with opposite I2S clock roles, and flashing the wrong one fails as
     * silence, which looks like something else entirely.
     */
    {
        char banner[112];

        snprintf(banner, sizeof(banner), "\r\n[BOOT] puretone_unidirectional node " BOARD_NAME " " RADIO_TAG " " FW_VERSION_STRING " "
                                         __DATE__ " " __TIME__ "\r\n");
        facade_print_string(banner);
    }

#if DEBUG_IO_TXEN
    /* Scope marker for correlating this side's frame timing against the radio module's own
     * SYNC_TXEN pin (SR1120 pin 5, module test point TP1). Off unless -DDEBUG_IO_TXEN=1. */
    facade_debug_txen_io_init();
#endif

    /* Initialize wireless core context switch handler before pairing is available. */
    facade_set_context_switch_handler(swc_connection_callbacks_processing_handler);

    facade_button_callbacks_t button_callbacks = {
        .pairing_callback = pairing_button_callback,
        .i2s_mux_callback = i2s_mux_button_callback,
        .volume_up_callback = volume_up,
        .volume_down_callback = volume_down,
    };
    facade_set_button_callbacks(button_callbacks);

    /* Every boot starts on the on-board codec -- the selection is deliberately not stored -- so
     * light its LED now rather than leave both dark until the first press. LED only: the mux
     * line itself is put there by quasar_audio_init_sai() each time the audio comes up. */
    facade_i2s_mux_status(false, false);

    /* Audio process timer initialization. */
    facade_audio_process_timer_init(audio_process_callback);

    /* Timer that updates statistics display every second and transmits button state to the Coordinator at the
     * DATA_TX_PERIOD_MS interval.
     */
    facade_data_timer_init(DATA_TX_PERIOD_MS);
    facade_data_timer_set_callback(data_callback);

    certification_mode = facade_get_node_certification_mode();
    if (certification_mode != FACADE_CERTIF_NONE) {
        /* Init app in certification mode. */
        facade_notify_certification_mode();
        app_init();
        device_pairing_state = DEVICE_PAIRED;
        while (1) {
            /* Certification heartbeat. Non-blocking, so it never stalls stats or TX. cert_led_tick is
             * file-scope on purpose: a bench with only an ST-Link reads it over SWD to tell a live main
             * loop from a wedged one (uwTick is the ISR time base and keeps counting either way). */
            uint32_t cert_now = facade_get_tick_ms();

            if ((cert_now - cert_led_tick) >= CERTIF_LED_TOGGLE_MS) {
                cert_led_tick = cert_now;
                facade_certification_led_toggle(false);
            }
            /* Statistics are displayed at intervals set by the timer when paired; timer stops if unpaired. */
            if (should_print_stats()) {
                print_stats();
            }
        }
    }

    device_pairing_state = DEVICE_UNPAIRED;

#if HOST_LINK_CONTROL
    /* The host starts the link. Nothing is brought up here -- no wireless core, no audio --
     * and the loop below idles until AT+LE_UWB_CONNECT or AT+LE_UWB_PAIR arrives. See
     * HOST_LINK_CONTROL. */
    facade_print_string("[BOOT] host link control; waiting for AT\r\n");
#else
#if RESET_CAUSE_REPORT
    /* From here on a main loop that stops for 4 s is a reset with IWDG as its cause. Fed from
     * every place main-loop context can spend time: the loop below, the pairing callback and the
     * two boot-reconnect polls. */
    facade_watchdog_start();
#endif
    /* Boot auto-reconnect: if a previous pairing was persisted, re-establish it silently
     * rather than pairing again. Only pair when there is no usable record -- a factory
     * device, or one the user unpaired -- or when the user asks for it mid-attempt. */
    boot_reconnect_result_t boot_result = try_boot_reconnect();

    if (boot_result == BOOT_RECONNECT_PAIR) {
        enter_pairing_mode();
    }
#if BOOT_RECONNECT_REPAIR_MS
    else if ((boot_result == BOOT_RECONNECT_IDLE) && boot_reconnect_idle_wait(BOOT_RECONNECT_GRACE_MS)) {
        /* Still silent after the grace period (or the user asked to pair during it): give up
         * on the stored link and pair. The flash record is kept on purpose -- the next boot
         * tries the stored peer first again. Opt-in; see BOOT_RECONNECT_REPAIR_MS. */
        facade_print_string("[BOOT] coordinator still silent after grace; pairing\r\n");
        unpair_device(false);
        enter_pairing_mode();
    }
#endif
#endif /* HOST_LINK_CONTROL */

    while (1) {
#if RESET_CAUSE_REPORT
        facade_watchdog_feed();
#endif
        facade_button_handling();
        at_cmd_core_process();

#if AUTO_REPAIR_MS
        auto_repair_tick();
#endif

#if HEARTBEAT_DOT
        {
            static uint32_t heartbeat_tick;
            uint32_t heartbeat_now = facade_get_tick_ms();

            static uint32_t loop_beat_tick;

            if ((heartbeat_now - heartbeat_tick) >= 1000U) {
                heartbeat_tick = heartbeat_now;
                facade_print_string(".");
            }
            /* The same heartbeat, sent to the DG -- see s_loop_beat. Twice a second, so the DG's
             * once-a-second look always finds it moved. */
            if ((heartbeat_now - loop_beat_tick) >= 500U) {
                loop_beat_tick = heartbeat_now;
                s_loop_beat = (uint8_t)((s_loop_beat % 100U) + 1U);
            }
        }
#else
        /* Statistics are displayed at intervals set by the timer when paired; timer stops if unpaired. */
        if (should_print_stats()) {
            print_stats();
        }
#endif

        /* Wait for an interrupt event. */
        facade_wait_for_interrupt();
    }

    return 0;
}

/* PRIVATE FUNCTIONS **********************************************************/
/** @brief Initialize the Wireless Core.
 *
 *  @param[in]  app_pairing  Addresses received from the pairing process.
 *  @param[out] swc_err      Wireless Core error code.
 */
static void app_swc_core_init(pairing_assigned_address_t *app_pairing, swc_error_t *swc_err)
{
    uint16_t local_address = app_pairing->node_address;
    uint16_t remote_address = app_pairing->coordinator_address;
    swc_radio_handle_t *radio_handle = NULL;
#if (SWC_RADIO_COUNT == 2)
    swc_radio_handle_t *radio_handle_2 = NULL;
#endif

    /* In cert mode, pairing has not run -- override addresses directly. */
    if (certification_mode != FACADE_CERTIF_NONE) {
        app_pairing->pan_id = 0xABC;
        remote_address = 0x1;
        local_address = 0x2;
    }

    /* Initialize Wireless Core. */
    const swc_cfg_t core_cfg = {
        .timeslot_sequence = timeslot_us,
        .timeslot_sequence_length = ARRAY_SIZE(timeslot_us),
        .channel_sequence = channel_sequence,
        .channel_sequence_length = ARRAY_SIZE(channel_sequence),
        .concurrency_mode = SWC_CONCURRENCY_MODE_HIGH_PERFORMANCE,
        .memory_pool = swc_memory_pool,
        .memory_pool_size = SWC_MEM_POOL_SIZE,
        .pan_id = app_pairing->pan_id,
    };

    /* Initialize Node. */
    const swc_node_cfg_t node_cfg = {
        .role = SWC_ROLE_NODE,
        .coordinator_address = remote_address,
        .local_address = local_address,
        .isi_mitig = NODE_ISI_MITIG,
    };

    swc_init(core_cfg, node_cfg, facade_context_switch_trigger, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Calibrate the radio. */
    radio_handle = swc_radio_module_calib(SWC_RADIO_ID_1, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Initialize the radio.
     *
     * The flag is pwr_cycle_saved_calib -- whether to bring up the receiver using the calibration
     * saved in the radio's NVM rather than only what swc_radio_module_calib() just produced. The
     * SDK example passes false and this app inherited it; SPARK's own audio demo passes true on
     * the same EVK hardware.
     *
     * It is a candidate for the close-range dropouts because calibration is what the demodulator
     * runs on, and the measured failure is decode failure -- rx_rej climbing while cca_fail does
     * not. Everything else comparable between the two firmwares has been checked and matches or
     * favours this one, on the same board, so what is left is either this, the schedule, or a
     * difference inside the prebuilt wireless core between SDK versions.
     */
    swc_radio_module_init(radio_handle, RADIO_USE_SAVED_CALIB, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

#if (SWC_RADIO_COUNT == 2)
    radio_handle_2 = swc_radio_module_calib(SWC_RADIO_ID_2, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Initialize the radio. */
    swc_radio_module_init(radio_handle_2, RADIO_USE_SAVED_CALIB, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

#if (MULTI_RADIO_FORCE != 0)
    /* Diagnostic only -- see MULTI_RADIO_FORCE. Deliberately after both radios are
     * initialised, so that everything about the dual build is still in place and the only
     * thing removed is the choosing. */
    swc_set_multi_radio_select_mode((MULTI_RADIO_FORCE == 1) ? SWC_MULTI_RADIO_SELECT_MODE_RADIO1
                                                             : SWC_MULTI_RADIO_SELECT_MODE_RADIO2,
                                    swc_err);
    ASSERT_SWC_STATUS(*swc_err);
#endif
#endif

    /* **** RX Connections **** */
    /* ** Main Channel: RX Audio Connection ** */
    swc_connection_cfg_t rx_audio_conn_cfg = {
        .name = "RX Audio Connection",
        .source_address = remote_address,
        .destination_address = local_address,
        .max_payload_size = MAIN_CHANNEL_SWC_PAYLOAD_SIZE + sizeof(sac_header_t),
        .queue_size = SWC_QUEUE_SIZE,
        .timeslot_id = rx_timeslots,
        .timeslot_count = ARRAY_SIZE(rx_timeslots),
    };

    rx_audio_conn = swc_connection_init(rx_audio_conn_cfg, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    swc_connection_set_modulation(rx_audio_conn, SWC_MOD_IOOK, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    swc_connection_set_fec_ratio(rx_audio_conn, SWC_FEC_1_2_5_0, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Audio connection concurrency settings. */
    const swc_connection_concurrency_cfg_t rx_audio_concurrency_cfg = {
        .enabled = true,
        .try_count = MAIN_CHANNEL_SWC_CCA_FB_TRY_COUNT, /* Use maximum CCA try count on this connection. */
        .retry_time = MAIN_CHANNEL_SWC_CCA_AUDIO_RETRY_TIME,
        .fail_action = SWC_CCA_ABORT_TX,
    };

    swc_connection_set_concurrency_cfg(rx_audio_conn, &rx_audio_concurrency_cfg, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Audio connection RF channels settings. */
    const uint8_t tx_ack_pulse_width[] = TX_ACK_PULSE_WIDTH;
    const uint8_t tx_ack_pulse_gain[] = TX_ACK_PULSE_GAIN;

    swc_channel_cfg_t rx_audio_channel_cfgs[ARRAY_SIZE(channel_frequency)];

    for (uint8_t i = 0; i < ARRAY_SIZE(channel_frequency); i++) {
        rx_audio_channel_cfgs[i] = (swc_channel_cfg_t){
            .tx_pulse_count = SR1100_PULSE_COUNT,
            .rx_pulse_count = SR1100_PULSE_COUNT,
            .frequency = channel_frequency[i],
            .tx_pulse_width = tx_ack_pulse_width[i],
            .tx_pulse_gain = tx_ack_pulse_gain[i],
        };
    }

    swc_channel_t *rx_audio_channels = swc_channel_list_init(rx_audio_channel_cfgs, ARRAY_SIZE(channel_frequency),
                                                             swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    swc_connection_set_channels(rx_audio_conn, rx_audio_channels, ARRAY_SIZE(channel_frequency), swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Audio connection priority settings. */
    swc_connection_set_connection_priority(rx_audio_conn, AUDIO_CONNECTION_PRIORITY, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Audio connection callback settings. */
    swc_connection_set_rx_success_callback(rx_audio_conn, conn_rx_audio_success_callback, NULL, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* ** RX Data Connection ** */
    swc_connection_cfg_t rx_data_conn_cfg = {
        .name = "RX Data Connection",
        .source_address = remote_address,
        .destination_address = local_address,
        .max_payload_size = MAX_DATA_PAYLOAD_SIZE,
        .queue_size = SWC_QUEUE_SIZE,
        .timeslot_id = rx_timeslots,
        .timeslot_count = ARRAY_SIZE(rx_timeslots),
    };

    rx_data_conn = swc_connection_init(rx_data_conn_cfg, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    swc_connection_set_modulation(rx_data_conn, SWC_MOD_IOOK, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    swc_connection_set_fec_ratio(rx_data_conn, SWC_FEC_1_2_5_0, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Data connection concurrency settings. */
    const swc_connection_concurrency_cfg_t rx_data_concurrency_cfg = {
        .enabled = true,
        .try_count = MAIN_CHANNEL_SWC_CCA_DATA_TRY_COUNT,
        .retry_time = MAIN_CHANNEL_SWC_CCA_DATA_RETRY_TIME,
        .fail_action = SWC_CCA_ABORT_TX,
    };

    swc_connection_set_concurrency_cfg(rx_data_conn, &rx_data_concurrency_cfg, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Data connection RF channels settings. */
    const uint8_t tx_data_ack_pulse_width[] = TX_DATA_ACK_PULSE_WIDTH;
    const uint8_t tx_data_ack_pulse_gain[] = TX_DATA_ACK_PULSE_GAIN;

    swc_channel_cfg_t rx_data_channel_cfgs[ARRAY_SIZE(channel_frequency)];

    for (uint8_t i = 0; i < ARRAY_SIZE(channel_frequency); i++) {
        rx_data_channel_cfgs[i] = (swc_channel_cfg_t){
            .tx_pulse_count = SR1100_PULSE_COUNT,
            .rx_pulse_count = SR1100_PULSE_COUNT,
            .frequency = channel_frequency[i],
            .tx_pulse_width = tx_data_ack_pulse_width[i],
            .tx_pulse_gain = tx_data_ack_pulse_gain[i],
        };
    }

    swc_channel_t *rx_data_channels = swc_channel_list_init(rx_data_channel_cfgs, ARRAY_SIZE(channel_frequency),
                                                            swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    swc_connection_set_channels(rx_data_conn, rx_data_channels, ARRAY_SIZE(channel_frequency), swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Data connection priority settings. */
    swc_connection_set_connection_priority(rx_data_conn, DATA_CONNECTION_PRIORITY, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Data connection callback settings. */
    swc_connection_set_rx_success_callback(rx_data_conn, conn_rx_data_success_callback, NULL, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* **** TX Connections **** */
    /* ** TX Data Connection ** */
    swc_connection_cfg_t tx_data_conn_cfg = {
        .name = "TX Data Connection",
        .source_address = local_address,
        .destination_address = remote_address,
        .max_payload_size = MAX_DATA_PAYLOAD_SIZE,
        .queue_size = SWC_QUEUE_SIZE,
        .timeslot_id = tx_timeslots,
        .timeslot_count = ARRAY_SIZE(tx_timeslots),
    };
    tx_data_conn = swc_connection_init(tx_data_conn_cfg, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    swc_connection_set_modulation(tx_data_conn, SWC_MOD_IOOK, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    swc_connection_set_fec_ratio(tx_data_conn, SWC_FEC_1_2_5_0, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Data connection concurrency settings. */
    const swc_connection_concurrency_cfg_t tx_data_concurrency_cfg = {
        .enabled = true,
        .try_count = MAIN_CHANNEL_SWC_CCA_DATA_TRY_COUNT,
        .retry_time = MAIN_CHANNEL_SWC_CCA_DATA_RETRY_TIME,
        .fail_action = SWC_CCA_ABORT_TX,
    };

    swc_connection_set_concurrency_cfg(tx_data_conn, &tx_data_concurrency_cfg, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Data connection RF channels settings. */
    const uint8_t tx_data_pulse_width[] = TX_DATA_PULSE_WIDTH;
    const uint8_t tx_data_pulse_gain[] = TX_DATA_PULSE_GAIN;

    swc_channel_cfg_t tx_data_channel_cfgs[ARRAY_SIZE(channel_frequency)];

    for (uint8_t i = 0; i < ARRAY_SIZE(channel_frequency); i++) {
        tx_data_channel_cfgs[i] = (swc_channel_cfg_t){
            .tx_pulse_count = TX_DATA_PULSE_COUNT,
            .rx_pulse_count = SR1100_PULSE_COUNT,
            .frequency = channel_frequency[i],
            .tx_pulse_width = tx_data_pulse_width[i],
            .tx_pulse_gain = tx_data_pulse_gain[i],
        };
    }

    swc_channel_t *tx_data_channels = swc_channel_list_init(tx_data_channel_cfgs, ARRAY_SIZE(channel_frequency),
                                                            swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    swc_connection_set_channels(tx_data_conn, tx_data_channels, ARRAY_SIZE(channel_frequency), swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Data connection priority settings. */
    swc_connection_set_connection_priority(tx_data_conn, DATA_CONNECTION_PRIORITY, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Data connection callback settings. */
    swc_connection_set_tx_success_callback(tx_data_conn, conn_tx_data_success_callback, NULL, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Handle certification mode. */
    swc_set_certification_mode(certification_mode != FACADE_CERTIF_NONE, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Wireless Core setup. */
    swc_setup(swc_err);
    ASSERT_SWC_STATUS(*swc_err);
}

/** @brief Callback function when an audio frame has been successfully received.
 *
 *  @param[in] conn  Connection the callback function has been linked to.
 *  @param[in] arg   Additional argument for the callback function.
 */
static void conn_rx_audio_success_callback(void *conn, void *arg)
{
    sac_status_t sac_status = SAC_OK;

    (void)conn;
    (void)arg;

#if DEBUG_IO_TXEN
    /* One pulse per received audio frame. The Node's own TP1 (SYNC_TXEN) only goes high for its
     * ACK/data bursts, so lining this pin up against TP1 shows where the ACK sits relative to the
     * RX slot -- which is the sync being checked. */
    facade_debug_txen_io_set();
#endif

    facade_rx_audio_conn_status();

    /* The SWC produces audio samples upon receiving them from the Coordinator. */
    sac_pipeline_produce(main_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Trigger main channel process. */
    facade_audio_process_timer_trigger();
    main_channel_trigger_count++;

#if DEBUG_IO_TXEN
    facade_debug_txen_io_clear();
#endif
}

/** @brief Callback function when a previously sent data frame has been ACK'd.
 *
 *  @note This function is empty, but can be filled by users in any way they see fit.
 *
 *  @param[in] conn  Connection the callback function has been linked to.
 *  @param[in] arg   Additional argument for the callback function.
 */
static void conn_tx_data_success_callback(void *conn, void *arg)
{
    (void)conn;
    (void)arg;
}

/** @brief Callback function when a data frame has been successfully received on data connection.
 *
 *  @param[in] conn  Connection the callback function has been linked to.
 *  @param[in] arg   Additional argument for the callback function.
 */
static void conn_rx_data_success_callback(void *conn, void *arg)
{
    swc_error_t swc_err = SWC_ERR_NONE;
    user_data_t received_user_data = {0};
    uint16_t read_data_size;

    (void)conn;
    (void)arg;

    /* Get received payload. */
    read_data_size = wireless_read_data(&received_user_data, sizeof(received_user_data), &swc_err);
    ASSERT_SWC_STATUS(swc_err);

    if (read_data_size > 0) {
        /* Depending on the requested button state from the Coordinator, the specified LED turns on or off. */
        if (received_user_data.button_state == false) {
            facade_empty_payload_received_status();
        } else {
            facade_payload_received_status();
        }

        /* Peer heartbeat for link_is_up(). The data connection rather than the audio one:
         * the coordinator sends on this every DATA_TX_PERIOD_MS whatever the audio is
         * doing, so it stays a heartbeat when the ladder is deep and the audio slots are
         * mostly idle. */
        uint32_t rx_now = facade_get_tick_ms();

        if (s_coord_rx_seen && ((rx_now - s_coord_rx_tick) > s_coord_rx_gap_max)) {
            s_coord_rx_gap_max = rx_now - s_coord_rx_tick;
        }
        s_coord_rx_tick = rx_now;
        s_coord_rx_seen = true;

        /* Media keys from the coordinator. Edge triggered, so a lost packet loses the press;
         * acceptable only because a person is in the loop to press it again. */
        switch (received_user_data.cmd_type) {
        case AT_CMD_NEXT_TRACK:
            at_cmd_core_notify_next_track_received();
            break;
        case AT_CMD_PRE_TRACK:
            at_cmd_core_notify_pre_track_received();
            break;
        case AT_CMD_PLAY:
            at_cmd_core_notify_play_received();
            break;
        case AT_CMD_STOP:
            at_cmd_core_notify_stop_received();
            break;
        default:
            break;
        }

        /* Vendor pass-through, unconditionally: a packet carrying no command still carries
         * the coordinator's acknowledgement of ours. */
        user_data_deliver_vendor(&received_user_data);
    }
}

/** @brief Audio peripheral transmit complete callback.
 *
 *  @note This feeds audio packets to the codec. It needs to be executed every time a DMA transfer to the codec is
 *        completed in order to keep playing audio.
 */
static void audio_tx_complete_callback(void)
{
#if SINE_INJECT_HS
    /* Feed the next sine chunk and re-arm TX. Nothing below runs: the point of the local test
     * is that the consumer never touches the pipeline, so a silent output means the I2S/SAI
     * side is at fault and not the link. */
    sac_facade_i2s_tx_sine((uint8_t *)main_channel_tx_sine_buf, sizeof(main_channel_tx_sine_buf));
#else
    sac_status_t sac_status = SAC_OK;

#if USB_AUDIO_ENABLED
    uint32_t usb_buf_rem = facade_app_audio_usb_get_epin_fifo_remaining();
    uint32_t target_fifo_size;

    target_fifo_size =
        main_channel_fbk_latency_fifo_size[sac_fallback_get_current_mode(&main_channel_fallback_instance, &sac_status)];
    facade_app_audio_usb_set_epin_target_fifo_size(target_fifo_size);

    if ((sac_pipeline_get_consumer_buffer_load(main_channel_accumulator_pipeline, &sac_status) > 0) &&
        ((usb_buf_rem / MAIN_CHANNEL_SWC_PAYLOAD_SIZE) > 1)) {
        sac_pipeline_consume(main_channel_accumulator_pipeline, &sac_status);
    }
#else
    uint32_t target_queue_size;

    /* Set audio latency based on the fallback mode. */
    target_queue_size =
        main_channel_fbk_latency_queue_size[sac_fallback_get_current_mode(&main_channel_fallback_instance,
                                                                          &sac_status)];
#if HS_CDC_RESAMPLE
    sac_cdc_ctrl(&main_channel_cdc_instance, main_channel_accumulator_pipeline, SAC_CDC_SET_TARGET_QUEUE_SIZE,
                 target_queue_size, &sac_status);
#else
    facade_app_audio_cdc_set_target_queue_size(main_channel_accumulator_pipeline, target_queue_size, &sac_status);
#endif
    ASSERT_SAC_STATUS(sac_status);

    sac_pipeline_consume(main_channel_accumulator_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#endif
#endif
}

/** @brief Callback handling the audio process that triggers with the app timer.
 */
static void audio_process_callback(void)
{
    sac_status_t sac_status = SAC_OK;

    if (main_channel_trigger_count > 0) {
        main_channel_trigger_count--;
    }

    sac_pipeline_process(main_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    while (sac_pipeline_get_producer_buffer_load(main_channel_accumulator_pipeline, &sac_status) > 0) {
        sac_pipeline_process(main_channel_accumulator_pipeline, &sac_status);
        ASSERT_SAC_STATUS(sac_status);
    }

#if USB_AUDIO_ENABLED
    {
        uint32_t buffer_load = 0;

        buffer_load = sac_pipeline_get_consumer_buffer_load(main_channel_accumulator_pipeline, &sac_status);
        ASSERT_SAC_STATUS(sac_status);

        /* Consume all nodes into the USB FIFO. */
        while (buffer_load > 0 && facade_app_audio_usb_get_epin_fifo_remaining() >= MAIN_CHANNEL_SWC_PAYLOAD_SIZE) {
            sac_pipeline_consume(main_channel_accumulator_pipeline, &sac_status);
            ASSERT_SAC_STATUS(sac_status);
            buffer_load--;
        }
    }
#endif

    if (main_channel_trigger_count > 0) {
        /* Retrigger the processing. */
        facade_audio_process_timer_trigger();
    }
}

/** @brief Initialize the Audio Core.
 */
static void app_audio_core_init(void)
{
    sac_status_t sac_status = SAC_OK;

    /* ** Endpoint Interfaces ** */
    sac_endpoint_interface_t main_channel_consumer_iface = {0};
    sac_endpoint_interface_t main_channel_swc_producer_iface = {0};

    /* ** Processing Stages Interfaces ** */
    sac_processing_interface_t fallback_iface = {0};
    sac_processing_interface_t main_channel_upsampling_iface = {0};
    sac_processing_interface_t main_channel_mute_packet_iface = {0};
    sac_processing_interface_t main_channel_unpacking_iface = {0};
    sac_processing_interface_t main_channel_decompression_iface = {0};
    sac_processing_interface_t main_channel_volume_iface = {0};
    sac_processing_interface_t main_channel_mute_on_underflow_iface = {0};

    sac_endpoint_swc_init(&main_channel_swc_producer_iface, NULL);
    sac_facade_audio_endpoint_init(NULL, &main_channel_consumer_iface);
    facade_set_audio_complete_callback(audio_tx_complete_callback, NULL);

    app_audio_core_fallback_interface_init(&fallback_iface);
    app_audio_core_upsampling_interface_init(&main_channel_upsampling_iface);
    app_audio_core_mute_packet_interface_init(&main_channel_mute_packet_iface);
    app_audio_core_unpacking_interface_init(&main_channel_unpacking_iface);
    app_audio_core_decompressing_interface_init(&main_channel_decompression_iface);
    app_audio_core_volume_interface_init(&main_channel_volume_iface);
    app_audio_core_mute_on_underflow_interface_init(&main_channel_mute_on_underflow_iface);

    main_channel_swc_producer_instance.connection = rx_audio_conn;

    /* Initialize Audio Core. */
    sac_cfg_t core_cfg = {
        .memory_pool = audio_memory_pool,
        .memory_pool_size = SAC_MEM_POOL_SIZE,
    };

    sac_init(core_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /*
     * Main Channel Audio Pipeline (RX)
     * ================================
     *
     * ***** NORMAL MODE USB (Fallback mode 0) *****
     * Input:      Stereo stream of 96kHz/24-bit depth samples is received over the air from the Coordinator.
     * Processing: Mute packet process.
     * Output:     Stereo stream of 96kHz/24-bit.
     *
     * +-----+    +-------------+    +-----+
     * | SWC | -> | Mute Packet | -> | USB |
     * +-----+    +-------------+    +-----+
     *
     * ***** NORMAL MODE I2S (Fallback mode 0) *****
     * Input:      Stereo stream of 96kHz/24-bit depth samples is received over the air from the Coordinator.
     * Processing: Mute packet process.
     * Processing: Unpacking from 24 bits to 24 bits encoded on 32 bits audio samples.
     * Processing: Digital volume control followed by clock drift compensation and mute on glitch.
     * Output:     Stereo stream of 96kHz/24-bit.
     *
     * +-----+    +-------------+    +-----------+    +----------------+    +-----+    +----------------+    +-----+
     * | SWC | -> | Mute Packet | -> | Unpacking | -> | Digital Volume | -> | CDC | -> | Mute on Glitch | -> | I2S |
     * +-----+    +-------------+    +-----------+    +----------------+    +-----+    +----------------+    +-----+
     *
     * ***** FALLBACK MODE USB (Fallback mode 1) *****
     * Input:      Stereo stream of 48kHz/24-bit depth samples is received over the air from the Coordinator.
     * Processing: Mute packet process.
     * Processing: Upsampling audio samples from 48kHz to 96kHz.
     * Processing: Audio sample accumulator.
     * Output:     Stereo stream of 96kHz/24-bit.
     *
     * +-----+    +-------------+    +---------------+    +------------------+    +-----+
     * | SWC | -> | Mute Packet | -> | Upsampling 2x | -> | Accumulator 1.7x | -> | USB |
     * +-----+    +-------------+    +---------------+    +------------------+    +-----+
     *
     * ***** FALLBACK MODE I2S (Fallback mode 1) *****
     * Input:      Stereo stream of 48kHz/24-bit depth samples is received over the air from the Coordinator.
     * Processing: Mute packet process.
     * Processing: Unpacking from 24 bits to 24 bits encoded on 32 bits audio samples.
     * Processing: Upsampling audio samples from 48kHz to 96kHz.
     * Processing: Audio sample accumulator.
     * Processing: Digital volume control followed by clock drift compensation and mute on glitch.
     * Output:     Stereo stream of 96kHz/24-bit.
     *
     * +-----+    +-------------+    +-----------+    +---------------+    +------------------+    +----------------+
     * | SWC | -> | Mute Packet | -> | Unpacking | -> | Upsampling 2x | -> | Accumulator 1.7x | -> | Digital Volume | --
     * +-----+    +-------------+    +-----------+    +---------------+    +------------------+    +----------------+  |
     *       -----------------------------------------------------------------------------------------------------------
     *       |    +-----+    +----------------+    +-----+
     *       ---> | CDC | -> | Mute on glitch | -> | I2S |
     *            +-----+    +----------------+    +-----+
     *
     * ***** FALLBACK MODE USB (Fallback mode 2) *****
     * Input:      Stereo stream of 48kHz/16-bit depth samples is received over the air from the Coordinator.
     * Processing: Mute packet process.
     * Processing: Unpacking from 16 bits to 24 bits.
     * Processing: Upsampling audio samples from 48kHz to 96kHz.
     * Processing: Audio sample accumulator.
     * Output:     Stereo stream of 96kHz/24-bit.
     *
     * +-----+    +-------------+    +-----------+    +---------------+    +------------------+    +-----+
     * | SWC | -> | Mute Packet | -> | Unpacking | -> | Upsampling 2x | -> | Accumulator 1.7x | -> | USB |
     * +-----+    +-------------+    +-----------+    +---------------+    +------------------+    +-----+
     *
     * ***** FALLBACK MODE I2S (Fallback mode 2) *****
     * Input:      Stereo stream of 48kHz/16-bit depth samples is received over the air from the Coordinator.
     * Processing: Mute packet process.
     * Processing: Unpacking from 16 bits to 24 bits encoded on 32 bits audio samples.
     * Processing: Upsampling audio samples from 48kHz to 96kHz.
     * Processing: Audio sample accumulator.
     * Processing: Digital volume control followed by clock drift compensation and mute on glitch.
     * Output:     Stereo stream of 96kHz/24-bit.
     *
     * +-----+    +-------------+    +-----------+    +---------------+    +------------------+    +----------------+
     * | SWC | -> | Mute Packet | -> | Unpacking | -> | Upsampling 2x | -> | Accumulator 1.7x | -> | Digital Volume | --
     * +-----+    +-------------+    +-----------+    +---------------+    +------------------+    +----------------+  |
     *       -----------------------------------------------------------------------------------------------------------
     *       |    +-----+    +----------------+    +-----+
     *       ---> | CDC | -> | Mute on glitch | -> | I2S |
     *            +-----+    +----------------+    +-----+
     *
     * ***** FALLBACK MODE USB (Fallback mode 3) *****
     * Input:      Stereo stream of 48kHz/24-bit depth samples is received over the air from the Coordinator.
     * Processing: Mute packet process.
     * Processing: Decompression of samples compressed with ADPCM.
     * Processing: Upsampling audio samples from 48kHz to 96kHz.
     * Processing: Audio sample accumulator 2.3x.
     * Output:     Stereo stream of 96kHz/24-bit.
     *
     * +-----+    +-------------+    +---------------------+    +---------------+    +------------------+    +-----+
     * | SWC | -> | Mute Packet | -> | ADPCM Decompression | -> | Upsampling 2x | -> | Accumulator 2.3x | -> | USB |
     * +-----+    +-------------+    +---------------------+    +---------------+    +------------------+    +-----+
     *
     * ***** FALLBACK MODE I2S (Fallback mode 3) *****
     * Input:      Stereo stream of 48kHz/24-bit depth samples is received over the air from the Coordinator.
     * Processing: Mute packet process.
     * Processing: Decompression of samples compressed with ADPCM.
     * Processing: Upsampling audio samples from 48kHz to 96kHz.
     * Processing: Audio sample accumulator 2.3x.
     * Processing: Digital volume control followed by clock drift compensation and mute on glitch.
     * Output:     Stereo stream of 96kHz/24-bit.
     *
     * +-----+    +-------------+    +---------------------+    +---------------+    +------------------+
     * | SWC | -> | Mute Packet | -> | ADPCM Decompression | -> | Upsampling 2x | -> | Accumulator 2.3x | ---
     * +-----+    +-------------+    +---------------------+    +---------------+    +------------------+   |
     *       ------------------------------------------------------------------------------------------------
     *       |    +----------------+    +-----+    +----------------+    +-----+
     *       ---> | Digital Volume | -> | CDC | -> | Mute on glitch | -> | I2S |
     *            +----------------+    +-----+    +----------------+    +-----+
     */

    /* Initialize SWC producer endpoint. */
    sac_endpoint_cfg_t main_channel_swc_producer_cfg = {
        .use_encapsulation = true,
        .delayed_action = false,
        .channel_count = MAIN_CHANNEL_CHANNEL_COUNT,
        .audio_payload_size = MAIN_CHANNEL_SWC_PAYLOAD_SIZE,
        .queue_size = (MAIN_CHANNEL_LATENCY_QUEUE_SIZE * MAIN_CHANNEL_MAX_ACC_DIV) / MAIN_CHANNEL_MAX_ACC_MUL,
    };
    main_channel_swc_producer_endpoint = sac_endpoint_init((void *)&main_channel_swc_producer_instance,
                                                           "SWC EP (Producer)", main_channel_swc_producer_iface,
                                                           main_channel_swc_producer_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    main_channel_fallback_instance.connection = rx_audio_conn;
    main_channel_fallback_instance.is_tx_device = false;
    /* Report the rung as it changes instead of letting the AT layer poll for it. The whole
     * warning this link can give a host is a couple of hundred milliseconds (see
     * AT_UWB_QUALITY_WEAK_RUNG), and a polling interval would be most of it. This fires in the
     * audio processing context; the notify only marks state dirty. */
    main_channel_fallback_instance.fallback_state_change_callback = at_cmd_core_notify_fb_rung_change;
    main_channel_fallback_processing = sac_processing_stage_init(&main_channel_fallback_instance,
                                                                 "Main channel fallback RX", fallback_iface,
                                                                 &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    main_channel_upsampling_instance.cfg.multiply_ratio = SAC_SRC_TWO;
    main_channel_upsampling_instance.cfg.divide_ratio = SAC_SRC_ONE;
    /* 24-bit packed audio from SWC at half sample rate. */
    main_channel_upsampling_instance.cfg.payload_size = MAIN_CHANNEL_SWC_PAYLOAD_SIZE *
                                                        main_channel_upsampling_instance.cfg.divide_ratio /
                                                        main_channel_upsampling_instance.cfg.multiply_ratio;
    main_channel_upsampling_instance.cfg.payload_size =
        (main_channel_upsampling_instance.cfg.payload_size * MAIN_CHANNEL_MAX_ACC_MUL) / MAIN_CHANNEL_MAX_ACC_DIV;

    /* Upsampling does not change the sample format. */
    main_channel_upsampling_instance.cfg.input_sample_format = MAIN_CHANNEL_CONSUMER_SAC_SAMPLE_FORMAT;
    main_channel_upsampling_instance.cfg.output_sample_format = MAIN_CHANNEL_CONSUMER_SAC_SAMPLE_FORMAT;
    main_channel_upsampling_instance.cfg.channel_count = MAIN_CHANNEL_CHANNEL_COUNT;
    main_channel_upsampling_processing = sac_processing_stage_init((void *)&main_channel_upsampling_instance,
                                                                   "Audio Upsampling", main_channel_upsampling_iface,
                                                                   &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* 24 -> 96 kHz for the bottom rung, mirroring the coordinator's 1:4. A single 4:1, not two
     * chained 2:1: the interpolation path validates its input against
     * pipeline->_internal.current_sample_count, which the fallback stage writes once per packet
     * and never updates between stages, so a chained second stage would always see half what the
     * check expects and be rejected. No discard variant, matching the coordinator -- see the note
     * on its 1:4 instance. */
    main_channel_upsampling4_instance.cfg.multiply_ratio = SAC_SRC_FOUR;
    main_channel_upsampling4_instance.cfg.divide_ratio = SAC_SRC_ONE;
    main_channel_upsampling4_instance.cfg.payload_size = MAIN_CHANNEL_SWC_PAYLOAD_SIZE *
                                                         main_channel_upsampling4_instance.cfg.divide_ratio /
                                                         main_channel_upsampling4_instance.cfg.multiply_ratio;
    main_channel_upsampling4_instance.cfg.payload_size =
        (main_channel_upsampling4_instance.cfg.payload_size * MAIN_CHANNEL_MAX_ACC_MUL) / MAIN_CHANNEL_MAX_ACC_DIV;

    /* Upsampling does not change the sample format. */
    main_channel_upsampling4_instance.cfg.input_sample_format = MAIN_CHANNEL_CONSUMER_SAC_SAMPLE_FORMAT;
    main_channel_upsampling4_instance.cfg.output_sample_format = MAIN_CHANNEL_CONSUMER_SAC_SAMPLE_FORMAT;
    main_channel_upsampling4_instance.cfg.channel_count = MAIN_CHANNEL_CHANNEL_COUNT;
    main_channel_upsampling4_processing = sac_processing_stage_init((void *)&main_channel_upsampling4_instance,
                                                                    "Audio Upsampling 4:1",
                                                                    main_channel_upsampling_iface, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Mute packet processing stage initialization. */
    main_channel_mute_packet_instance.is_tx = false;
    main_channel_mute_packet_processing = sac_processing_stage_init((void *)&main_channel_mute_packet_instance,
                                                                    "Mute packet", main_channel_mute_packet_iface,
                                                                    &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Processing stage unpacks into 24 bits on 32-bit words for I2S. */
    main_channel_unpacking_instance.packing_mode = SAC_UNPACK_24BITS;
    main_channel_unpacking_processing = sac_processing_stage_init((void *)&main_channel_unpacking_instance,
                                                                  "Audio Unpacking", main_channel_unpacking_iface,
                                                                  &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Processing stage that unpacks the received audio samples from 16 bits to 24 bits. */
#if (USB_AUDIO_ENABLED)
    main_channel_fbk_unpacking_instance.packing_mode = SAC_SCALE_16BITS_24BITS;
#else
    main_channel_fbk_unpacking_instance.packing_mode = SAC_UNPACK_24BITS_16BITS;
#endif
    main_channel_fbk_unpacking_processing = sac_processing_stage_init((void *)&main_channel_fbk_unpacking_instance,
                                                                      "Audio Unpacking", main_channel_unpacking_iface,
                                                                      &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Processing stage that decompresses audio samples if fallback is activated. */
    main_channel_decompression_instance.compression_mode = SAC_COMPRESSION_UNPACK_STEREO;
    main_channel_decompression_instance.sample_format = MAIN_CHANNEL_CONSUMER_SAC_SAMPLE_FORMAT;
    main_channel_decompression_processing = sac_processing_stage_init((void *)&main_channel_decompression_instance,
                                                                      "Audio Decompressing",
                                                                      main_channel_decompression_iface, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Audio sample accumulator processing stage initialization. */
    sac_processing_interface_t main_channel_sample_accumulator_iface = {
        .init = sac_sample_accumulator_init,
        .process = sac_sample_accumulator_process,
    };
    /* Make consumer packets always the same size. */
    main_channel_sample_accumulator_instance.max_accumulator_size = USB_AUDIO_ENABLED ? MAIN_CHANNEL_SWC_PAYLOAD_SIZE :
                                                                                        MAIN_CHANNEL_I2S_PAYLOAD_SIZE;
    main_channel_sample_accumulator_processing =
        sac_processing_stage_init((void *)&main_channel_sample_accumulator_instance, "Audio Sample Accumulator",
                                  main_channel_sample_accumulator_iface, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Processing stage that handles the volume control. */
    main_channel_volume_instance.initial_volume_level = 100;
    main_channel_volume_instance.sample_format = MAIN_CHANNEL_CONSUMER_SAC_SAMPLE_FORMAT;
    main_channel_volume_processing = sac_processing_stage_init((void *)&main_channel_volume_instance,
                                                               "Digital Volume Control", main_channel_volume_iface,
                                                               &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Processing stage that compensates the clock drift. */
#if HS_CDC_RESAMPLE
    /* Runs on the I2S side, after the rung's upsampler, so the rate and payload are the I2S ones on
     * every rung. Mirrors puretone_dongle's back channel, the SDK's other resampling CDC on I2S. */
    sac_processing_interface_t main_channel_cdc_iface = {
        .init = sac_cdc_init,
        .ctrl = sac_cdc_ctrl,
        .process = sac_cdc_process,
        .gate = NULL,
    };
    main_channel_cdc_instance.cdc_resampling_length = CDC_DEFAULT_RESAMPLING_LENGTH;
    main_channel_cdc_instance.cdc_queue_avg_size = sac_cdc_calculate_queue_average_size(
        HS_CDC_MAX_DRIFT_PPM, I2S_SAMPLE_RATE_HZ, MAIN_CHANNEL_SAMPLE_COUNT, CDC_DEFAULT_RESAMPLING_LENGTH);
    main_channel_cdc_instance.sample_format = MAIN_CHANNEL_CONSUMER_SAC_SAMPLE_FORMAT;
    main_channel_cdc_processing = sac_processing_stage_init((void *)&main_channel_cdc_instance, "CDC",
                                                            main_channel_cdc_iface, &sac_status);
#else
    main_channel_cdc_processing = sac_facade_cdc_processing_init(MAIN_CHANNEL_CONSUMER_SAC_SAMPLE_FORMAT, &sac_status);
#endif
    ASSERT_SAC_STATUS(sac_status);

    /* Processing stage that handles the mute on underflow. */
    main_channel_mute_on_underflow_instance.reload_value =
        sac_get_nb_packets_in_x_ms(30, MAIN_CHANNEL_I2S_PAYLOAD_SIZE, MAIN_CHANNEL_CHANNEL_COUNT,
                                   MAIN_CHANNEL_CONSUMER_SAC_SAMPLE_FORMAT, I2S_SAMPLE_RATE_HZ);

    main_channel_mute_on_underflow_processing =
        sac_processing_stage_init((void *)&main_channel_mute_on_underflow_instance, "Mute on underflow",
                                  main_channel_mute_on_underflow_iface, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Dummy consumer endpoint for the first pipeline stage. */
    sac_endpoint_cfg_t dummy_consumer_cfg = {
        .use_encapsulation = false,
        .delayed_action = false,
        .channel_count = MAIN_CHANNEL_CHANNEL_COUNT,
        .audio_payload_size = ((USB_AUDIO_ENABLED ? MAIN_CHANNEL_SWC_PAYLOAD_SIZE : MAIN_CHANNEL_I2S_PAYLOAD_SIZE) *
                               MAIN_CHANNEL_MAX_ACC_MUL) /
                              MAIN_CHANNEL_MAX_ACC_DIV,
        .queue_size = (MAIN_CHANNEL_MAX_ACC_MUL / MAIN_CHANNEL_MAX_ACC_DIV) + 1,
    };
    sac_endpoint_interface_t dummy_iface = {
        .action = ep_dummy_consume,
        .start = ep_dummy_start,
        .stop = ep_dummy_stop,
    };
    dummy_audio_consumer = sac_endpoint_init(NULL, "Audio EP (Consumer1)", dummy_iface, dummy_consumer_cfg,
                                             &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Audio pipeline initialization (SWC -> Accumulator). */
    sac_pipeline_cfg_t main_channel_pipeline_cfg = {
        .do_initial_buffering = false,
    };
    main_channel_sac_pipeline = sac_pipeline_init("SWC -> Accumulator", main_channel_swc_producer_endpoint,
                                                  main_channel_pipeline_cfg, dummy_audio_consumer, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Add processing stages. */
    sac_pipeline_add_processing(main_channel_sac_pipeline, main_channel_mute_packet_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_add_processing(main_channel_sac_pipeline, main_channel_fallback_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    /* Decompress. */
    sac_pipeline_add_processing(main_channel_sac_pipeline, main_channel_decompression_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    /* Unpack to 24-bit. */
    sac_pipeline_add_processing(main_channel_sac_pipeline, main_channel_fbk_unpacking_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#if !USB_AUDIO_ENABLED
    /* Unpack to 32-bit for I2S DMA transfer. */
    sac_pipeline_add_processing(main_channel_sac_pipeline, main_channel_unpacking_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#endif
    /* SRC. */
    sac_pipeline_add_processing(main_channel_sac_pipeline, main_channel_upsampling_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Audio pipeline setup. */
    sac_pipeline_setup(main_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Fallback mode configuration. */
    sac_fallback_mode_cfg_t mode_cfg = sac_fallback_mode_get_defaults();
    uint8_t mode_index;

    /* Fallback mode 0 configuration: 96kHz 24-bit. */
    mode_cfg.sample_count = MAIN_CHANNEL_SAMPLE_COUNT;
    uint8_t mode_index_96k = sac_fallback_add_mode(&main_channel_fallback_instance, "96kHz 24-bit", mode_cfg,
                                                   &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#if !USB_AUDIO_ENABLED
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index_96k, main_channel_unpacking_processing,
                                     &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#else
    (void)mode_index_96k;
#endif

    /* Fallback mode 1 configuration: 48kHz 24-bit. */
    mode_cfg.sample_count = MAIN_CHANNEL_FBK_1_SAMPLE_COUNT;
    mode_index = sac_fallback_add_mode(&main_channel_fallback_instance, "48kHz 24-bit", mode_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#if !USB_AUDIO_ENABLED
    /* When using I2S, unpacking is required to convert 24-bit audio aligned on 32-bit words. */
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index, main_channel_unpacking_processing,
                                     &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#endif
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index, main_channel_upsampling_processing,
                                     &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Fallback mode 2 configuration: 48kHz 16-bit. */
    mode_cfg.sample_count = MAIN_CHANNEL_FBK_2_SAMPLE_COUNT;
    mode_index = sac_fallback_add_mode(&main_channel_fallback_instance, "48kHz 16-bit", mode_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index, main_channel_upsampling_processing,
                                     &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index, main_channel_fbk_unpacking_processing,
                                     &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Fallback mode 3 configuration: 48kHz ADPCM. */
    mode_cfg.sample_count = MAIN_CHANNEL_FBK_3_SAMPLE_COUNT;
    mode_index = sac_fallback_add_mode(&main_channel_fallback_instance, "48kHz ADPCM", mode_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index, main_channel_upsampling_processing,
                                     &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index, main_channel_decompression_processing,
                                     &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Fallback mode 4 configuration: 24kHz ADPCM. Mirrors the coordinator's mode 4 -- same chain
     * as mode 3 with the 4:1 interpolator in place of the 2:1. The mode index is a wire-level
     * contract, so both sides must be flashed together. */
    mode_cfg.sample_count = MAIN_CHANNEL_FBK_4_SAMPLE_COUNT;
    mode_index = sac_fallback_add_mode(&main_channel_fallback_instance, "24kHz ADPCM", mode_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index, main_channel_upsampling4_processing,
                                     &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index, main_channel_decompression_processing,
                                     &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /** Start fallback at the highest ACTIVE mode. */
#if MAIN_CHANNEL_ALLOW_96K
    sac_fallback_set_current_mode(&main_channel_fallback_instance, 0, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#else
    /* Mirror the coordinator's ceiling -- see MAIN_CHANNEL_ALLOW_96K in sac_cfg.h.
     *
     * This side receives and follows the mode in the transmitted header, so capping the
     * coordinator does cap what actually crosses the air. What it does not cap is where this
     * side STARTS: the node keeps its own fallback instance, with its own trigger and
     * recover counters, and it began at mode 0 regardless. That showed as fb=0 96kHz on the
     * console from boot until the first packet arrived, which is both misleading and simply
     * untrue -- the coordinator was never going to send that mode.
     *
     * Deactivating it here also stops this instance's own recovery from ever selecting a
     * mode the other end has switched off. */
    sac_fallback_mode_set_active_state(&main_channel_fallback_instance, 0, false, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_set_current_mode(&main_channel_fallback_instance, 1, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#endif

    /* Second pipeline stage: Accumulator -> Audio output. */
    dummy_audio_producer = sac_endpoint_init(NULL, "ACC EP (Producer)", dummy_iface, dummy_consumer_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    sac_endpoint_cfg_t audio_consumer_cfg = {
        .use_encapsulation = false,
        .delayed_action = !USB_AUDIO_ENABLED,
        .channel_count = MAIN_CHANNEL_CHANNEL_COUNT,
        .audio_payload_size = USB_AUDIO_ENABLED ? MAIN_CHANNEL_SWC_PAYLOAD_SIZE : MAIN_CHANNEL_I2S_PAYLOAD_SIZE,
        .queue_size = MAIN_CHANNEL_LATENCY_QUEUE_SIZE,
    };
    main_channel_consumer_endpoint = sac_endpoint_init(NULL, "Audio EP (Consumer)", main_channel_consumer_iface,
                                                       audio_consumer_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    sac_pipeline_cfg_t main_channel_accumulator_pipeline_cfg = {
        .do_initial_buffering = false,
    };
    main_channel_accumulator_pipeline = sac_pipeline_init("Accumulator -> Audio", dummy_audio_producer,
                                                          main_channel_accumulator_pipeline_cfg,
                                                          main_channel_consumer_endpoint, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    sac_endpoint_link(dummy_audio_consumer, dummy_audio_producer, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    sac_pipeline_add_processing(main_channel_accumulator_pipeline, main_channel_sample_accumulator_processing,
                                &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#if !USB_AUDIO_ENABLED
    /* 24-bit packed audio volume not supported. */
    sac_pipeline_add_processing(main_channel_accumulator_pipeline, main_channel_volume_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_add_processing(main_channel_accumulator_pipeline, main_channel_cdc_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_add_processing(main_channel_accumulator_pipeline, main_channel_mute_on_underflow_processing,
                                &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#endif

    /* Audio pipeline setup. */
    sac_pipeline_setup(main_channel_accumulator_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
}

/** @brief Initialize the audio fallback processing stage interface.
 *
 *  @param[out] iface  Processing interface.
 */
static void app_audio_core_fallback_interface_init(sac_processing_interface_t *iface)
{
    iface->init = sac_fallback_init;
    iface->ctrl = NULL;
    iface->process = sac_fallback_process;
    iface->gate = NULL;
}

/** @brief Initialize the audio upsampling processing stage interface.
 *
 *  @param[out] iface  Processing interface.
 */
static void app_audio_core_upsampling_interface_init(sac_processing_interface_t *iface)
{
    iface->init = sac_src_cmsis_init;
    iface->ctrl = NULL;
    iface->process = sac_src_cmsis_process;
    iface->gate = sac_fallback_gate_is_process_active;
}

/** @brief Initialize the audio mute packet processing stage interface.
 *
 *  @param[out] iface  Processing interface.
 */
static void app_audio_core_mute_packet_interface_init(sac_processing_interface_t *iface)
{
    iface->init = NULL;
    iface->ctrl = NULL;
    iface->process = sac_mute_packet_process;
    iface->gate = NULL;
}

/** @brief Initialize the audio unpacking processing stage interface.
 *
 *  @param[out] iface  Processing interface.
 */
static void app_audio_core_unpacking_interface_init(sac_processing_interface_t *iface)
{
    iface->init = sac_packing_init;
    iface->ctrl = sac_packing_ctrl;
    iface->process = sac_packing_process;
    iface->gate = sac_fallback_gate_is_process_active;
}

/** @brief Initialize the audio decompressing processing stage interface.
 *
 *  @param[out] iface  Processing interface.
 */
static void app_audio_core_decompressing_interface_init(sac_processing_interface_t *iface)
{
    iface->init = sac_compression_init;
    iface->ctrl = sac_compression_ctrl;
    iface->process = sac_compression_process;
    iface->gate = sac_fallback_gate_is_process_active;
}

/** @brief Initialize the digital volume control audio processing stage interface.
 *
 *  @param[out] iface  Processing interface.
 */
static void app_audio_core_volume_interface_init(sac_processing_interface_t *iface)
{
    iface->init = sac_volume_init;
    iface->ctrl = sac_volume_ctrl;
    iface->process = sac_volume_process;
    iface->gate = NULL;
}

/** @brief Initialize the mute on underflow audio processing stage interface.
 *
 *  @param[out] iface  Processing interface.
 */
static void app_audio_core_mute_on_underflow_interface_init(sac_processing_interface_t *iface)
{
    iface->init = sac_mute_on_underflow_init;
    iface->ctrl = NULL;
    iface->process = sac_mute_on_underflow_process;
    iface->gate = NULL;
}

/** @brief Volume up button callback.
 */
static void volume_up(void)
{
    sac_status_t sac_status = SAC_OK;

    sac_processing_ctrl(main_channel_volume_processing, main_channel_accumulator_pipeline, SAC_VOLUME_INCREASE,
                        SAC_NO_ARG, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
}

/** @brief Volume down button callback.
 */
static void volume_down(void)
{
    sac_status_t sac_status = SAC_OK;

    sac_processing_ctrl(main_channel_volume_processing, main_channel_accumulator_pipeline, SAC_VOLUME_DECREASE,
                        SAC_NO_ARG, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
}

/** @brief Check if stats should be printed.
 *
 *  @retval 0  Stats should not be printed.
 *  @retval 1  Stats should be printed.
 */
static bool should_print_stats(void)
{
    static uint32_t tick_start;
    uint32_t current_tick = facade_get_tick_ms();

    if (device_pairing_state != DEVICE_PAIRED) {
        tick_start = current_tick;
        return false;
    }

    if ((current_tick - tick_start) >= PRINT_INTERVAL_MS) {
        tick_start = current_tick;
        return true;
    }

    return false;
}

/** @brief Print the audio and wireless statistics.
 */
static void print_stats(void)
{
    if (device_pairing_state != DEVICE_PAIRED) {
        return;
    }

#if !STATS_VERBOSE
    print_stats_compact();
#else

    static char stats_string[STATS_ARRAY_LENGTH];
    int string_length = 0;
    sac_status_t sac_status = SAC_OK;
    swc_error_t swc_err = SWC_ERR_NONE;

    const char *device_str = "\n<   NODE   >\n\r";
    const char *audio_stats_str = "\n<<  Audio Core Statistics  >>\n\r";
    const char *fallback_stats_str = "\n<<  Fallback Statistics  >>\n\r";
    const char *wireless_stats_str = "\n<<  Wireless Core Statistics  >>\n\r";

    memset(stats_string, 0, sizeof(stats_string));

    /* ** Device Prelude ** */
    string_length += snprintf(stats_string + string_length, sizeof(stats_string) - string_length, device_str);

    if (certification_mode != FACADE_CERTIF_NONE) {
        string_length += snprintf(stats_string + string_length, sizeof(stats_string) - string_length,
                                  "Cert. Mode: %i\r\n", certification_mode);
    }

    /* ** Audio statistics ** */
    string_length += snprintf(stats_string + string_length, sizeof(stats_string) - string_length, audio_stats_str);
    /* What the pool actually cost, so SAC_MEM_POOL_SIZE can be set from a measurement. Allocation
     * happens once at init and never grows, so this figure is final by the first print. */
    string_length += snprintf(stats_string + string_length, sizeof(stats_string) - string_length,
                              "Mem Pool: %lu/%u bytes\r\n",
                              (unsigned long)sac_get_allocated_bytes(&sac_status), (unsigned)SAC_MEM_POOL_SIZE);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_update_stats(main_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    string_length += sac_pipeline_format_stats(main_channel_sac_pipeline, stats_string + string_length,
                                               sizeof(stats_string) - string_length, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    sac_pipeline_update_stats(main_channel_accumulator_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#if HS_CDC_RESAMPLE
    /* Inflated/deflated packet counts: the only direct evidence the drift is being absorbed. Both
     * staying at zero on a slave HS means the CDC is not acting; one climbing steadily is normal. */
    string_length += sac_cdc_format_stats(&main_channel_cdc_instance, stats_string + string_length,
                                          sizeof(stats_string) - string_length, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#endif
    string_length += sac_pipeline_format_stats(main_channel_accumulator_pipeline, stats_string + string_length,
                                               sizeof(stats_string) - string_length, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* ** Audio fallback statistics ** */
    string_length += snprintf(stats_string + string_length, sizeof(stats_string) - string_length, fallback_stats_str);
    string_length += sac_fallback_format_stats(&main_channel_fallback_instance, stats_string + string_length,
                                               sizeof(stats_string) - string_length, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* ** Wireless statistics ** */
    string_length += snprintf(stats_string + string_length, sizeof(stats_string) - string_length, wireless_stats_str);
    swc_connection_t *connections[] = {rx_audio_conn, tx_data_conn, rx_data_conn};

    for (uint8_t i = 0; i < ARRAY_SIZE(connections); i++) {
        swc_connection_update_stats(connections[i], &swc_err);
        ASSERT_SWC_STATUS(swc_err);
        string_length += swc_connection_format_stats(connections[i], stats_string + string_length,
                                                     sizeof(stats_string) - string_length, &swc_err);
        ASSERT_SWC_STATUS(swc_err);
    }

    facade_print_string(stats_string);
#endif /* !STATS_VERBOSE */

    print_diagnostics();
}

#if !STATS_VERBOSE
/** @brief Map a fallback mode index to the rung's name. */
static const char *fallback_mode_name(uint8_t mode)
{
    static const char *const names[] = {
        "96kHz 24-bit", "48kHz 24-bit", "48kHz 16-bit", "48kHz ADPCM", "24kHz ADPCM",
    };

    return (mode < ARRAY_SIZE(names)) ? names[mode] : "?";
}

/** @brief One line a second: which rung, and the counters that belong to this role.
 *
 *  The node receives, so rejected packets are its business. rej/s counts packets that arrived and
 *  could not be decoded -- which is what close-range obstruction is expected to produce, since the
 *  direct path is blocked and what reaches the antenna is reflections at different delays. That is
 *  inter-symbol interference, and it is answered by ISI mitigation, not by retransmission: every
 *  retry of a smeared packet is smeared the same way.
 *
 *  Read against the coordinator's cca_fail/s, which counts packets that were never sent at all.
 *  rej climbing while rx holds is the multipath signature; cca_fail climbing is the busy-channel
 *  one. They need different fixes and sound identical.
 *
 *  Rates rather than totals, because a dropout lasts tens of milliseconds and a free-running
 *  counter cannot show one without differencing two lines by eye.
 */
static void print_stats_compact(void)
{
    static uint32_t prev_rx_ok, prev_rej, prev_miss, prev_tick;
    static bool prev_valid;

    char line[224];
    int len;
    swc_error_t swc_err = SWC_ERR_NONE;
    sac_status_t sac_status = SAC_OK;
    uint32_t now = facade_get_tick_ms();
    swc_fallback_info_t info = swc_connection_get_fallback_info(rx_audio_conn, &swc_err);
    swc_statistics_t *rx = swc_connection_update_stats(rx_audio_conn, &swc_err);
    uint8_t fb_mode = sac_fallback_get_current_mode(&main_channel_fallback_instance, &sac_status);
    uint32_t rx_ok = (rx != NULL) ? rx->packet_successfully_received_count : 0;
    uint32_t rej = (rx != NULL) ? rx->packet_rejected_count : 0;
    uint32_t miss = (rx != NULL) ? rx->no_packet_reception_count : 0;
    uint32_t rx_rate = 0;
    uint32_t rej_rate = 0;
    uint32_t miss_rate = 0;

    if (prev_valid) {
        uint32_t dms = now - prev_tick;

        if (dms > 0) {
            rx_rate = (uint32_t)(((uint64_t)(rx_ok - prev_rx_ok) * 1000U) / dms);
            rej_rate = (uint32_t)(((uint64_t)(rej - prev_rej) * 1000U) / dms);
            miss_rate = (uint32_t)(((uint64_t)(miss - prev_miss) * 1000U) / dms);
        }
    }
    prev_rx_ok = rx_ok;
    prev_rej = rej;
    prev_miss = miss;
    prev_tick = now;
    prev_valid = true;

    uint32_t slots = rx_rate + miss_rate;
    uint32_t fill_pct = (slots > 0) ? (uint32_t)(((uint64_t)rx_rate * 100U) / slots) : 0;

    /* Longest silence on the coordinator's data connection this second, in ms, counting a
     * silence still in progress. This is the quantity link_is_up() times out on: nominal is
     * DATA_TX_PERIOD_MS (10), COORD_RX_TIMEOUT_MS (200) makes the link read down, and 200 plus
     * the AT layer's 400 ms debounce is LE_UWB_DISCONNECTED. Printed because a disconnect on
     * the walk back from an obstruction was reported and not reproduced. The first bench
     * capture with it (2026-09-29) showed the coordinator's data connection sending nothing for
     * ~5 s while its audio still flowed with idle slots to spare -- so dgap climbing while rx=
     * holds is the data connection stalling, and dgap climbing with rx= at 0 as well is a link
     * that is really gone. The DG's dslot/dcca/dfull say why its data stopped.
     *
     * Reset after reading. A packet landing between the read and the reset loses its gap, which
     * can only under-report by one sample; not worth a critical section in a stats print. */
    uint32_t gap_ms = s_coord_rx_gap_max;

    if (s_coord_rx_seen && ((now - s_coord_rx_tick) > gap_ms)) {
        gap_ms = now - s_coord_rx_tick;
    }
    s_coord_rx_gap_max = 0;

    /* Fraction of this connection's scheduled receive slots that carried a packet.
     *
     * rx + miss is the number of slots the schedule gave this connection, and it was measured
     * equal to the coordinator's transmitted packet count -- 834 + 1964 against tx=2798,
     * exact -- so at a rung where the coordinator fills every slot this IS the arrival rate,
     * and it is available here without correlating two consoles.
     *
     * It is NOT the arrival rate at a rung where the coordinator has slots with nothing to
     * send. Those idle slots are counted as misses here, so the figure reads low: at mode 4
     * the coordinator idles around 1200 slots a second, which turns a real 34% into 19%. Read
     * it at a rung where the DG reports idle=0 -- modes 0 to 2 measured exactly 0 -- or read
     * it only as a relative number between two distances.
     *
     * Integer percent on purpose: this gets compared between distances by eye, and a decimal
     * would imply a precision a one-second window does not have.
     */
    len = snprintf(line, sizeof(line),
                   "[HS] " FW_VERSION_COMPACT " %lu fb=%u %-13s rx=%lu/s rej=%lu/s miss=%lu/s fill=%lu%% lm=%u dgap=%lums",
                   (unsigned long)now, (unsigned)fb_mode, fallback_mode_name(fb_mode), (unsigned long)rx_rate,
                   (unsigned long)rej_rate, (unsigned long)miss_rate, (unsigned long)fill_pct,
                   (unsigned)info.link_margin, (unsigned long)gap_ms);

    /* Scheduler-timer state on the SAME line, not a second one. It is only ever read next to
     * the packet counters -- the wedge shows as those counters going quiet WHILE the timer
     * still says it is running -- and on two lines a terminal can scroll them apart, or a
     * paste can carry one without the other. Omitted entirely when it reads the all-zero that
     * a single-radio board always gives, so single-radio logs are unchanged.
     *
     * Truncation is guarded rather than assumed: snprintf returns what it WOULD have written,
     * so len can already exceed the buffer, and using it as an offset would be undefined. */
    if ((len > 0) && ((size_t)len < sizeof(line))) {
        uint32_t t_cr1 = 0, t_arr = 0, t_cnt = 0, t_dier = 0;

        if (facade_get_multi_radio_timer_regs(&t_cr1, &t_arr, &t_cnt, &t_dier) &&
            ((t_cr1 | t_arr | t_cnt | t_dier) != 0)) {
            snprintf(line + len, sizeof(line) - (size_t)len,
                     " tim4: cen=%lu arr=%lu cnt=%lu uie=%lu (cr1=0x%lX dier=0x%lX)",
                     (unsigned long)(t_cr1 & 0x1u), (unsigned long)t_arr, (unsigned long)t_cnt,
                     (unsigned long)(t_dier & 0x1u), (unsigned long)t_cr1, (unsigned long)t_dier);
        }
    }

    facade_print_string(line);
    facade_print_string("\r\n");
}
#endif /* !STATS_VERBOSE */

/** @brief Print the liveness counters, and the HardFault snapshot if there is one.
 *
 *  This is the role that can be built dual-radio, so the per-radio split earns its place here: one
 *  radio's interrupt and DMA counters freezing while the other keeps ticking is the wedge
 *  signature, and the packet statistics cannot show it -- the connection goes quiet either way.
 *  mrt separates a dead scheduler from radios that are simply not being serviced.
 *
 *  The fault line appears only when there has been a fault. Its absence proves nothing, since a
 *  board stuck in a while(1) faults nothing; its presence proves the failure was a fault rather
 *  than a hang, which is the first thing worth knowing and is invisible from outside.
 */
static void print_diagnostics(void)
{
    char line[160];
    uint32_t r1_irq = 0, r2_irq = 0, r1_dma = 0, r2_dma = 0;
    uint32_t mrt = 0, frt_unused = 0;
    bool irq1 = false, irq2 = false;

    (void)facade_get_radio_hw_counters(&r1_irq, &r2_irq, &r1_dma, &r2_dma);
    /* frt is discarded: it is the same counter facade_get_tick_ms() returns. */
    (void)facade_get_sched_liveness(&mrt, &frt_unused, &irq1, &irq2);

#if STATS_VERBOSE
    snprintf(line, sizeof(line), "Liveness: irq=%lu/%lu dma=%lu/%lu mrt=%lu irq_pin=%d/%d\r\n",
             (unsigned long)r1_irq, (unsigned long)r2_irq, (unsigned long)r1_dma, (unsigned long)r2_dma,
             (unsigned long)mrt, (int)irq1, (int)irq2);
    facade_print_string(line);
#endif

    uint32_t cfsr = 0, hfsr = 0, pc = 0, lr = 0;

    if (facade_get_hardfault_snapshot(&cfsr, &hfsr, &pc, &lr) && ((cfsr | hfsr | pc | lr) != 0)) {
        snprintf(line, sizeof(line), "Fault: cfsr=0x%08lX hfsr=0x%08lX pc=0x%08lX lr=0x%08lX\r\n",
                 (unsigned long)cfsr, (unsigned long)hfsr, (unsigned long)pc, (unsigned long)lr);
        facade_print_string(line);
    }

}

/** @brief Callback sends the link margin at the DATA_TX_PERIOD_MS interval.
 */
static void data_callback(void)
{
    swc_error_t swc_err = SWC_ERR_NONE;
    swc_fallback_info_t fallback_info = {0};
    user_data_t transmitted_user_data = {0};

    /* Send the link margin to the Coordinator. */
    fallback_info = swc_connection_get_fallback_info(rx_audio_conn, &swc_err);
    ASSERT_SWC_STATUS(swc_err);

    transmitted_user_data.link_margin = fallback_info.link_margin;
#if HEARTBEAT_DOT
    transmitted_user_data.battery_pct = s_loop_beat;
#endif
#if RESET_CAUSE_REPORT
    {
        /* Fifteen frames, one a packet: the high nibble numbers the frame 1..15, the low nibble
         * is its data -- cause (2), uptime (2), fault kind (1), fault code (2), fault pc (8). The
         * values are sampled once a cycle, at frame 1, so the DG never joins halves of two
         * different seconds. Called from the data timer's interrupt only, so the statics need no
         * guard. Layout at RESET_CAUSE_REPORT in puretone_unidirectional_coord.c. */
        static uint8_t frame;       /* 0..14 */
        static uint8_t nibble[15];

        if (frame == 0U) {
            uint32_t uptime_s = facade_get_tick_ms() / 1000U;
            uint8_t cause = facade_get_reset_cause();
            uint8_t fault_kind = FACADE_FAULT_NONE;
            int32_t fault_code = 0;
            uint32_t fault_pc = 0;

            facade_fault_last(&fault_kind, &fault_code, &fault_pc);
            if (uptime_s > 255U) {
                uptime_s = 255U;
            }
            nibble[0] = cause & 0x0FU;
            nibble[1] = (cause >> 4) & 0x0FU;
            nibble[2] = (uint8_t)(uptime_s & 0x0FU);
            nibble[3] = (uint8_t)((uptime_s >> 4) & 0x0FU);
            nibble[4] = fault_kind & 0x0FU;
            nibble[5] = (uint8_t)((uint32_t)fault_code & 0x0FU);
            nibble[6] = (uint8_t)(((uint32_t)fault_code >> 4) & 0x0FU);
            for (uint8_t i = 0; i < 8U; i++) {
                nibble[7U + i] = (uint8_t)((fault_pc >> (4U * i)) & 0x0FU);
            }
        }
        transmitted_user_data.battery_pct = (uint8_t)(((frame + 1U) << 4) | nibble[frame]);
        frame = (uint8_t)((frame + 1U) % 15U);
    }
#endif
    /* button_state stays zero. Up to v2.4.1 it mirrored button 2 onto the peer's LED 4; button 2
     * now switches the I2S, and a press there has no business blinking a LED on the other
     * device. The field keeps its place -- user_data_t is append-only -- and zero reads as
     * "not pressed" on a v2.4.1 peer. */

    /* Media key, if one is waiting. Cleared as it is packed: it is an edge, and the sender
     * has no way to learn whether this packet arrived. Costs no airtime -- cmd_type sits
     * ahead of vendor_id, so user_data_tx_size() was already sending this byte as a zero. */
    transmitted_user_data.cmd_type = s_pending_cmd;
    s_pending_cmd = 0;

    user_data_pack_vendor(&transmitted_user_data);

    /* user_data_tx_size(), not sizeof(). The struct now reserves room for the vendor block,
     * which is empty in almost every packet; sending the whole thing would put that reserved
     * space on the air a hundred times a second to carry nothing. See the header. */
    wireless_send_data(&transmitted_user_data, user_data_tx_size(&transmitted_user_data), &swc_err);
}

/** @brief Button 2: switch the I2S between the on-board codec and the external header.
 *
 *  Goes through at_cmd_core so that the button and AT+I2S_MUX share one selection; see
 *  at_cmd_core_toggle_i2s_mux(). Safe from wherever facade_button_handling() is pumped --
 *  paired, unpaired, mid-pairing or during the boot reconnect -- because it touches no
 *  connection or pipeline state: a GPIO, two LEDs and a flag the I2S backend re-applies the
 *  next time the audio comes up.
 */
static void i2s_mux_button_callback(void)
{
    facade_print_string(at_cmd_core_toggle_i2s_mux() ? "[I2S] mux -> EXT\r\n" : "[I2S] mux -> ON_BOARD\r\n");
}

/** @brief Apply an I2S MUX selection, from AT+I2S_MUX or from the button, and show it.
 *
 *  @param[in] use_ext  true = external header, false = on-board codec.
 */
static void i2s_mux_apply(bool use_ext)
{
    facade_set_i2s_mux(use_ext);
    facade_i2s_mux_status(use_ext, false);
}

/** @brief Handle pairing button callback.
 */
static void pairing_button_callback(void)
{
    /* Called from inside the boot-reconnect polling loop: defer, so the connection handles
     * stay valid until the loop has unwound. */
    if (s_boot_reconnect_active) {
        s_boot_reconnect_abort = true;
        return;
    }

    switch (device_pairing_state) {
    case DEVICE_PAIRED:
        unpair_device(true);
        break;
    case DEVICE_PAIRING:
        abort_pairing_procedure();
        break;
    case DEVICE_UNPAIRED:
        enter_pairing_mode();
        break;
    default:
        break;
    }
}

/** @brief Enter Pairing Mode using the Pairing Module.
 */
static void enter_pairing_mode(void)
{
    swc_error_t swc_err = SWC_ERR_NONE;
    pairing_error_t pairing_err = PAIRING_ERR_NONE;
    pairing_event_t pairing_event = PAIRING_EVENT_NONE;

    /* Set the pairing state. */
    device_pairing_state = DEVICE_PAIRING;

    facade_notify_enter_pairing();
    at_cmd_core_notify_pairing_started();

    /* The wireless core must be stopped before starting the pairing procedure. */
    if (swc_get_status() == SWC_STATUS_RUNNING) {
        swc_disconnect(&swc_err);
        ASSERT_SWC_STATUS(swc_err);
    }

    /* Give the information to the Pairing Module. */
    app_pairing_cfg.app_code = PAIRING_APP_CODE;
    app_pairing_cfg.timeout_sec = PAIRING_TIMEOUT_IN_SECONDS;
    app_pairing_cfg.application_callback = pairing_process_callback;
    app_pairing_cfg.memory_pool = swc_memory_pool;
    app_pairing_cfg.memory_pool_size = SWC_MEM_POOL_SIZE;
    app_pairing_cfg.context_switch_callback = facade_context_switch_trigger;
    pairing_event = pairing_node_start(&app_pairing_cfg, &pairing_assigned_address, PAIRING_DEVICE_ROLE_NODE,
                                       &pairing_err);
    if (pairing_err != PAIRING_ERR_NONE) {
        /* Both codes, because the sentence alone cannot tell a dead SPI bus from a full queue:
         * pairing_err is a pairing_error_t (pairing_def.h), and when it is
         * PAIRING_ERR_WIRELESS_ERROR (7) swc names the swc_error_t of the first SWC call that failed.
         * swc=0 next to a 7 means no SWC call failed: the module rejected a received message.
         */
        char buffer[80];

        snprintf(buffer, sizeof(buffer), "An error occurred during the pairing process. pairing_err=%d swc=%d",
                 (int)pairing_err, (int)pairing_get_swc_error());
        facade_print_error_string(buffer);
#if RESET_CAUSE_REPORT
        /* code: the pairing error in the low nibble, the SWC error behind it above. */
        facade_fault_reset(FACADE_FAULT_PAIRING, (int32_t)pairing_err, (uint32_t)(int32_t)pairing_get_swc_error());
#endif
        while (1);
    }

    /* Handle the pairing events. */
    switch (pairing_event) {
    case PAIRING_EVENT_SUCCESS:
        /* Indicate that the pairing process was successful. */
        facade_notify_pairing_successful();
        at_cmd_core_notify_pairing_result(true);

        /* Persist before connecting, so a power cut between the two does not lose a pairing
         * the user has already been told succeeded. */
        (void)reconnect_store_save(&pairing_assigned_address);

        app_init();
        device_pairing_state = DEVICE_PAIRED;

        break;
    case PAIRING_EVENT_TIMEOUT:
    case PAIRING_EVENT_INVALID_APP_CODE:
    case PAIRING_EVENT_ABORT:
    default:
        /* Indicate that the pairing process was unsuccessful. */
        facade_notify_not_paired();

        /* Every unsuccessful outcome reports the same way -- timeout, invalid app code and
         * abort all reach here. A host that asked for pairing needs to learn that it ended
         * far more than it needs to learn which of the three ended it, and silence is the one
         * answer it cannot act on. */
        at_cmd_core_notify_pairing_result(false);
        device_pairing_state = DEVICE_UNPAIRED;
        break;
    }
}

/** @brief Has the coordinator been heard from recently?
 *
 *  Measured directly rather than asked of the Wireless Core. A node CAN answer this from
 *  connection status -- it loses sync when the coordinator goes away, unlike a coordinator,
 *  which is handed synced == true unconditionally -- but doing it the same way on both roles
 *  means one mechanism to reason about instead of two that fail differently.
 *
 *  @return true if a packet arrived within COORD_RX_TIMEOUT_MS.
 */
static bool link_is_up(void)
{
    if (!s_coord_rx_seen) {
        return false;
    }

    return (facade_get_tick_ms() - s_coord_rx_tick) < COORD_RX_TIMEOUT_MS;
}

/** @brief Bring the link up on the persisted pairing, without waiting for the peer.
 *
 *  The half of a reconnect that boot and AT+LE_UWB_CONNECT share: load the record, rebuild
 *  what the wireless core needs from it, start the core and the audio path. Returns as soon
 *  as that is done -- whether the coordinator is actually there is the caller's question, and
 *  link_is_up() answers it.
 *
 *  @return true if a record was found and the link was started (device is DEVICE_PAIRED);
 *          false if there is no usable record, in which case nothing was touched.
 */
static bool restore_stored_link(void)
{
    if (!reconnect_store_load(&pairing_assigned_address)) {
        return false;
    }

    if (pairing_assigned_address.node_address == 0) {
        return false;
    }

    /* No discovery list to rebuild on this role: app_swc_core_init() takes both addresses
     * straight out of pairing_assigned_address, which reconnect_store_load() has just
     * filled. The coordinator needs the extra step; this side does not. */

    /* Say so on the LED as well as the console. The console is the bench's instrument; the
     * LED is what someone standing in front of the product can read, and on a board with no
     * display it is the only thing separating "restoring your pairing" from "pairing now".
     */
    facade_notify_reconnecting();
    facade_print_string("[BOOT] reconnecting to stored pair\r\n");
    /* And on the AT port, which is the only channel a host has: the console line above is
     * compiled out on the boards that ship with CONSOLE_SILENT. */
    at_cmd_core_notify_reconnecting();

    app_init();
    device_pairing_state = DEVICE_PAIRED;

    return true;
}

#if !HOST_LINK_CONTROL
/** @brief Re-establish a persisted pairing without running the pairing procedure.
 *
 *  @return BOOT_RECONNECT_OK    link re-established;
 *          BOOT_RECONNECT_PAIR  no usable record, or the user aborted -- caller pairs;
 *          BOOT_RECONNECT_IDLE  a record existed but the coordinator was not up in time.
 */
static boot_reconnect_result_t try_boot_reconnect(void)
{
    uint32_t start;
    bool connected = false;

#if !BOOT_RECONNECT_ENABLE
    /* Built to pair on every boot: answer as a factory device would. See BOOT_RECONNECT_ENABLE. */
    facade_print_string("[BOOT] reconnect disabled by build; pairing\r\n");
    return BOOT_RECONNECT_PAIR;
#endif

    if (!restore_stored_link()) {
        return BOOT_RECONNECT_PAIR;
    }

    s_boot_reconnect_abort = false;
    s_boot_reconnect_active = true;

    start = facade_get_tick_ms();
    while ((facade_get_tick_ms() - start) < RECONNECT_TIMEOUT_MS) {
        if (link_is_up()) {
            connected = true;
            break;
        }
#if RESET_CAUSE_REPORT
        facade_watchdog_feed();
#endif
        facade_button_handling();
        at_cmd_core_process();

        if (s_boot_reconnect_abort) {
            break;
        }
    }

    s_boot_reconnect_active = false;

    if (connected) {
        facade_notify_pairing_successful();
        facade_print_string("[BOOT] reconnected\r\n");
        return BOOT_RECONNECT_OK;
    }

    if (s_boot_reconnect_abort) {
        unpair_device(false);
        return BOOT_RECONNECT_PAIR;
    }

    /* Timeout with the core still up: the coordinator just is not on yet. Leave the wireless
     * core running and keep waiting, exactly as the coordinator does.
     *
     * This side could instead fall through to pairing, and that would be wrong in a way that
     * is not obvious: a coordinator that timed out is sitting with its core running and
     * transmitting a schedule -- it is NOT in pairing mode. A node that answered a timeout by
     * entering pairing would therefore never meet it. Whichever device is switched on second
     * has to be able to join the first, and both waiting is what makes that true. Pairing
     * stays reachable through the button. */
    facade_print_string("[BOOT] stored pair did not answer; core left running\r\n");
    return BOOT_RECONNECT_IDLE;
}
#endif /* !HOST_LINK_CONTROL */

#if BOOT_RECONNECT_REPAIR_MS
/** @brief Keep the restored link open a little longer after a boot-reconnect timeout.
 *
 *  Same contract as the polling loop in try_boot_reconnect(): a pairing request from a button
 *  or AT only raises s_boot_reconnect_abort, and this loop unwinds before anything is torn
 *  down. It reads no connection handle -- link_is_up() looks at the heartbeat stamp only -- so
 *  an AT+LE_UWB_DISCONNECT that tears the link down from inside at_cmd_core_process() is safe
 *  here, and is noticed as the pairing state leaving DEVICE_PAIRED.
 *
 *  @param[in] duration_ms  How long to keep waiting for the coordinator.
 *  @return true if the caller should tear down and pair: the coordinator stayed silent, or the user
 *          asked to pair. false if the link came up, or something else already took the link
 *          down -- in both cases there is nothing left for the caller to do.
 */
static bool boot_reconnect_idle_wait(uint32_t duration_ms)
{
    uint32_t start = facade_get_tick_ms();
    bool pair = true;

    /* Before the loop, not only inside it: with a zero grace the loop body never runs, and an
     * AT+LE_UWB_DISCONNECT handled during the reconnect poll has already torn everything down.
     * Answering "pair" then would have the caller tear down a second time. */
    if (device_pairing_state != DEVICE_PAIRED) {
        return false;
    }

    s_boot_reconnect_abort = false;
    s_boot_reconnect_active = true;

    while ((facade_get_tick_ms() - start) < duration_ms) {
        if (device_pairing_state != DEVICE_PAIRED) {
            pair = false;
            break;
        }
        if (link_is_up()) {
            facade_notify_pairing_successful();
            facade_print_string("[BOOT] reconnected\r\n");
            pair = false;
            break;
        }
#if RESET_CAUSE_REPORT
        facade_watchdog_feed();
#endif
        facade_button_handling();
        at_cmd_core_process();

        if (s_boot_reconnect_abort) {
            break;
        }
    }

    s_boot_reconnect_active = false;

    return pair;
}
#endif /* BOOT_RECONNECT_REPAIR_MS */

#if AUTO_REPAIR_MS
/** @brief Start another pairing attempt once the device has been UNPAIRED for a while.
 *
 *  Main-loop tick. Covers every way of ending up unpaired -- a pairing that timed out
 *  (including the one started after the boot-reconnect grace period), a never-paired boot, a
 *  button unpair. Pairing is blocking, so the timer simply restarts from the moment the loop
 *  sees UNPAIRED again.
 *
 *  Not after AT+LE_UWB_DISCONNECT / SHUTDOWN. Those leave this application UNPAIRED as well --
 *  it has no standby state to park in, unlike the headset line this was ported from -- so
 *  without s_auto_repair_inhibit a host that asked for the link down would get a pairing
 *  attempt three seconds later, on radios that SHUTDOWN has just unpowered.
 */
static void auto_repair_tick(void)
{
    static bool armed;
    static uint32_t unpaired_since;

    if ((device_pairing_state != DEVICE_UNPAIRED) || s_auto_repair_inhibit) {
        armed = false;
        return;
    }
    if (!armed) {
        armed = true;
        unpaired_since = facade_get_tick_ms();
        return;
    }
    if ((facade_get_tick_ms() - unpaired_since) < AUTO_REPAIR_MS) {
        return;
    }
    armed = false;
    facade_print_string("[PAIR] unpaired; pairing again\r\n");
    enter_pairing_mode();
}
#endif /* AUTO_REPAIR_MS */

/** @brief Unpair the device. This will reset its internal state.
 *
 *  @param[in] forget_peer  true to also erase the persisted pairing address. false tears the
 *                          link down but KEEPS the record, which is what an aborted
 *                          reconnect wants: the user asked to pair now, not to forget who
 *                          they were paired with.
 */
static void unpair_device(bool forget_peer)
{
    swc_error_t swc_err = SWC_ERR_NONE;
    sac_status_t sac_status = SAC_OK;

    device_pairing_state = DEVICE_UNPAIRED;

    /* Stop timers. */
    facade_audio_process_timer_stop();
    facade_data_timer_stop();

    /* Disconnect the Wireless Core. */
    swc_disconnect(&swc_err);
    ASSERT_SWC_STATUS(swc_err);

    rx_audio_conn = NULL;
    rx_data_conn = NULL;
    tx_data_conn = NULL;

    /* The heartbeat belongs to the connections that just went away. */
    s_coord_rx_seen = false;

    /* Forget the peer only when asked. */
    if (forget_peer) {
        (void)reconnect_store_clear();
        /* Only when the record is actually erased. Tearing the link down and forgetting who
         * the peer was call for opposite responses from a host -- one is reconnectable, the
         * other needs pairing -- so reporting the first as the second would send it looking
         * for a person to press a button that nothing was waiting for. */
        at_cmd_core_notify_unpaired();
    }

    /* Stop the audio pipelines. */
    sac_pipeline_stop(main_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_stop(main_channel_accumulator_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    main_channel_sac_pipeline = NULL;
    main_channel_accumulator_pipeline = NULL;

    facade_audio_deinit();

    /* Indicate that the device is unpaired. */
    facade_led_all_off();
    facade_notify_not_paired();
}

/** @brief Pairing process callback called during pairing.
 */
static void pairing_process_callback(void)
{
    /*
     * Note: The button press will only be detected when the pairing executes the registered pairing process callback,
     *       which might take a variable amount of time.
     */
#if RESET_CAUSE_REPORT
    facade_watchdog_feed();
#endif
    facade_button_handling();

    /* And the AT channel, for the same reason. pairing_coordinator_start() does not return
     * until the procedure succeeds, times out or is aborted, so this callback is the only
     * thing running for the whole pairing window -- without it the module stops answering AT
     * for PAIRING_TIMEOUT_IN_SECONDS, which is precisely when a host has just sent
     * AT+LE_UWB_PAIR and is waiting to hear how it went. */
    at_cmd_core_process();
}

/** @brief Abort the pairing procedure.
 */
static void abort_pairing_procedure(void)
{
    pairing_abort();
}

/** @brief Send data with a specific connection.
 *
 *  @param[in]  transmitted_data  Data to be sent over the air.
 *  @param[in]  size              Size of the data to be sent over the air.
 *  @param[out] swc_err           Wireless Core error code.
 */
/** @brief AT+LE_UWB_PAIR -- start pairing.
 *
 *  Mirrors the pairing button rather than adding a second way to reach the same state
 *  machine, including the deferral while boot reconnect is polling: the connection handles
 *  have to stay valid until that loop unwinds.
 *
 *  Unpairs WITHOUT forgetting the stored peer. A pairing attempt that is started and then
 *  abandoned would otherwise cost the device the record it already had, leaving it unable to
 *  reconnect to a peer it was perfectly able to reach a moment earlier. The record is
 *  replaced when a new pairing succeeds, which is the only point at which the old one is
 *  genuinely obsolete.
 */
static void at_start_pairing(void)
{
    if (s_boot_reconnect_active) {
        s_boot_reconnect_abort = true;
        return;
    }

    if (device_pairing_state == DEVICE_PAIRING) {
        return;
    }

    if (device_pairing_state == DEVICE_PAIRED) {
        unpair_device(false);
    }

    enter_pairing_mode();
}

/** @brief AT+LE_UWB_CONNECT -- re-establish the stored link.
 *
 *  A reset, not a connect. Re-establishing a link means rebuilding the wireless core from the
 *  stored record, and main() already does exactly that on the way up, through
 *  try_boot_reconnect(). Doing it again in place would mean a second implementation of the
 *  same sequence, kept in step with the first by hand.
 *
 *  Does nothing when already paired, and nothing while boot reconnect is still running --
 *  resetting a device that is a second away from connecting by itself would restart the wait
 *  rather than shorten it.
 *
 *  Under HOST_LINK_CONTROL none of that applies and this is a connect after all: boot did not
 *  run the sequence, so there is nothing to keep in step with, and a reset would only land
 *  back in the idle wait. It calls restore_stored_link() in place and returns; the link poll
 *  reports LE_UWB_CONNECTED whenever the peer is heard, with no timeout.
 */
static void at_start_connect(void)
{
    if (device_pairing_state == DEVICE_PAIRED) {
        return;
    }

    if (s_boot_reconnect_active) {
        return;
    }

#if HOST_LINK_CONTROL
    /* In place, not through a reset: a reset in this mode lands back in the idle wait, and
     * nothing has to be undone first -- the device is unpaired, so there is no core and no
     * pipeline standing. Not while pairing: the pairing module owns the radio and the SWC
     * memory pool until it returns. */
    if (device_pairing_state != DEVICE_UNPAIRED) {
        return;
    }

    if (s_radio_shut_down) {
        /* AT+LE_UWB_SHUTDOWN unpowered the radios and only board init powers them again.
         * The host sees LE_UWB_READY and asks again. */
        facade_expansion_uart_flush();
        facade_system_reset();
    }

    if (!restore_stored_link()) {
        /* Never paired, or the record was erased: connecting cannot work and waiting will
         * not change that. Say so now -- the host's next move is AT+LE_UWB_PAIR. */
        at_cmd_core_notify_connect_failed();
    }
#else
    facade_expansion_uart_flush();
    facade_system_reset();
#endif
}

/** @brief AT+LE_UWB_DISCONNECT -- take the link down, keep the pairing.
 *
 *  Tears the connections down and stays idle. The peer record survives, so AT+LE_UWB_CONNECT
 *  or a power cycle brings the link back without pairing again -- "disconnect" means the link,
 *  not the relationship.
 *
 *  The headset line answers this command by entering Standby instead, which is a deeper
 *  power-down. This application has no standby facade, and inventing one here to match a
 *  command name would be a power-management decision taken by accident. If the ODM needs the
 *  radios down as well, that is AT+LE_UWB_SHUTDOWN below, which says so.
 */
static void at_start_disconnect(void)
{
#if AUTO_REPAIR_MS
    /* Before the early return: SHUTDOWN comes through here too, and it must stop the automatic
     * pairing even when there was no link to take down. */
    s_auto_repair_inhibit = true;
#endif

    if (device_pairing_state != DEVICE_PAIRED) {
        return;
    }

    unpair_device(false);
}

/** @brief AT+LE_UWB_SHUTDOWN -- take the link down and power the radios off.
 *
 *  The SR1100 sits on its own supply, so tearing down the connections leaves it drawing
 *  current. This is the command that stops that, and the only difference from disconnect.
 *
 *  Not a reset: the MCU keeps running and keeps answering AT, which is what makes the state
 *  reportable afterwards. Coming back needs AT+LE_UWB_CONNECT, which resets.
 */
static void at_start_shutdown(void)
{
    at_start_disconnect();
    facade_uwb_shutdown();
#if HOST_LINK_CONTROL
    s_radio_shut_down = true;
#endif
}

/** @brief AT+LE_UWB_CONN_STATUS? -- is there a link right now.
 *
 *  Paired is not connected. The pairing state says a peer is known; link_is_up() says packets
 *  are arriving from it. Reporting the first as the second would tell a host the link is fine
 *  while the other end is switched off.
 */
static bool at_get_link_status(void)
{
    if (device_pairing_state != DEVICE_PAIRED) {
        return false;
    }

    return link_is_up();
}

/** @brief AT+CONN_LM? -- link margin in dB, measured on the data connection.
 *
 *  The data connection rather than the audio one, for the same reason the heartbeat uses it:
 *  it carries a packet every DATA_TX_PERIOD_MS whatever else is happening, so the figure is
 *  live even with nothing playing. The audio connection's margin went to zero whenever the
 *  source paused, which is how AT+CONN_LM? came to answer 0 at half a metre.
 *
 *  Real dB, unlike what this used to return. swc_fallback_info_t::link_margin is a raw
 *  transceiver code -- around 200 close in -- and reporting it with a "dB" suffix invited
 *  exactly the reading it got. stats::link_margin_avg is documented in tenths of a dB.
 *
 *  Block average when the platform fills it, running average otherwise: same quantity and
 *  same unit either way, the block one just follows the room instead of everything since the
 *  link came up. If this number does not move when the boards do, the fallback is what is
 *  being reported.
 */
static int32_t at_get_link_margin(void)
{
    swc_error_t swc_err = SWC_ERR_NONE;
    swc_statistics_t *stats = NULL;
    uint32_t tenth_db;

    if (device_pairing_state != DEVICE_PAIRED) {
        return 0;
    }

    stats = swc_connection_update_stats(rx_data_conn, &swc_err);
    if ((stats == NULL) || (swc_err != SWC_ERR_NONE)) {
        return 0;
    }

    tenth_db = (stats->link_margin_block_avg_tenth_db != 0) ? stats->link_margin_block_avg_tenth_db
                                                            : stats->link_margin_avg;

    return (int32_t)(tenth_db / 10);
}

/** @brief The rung the coordinator is currently sending at.
 *
 *  Mirrored rather than decided: this side's fallback instance follows the mode carried in the
 *  received header, so this is the coordinator's judgement arriving one packet late. Which is
 *  as early as it can be known here, and earlier than any measurement this side could make --
 *  the ladder moves on the coordinator's transmit queue, before a packet goes missing.
 *
 *  Returns 0 rather than asserting when there is nothing to ask. This is a status query, and a
 *  status query that halts the firmware is worse than one that says "top rung".
 */
static uint8_t at_get_fb_rung(void)
{
    sac_status_t sac_status = SAC_OK;
    uint8_t rung;

    if (device_pairing_state != DEVICE_PAIRED) {
        return 0;
    }

    rung = sac_fallback_get_current_mode(&main_channel_fallback_instance, &sac_status);

    return (sac_status == SAC_OK) ? rung : 0;
}

/** @brief How many times the output has run dry -- free running, the AT layer differences it.
 *
 *  The accumulator pipeline, not the main one: its consumer is the codec, and it is the one
 *  carrying the mute-on-underflow stage. That stage watches this same counter and mutes for
 *  30 ms on every increment, so one count here is one audible gap, which is what makes it
 *  worth reporting at all.
 *
 *  Zero while the pipeline is gone. That only happens after unpairing has torn the audio core
 *  down, by which point the link is not CONNECTED and the AT layer has already discarded its
 *  baseline -- so the step back down to zero is never read as a change.
 */
static uint32_t at_get_dropout_count(void)
{
    sac_status_t sac_status = SAC_OK;
    uint32_t count;

    if (main_channel_accumulator_pipeline == NULL) {
        return 0;
    }

    count = sac_pipeline_get_consumer_buffer_underflow_count(main_channel_accumulator_pipeline, &sac_status);

    return (sac_status == SAC_OK) ? count : 0;
}

/** @brief AT+VOL -- set the output level, 0..100.
 *
 *  The volume stage has no absolute setter, only mute and step-up, so an absolute level is
 *  reached by muting and stepping. Rounded to the nearest step rather than truncated, so that
 *  AT+VOL=100 reaches the top and AT+VOL=5 is not silently zero.
 *
 *  Applied locally and never forwarded. This is the only side with an output, so the level
 *  has exactly one owner.
 */
static void at_set_vol(uint8_t vol)
{
    sac_status_t sac_status = SAC_OK;
    uint8_t steps;

    if (device_pairing_state != DEVICE_PAIRED) {
        return;
    }

    steps = (uint8_t)((vol + 5) / 10);

    sac_processing_ctrl(main_channel_volume_processing, main_channel_accumulator_pipeline,
                        SAC_VOLUME_MUTE, SAC_NO_ARG, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    for (uint8_t i = 0; i < steps; i++) {
        sac_processing_ctrl(main_channel_volume_processing, main_channel_accumulator_pipeline,
                            SAC_VOLUME_INCREASE, SAC_NO_ARG, &sac_status);
        ASSERT_SAC_STATUS(sac_status);
    }
}

/** @brief AT+PLAY / STOP / NEXT_TRACK / PRE_TRACK -- forward a media key to the coordinator.
 *
 *  This is the hook the AT core was designed around, and registering it here rather than the
 *  per-key hardware callbacks is what keeps the link from echoing. at_cmd_core_notify_*_received()
 *  calls those same hardware callbacks, so a side that forwarded from them would bounce every
 *  key the peer sent straight back, forever, at the 10 ms packet rate. That loop was found and
 *  removed on the headset line; see MD/at_cmd_bidir_decision_spec.md section 7. The hardware
 *  callbacks stay NULL on this side, so an arriving key only raises +EVENT for the local SOC.
 *
 *  Queued, not sent: the data packet goes out on its own 10 ms timer, and sending here would
 *  mean a second transmit path with its own failure modes.
 *
 *  AT_CMD_VOL is dropped rather than queued, as it is on the coordinator. Volume on this link
 *  is this side's own output level and at_set_vol() has already applied it; forwarding it
 *  would give one setting two owners.
 */
static void at_cmd_tx(uint8_t cmd_type, uint8_t value)
{
    (void)value;

    if (cmd_type == AT_CMD_VOL) {
        return;
    }

    s_pending_cmd = cmd_type;
}

static void wireless_send_data(const void *transmitted_data, uint8_t size, swc_error_t *swc_err)
{
    uint8_t *buffer = NULL;

    /* Get buffer from queue to hold data. */
    swc_connection_get_payload_buffer(tx_data_conn, &buffer, swc_err);
    if ((*swc_err != SWC_ERR_NONE) || (buffer == NULL)) {
        return;
    }

    /* Format the new payload. */
    if (transmitted_data != NULL) {
        memcpy(buffer, transmitted_data, size);
    }

    /* Send the payload through the Wireless Core. */
    swc_connection_send(tx_data_conn, buffer, size, swc_err);
    ASSERT_SWC_STATUS(*swc_err);
}

/** @brief Read data from a specific connection.
 *
 *  @param[out] received_data  Pointer to data buffer to write to.
 *  @param[in]  size           Size of the data buffer.
 *  @param[out] swc_err        Wireless Core error code.
 *  @return Size of the data read.
 */
static uint16_t wireless_read_data(void *received_data, uint8_t size, swc_error_t *swc_err)
{
    uint8_t *payload = NULL;
    uint16_t payload_size = 0;
    uint16_t copy_size = 0;

    /* Read received data. */
    payload_size = swc_connection_receive(rx_data_conn, &payload, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Copy only what the caller's struct can hold, and copy it whatever the sizes are.
     *
     * This used to return 0 on an oversized payload WITHOUT calling
     * swc_connection_receive_complete(), which leaks the receive buffer. Unreachable while
     * both ends run identical firmware, which is why it survived: user_data_t was two bytes
     * on both sides and nothing could ever arrive longer.
     *
     * That stops being true the moment the struct grows -- the AT vendor pass-through takes
     * it to five bytes in the common case -- because then an older build receives a longer
     * packet, which is an ordinary condition during a rollout rather than an error. And the
     * failure is not the mild one it looks like. A leaked buffer every 10 ms fills the
     * receive queue and kills the data connection for good: link margin stops updating and
     * the fallback ladder, which reads queue depth, wanders on stale information.
     *
     * Truncating is safe because user_data_t is append-only, so the prefix a shorter struct
     * understands sits at the same offsets in the longer one. The opposite case -- a payload
     * shorter than the struct -- already worked, because callers zero-initialize and every
     * field's zero means "absent". Both directions therefore degrade to "the fields this
     * build knows about", which is the whole intent of the layout. */
    copy_size = (payload_size > size) ? size : payload_size;

    if ((received_data != NULL) && (payload != NULL) && (copy_size > 0)) {
        memcpy(received_data, payload, copy_size);
    }

    /* Free the payload memory. Must happen on every path that took a payload. */
    swc_connection_receive_complete(rx_data_conn, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    return copy_size;
}

/** @brief Initialize the application.
 */
static void app_init(void)
{
    swc_error_t swc_err = SWC_ERR_NONE;
    sac_status_t sac_status = SAC_OK;

    /* Initialize Wireless Core. */
    app_swc_core_init(&pairing_assigned_address, &swc_err);
    ASSERT_SWC_STATUS(swc_err);

    /* Connect the Wireless Core. */
    swc_connect(&swc_err);
    ASSERT_SWC_STATUS(swc_err);

    /* Initialize Audio Core. */
    app_audio_core_init();

    /* Initialize GPIOs and peripherals for audio operations. */
    facade_audio_node_init();

    /* Start the audio pipelines. */
    sac_pipeline_start(main_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_start(main_channel_accumulator_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

#if SINE_INJECT_HS
    /* Kick the first SAI TX so the self-clocked sine loop starts. Without this the consumer
     * never starts -- the queue stays empty with no audio arriving over the air -- so no
     * TX-complete would ever fire and there would be nothing to re-arm. */
    sac_facade_i2s_tx_sine((uint8_t *)main_channel_tx_sine_buf, sizeof(main_channel_tx_sine_buf));
#endif

    /* Start timer used for audio process. */
    facade_audio_process_timer_start();

    /* Start data and statistics timer. */
    facade_data_timer_start();
}

/* noinline on both handlers: under RESET_CAUSE_REPORT the address they were called from is what
 * names the failing call, and an inlined handler has no caller to name. */
__attribute__((noinline)) void sac_error_handler(sac_status_t sac_status)
{
    char buffer[ERROR_MESSAGE_BUFFER_SIZE];

    snprintf(buffer, sizeof(buffer), "SAC Error! Code: %d\n\r", sac_status);
    facade_print_error_string(buffer);

#if RESET_CAUSE_REPORT
    facade_fault_reset(FACADE_FAULT_SAC, (int32_t)sac_status, (uint32_t)(uintptr_t)__builtin_return_address(0));
#endif
    while (1);
}

__attribute__((noinline)) void swc_error_handler(swc_error_t swc_status)
{
    char buffer[ERROR_MESSAGE_BUFFER_SIZE];

    snprintf(buffer, sizeof(buffer), "SWC Error ! Code: %d\n\r", swc_status);
    facade_print_error_string(buffer);

#if RESET_CAUSE_REPORT
    facade_fault_reset(FACADE_FAULT_SWC, (int32_t)swc_status, (uint32_t)(uintptr_t)__builtin_return_address(0));
#endif
    while (1);
}
