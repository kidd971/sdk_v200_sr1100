/** @file  puretone_headset_coord.c
 *  @brief This application creates a bidirectional audio stream at 96kHz/24-bit from the audio interface of the
 *         Coordinator to the audio interface of the Node, and at 48kHz/16-bit from the Node to the Coordinator.
 *         It utilizes multiple fallback modes to reduce audio quality down to 48 kHz ADPCM to preserve link quality
 *         under varying conditions.
 *
 *  @copyright Copyright (C) 2026 SPARK Microsystems International Inc. All rights reserved.
 *  @license   This source code is proprietary and subject to the SPARK Microsystems
 *             Software EULA found in this package in file EULA.txt.
 *  @author    SPARK FW Team.
 */

/* INCLUDES ******************************************************************/
#include <stdio.h>
#include "at_cmd_core.h"
#include "at_cmd_core_facade.h"  /* facade_system_reset: AT+UWB_CONNECT reboots into boot auto-reconnect */
#include "pairing_api.h"
#include "pairing_cfg.h"
#include "pairing_diag.h"
#include "puretone_headset_facade.h"
#include "reconnect_store.h"  /* boot auto-reconnect: persist/restore the pairing address */
#include "sac_api.h"
#include "sac_cdc.h"
#include "sac_cfg.h"
#include "sac_compression.h"
#include "sac_dummy_endpoint.h"
#include "sac_endpoint_swc.h"
#include "sac_fallback.h"
#include "sac_fallback_gate.h"
#include "sac_hal_facade.h"
#include "sac_mute_packet.h"
#include "sac_packing.h"
#include "sac_sample_accumulator.h"
#include "sac_src_cmsis.h"
#include "sac_stats.h"
#include "sac_volume.h"
#include "swc_api.h"
#include "swc_cfg.h"
#include "swc_cfg_coord.h"
#include "swc_error.h"
#include "swc_stats.h"

/* CONSTANTS ******************************************************************/
/* Total memory needed for the Audio Core. */
#define SAC_MEM_POOL_SIZE 100000
/* Total memory needed for the Wireless Core. */
#define SWC_MEM_POOL_SIZE 10500
/* The data connection supports up to 16 bytes. */
#define MAX_DATA_PAYLOAD_SIZE 16
/* Length of the statistics array used for terminal display. */
#define STATS_ARRAY_LENGTH 5000
/* Period for data transmission timer in ms. */
#define DATA_TX_PERIOD_MS 10
/* Boot auto-reconnect: max time to wait for the persisted peer before falling back to pairing. */
#define RECONNECT_TIMEOUT_MS 10000
/* After that timeout the coordinator used to sit in BOOT_RECONNECT_IDLE for good, core running, waiting
 * for the node to boot. On the u535 bench DG that is a dead end: the HS on this line powers down when its
 * own reconnect fails, so nobody ever shows up, and the only way out was a button press. With this set,
 * the coordinator (a) keeps the restored link open this much longer after the reconnect timeout and then
 * enters pairing on its own, and (b) whenever it finds itself UNPAIRED for this long in the main loop --
 * a pairing that timed out, a never-paired boot, a button unpair -- starts the next pairing attempt, so
 * the DG is discoverable continuously instead of for one 10 s window at second 13 (the first cut did
 * only (a) and the HS, put into pairing by hand, kept missing that window). The flash record is kept
 * throughout; a successful pairing overwrites it. 0 restores the wait-forever behaviour. Trade-off: a
 * node switched on later than RECONNECT_TIMEOUT_MS + this finds a coordinator cycling through pairing
 * instead of a running schedule. The root CMakeLists sets 3000 for MCU_VARIANT=U535 (this file cannot
 * see a board macro -- QUASAR_U535 is private to the hardware target) and forwards any explicit
 * -DBOOT_RECONNECT_REPAIR_MS=<ms>; the default here is the old behaviour. */
#ifndef BOOT_RECONNECT_ENABLE
#define BOOT_RECONNECT_ENABLE 1
#endif
#ifndef BOOT_RECONNECT_REPAIR_MS
#define BOOT_RECONNECT_REPAIR_MS 0
#endif
/* Period for statistics print timer in ms. */
#define STATS_PRINT_PERIOD_MS 1000
/* Size of the buffer used to print errors. Must hold a full trap line:
 * "<TAG> TRAP <file>:<line> code=<n>". */
#define ERROR_MESSAGE_BUFFER_SIZE 96
/* Interval to print statistics in ms. */
#define PRINT_INTERVAL_MS 1000
/* Certification-mode heartbeat: status LED toggles every this many ms (~2 Hz blink,
 * deliberately faster than the pairing patterns so cert mode is visually distinct). */
#define CERTIF_LED_TOGGLE_MS 250

/* **** Link watch ****
 * DG-side diagnostic counterpart of the HS link_watch. Prints one line every
 * LINK_WATCH_INTERVAL_MS via facade_stats_write (board-aware: ST-Link VCP / UART4 PC10-PC11
 * on U535, USB CDC elsewhere), focused on the TX
 * side and on what the DG actually learns from the node:
 *   - node_lm : link margin the HS reported back over the data link (drives auto fallback).
 *               If this stays low/0 while the HS prints lm=255, the HS->DG back channel
 *               is not delivering, so the DG keeps audio pinned at the worst fallback.
 *   - bk_ok/bk_miss : back-channel (HS->DG) data RX counts -- health of that report path.
 *   - tx_slot/tx_noframe : audio TX timeslots vs slots where the DG had nothing to send.
 *               tx_noframe climbing in lockstep with the HS rx_miss == DG producer starved.
 * All SWC reads are non-asserting so the watch survives a link drop.
 * Set LINK_WATCH to 0 to compile it out. */
#ifndef LINK_WATCH
#define LINK_WATCH 1
#endif

/* Clear Channel Assessment on every connection this DG owns. 0 disables it (link_cca_disable in the
 * SWC): the radio goes straight to TX without the pre-TX listen window, so no FEM RX->TX transition
 * inside the slot and no CCA abort ever. Bench knob (-DSWC_CCA_ENABLED=0) for the PA board, where
 * the external LNA sits in front of the CCA window; not a product setting -- coexistence relies on it. */
#ifndef SWC_CCA_ENABLED
#define SWC_CCA_ENABLED 1
#endif
/* Seconds the node's link margin must stay good on a rung before the ladder climbs off it
 * (fb3 -> fb2 and fb2 -> fb1). The climb looks at link margin only, the way down at the TX queue
 * load: on a strong link that still retransmits a lot (PA board at close range) the margin is
 * always good, so the stock 2 s / 4 s make the ladder climb, back up, drop and climb again every
 * few seconds, with an audible break at each switch. A longer wait does not cure the
 * retransmissions, it only makes the attempts rare. Bench knobs, -DFBK3_UP_WAIT_SEC= / -DFBK2_UP_WAIT_SEC=. */
#ifndef FBK3_UP_WAIT_SEC
#define FBK3_UP_WAIT_SEC 2
#endif
#ifndef FBK2_UP_WAIT_SEC
#define FBK2_UP_WAIT_SEC 4
#endif
/* Poll/print cadence for the link watch in ms. */
#define LINK_WATCH_INTERVAL_MS 500
/* Temporarily silence the per-second statistics dump so the CDC port only shows the
 * link watch. Set back to 1 to restore the normal stats print. */
#define STATS_PRINT_ENABLED 0

/* **** CDC **** */
/* Maximum amount of drift to compensate. */
#define MAX_DRIFT_PPM 50

/* Number of SWC fallback modes. */
#define SWC_FALLBACK_MODE_COUNT 3

/* **** Standby test hook (bench only — off in product builds) ****
 * Set to 1 to bind USER_3 to at_start_disconnect(), i.e. the Standby power-down, so the
 * sleep path can be exercised from the board rather than only over AT+UWB_DISCONNECT.
 * Mirrors the HS side. Left at 0 so USER_3 keeps the back-channel volume control. */
#ifndef STANDBY_TEST_HOOKS
#define STANDBY_TEST_HOOKS 0
#endif

/* **** Assert-site capture (no ST-Link needed) ****
 * The library ASSERT_SWC/SAC_STATUS macros only pass the error CODE to the fatal
 * handler, not where the assert tripped. Re-define them for THIS translation unit
 * so they stash __FILE__/__LINE__ into the globals below before trapping; the fatal
 * handler then prints "<TAG> TRAP <file>:<line> code=<n>". Mirrors the HS side.
 * Matters most on the app_init() re-entry path (AT+UWB_CONNECT, boot auto-reconnect):
 * every step there is asserted, so without this a failed re-init is an anonymous wedge. */
static volatile const char *s_assert_file = NULL;
static volatile uint32_t s_assert_line = 0;

#undef ASSERT_SWC_STATUS
#define ASSERT_SWC_STATUS(swc_status)        \
    do {                                     \
        if ((swc_status) == SWC_ERR_NONE) {  \
            break;                           \
        }                                    \
        if ((swc_status) > 0) {              \
            swc_warning_handler(swc_status); \
            break;                           \
        }                                    \
        s_assert_file = __FILE__;            \
        s_assert_line = __LINE__;            \
        swc_error_handler(swc_status);       \
    } while (0)

#undef ASSERT_SAC_STATUS
#define ASSERT_SAC_STATUS(sac_status)        \
    do {                                     \
        if ((sac_status) == SAC_OK) {        \
            break;                           \
        }                                    \
        if ((sac_status) > SAC_OK) {         \
            sac_warning_handler(sac_status); \
            break;                           \
        }                                    \
        s_assert_file = __FILE__;            \
        s_assert_line = __LINE__;            \
        sac_error_handler(sac_status);       \
    } while (0)

/* TYPES **********************************************************************/
/** @brief Enumeration representing device pairing states.
 */
typedef enum device_pairing_state {
    /*! The device is unpaired with the Node. */
    DEVICE_UNPAIRED,
    /*! The device pairing is active. */
    DEVICE_PAIRING,
    /*! The device is paired with the Node. */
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

/** @brief Data used for transmitting and receiving link margin and button state.
 */
typedef struct user_data {
    /*! A boolean indicating the button's state. */
    bool button_state;
    /*! The link margin to monitor link quality. */
    uint8_t link_margin;
    /*! Pending command from node: 0=none, 1=next_track, 2=pre_track, 3=play, 4=stop. */
    uint8_t cmd_type;
    /*! Battery level of the node (0-100%). */
    uint8_t battery_pct;
    /*! PA bench, DG -> HS only: low 16 bits of the DG audio connection's cumulative CCA abort count,
     * refreshed by the DG's link_watch tick. The PA board's DG has no reachable console, so the HS
     * prints it as dg_cca=. Zero from a node, or from a DG built without LINK_WATCH. */
    uint16_t dg_cca_fail;
    /*! PA bench, DG -> HS only: the DG's own noise floor (rnsi_inst, tenths of dB), same source. */
    uint16_t dg_rnsi;
    /*! PA bench, DG -> HS only: low 16 bits of the DG main pipeline's producer overflow count (USB
     * audio arriving faster than the pipeline takes it) and consumer underflow count (a TX slot came
     * with nothing to send). Both are audio discontinuities the HS cannot see in its own counters. */
    uint16_t dg_prod_of;
    uint16_t dg_cons_uf;
} user_data_t;

/** @brief Enumeration representing the fallback states.
 */
typedef enum fallback_states {
    /*! Default fallback state with automatic algorithm. */
    FALLBACK_AUTO,
    /*! Forced fallback state to 96kHz/24-bit uncompressed audio. */
    FALLBACK_96K_24BIT_UNCOMPRESSED,
    /*! Forced fallback state to 48kHz/24-bit uncompressed audio. */
    FALLBACK_48K_24BIT_UNCOMPRESSED,
    /*! Forced fallback state to 48kHz/16-bit uncompressed audio. */
    FALLBACK_48K_16BIT_UNCOMPRESSED,
    /*! Forced fallback state to 48kHz compressed audio. */
    FALLBACK_48K_ADPCM_STEREO,
    /*! Total number of fallback states. */
    FALLBACK_STATE_COUNT,
} fallback_states_t;

/* PRIVATE GLOBALS ************************************************************/
/* **** Audio Core **** */
/** Sample format of audio samples produced or received by the codec of the Coordinator.
 *
 *  The audio format produced by the codec is configured according to the requirements of the main channel. However,
 *  since the codec configuration remains the same for both audio produced and received, the audio from the back
 *  channel received by the codec also needs to adhere to the same audio format.
 */
static const sac_sample_format_t I2S_SAC_SAMPLE_FORMAT = {
    .bit_depth = SAC_24BITS,
    .sample_encoding = SAC_SAMPLE_UNPACKED,
};

/* Sample format of audio samples sent by the SWC of the Coordinator. */
static const sac_sample_format_t MAIN_CHANNEL_SAC_SAMPLE_FORMAT = {
    .bit_depth = SAC_24BITS,
    .sample_encoding = SAC_SAMPLE_PACKED,
};

/* Sample format of audio samples received by the SWC of the Coordinator. */
static const sac_sample_format_t BACK_CHANNEL_SAC_SAMPLE_FORMAT = {
    .bit_depth = SAC_16BITS,
    .sample_encoding = SAC_SAMPLE_PACKED,
};

#define MAIN_CHANNEL_PRODUCER_SAC_SAMPLE_FORMAT \
    (USB_AUDIO_ENABLED ? MAIN_CHANNEL_SAC_SAMPLE_FORMAT : I2S_SAC_SAMPLE_FORMAT)

#define BACK_CHANNEL_CONSUMER_SAC_SAMPLE_FORMAT \
    (USB_AUDIO_ENABLED ? BACK_CHANNEL_SAC_SAMPLE_FORMAT : I2S_SAC_SAMPLE_FORMAT)

static uint8_t audio_memory_pool[SAC_MEM_POOL_SIZE];
static sac_pipeline_t *main_channel_sac_pipeline;
static sac_pipeline_t *back_channel_sac_pipeline;
static sac_pipeline_t *back_channel_accumulator_pipeline;

/* **** Main Channel Processing Stages **** */
static sac_fallback_instance_t main_channel_fallback_instance;
static sac_processing_t *main_channel_fallback_processing;
static sac_packing_instance_t main_channel_packing_instance;
static sac_processing_t *main_channel_packing_processing;
static sac_packing_instance_t main_channel_fbk_packing_instance;
static sac_processing_t *main_channel_fbk_packing_processing;
static sac_compression_instance_t main_channel_compression_instance;
static sac_processing_t *main_channel_compression_processing;
static sac_processing_t *main_channel_compression_discard_processing;
static sac_sample_accumulator_instance_t main_channel_sample_accumulator_instance;
static sac_processing_t *main_channel_sample_accumulator_processing;
static src_cmsis_instance_t main_channel_downsampling_instance;
static sac_processing_t *main_channel_downsampling_processing;
static sac_processing_t *main_channel_downsampling_discard_processing;
/* Second, independent SRC for the 24 kHz rung. A ratio is fixed at init, so the 96->48 kHz
 * instance above cannot be reused; and it must be a single 1:4 rather than two chained 1:2,
 * because the discard handover is a TX/RX contract -- the decimator sends half the FIR
 * correction over the air and the interpolator expects exactly (FIR_NUMTAPS / ratio *
 * channel_count) / 2 extra samples, which only lines up when divide_ratio on this side
 * equals multiply_ratio on the headset. See sac_src_cmsis.c:479 and :583. */
static src_cmsis_instance_t main_channel_downsampling4_instance;
static sac_processing_t *main_channel_downsampling4_processing;
static sac_mute_packet_instance_t main_channel_mute_packet_instance;
static sac_processing_t *main_channel_mute_packet_processing;

/* **** Back Channel Processing Stages **** */
static sac_fallback_instance_t back_channel_fallback_instance;
static sac_processing_t *back_channel_fallback_processing;
static sac_compression_instance_t back_channel_decompression_instance;
static sac_processing_t *back_channel_decompression_processing;
static sac_packing_instance_t back_channel_unpacking_instance;
static sac_processing_t *back_channel_unpacking_processing;
static sac_processing_t *back_channel_cdc_processing;
static sac_sample_accumulator_instance_t back_channel_sample_accumulator_instance;
static sac_processing_t *back_channel_sample_accumulator_processing;
static src_cmsis_instance_t back_channel_upsampling_instance;
static sac_processing_t *back_channel_upsampling_processing;
static sac_volume_instance_t back_channel_volume_instance;
static sac_processing_t *back_channel_volume_processing;

/* **** Endpoints **** */
static sac_endpoint_t *main_channel_producer_endpoint;
static ep_swc_instance_t main_channel_swc_consumer_instance;
static sac_endpoint_t *main_channel_swc_consumer_endpoint;
static sac_endpoint_t *back_channel_consumer_endpoint;
static ep_swc_instance_t back_channel_swc_producer_instance;
static sac_endpoint_t *back_channel_swc_producer_endpoint;
static sac_endpoint_t *dummy_audio_consumer;
static sac_endpoint_t *dummy_audio_producer;

/* **** Wireless Core **** */
static uint8_t swc_memory_pool[SWC_MEM_POOL_SIZE];

/* ** TX Connections ** */
static swc_connection_t *tx_audio_conn;
static swc_connection_t *tx_data_conn;

/* ** RX Connections ** */
static swc_connection_t *rx_audio_conn;
static swc_connection_t *rx_data_conn;

static uint32_t timeslot_us[] = SCHEDULE;
static uint32_t channel_sequence[] = CHANNEL_SEQUENCE;
static uint32_t channel_frequency[] = CHANNEL_FREQ;

/* There is a bidirectional link for audio and a bidirectional link for data with a lower connection priority. */
static int32_t tx_timeslots[] = COORD_TIMESLOTS;
static int32_t rx_timeslots[] = NODE_TIMESLOTS;

/* Non-fatal error tracking for the 10 ms data path (was ASSERT_SWC_STATUS -> while(1)). */
static volatile swc_error_t s_last_fb_info_err;  /* last err from swc_connection_get_fallback_info */
static volatile swc_error_t s_last_send_err;     /* last err from swc_connection_send */
static volatile uint32_t s_send_err_count;       /* cumulative data-send failures */
/* Snapshot taken in link_watch() (main loop) and copied into user_data_t by data_callback() (ISR),
 * so the ISR never touches the statistics itself. */
static volatile uint16_t s_dg_cca_fail_lo16;
static volatile uint16_t s_dg_rnsi;
static volatile uint16_t s_dg_prod_of_lo16;
static volatile uint16_t s_dg_cons_uf_lo16;
static void dg_diag_tick(void);
/* Last link margin the node reported over the back channel (fed to the audio fallback). */
static volatile uint8_t s_node_rx_lm;

/* **** Application Specific **** */
static facade_certification_mode_t certification_mode;
static fallback_states_t fallback_state;
/* Variables supporting pairing between the two devices. */
static device_pairing_state_t device_pairing_state;
static pairing_cfg_t app_pairing_cfg;
static pairing_assigned_address_t pairing_assigned_address;
static pairing_discovery_list_t pairing_discovery_list[PAIRING_DISCOVERY_LIST_SIZE];
/* True while try_boot_reconnect() owns the half-open link and is polling it. During that
 * window device_pairing_state is already DEVICE_PAIRED, so any teardown reached from the
 * polled button / AT handlers (unpair_device(), at_start_disconnect()) would NULL the
 * connection handles under the polling loop -- and swc_connection_get_connect_status()
 * dereferences its argument with no NULL check. Teardown is therefore deferred: the
 * handlers only raise s_boot_reconnect_abort and the loop unwinds itself. */
static volatile bool s_boot_reconnect_active;
static volatile bool s_boot_reconnect_abort;
static sac_cdc_instance_t back_channel_cdc_instance;

/* Fallback latency. */
uint8_t back_channel_fbk_latency_queue_size[] = BACK_CHANNEL_FALLBACK_LATENCY_QUEUE_SIZE;
uint8_t back_channel_fbk_latency_fifo_size[] = BACK_CHANNEL_FALLBACK_LATENCY_FIFO_SIZE;

/* Main channel audio sample accumulator settings. */
uint8_t main_channel_acc_mul[] = MAIN_CHANNEL_ACC_MUL;
uint8_t main_channel_acc_div[] = MAIN_CHANNEL_ACC_DIV;

static volatile uint32_t back_channel_trigger_count;

/* PRIVATE FUNCTION PROTOTYPE *************************************************/
static void app_init(void);
static void app_swc_core_init(pairing_assigned_address_t *app_pairing, swc_error_t *swc_err);
static void app_audio_core_init(void);

/* **** Callbacks **** */
/* Callbacks that are used for the main channel. */
static void conn_tx_audio_success_callback(void *conn, void *arg);
static void conn_rx_data_success_callback(void *conn, void *arg);
static void main_channel_audio_rx_complete_callback(void);
static void audio_process_main_channel_callback(void);
/* Callbacks that are used for the back channel. */
static void conn_tx_data_success_callback(void *conn, void *arg);
static void conn_rx_audio_success_callback(void *conn, void *arg);
static void back_channel_audio_tx_complete_callback(void);
static void audio_process_back_channel_callback(void);
/* Callbacks that are used for data and pairing processes. */
static void data_callback(void);
static void pairing_process_callback(void);
static void pairing_button_callback(void);
/* Unreferenced while STANDBY_TEST_HOOKS owns USER_3; kept so setting that flag to 0
 * restores the back-channel volume control unchanged. */
static void volume_up(void) __attribute__((unused));
static void volume_down(void);
static void change_fallback_state(void);

/* **** Processing Stages **** */
/* Processing stages that are used for the main channel. */
static void app_audio_core_fallback_interface_init(sac_processing_interface_t *iface);
static void app_audio_core_downsampling_interface_init(sac_processing_interface_t *iface);
static void app_audio_core_downsampling_discard_interface_init(sac_processing_interface_t *iface);
static void app_audio_core_packing_interface_init(sac_processing_interface_t *iface);
static void app_audio_core_mute_packet_interface_init(sac_processing_interface_t *iface);
static void app_audio_core_compressing_interface_init(sac_processing_interface_t *iface);
static void app_audio_core_compression_discard_interface_init(sac_processing_interface_t *iface);
/* Processing stages that are used for the back channel. */
static void app_audio_core_upsampling_interface_init(sac_processing_interface_t *iface);
static void app_audio_core_cdc_interface_init(sac_processing_interface_t *iface);
static void app_audio_core_decompressing_interface_init(sac_processing_interface_t *iface);
static void app_audio_core_unpacking_interface_init(sac_processing_interface_t *iface);
static void app_audio_core_volume_interface_init(sac_processing_interface_t *iface);

/* Outcome of a boot auto-reconnect attempt. */
typedef enum {
    BOOT_RECONNECT_OK,   /* The stored link was re-established; stay paired and stream. */
    BOOT_RECONNECT_PAIR, /* No usable record, or the user asked to pair mid-attempt: enter pairing. */
    BOOT_RECONNECT_IDLE, /* Had a record but the node was not up yet: keep the coordinator's core
                            running (it is the timebase master) so the node syncs whenever it boots. */
} boot_reconnect_result_t;

/* **** Button Actions **** */
static void enter_pairing_mode(void);
static void unpair_device(bool forget_peer);
static boot_reconnect_result_t try_boot_reconnect(void);
static bool boot_reconnect_idle_wait(uint32_t duration_ms);
static void auto_repair_tick(void);
static void abort_pairing_procedure(void);

/* **** Fallback LED and Terminal Display **** */
static bool should_print_stats(void);
static void print_stats(void);
#if LINK_WATCH
static void link_watch(void);
#endif

static void wireless_send_data(void *transmitted_data, uint8_t size, swc_error_t *swc_err);
static uint16_t wireless_read_data(void *received_data, uint8_t size, swc_error_t *swc_err);
static void fatal_trap(const char *tag, int code);
static uint32_t get_accumulator_size(sac_pipeline_t *pipeline);

/* **** AT Command Core Callbacks **** */
static void at_start_pairing(void);
static void at_start_connect(void);
static void at_start_disconnect(void);
static void app_teardown(void);
static void at_start_shutdown(void);
static bool at_get_link_status(void);
static int32_t at_get_link_margin(void);
static void at_set_vol(uint8_t vol);

/* PUBLIC FUNCTIONS ***********************************************************/
int main(void)
{
#if USB_AUDIO_ENABLED
    /* Configure usb audio before board initialization. */
    facade_configure_coord_usb_audio();
#endif
    /* Initialize the board and all GPIOs and peripherals for minimal operations. */
    facade_board_init();

    /* Initialize wireless core context switch handler before pairing is available */
    facade_set_context_switch_handler(swc_connection_callbacks_processing_handler);

    facade_button_callbacks_t button_callbacks = {
        .pairing_callback = pairing_button_callback,
#if STANDBY_TEST_HOOKS
        /* USER_3 drives the Standby power-down (see STANDBY_TEST_HOOKS). */
        .volume_up_callback = at_start_disconnect,
#else
        .volume_up_callback = volume_up,
#endif
        .volume_down_callback = volume_down,
        .fallback_callback = change_fallback_state,
    };
    facade_set_button_callbacks(button_callbacks);

    at_cmd_core_init();
    at_cmd_core_set_device_role(AT_DEVICE_ROLE_COORDINATOR);
    at_cmd_core_register_pair_cb(at_start_pairing);
    at_cmd_core_register_connect_cb(at_start_connect);
    at_cmd_core_register_disconnect_cb(at_start_disconnect);
    at_cmd_core_register_shutdown_cb(at_start_shutdown);
    at_cmd_core_register_link_status_cb(at_get_link_status);
    at_cmd_core_register_link_margin_cb(at_get_link_margin);
    at_cmd_core_register_vol_cb(at_set_vol);
    at_cmd_core_register_i2s_mux_cb(facade_set_i2s_mux);
    /* Boot banner, ahead of UWB_READY. The DG has no periodic crash dump and its LINK_WATCH
     * output goes to the ST-Link VCP (UART4), which a customer board does not necessarily
     * wire out -- so on the AT port this pair of lines is the only evidence of a boot. A
     * BUILD line that reappears every ~10 s means the module is resetting; a single one
     * followed by silence means boot reconnect timed out and the coordinator is sitting in
     * BOOT_RECONNECT_IDLE, which is otherwise indistinguishable over this port. */
    at_cmd_core_notify_build(AT_CMD_CORE_BUILD_ID);
    at_cmd_core_notify_uwb_ready();

    /* Audio process timer initialization. */
    facade_audio_process_main_channel_timer_init(audio_process_main_channel_callback);
    facade_audio_process_back_channel_timer_init(audio_process_back_channel_callback);

    /* Timer that updates statistics display every second and transmits button state to the Node every 10 ms. */
    facade_data_timer_init(DATA_TX_PERIOD_MS);
    facade_data_timer_set_callback(data_callback);

    certification_mode = facade_coord_get_certification_mode();
    if (certification_mode != FACADE_CERTIF_NONE) {
        /* Init app in certification mode. */
        app_init();
        device_pairing_state = DEVICE_PAIRED;
        while (1) {
            /* Certification heartbeat: blink LED_USER_1 at ~1 Hz so it is visually
             * obvious the board is running in certification mode. Non-blocking (unlike
             * the button-selection blink), so it never stalls stats/link_watch or TX. */
            {
                static uint32_t cert_led_tick;
                uint32_t now = facade_get_tick_ms();
                if ((now - cert_led_tick) >= CERTIF_LED_TOGGLE_MS) {
                    cert_led_tick = now;
                    facade_certification_led_toggle();
                }
            }
            /* Statistics are displayed at intervals set by the timer when paired; timer stops if unpaired. */
            if (STATS_PRINT_ENABLED && should_print_stats()) {
                print_stats();
            }
#if LINK_WATCH
            link_watch();
#endif
        }
    }

    device_pairing_state = DEVICE_UNPAIRED;

    /* Boot auto-reconnect: if a previous pairing was persisted to flash, try to
     * re-establish it silently. Only enter pairing when there is no usable record
     * (never paired) or the user asked to pair mid-attempt. A record that simply
     * could not reach its node in time does NOT re-pair: the coordinator keeps its
     * wireless core running (it is the timebase master) and the node syncs whenever
     * it boots -- the main loop's AT status machine emits UWB_CONNECTED then. */
    boot_reconnect_result_t boot = try_boot_reconnect();

    if (boot == BOOT_RECONNECT_PAIR) {
        enter_pairing_mode();
    }
#if BOOT_RECONNECT_REPAIR_MS
    else if (boot == BOOT_RECONNECT_IDLE && !boot_reconnect_idle_wait(BOOT_RECONNECT_REPAIR_MS)) {
        /* Node still silent after the grace period: give up on the stored link and pair. The
         * flash record is kept on purpose -- the next boot retries the reconnect first. */
        facade_stats_write("\r\nBOOT RECONNECT: node silent after timeout + grace -> pairing\r\n");
        app_teardown();
        enter_pairing_mode();
    }
#endif

    while (1) {
        facade_button_handling();
        at_cmd_core_process();

        /* Statistics are displayed at intervals set by the timer when paired; timer stops if unpaired. */
        if (STATS_PRINT_ENABLED && should_print_stats()) {
            print_stats();
        }

#if LINK_WATCH
        link_watch();
#endif
        dg_diag_tick();

#if BOOT_RECONNECT_REPAIR_MS
        auto_repair_tick();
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
    uint8_t remote_address = pairing_discovery_list[PAIRING_DEVICE_ROLE_NODE].node_address;
    uint8_t local_address = pairing_discovery_list[PAIRING_DEVICE_ROLE_COORDINATOR].node_address;
    uint8_t fallback_thresholds[] = MAIN_CHANNEL_FALLBACK_PAYLOAD_SIZE;
    uint8_t fallback_cca_try_count[] = {SWC_CCA_AUDIO_FBK_1_TRY_COUNT, SWC_CCA_AUDIO_FBK_2_TRY_COUNT,
                                        SWC_CCA_AUDIO_FBK_3_TRY_COUNT};

    if (certification_mode != FACADE_CERTIF_NONE) {
        app_pairing->coordinator_address = 0x1;
        app_pairing->node_address = 0x2;
        app_pairing->pan_id = 0xABC;
        remote_address = 0x2;
        local_address = 0x1;
    }

    /* Initialize Wireless Core. */
    swc_cfg_t core_cfg = {
        .timeslot_sequence = timeslot_us,
        .timeslot_sequence_length = ARRAY_SIZE(timeslot_us),
        .channel_sequence = channel_sequence,
        .channel_sequence_length = ARRAY_SIZE(channel_sequence),
        .concurrency_mode = SWC_CONCURRENCY_MODE_HIGH_PERFORMANCE,
        .memory_pool = swc_memory_pool,
        .memory_pool_size = SWC_MEM_POOL_SIZE,
    };

    /* Initialize Node. */
    swc_node_cfg_t node_cfg = {
        .role = SWC_ROLE_COORDINATOR,
        .pan_id = app_pairing->pan_id,
        .coordinator_address = app_pairing->coordinator_address,
        .local_address = local_address,
        .isi_mitig = NODE_ISI_MITIG,
    };
    swc_init(core_cfg, node_cfg, facade_context_switch_trigger, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Initialize radio. */
    swc_radio_module_init(SWC_RADIO_ID_1, true, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* **** TX Connections **** */
    /* ** Main Channel: TX Audio Connection ** */
    swc_connection_cfg_t tx_audio_conn_cfg = {
        .name = "TX Audio Connection",
        .source_address = local_address,
        .destination_address = remote_address,
        .max_payload_size = MAIN_CHANNEL_SWC_PAYLOAD_SIZE + sizeof(sac_header_t),
        .queue_size = SWC_QUEUE_SIZE + (USB_AUDIO_ENABLED ? MAIN_CHANNEL_USB_FS_PRODUCER_BUFFERING : 0),
        .timeslot_id = tx_timeslots,
        .timeslot_count = ARRAY_SIZE(tx_timeslots),
    };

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

    if (certification_mode == FACADE_CERTIF_DATA) {
        /* Add data connection first to use it for certification mode. */
        tx_data_conn = swc_connection_init(tx_data_conn_cfg, swc_err);
        ASSERT_SWC_STATUS(*swc_err);

        swc_connection_set_modulation(tx_data_conn, SWC_MOD_IOOK, swc_err);
        ASSERT_SWC_STATUS(*swc_err);

        swc_connection_set_fec_ratio(tx_data_conn, SWC_FEC_1_2_5_0, swc_err);
        ASSERT_SWC_STATUS(*swc_err);

        swc_connection_set_connection_priority(tx_data_conn, AUDIO_CONNECTION_PRIORITY, swc_err);
        ASSERT_SWC_STATUS(*swc_err);

        tx_audio_conn = swc_connection_init(tx_audio_conn_cfg, swc_err);
        ASSERT_SWC_STATUS(*swc_err);

        swc_connection_set_modulation(tx_audio_conn, SWC_MOD_IOOK, swc_err);
        ASSERT_SWC_STATUS(*swc_err);

        swc_connection_set_fec_ratio(tx_audio_conn, SWC_FEC_1_2_5_0, swc_err);
        ASSERT_SWC_STATUS(*swc_err);

        swc_connection_set_connection_priority(tx_audio_conn, DATA_CONNECTION_PRIORITY, swc_err);
        ASSERT_SWC_STATUS(*swc_err);
    } else {
        /* Change the connection's max payload size to match the certification mode. */
        if (certification_mode == FACADE_CERTIF_AUDIO_48k_24_BIT) {
            tx_audio_conn_cfg.max_payload_size = fallback_thresholds[0];
        } else if (certification_mode == FACADE_CERTIF_AUDIO_48k_16_BIT) {
            tx_audio_conn_cfg.max_payload_size = fallback_thresholds[1];
        } else if (certification_mode == FACADE_CERTIF_AUDIO_48k_ADPCM) {
            tx_audio_conn_cfg.max_payload_size = fallback_thresholds[2];
        }
        tx_audio_conn = swc_connection_init(tx_audio_conn_cfg, swc_err);
        ASSERT_SWC_STATUS(*swc_err);

        swc_connection_set_modulation(tx_audio_conn, SWC_MOD_IOOK, swc_err);
        ASSERT_SWC_STATUS(*swc_err);

        swc_connection_set_fec_ratio(tx_audio_conn, SWC_FEC_1_2_5_0, swc_err);
        ASSERT_SWC_STATUS(*swc_err);

        swc_connection_set_connection_priority(tx_audio_conn, AUDIO_CONNECTION_PRIORITY, swc_err);
        ASSERT_SWC_STATUS(*swc_err);

        tx_data_conn = swc_connection_init(tx_data_conn_cfg, swc_err);
        ASSERT_SWC_STATUS(*swc_err);

        swc_connection_set_modulation(tx_data_conn, SWC_MOD_IOOK, swc_err);
        ASSERT_SWC_STATUS(*swc_err);

        swc_connection_set_fec_ratio(tx_data_conn, SWC_FEC_1_2_5_0, swc_err);
        ASSERT_SWC_STATUS(*swc_err);

        swc_connection_set_connection_priority(tx_data_conn, DATA_CONNECTION_PRIORITY, swc_err);
        ASSERT_SWC_STATUS(*swc_err);
    }

    /* Audio connection concurrency settings. */
    swc_connection_concurrency_cfg_t tx_audio_concurrency_cfg = {
        .enabled = (SWC_CCA_ENABLED != 0),
        .try_count = MAIN_CHANNEL_SWC_CCA_AUDIO_TRY_COUNT,
        .retry_time = MAIN_CHANNEL_SWC_CCA_AUDIO_RETRY_TIME,
        .fail_action = SWC_CCA_ABORT_TX,
    };

    swc_connection_set_concurrency_cfg(tx_audio_conn, &tx_audio_concurrency_cfg, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Audio connection fallback settings. */
    swc_connection_fallback_cfg_t fallback_cfg = {
        .enabled = true,
        .fallback_mode_count = SWC_FALLBACK_MODE_COUNT,
        .thresholds = fallback_thresholds,
        .cca_try_count = fallback_cca_try_count,
    };

    swc_connection_set_fallback_cfg(tx_audio_conn, &fallback_cfg, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Audio connection RF channels settings. */
    swc_channel_cfg_t tx_audio_channel_cfg = {
        .tx_pulse_count = SR1100_PULSE_COUNT,
        .rx_pulse_count = SR1100_PULSE_COUNT,
    };
    uint8_t tx_audio_pulse_width[] = TX_AUDIO_PULSE_WIDTH;
    uint8_t tx_audio_pulse_gain[] = TX_AUDIO_PULSE_GAIN;

    swc_fallback_channel_cfg_t tx_audio_fallback_channel_cfg = {
        .tx_pulse_count = SR1100_PULSE_COUNT,
    };
    uint8_t tx_audio_fb_pulse_width[][MAX_CHANNEL_NUMBER] = {
        TX_AUDIO_FB_BAND_1_PULSE_WIDTH,
        TX_AUDIO_FB_BAND_2_PULSE_WIDTH,
        TX_AUDIO_FB_BAND_3_PULSE_WIDTH,
        TX_AUDIO_FB_BAND_4_PULSE_WIDTH,
    };

    uint8_t tx_audio_fb_pulse_gain[][MAX_CHANNEL_NUMBER] = {
        TX_AUDIO_FB_BAND_1_PULSE_GAIN,
        TX_AUDIO_FB_BAND_2_PULSE_GAIN,
        TX_AUDIO_FB_BAND_3_PULSE_GAIN,
        TX_AUDIO_FB_BAND_4_PULSE_GAIN,
    };

    for (uint8_t i = 0; i < ARRAY_SIZE(channel_frequency); i++) {
        tx_audio_channel_cfg.frequency = channel_frequency[i];
        tx_audio_channel_cfg.tx_pulse_width = tx_audio_pulse_width[i];
        tx_audio_channel_cfg.tx_pulse_gain = tx_audio_pulse_gain[i];
        swc_connection_add_channel(tx_audio_conn, tx_audio_channel_cfg, swc_err);
        ASSERT_SWC_STATUS(*swc_err);

        for (uint8_t j = 0; j < SWC_FALLBACK_MODE_COUNT; j++) {
            tx_audio_fallback_channel_cfg.tx_pulse_width = tx_audio_fb_pulse_width[i][j];
            tx_audio_fallback_channel_cfg.tx_pulse_gain = tx_audio_fb_pulse_gain[i][j];
            swc_connection_add_fallback_channel(tx_audio_conn, tx_audio_channel_cfg, tx_audio_fallback_channel_cfg, i,
                                                j, swc_err);
        }

        ASSERT_SWC_STATUS(*swc_err);
    }

    /* Audio connection callback settings. */
    swc_connection_set_tx_success_callback(tx_audio_conn, conn_tx_audio_success_callback, NULL, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Data connection concurrency settings. */
    swc_connection_concurrency_cfg_t tx_data_concurrency_cfg = {
        .enabled = (SWC_CCA_ENABLED != 0),
        .try_count = MAIN_CHANNEL_SWC_CCA_DATA_TRY_COUNT,
        .retry_time = MAIN_CHANNEL_SWC_CCA_DATA_RETRY_TIME,
        .fail_action = SWC_CCA_ABORT_TX,
    };

    swc_connection_set_concurrency_cfg(tx_data_conn, &tx_data_concurrency_cfg, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Data connection RF channels settings. */
    swc_channel_cfg_t tx_data_channel_cfg = {
        .tx_pulse_count = SR1100_PULSE_COUNT,
        .rx_pulse_count = SR1100_PULSE_COUNT,
    };
    uint8_t tx_data_pulse_width[] = TX_DATA_PULSE_WIDTH;
    uint8_t tx_data_pulse_gain[] = TX_DATA_PULSE_GAIN;

    for (uint8_t i = 0; i < ARRAY_SIZE(channel_frequency); i++) {
        tx_data_channel_cfg.frequency = channel_frequency[i];
        tx_data_channel_cfg.tx_pulse_width = tx_data_pulse_width[i];
        tx_data_channel_cfg.tx_pulse_gain = tx_data_pulse_gain[i];
        swc_connection_add_channel(tx_data_conn, tx_data_channel_cfg, swc_err);
        ASSERT_SWC_STATUS(*swc_err);
    }

    /* Data connection callback settings. */
    swc_connection_set_tx_success_callback(tx_data_conn, conn_tx_data_success_callback, NULL, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* **** RX Connections **** */
    /* ** Back Channel: RX Audio Connection ** */
    swc_connection_cfg_t rx_audio_conn_cfg = {
        .name = "RX Audio Connection",
        .source_address = remote_address,
        .destination_address = local_address,
        .max_payload_size = BACK_CHANNEL_SWC_PAYLOAD_SIZE + sizeof(sac_header_t),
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
    swc_connection_concurrency_cfg_t rx_audio_concurrency_cfg = {
        .enabled = (SWC_CCA_ENABLED != 0),
        .try_count = BACK_CHANNEL_SWC_CCA_FB_TRY_COUNT, /* Use maximum CCA try count on this connection. */
        .retry_time = BACK_CHANNEL_SWC_CCA_AUDIO_RETRY_TIME,
        .fail_action = SWC_CCA_ABORT_TX,
    };

    swc_connection_set_concurrency_cfg(rx_audio_conn, &rx_audio_concurrency_cfg, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Audio connection RF channels settings. */
    swc_channel_cfg_t rx_audio_channel_cfg = {
        .tx_pulse_count = SR1100_PULSE_COUNT,
        .rx_pulse_count = SR1100_PULSE_COUNT,
    };
    uint8_t tx_ack_pulse_width[] = TX_ACK_PULSE_WIDTH;
    uint8_t tx_ack_pulse_gain[] = TX_ACK_PULSE_GAIN;

    for (uint8_t i = 0; i < ARRAY_SIZE(channel_frequency); i++) {
        rx_audio_channel_cfg.frequency = channel_frequency[i];
        rx_audio_channel_cfg.tx_pulse_width = tx_ack_pulse_width[i];
        rx_audio_channel_cfg.tx_pulse_gain = tx_ack_pulse_gain[i];
        swc_connection_add_channel(rx_audio_conn, rx_audio_channel_cfg, swc_err);
        ASSERT_SWC_STATUS(*swc_err);
    }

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
    swc_connection_concurrency_cfg_t rx_data_concurrency_cfg = {
        .enabled = (SWC_CCA_ENABLED != 0),
        .try_count = BACK_CHANNEL_SWC_CCA_DATA_TRY_COUNT,
        .retry_time = BACK_CHANNEL_SWC_CCA_DATA_RETRY_TIME,
        .fail_action = SWC_CCA_ABORT_TX,
    };

    swc_connection_set_concurrency_cfg(rx_data_conn, &rx_data_concurrency_cfg, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Data connection RF channels settings. */
    swc_channel_cfg_t rx_data_channel_cfg = {
        .tx_pulse_count = SR1100_PULSE_COUNT,
        .rx_pulse_count = SR1100_PULSE_COUNT,
    };
    uint8_t tx_data_ack_pulse_width[] = TX_DATA_ACK_PULSE_WIDTH;
    uint8_t tx_data_ack_pulse_gain[] = TX_DATA_ACK_PULSE_GAIN;

    for (uint8_t i = 0; i < ARRAY_SIZE(channel_frequency); i++) {
        rx_data_channel_cfg.frequency = channel_frequency[i];
        rx_data_channel_cfg.tx_pulse_width = tx_data_ack_pulse_width[i];
        rx_data_channel_cfg.tx_pulse_gain = tx_data_ack_pulse_gain[i];
        swc_connection_add_channel(rx_data_conn, rx_data_channel_cfg, swc_err);
        ASSERT_SWC_STATUS(*swc_err);
    }

    /* Data connection priority settings. */
    swc_connection_set_connection_priority(rx_data_conn, DATA_CONNECTION_PRIORITY, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Data connection callback settings. */
    swc_connection_set_rx_success_callback(rx_data_conn, conn_rx_data_success_callback, NULL, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Handle certification mode. */
    swc_set_certification_mode(certification_mode != FACADE_CERTIF_NONE, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    /* Setup Wireless Core. */
    swc_setup(swc_err);
    ASSERT_SWC_STATUS(*swc_err);
}

/** @brief Callback function when a previously sent audio frame has been ACK'd.
 *
 *  @param[in] conn  Connection the callback function has been linked to.
 *  @param[in] arg   Additional argument for the callback function.
 */
static void conn_tx_audio_success_callback(void *conn, void *arg)
{
    (void)conn;
    (void)arg;

    facade_tx_audio_conn_status();

    /* Trigger main channel process. */
    facade_audio_process_main_channel_timer_trigger();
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

    facade_rx_audio_conn_status();

    /* The SWC produces audio samples upon receiving them from the Node. */
    sac_pipeline_produce(back_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Trigger back channel process. */
    facade_audio_process_back_channel_timer_trigger();
    back_channel_trigger_count++;
}

/* DG audio production counter — ALWAYS compiled (not gated on SINE_DEBUG_CAPTURE) so the produce
 * rate can be read over UART on no-SINE builds: LINK_WATCH prints its per-second delta as prod=<n>/s.
 * Incremented once per main-channel audio buffer produced (SAI RX-DMA complete). Expect 2400/s
 * (96000/40); a sustained value below that = producer starved = the "dead air" the node sees. */
volatile uint32_t dbg_dg_produce_cnt = 0;

#ifdef SINE_DEBUG_CAPTURE
/* DG-side TX observability. The rest are refreshed every ~10 ms in
 * conn_rx_data_success_callback. Compare the per-second deltas:
 *   dbg_tx_queue_load   = DG TX (radio) consumer buffer load; climbing/full => produce faster than
 *                         the radio can send => buffers dropped before TX.
 *   dbg_tx_acked        = packets actually sent+acked/sec.
 *   dbg_tx_dropped      = Wireless Core timeout drops (produce faster than TX).
 *   dbg_tx_notx         = TX timeslots with nothing to send (producer starved).
 *   dbg_tx_cca_fail     = CCA fails (channel busy). */
volatile uint32_t dbg_tx_queue_load  = 0;
volatile uint32_t dbg_tx_acked       = 0;
volatile uint32_t dbg_tx_dropped     = 0;
volatile uint32_t dbg_tx_notx        = 0;
volatile uint32_t dbg_tx_cca_fail    = 0;
#endif

/** @brief Callback function when a data frame has been successfully received on data connection.
 *
 *  @param[in] conn  Connection the callback function has been linked to.
 *  @param[in] arg   Additional argument for the callback function.
 */
static void conn_rx_data_success_callback(void *conn, void *arg)
{
    sac_status_t sac_status = SAC_OK;
    swc_error_t swc_err = SWC_ERR_NONE;
    user_data_t received_user_data = {0};
    uint16_t read_data_size;

    (void)conn;
    (void)arg;

    /* Get received payload. */
    read_data_size = wireless_read_data(&received_user_data, sizeof(received_user_data), &swc_err);
    ASSERT_SWC_STATUS(swc_err);

    if (read_data_size > 0) {
        /* Depending on the requested button state from the Node, the specified LED turns on or off. */
        if (received_user_data.button_state == false) {
            facade_empty_payload_received_status();
        } else {
            facade_payload_received_status();
        }

        /* The fallback state is updated. */
        sac_fallback_set_rx_link_margin(&main_channel_fallback_instance, received_user_data.link_margin, &sac_status);
        ASSERT_SAC_STATUS(sac_status);
        /* Snapshot for link_watch: this is the margin the DG actually uses to pick the
         * fallback mode. Compare against the lm the HS prints to spot a dead back channel. */
        s_node_rx_lm = received_user_data.link_margin;

        /* Forward commands from node to SOC via UART. */
        if (received_user_data.cmd_type == 1) {
            at_cmd_core_notify_next_track_received();
        } else if (received_user_data.cmd_type == 2) {
            at_cmd_core_notify_pre_track_received();
        } else if (received_user_data.cmd_type == 3) {
            at_cmd_core_notify_play_received();
        } else if (received_user_data.cmd_type == 4) {
            at_cmd_core_notify_stop_received();
        }

        /* Cache battery level reported by node. */
        at_cmd_core_set_battery_level(received_user_data.battery_pct);
    }

#ifdef SINE_DEBUG_CAPTURE
    {
        swc_statistics_t *tx_stats = swc_connection_update_stats(tx_audio_conn, &swc_err);

        dbg_tx_queue_load = sac_pipeline_get_consumer_buffer_load(main_channel_sac_pipeline, &sac_status);
        if (tx_stats != NULL) {
            dbg_tx_acked    = tx_stats->packet_sent_and_acked_count;
            dbg_tx_dropped  = tx_stats->packet_dropped_count;
            dbg_tx_notx     = tx_stats->no_packet_tranmission_count;
            dbg_tx_cca_fail = tx_stats->cca_fail_count;
        }
    }
#endif
}

/** @brief Initialize the Audio Core.
 */
static void app_audio_core_init(void)
{
    sac_status_t sac_status = SAC_OK;

    /* ** Endpoint Interfaces ** */
    sac_endpoint_interface_t main_channel_producer_iface = {0};
    sac_endpoint_interface_t main_channel_swc_consumer_iface = {0};
    sac_endpoint_interface_t back_channel_consumer_iface = {0};
    sac_endpoint_interface_t back_channel_swc_producer_iface = {0};

    /* ** Processing Stage Interfaces ** */
    sac_processing_interface_t fallback_iface = {0};
    sac_processing_interface_t main_channel_downsampling_iface = {0};
    sac_processing_interface_t main_channel_downsampling_discard_iface = {0};
    sac_processing_interface_t main_channel_packing_iface = {0};
    sac_processing_interface_t main_channel_mute_packet_iface = {0};
    sac_processing_interface_t main_channel_compression_iface = {0};
    sac_processing_interface_t main_channel_compression_discard_iface = {0};
    sac_processing_interface_t back_channel_upsampling_iface = {0};
    sac_processing_interface_t back_channel_cdc_iface = {0};
    sac_processing_interface_t back_channel_decompression_iface = {0};
    sac_processing_interface_t back_channel_unpacking_iface = {0};
    sac_processing_interface_t back_channel_volume_iface = {0};

    sac_endpoint_swc_init(&back_channel_swc_producer_iface, &main_channel_swc_consumer_iface);
    sac_facade_audio_endpoint_init(&main_channel_producer_iface, &back_channel_consumer_iface);
    facade_set_audio_complete_callback(back_channel_audio_tx_complete_callback,
                                       main_channel_audio_rx_complete_callback);

    app_audio_core_fallback_interface_init(&fallback_iface);
    app_audio_core_downsampling_interface_init(&main_channel_downsampling_iface);
    app_audio_core_downsampling_discard_interface_init(&main_channel_downsampling_discard_iface);
    app_audio_core_packing_interface_init(&main_channel_packing_iface);
    app_audio_core_mute_packet_interface_init(&main_channel_mute_packet_iface);
    app_audio_core_compression_discard_interface_init(&main_channel_compression_discard_iface);
    app_audio_core_compressing_interface_init(&main_channel_compression_iface);

    app_audio_core_upsampling_interface_init(&back_channel_upsampling_iface);
    app_audio_core_cdc_interface_init(&back_channel_cdc_iface);
    app_audio_core_decompressing_interface_init(&back_channel_decompression_iface);
    app_audio_core_unpacking_interface_init(&back_channel_unpacking_iface);
    app_audio_core_volume_interface_init(&back_channel_volume_iface);

    main_channel_swc_consumer_instance.connection = tx_audio_conn;
    back_channel_swc_producer_instance.connection = rx_audio_conn;

    /* Initialize Audio Core. */
    sac_cfg_t core_cfg = {
        .memory_pool = audio_memory_pool,
        .memory_pool_size = SAC_MEM_POOL_SIZE,
    };
    sac_init(core_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /*
     * Main Channel Audio Pipeline (TX)
     * ================================
     *
     ***** NORMAL MODE USB (Fallback mode 0) *****
     * Input:       Stereo stream of 96kHz/24-bit depth samples.
     * Output:      Stereo stream of 96kHz/24-bit is sent over the air to the Node.
     * +-----+    +-----+
     * | USB | -> | SWC |
     * +-----+    +-----+
     *
     ***** NORMAL MODE I2S (Fallback mode 0) *****
     * Input:       Stereo stream of 96kHz/24-bit depth samples, encoded on 32 bits.
     * Processing:  Packing from 32 bits to 24 bits audio samples.
     * Output:      Stereo stream of 96kHz/24-bit is sent over the air to the Node.
     *
     * +-----+    +--------------------+    +-----+
     * | I2S | -> | Packing to 24 bits | -> | SWC |
     * +-----+    +--------------------+    +-----+
     *
     ***** FALLBACK MODE USB (Fallback mode 1) *****
     * Input:       Stereo stream of 96kHz/24-bit packed depth samples.
     * Processing:  Audio sample accumulator 1.7x.
     * Processing:  Downsampling audio samples from 96kHz to 48kHz.
     * Output:      Stereo stream of 48kHz/24-bit is sent over the air to the Node.
     *
     * +-----+    +------------------+    +-----------------+    +-----+
     * | USB | -> | Accumulator 1.7x | -> | Downsampling 2x | -> | SWC |
     * +-----+    +------------------+    +-----------------+    +-----+
     *
     ***** FALLBACK MODE I2S (Fallback mode 1) *****
     * Input:       Stereo stream of 96kHz/24-bit depth samples, encoded on 32 bits.
     * Processing:  Audio sample accumulator 1.7x.
     * Processing:  Downsampling audio samples from 96kHz to 48kHz.
     * Processing:  Packing from 32 bits to 24 bits audio samples.
     * Output:      Stereo stream of 48kHz/24-bit is sent over the air to the Node.
     *
     * +-----+    +------------------+    +-----------------+    +--------------------+    +-----+
     * | I2S | -> | Accumulator 1.7x | -> | Downsampling 2x | -> | Packing to 24 bits | -> | SWC |
     * +-----+    +------------------+    +-----------------+    +--------------------+    +-----+
     *
     ***** FALLBACK MODE USB (Fallback mode 2) *****
     * Input:       Stereo stream of 96kHz/24-bit depth samples.
     * Processing:  Audio sample accumulator 1.7x.
     * Processing:  Downsampling audio samples from 96kHz to 48kHz.
     * Processing:  Packing from 32 bits to 16 bits audio samples.
     * Output:      Stereo stream of 48kHz/16-bit is sent over the air to the Node.
     *
     * +-----+    +------------------+    +-----------------+    +--------------------+    +-----+
     * | USB | -> | Accumulator 1.7x | -> | Downsampling 2x | -> | Packing to 16 bits | -> | SWC |
     * +-----+    +------------------+    +-----------------+    +--------------------+    +-----+
     *
     ***** FALLBACK MODE I2S (Fallback mode 2) *****
     * Input:       Stereo stream of 96kHz/24-bit depth samples, encoded on 32 bits.
     * Processing:  Audio sample accumulator 1.7x.
     * Processing:  Downsampling audio samples from 96kHz to 48kHz.
     * Processing:  Packing from 32 bits to 16 bits audio samples.
     * Output:      Stereo stream of 48kHz/16-bit is sent over the air to the Node.
     *
     * +-----+    +------------------+    +-----------------+    +--------------------+    +-----+
     * | I2S | -> | Accumulator 1.7x | -> | Downsampling 2x | -> | Packing to 16 bits | -> | SWC |
     * +-----+    +------------------+    +-----------------+    +--------------------+    +-----+
     *
     ***** FALLBACK MODE USB (Fallback mode 3) *****
     * Input:       Stereo stream of 96kHz/24-bit depth samples.
     * Processing:  Audio sample accumulator 2.3x.
     * Processing:  Downsampling audio samples from 96kHz to 48kHz.
     * Processing:  Audio compression using ADPCM.
     * Output:      ADPCM compressed stereo stream of 48 kHz/24-bit is sent over the air to the Node.
     *
     * +-----+    +------------------+    +-----------------+    +-------------------+    +-----+
     * | USB | -> | Accumulator 2.3x | -> | Downsampling 2x | -> | ADPCM Compression | -> | SWC |
     * +-----+    +------------------+    +-----------------+    +-------------------+    +-----+
     *
     ***** FALLBACK MODE I2S (Fallback mode 3) *****
     * Input:       Stereo stream of 96kHz/24-bit depth samples, encoded on 32 bits.
     * Processing:  Audio sample accumulator 2.3x.
     * Processing:  Downsampling audio samples from 96kHz to 48kHz.
     * Processing:  Audio compression using ADPCM.
     * Output:      ADPCM compressed stereo stream of 48 kHz/24-bit is sent over the air to the Node.
     *
     * +-----+    +------------------+    +-----------------+    +-------------------+    +-----+
     * | I2S | -> | Accumulator 2.3x | -> | Downsampling 2x | -> | ADPCM Compression | -> | SWC |
     * +-----+    +------------------+    +-----------------+    +-------------------+    +-----+
     */

    /* Initialize codec producer endpoint. */
    sac_endpoint_cfg_t main_channel_producer_cfg = {
        .use_encapsulation = false,
        .delayed_action = !USB_AUDIO_ENABLED,
        .channel_count = MAIN_CHANNEL_CHANNEL_COUNT,
        .audio_payload_size = USB_AUDIO_ENABLED ? MAIN_CHANNEL_SWC_PAYLOAD_SIZE : MAIN_CHANNEL_I2S_PAYLOAD_SIZE,
        .queue_size = SAC_MIN_PRODUCER_QUEUE_SIZE + (USB_AUDIO_ENABLED ? MAIN_CHANNEL_USB_FS_PRODUCER_BUFFERING : 0),
    };
    main_channel_producer_endpoint = sac_endpoint_init(NULL, "Audio EP (Producer)", main_channel_producer_iface,
                                                       main_channel_producer_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    main_channel_fallback_instance.connection = tx_audio_conn;
    main_channel_fallback_instance.is_tx_device = true;
    main_channel_fallback_instance.get_tick = facade_get_tick_ms;
    main_channel_fallback_instance.tick_frequency_hz = 1000;
    main_channel_fallback_processing = sac_processing_stage_init(&main_channel_fallback_instance,
                                                                 "Main channel fallback TX", fallback_iface,
                                                                 &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    sac_processing_interface_t main_channel_sample_accumulator_iface = {
        .init = sac_sample_accumulator_init,
        .process = sac_sample_accumulator_process,
        .gate = sac_fallback_gate_is_process_active,
    };
    /* Increase packet size in fallback to increase retx. */
    main_channel_sample_accumulator_instance.max_accumulator_size =
        (main_channel_producer_cfg.audio_payload_size * MAIN_CHANNEL_MAX_ACC_MUL) / MAIN_CHANNEL_MAX_ACC_DIV;
    main_channel_sample_accumulator_instance.get_accumulator_size = get_accumulator_size;
    main_channel_sample_accumulator_processing =
        sac_processing_stage_init((void *)&main_channel_sample_accumulator_instance, "Audio Sample Accumulator",
                                  main_channel_sample_accumulator_iface, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Processing stage that downsamples the audio samples from 96kHz to 48kHz. */
    main_channel_downsampling_instance.cfg.multiply_ratio = SAC_SRC_ONE;
    main_channel_downsampling_instance.cfg.divide_ratio = SAC_SRC_TWO;
    main_channel_downsampling_instance.cfg.payload_size = USB_AUDIO_ENABLED ? MAIN_CHANNEL_SWC_PAYLOAD_SIZE :
                                                                              MAIN_CHANNEL_I2S_PAYLOAD_SIZE;
    main_channel_downsampling_instance.cfg.payload_size =
        (main_channel_downsampling_instance.cfg.payload_size * MAIN_CHANNEL_MAX_ACC_MUL) / MAIN_CHANNEL_MAX_ACC_DIV;
    /* Upsampling does not change the sample format. */
    main_channel_downsampling_instance.cfg.input_sample_format = MAIN_CHANNEL_PRODUCER_SAC_SAMPLE_FORMAT;
    main_channel_downsampling_instance.cfg.output_sample_format = MAIN_CHANNEL_PRODUCER_SAC_SAMPLE_FORMAT;
    main_channel_downsampling_instance.cfg.channel_count = MAIN_CHANNEL_CHANNEL_COUNT;
    /* Processing stage that downsamples the audio samples from 96kHz to 24kHz (fallback mode 3).
     * Takes the same input as the 1:2 instance -- the accumulator output at 96 kHz -- so it is
     * configured identically apart from the ratio; the two are alternatives at the same point in
     * the chain, never chained.
     *
     * No discard variant is registered for this instance on purpose. Without one, discard_active
     * never becomes true here, so this stage always emits exactly sample_count_out samples and
     * the headset always sees the size it expects -- the transition into mode 3 costs a cold-FIR
     * transient instead of risking the oversized-transition-packet path that would hard-fail with
     * SAC_ERR_INVALID_PACKET_SIZE. Warm-up can be added once the plain path is proven on a bench. */
    main_channel_downsampling4_instance.cfg.multiply_ratio = SAC_SRC_ONE;
    main_channel_downsampling4_instance.cfg.divide_ratio = SAC_SRC_FOUR;
    main_channel_downsampling4_instance.cfg.payload_size = main_channel_downsampling_instance.cfg.payload_size;
    main_channel_downsampling4_instance.cfg.input_sample_format = MAIN_CHANNEL_PRODUCER_SAC_SAMPLE_FORMAT;
    main_channel_downsampling4_instance.cfg.output_sample_format = MAIN_CHANNEL_PRODUCER_SAC_SAMPLE_FORMAT;
    main_channel_downsampling4_instance.cfg.channel_count = MAIN_CHANNEL_CHANNEL_COUNT;
    main_channel_downsampling4_processing = sac_processing_stage_init((void *)&main_channel_downsampling4_instance,
                                                                      "Audio Downsampling 4x",
                                                                      main_channel_downsampling_iface, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    main_channel_downsampling_processing = sac_processing_stage_init((void *)&main_channel_downsampling_instance,
                                                                     "Audio Downsampling",
                                                                     main_channel_downsampling_iface, &sac_status);
    main_channel_downsampling_discard_processing =
        sac_processing_stage_init((void *)&main_channel_downsampling_instance, "Audio Downsampling Discard",
                                  main_channel_downsampling_discard_iface, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Processing stage compresses using ADPCM before sending if fallback is activated. */
    main_channel_compression_instance.compression_mode = SAC_COMPRESSION_PACK_STEREO;
    main_channel_compression_instance.sample_format = main_channel_downsampling_instance.cfg.output_sample_format;
    main_channel_compression_processing = sac_processing_stage_init((void *)&main_channel_compression_instance,
                                                                    "Audio Compression", main_channel_compression_iface,
                                                                    &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Processing stage removes compressed audio samples, applicable when returning from fallback mode. */
    main_channel_compression_discard_processing = sac_processing_stage_init((void *)&main_channel_compression_instance,
                                                                            "Audio Compression Discard",
                                                                            main_channel_compression_discard_iface,
                                                                            &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Processing stage packs 24-bit audio before sending. Real audio (master or slave,
     * RJF) and SINE_INJECT_DG both deliver right-justified 24-bit audio (bits[23:0]),
     * so use the plain 24-bit packing == v230_official / the AP-validated config. */
    main_channel_packing_instance.packing_mode = SAC_PACK_24BITS;
    main_channel_packing_processing = sac_processing_stage_init((void *)&main_channel_packing_instance, "Audio Packing",
                                                                main_channel_packing_iface, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Processing stage that unpacks the received audio samples from 16 bits to 24 bits. */
    if (USB_AUDIO_ENABLED) {
        main_channel_fbk_packing_instance.packing_mode = SAC_SCALE_24BITS_16BITS;
    } else {
        main_channel_fbk_packing_instance.packing_mode = SAC_PACK_24BITS_16BITS;
    }
    main_channel_fbk_packing_processing = sac_processing_stage_init((void *)&main_channel_fbk_packing_instance,
                                                                    "Audio Unpacking", main_channel_packing_iface,
                                                                    &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Mute packet processing stage initialization. */
    main_channel_mute_packet_instance.is_tx = true;
    main_channel_mute_packet_processing = sac_processing_stage_init((void *)&main_channel_mute_packet_instance,
                                                                    "Mute packet", main_channel_mute_packet_iface,
                                                                    &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Initialize SWC consumer endpoint. */
    sac_endpoint_cfg_t main_channel_swc_consumer_cfg = {
        .use_encapsulation = true,
        .delayed_action = false,
        .channel_count = MAIN_CHANNEL_CHANNEL_COUNT,
        .audio_payload_size = MAIN_CHANNEL_SWC_PAYLOAD_SIZE,
        .queue_size = MAIN_CHANNEL_LATENCY_QUEUE_SIZE,
    };
    main_channel_swc_consumer_endpoint = sac_endpoint_init((void *)&main_channel_swc_consumer_instance,
                                                           "SWC EP (Consumer)", main_channel_swc_consumer_iface,
                                                           main_channel_swc_consumer_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Initialize audio pipeline. */
    sac_pipeline_cfg_t main_channel_pipeline_cfg = {
        .do_initial_buffering = true,
        .max_payload_size = main_channel_sample_accumulator_instance.max_accumulator_size,
    };
    main_channel_sac_pipeline = sac_pipeline_init("Audio -> SWC", main_channel_producer_endpoint,
                                                  main_channel_pipeline_cfg, main_channel_swc_consumer_endpoint,
                                                  &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Add processing stages to the audio pipeline. */
    sac_pipeline_add_processing(main_channel_sac_pipeline, main_channel_fallback_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_add_processing(main_channel_sac_pipeline, main_channel_sample_accumulator_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_add_processing(main_channel_sac_pipeline, main_channel_downsampling_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_add_processing(main_channel_sac_pipeline, main_channel_downsampling_discard_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    /* Sits in the same slot as the 1:2 stages -- gated to mode 3, where none of them run. */
    sac_pipeline_add_processing(main_channel_sac_pipeline, main_channel_downsampling4_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#if !USB_AUDIO_ENABLED
    /* When using I2S, packing is required to convert 24-bit audio aligned on 32-bit words. */
    sac_pipeline_add_processing(main_channel_sac_pipeline, main_channel_packing_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#endif
    sac_pipeline_add_processing(main_channel_sac_pipeline, main_channel_compression_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_add_processing(main_channel_sac_pipeline, main_channel_compression_discard_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_add_processing(main_channel_sac_pipeline, main_channel_fbk_packing_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_add_processing(main_channel_sac_pipeline, main_channel_mute_packet_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Setup audio pipeline. */
    sac_pipeline_setup(main_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Fallback mode configuration. */
    sac_fallback_mode_cfg_t mode_cfg = sac_fallback_mode_get_defaults();
    uint8_t mode_index;

    /* Fallback mode 0 configuration. */
    mode_cfg.cca_bad_fail_count_threshold_perc = 2;
    mode_cfg.cca_bad_time_sec = 0.1;
    mode_cfg.consumer_buffer_load_threshold_tenths = 33;
    mode_cfg.sample_count = MAIN_CHANNEL_SAMPLE_COUNT;
    mode_index = sac_fallback_add_mode(&main_channel_fallback_instance, "96kHz 24-bit", mode_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index,
                                     main_channel_sample_accumulator_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index,
                                     main_channel_downsampling_discard_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#if !USB_AUDIO_ENABLED
    /* When using I2S, packing is required to convert 24-bit audio aligned on 32-bit words. */
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index, main_channel_packing_processing,
                                     &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#endif

    /* Fallback mode 1 configuration. */
    mode_cfg = sac_fallback_mode_get_defaults();
    mode_cfg.cca_bad_fail_count_threshold_perc = 5;
    mode_cfg.cca_bad_time_sec = 0.1;
    mode_cfg.consumer_buffer_load_threshold_tenths = 40;
    mode_cfg.cca_good_fail_count_threshold_perc = 5;
    mode_cfg.cca_good_time_sec = 30;
    mode_cfg.link_margin_threshold = 60;
    mode_cfg.link_margin_good_time_sec = 5;
    mode_cfg.sample_count = MAIN_CHANNEL_FBK_1_SAMPLE_COUNT;
    mode_index = sac_fallback_add_mode(&main_channel_fallback_instance, "48kHz 24-bit", mode_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index,
                                     main_channel_sample_accumulator_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index, main_channel_downsampling_processing,
                                     &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#if !USB_AUDIO_ENABLED
    /* When using I2S, packing is required to convert 24-bit audio aligned on 32-bit words. */
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index, main_channel_packing_processing,
                                     &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#endif

    /* Fallback mode 2 configuration. */
    mode_cfg = sac_fallback_mode_get_defaults();
    mode_cfg.cca_bad_fail_count_threshold_perc = 60;
    mode_cfg.cca_bad_time_sec = 0.1;
    mode_cfg.consumer_buffer_load_threshold_tenths = 48;
    mode_cfg.cca_good_fail_count_threshold_perc = 60;
    mode_cfg.cca_good_time_sec = 30;
    mode_cfg.link_margin_threshold = 40;
    mode_cfg.link_margin_good_time_sec = FBK2_UP_WAIT_SEC;
    mode_cfg.sample_count = MAIN_CHANNEL_FBK_2_SAMPLE_COUNT;
    mode_index = sac_fallback_add_mode(&main_channel_fallback_instance, "48kHz 16-bit", mode_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index,
                                     main_channel_sample_accumulator_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index, main_channel_downsampling_processing,
                                     &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index, main_channel_fbk_packing_processing,
                                     &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index,
                                     main_channel_compression_discard_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Fallback mode 3 configuration. */
    mode_cfg = sac_fallback_mode_get_defaults();
    mode_cfg.cca_good_fail_count_threshold_perc = 60;
    mode_cfg.cca_good_time_sec = 10;
    mode_cfg.link_margin_threshold = 40;
    mode_cfg.link_margin_good_time_sec = FBK3_UP_WAIT_SEC;
    mode_cfg.sample_count = MAIN_CHANNEL_FBK_3_SAMPLE_COUNT;
    mode_index = sac_fallback_add_mode(&main_channel_fallback_instance, "24kHz ADPCM", mode_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index,
                                     main_channel_sample_accumulator_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#if FBK3_RUNG_24K
    /* 1:4 instead of the 1:2 used by modes 1 and 2. Must stay mirrored by the headset's 4x
     * upsampling on this same mode index, which is carried in the SAC header. */
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index, main_channel_downsampling4_processing,
                                     &sac_status);
#else
    /* Same 1:2 the rest of the ladder uses, so the resampler runs unbroken across 2<->3 and the
     * boundary has no seam. The accumulator still supplies the retransmission headroom either way. */
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index, main_channel_downsampling_processing,
                                     &sac_status);
#endif
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&main_channel_fallback_instance, mode_index, main_channel_compression_processing,
                                     &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    if (USB_AUDIO_ENABLED) {
        /** Start fallback in best quality.
         *
         *  When using USB dongle, fallback state will not update until USB audio playback starts. To avoid the user
         *  thinking the audio quality is bad on startup, the fallback is initialized to its best quality.
         */
        sac_fallback_set_current_mode(&main_channel_fallback_instance, 0, &sac_status);
        ASSERT_SAC_STATUS(sac_status);
    }

#if SINE_INJECT_DG
    /* SINE test: pin the main channel to mode 0 (96 kHz 24-bit, no resample/compression) and
     * disable automatic fallback. The link-margin auto-fallback otherwise drops to mode 2/3
     * (48 kHz 16-bit / ADPCM), whose resampling + lossy compression introduce phase
     * discontinuities at buffer boundaries that sound like noise on a pure tone. Manual mode
     * stops automatic mode change; the node follows the mode 0 we transmit. */
    sac_fallback_set_current_mode(&main_channel_fallback_instance, 0, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_set_manual_mode(&main_channel_fallback_instance, true, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#else
    /* Main-channel ceiling capped at mode 1 (48 kHz 24-bit uncompressed): deactivate mode 0
     * (96 kHz) while leaving automatic fallback enabled. Downward degradation still works
     * (trigger_next_mode() drops to mode 2/3 on a bad link) and recover_to_previous_mode()
     * skips the inactive mode 0, so the link degrades and recovers up to 48 kHz but never
     * climbs to 96 kHz. Only the DG needs this: the node's main channel is RX (follows the
     * transmitted header), so capping the coordinator caps the whole main-channel path.
     *
     * The cap is kept because 96 kHz still parks: the SDK v2.3.1 TDMA re-sync fix did NOT
     * resolve the dual-radio TIM4-arr-max wedge at fb=0 (confirmed on u535 with the fixed
     * build). Re-enable mode 0 only once that park is fixed. Mutually exclusive with
     * SINE_INJECT_DG, which pins mode 0 for pure-tone testing. */
    sac_fallback_mode_set_active_state(&main_channel_fallback_instance, 0, false, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_set_current_mode(&main_channel_fallback_instance, 1, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

#ifdef TX_PA_LOCK_FB_MODE
    /* PA bench: boot on the bottom rung (mode 3, 48 kHz ADPCM) and stay there, so the link carries the
     * least data and a range difference between TX_PA_LEVEL builds is down to power, not fallback. The
     * node follows the mode in the header. fallback_state is kept in step so the button cycles on from here. */
    sac_fallback_set_current_mode(&main_channel_fallback_instance, TX_PA_LOCK_FB_MODE, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_set_manual_mode(&main_channel_fallback_instance, true, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    fallback_state = (fallback_states_t)(FALLBACK_AUTO + 1 + TX_PA_LOCK_FB_MODE);
#endif
#endif

    /*
     * Back Channel Audio Pipeline (RX)
     * ================================
     *
     ****** NORMAL MODE USB (Fallback mode 0) *****
     * Input:       Mono stream of 48kHz/16-bit depth samples is received over the air from the Node.
     * Processing:  Audio sample accumulator 1.7647x.
     * Processing:  Digital volume control.
     * Output:      Mono stream of 48kHz/16-bit.
     *
     * +-----+    +---------------------+    +----------------+    +-----+
     * | SWC | -> | Accumulator 1.7647x | -> | Digital Volume | -> | USB |
     * +-----+    +---------------------+    +----------------+    +-----+
     *
     ***** NORMAL MODE I2S (Fallback mode 0) *****
     * Input:       Mono stream of 32kHz/16-bit depth samples is received over the air from the Node.
     * Processing:  Audio sample accumulator 1.7647x.
     * Processing:  Upsampling audio samples from 48kHz to 96kHz.
     * Processing:  Unpacking from 16 to 24 bits encoded on 32 bits audio samples.
     * Processing:  Digital volume control followed by clock drift compensation.
     * Output:      Mono stream of 48kHz/24-bit.
     *
     * +-----+    +---------------------+    +---------------+    +-----------+    +----------------+    +-----+
     * | SWC | -> | Accumulator 1.7647x | -> | Upsampling 2x | -> | Unpacking | -> | Digital Volume | -> | CDC | ---
     * +-----+    +---------------------+    +---------------+    +-----------+    +----------------+    +-----+   |
     *       -------------------------------------------------------------------------------------------------------
     *       |    +-----+
     *       ---> | I2S |
     *            +-----+
     *
     * ****** FALLBACK MODE USB (Fallback mode 1) *****
     * Input:       Mono stream of 48kHz/16-bit depth samples is received over the air from the Node.
     * Processing:  Decompression of samples compressed with ADPCM.
     * Processing:  Audio sample accumulator 1.7647x.
     * Processing:  Digital volume control.
     * Output:      Mono stream of 48kHz/16-bit.
     *
     * +-----+    +---------------------+    +---------------------+    +----------------+    +-----+
     * | SWC | -> | ADPCM Decompression | -> | Accumulator 1.7647x | -> | Digital Volume | -> | USB |
     * +-----+    +---------------------+    +---------------------+    +----------------+    +-----+
     *
     ***** FALLBACK MODE (Fallback mode 1) *****
     * Input:       Mono stream of 48kHz/16-bit depth samples is received over the air from the Node.
     * Processing:  Decompression of samples compressed with ADPCM.
     * Processing:  Audio sample accumulator 1.7647x.
     * Processing:  Upsampling audio samples from 48kHz to 96kHz.
     * Processing:  Unpacking from 16 to 24 bits encoded on 32 bits audio samples.
     * Processing:  Digital volume control followed by clock drift compensation and mute on glitch.
     * Output:      Mono stream of 96kHz/24-bit.
     *
     * +-----+    +---------------------+    +--------------------+    +------------+    +-----------+
     * | SWC | -> | ADPCM Decompressing | -> | Accumulator 1.7647 | -> | Upsampling | -> | Unpacking | ---
     * +-----+    +---------------------+    +--------------------+    +------------+    +-----------+   |
     *       ---------------------------------------------------------------------------------------------
     *       |    +----------------+    +-----+    +-----+
     *       ---> | Digital Volume | -> | CDC | -> | I2S |
     *            +----------------+    +-----+    +-----+
     */

    /* Initialize SWC producer endpoint. */
    sac_endpoint_cfg_t back_channel_swc_producer_cfg = {
        .use_encapsulation = true,
        .delayed_action = false,
        .channel_count = BACK_CHANNEL_CHANNEL_COUNT,
        .audio_payload_size = BACK_CHANNEL_SWC_PAYLOAD_SIZE,
        .queue_size = (SAC_MIN_PRODUCER_QUEUE_SIZE * BACK_CHANNEL_MAX_ACC_DIV) / BACK_CHANNEL_MAX_ACC_MUL,
    };
    back_channel_swc_producer_endpoint = sac_endpoint_init((void *)&back_channel_swc_producer_instance,
                                                           "SWC EP (Producer)", back_channel_swc_producer_iface,
                                                           back_channel_swc_producer_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    back_channel_fallback_instance.connection = rx_audio_conn;
    back_channel_fallback_instance.is_tx_device = false;
    back_channel_fallback_processing = sac_processing_stage_init(&back_channel_fallback_instance,
                                                                 "Back channel fallback RX", fallback_iface,
                                                                 &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Processing stage that decompresses audio samples if fallback is activated. */
    back_channel_decompression_instance.compression_mode = SAC_COMPRESSION_UNPACK_MONO;
    back_channel_decompression_instance.sample_format = BACK_CHANNEL_SAC_SAMPLE_FORMAT;
    back_channel_decompression_processing = sac_processing_stage_init((void *)&back_channel_decompression_instance,
                                                                      "Audio Decompressing",
                                                                      back_channel_decompression_iface, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Audio consumer endpoint initialization. */
    sac_endpoint_cfg_t dummy_consumer_cfg = {
        .use_encapsulation = false,
        .delayed_action = false,
        .channel_count = BACK_CHANNEL_CHANNEL_COUNT,
        .audio_payload_size = (BACK_CHANNEL_SWC_PAYLOAD_SIZE * BACK_CHANNEL_MAX_ACC_MUL) / BACK_CHANNEL_MAX_ACC_DIV,
        .queue_size = 3,
    };
    sac_endpoint_interface_t dummy_iface = {
        .action = ep_dummy_consume,
        .start = ep_dummy_start,
        .stop = ep_dummy_stop,
    };

    dummy_audio_consumer = sac_endpoint_init(NULL, "Audio EP (Consumer1)", dummy_iface, dummy_consumer_cfg,
                                             &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Audio pipeline initialization. */
    sac_pipeline_cfg_t swc_pipeline_cfg = {
        .do_initial_buffering = false,
    };
    back_channel_sac_pipeline = sac_pipeline_init("SWC -> Accumulator", back_channel_swc_producer_endpoint,
                                                  swc_pipeline_cfg, dummy_audio_consumer, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Add processing stage to the audio pipeline. */
    sac_pipeline_add_processing(back_channel_sac_pipeline, back_channel_fallback_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_add_processing(back_channel_sac_pipeline, back_channel_decompression_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Audio pipeline setup. */
    sac_pipeline_setup(back_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Fallback mode configuration. */
    mode_cfg = sac_fallback_mode_get_defaults();

    /* Fallback mode 0 configuration. */
    mode_cfg.sample_count = BACK_CHANNEL_SAMPLE_COUNT;
    mode_index = sac_fallback_add_mode(&back_channel_fallback_instance, "48kHz 16-bit", mode_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Fallback mode 1 configuration. */
    mode_cfg.sample_count = BACK_CHANNEL_FBK_1_SAMPLE_COUNT;
    mode_index = sac_fallback_add_mode(&back_channel_fallback_instance, "48kHz ADPCM", mode_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_fallback_mode_assign_process(&back_channel_fallback_instance, mode_index, back_channel_decompression_processing,
                                     &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /** Start fallback in best quality.
     *
     *  When using USB dongle, fallback state will not update until USB audio playback starts. To avoid the user
     *  thinking the audio quality is bad on startup, the fallback is initialized to its best quality.
     */
    sac_fallback_set_current_mode(&back_channel_fallback_instance, 0, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* **** Accumulator pipeline **** */
    dummy_audio_producer = sac_endpoint_init(NULL, "ACC EP (Producer)", dummy_iface, dummy_consumer_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Audio sample accumulator processing stage initialization. */
    sac_processing_interface_t back_channel_sample_accumulator_iface = {
        .init = sac_sample_accumulator_init,
        .process = sac_sample_accumulator_process,
    };
    /* Make consumer packets always the same size. */
    back_channel_sample_accumulator_instance.max_accumulator_size = BACK_CHANNEL_SWC_PAYLOAD_SIZE;
    back_channel_sample_accumulator_processing =
        sac_processing_stage_init((void *)&back_channel_sample_accumulator_instance, "Audio Sample Accumulator",
                                  back_channel_sample_accumulator_iface, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Processing stage that upsamples the audio samples from 48 kHz to 96 kHz. */
    back_channel_upsampling_instance.cfg.multiply_ratio = SAC_SRC_TWO;
    back_channel_upsampling_instance.cfg.divide_ratio = SAC_SRC_ONE;
    back_channel_upsampling_instance.cfg.payload_size = BACK_CHANNEL_SWC_PAYLOAD_SIZE;
    back_channel_upsampling_instance.cfg.input_sample_format = BACK_CHANNEL_SAC_SAMPLE_FORMAT;
    back_channel_upsampling_instance.cfg.output_sample_format = BACK_CHANNEL_SAC_SAMPLE_FORMAT;
    back_channel_upsampling_instance.cfg.channel_count = BACK_CHANNEL_CHANNEL_COUNT;
    back_channel_upsampling_processing = sac_processing_stage_init((void *)&back_channel_upsampling_instance,
                                                                   "Audio Upsampling", back_channel_upsampling_iface,
                                                                   &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Processing stage that unpacks the received audio samples from 16 bits to 24 bits. */
    back_channel_unpacking_instance.packing_mode = SAC_UNPACK_24BITS_16BITS;
    back_channel_unpacking_processing = sac_processing_stage_init((void *)&back_channel_unpacking_instance,
                                                                  "Audio Unpacking", back_channel_unpacking_iface,
                                                                  &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Processing stage that handles the volume control. */
    back_channel_volume_instance.initial_volume_level = 100;
    back_channel_volume_instance.sample_format = BACK_CHANNEL_CONSUMER_SAC_SAMPLE_FORMAT;
    back_channel_volume_processing = sac_processing_stage_init((void *)&back_channel_volume_instance,
                                                               "Digital Volume Control", back_channel_volume_iface,
                                                               &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Processing stage that compensates the clock drift using CDC resampling. */
    back_channel_cdc_instance.cdc_resampling_length = CDC_DEFAULT_RESAMPLING_LENGTH * 2;
    /* Calculate queue averaging size based on sampling rate on the consumer. */
    back_channel_cdc_instance.cdc_queue_avg_size =
        sac_cdc_calculate_queue_average_size(MAX_DRIFT_PPM, I2S_SAMPLE_RATE_HZ,
                                             BACK_CHANNEL_I2S_PAYLOAD_SIZE / sizeof(uint32_t),
                                             CDC_DEFAULT_RESAMPLING_LENGTH * 2);
    back_channel_cdc_instance.sample_format = BACK_CHANNEL_CONSUMER_SAC_SAMPLE_FORMAT;
    back_channel_cdc_processing = sac_processing_stage_init((void *)&back_channel_cdc_instance, "CDC",
                                                            back_channel_cdc_iface, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Initialize codec consumer endpoint. */
    sac_endpoint_cfg_t back_channel_consumer_cfg = {
        .use_encapsulation = false,
        .delayed_action = !USB_AUDIO_ENABLED,
        .channel_count = BACK_CHANNEL_CHANNEL_COUNT,
        .audio_payload_size = USB_AUDIO_ENABLED ? BACK_CHANNEL_SWC_PAYLOAD_SIZE : BACK_CHANNEL_I2S_PAYLOAD_SIZE,
        .queue_size = BACK_CHANNEL_LATENCY_QUEUE_SIZE,
    };
    back_channel_consumer_endpoint = sac_endpoint_init(NULL, "Audio EP (Consumer)", back_channel_consumer_iface,
                                                       back_channel_consumer_cfg, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Initialize audio pipeline. */
    sac_pipeline_cfg_t back_channel_accumulator_pipeline_cfg = {
        .do_initial_buffering = false,
    };
    back_channel_accumulator_pipeline = sac_pipeline_init("Accumulator -> Audio", dummy_audio_producer,
                                                          back_channel_accumulator_pipeline_cfg,
                                                          back_channel_consumer_endpoint, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    sac_endpoint_link(dummy_audio_consumer, dummy_audio_producer, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Add processing stages to the audio pipeline. */
    sac_pipeline_add_processing(back_channel_accumulator_pipeline, back_channel_sample_accumulator_processing,
                                &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#if !USB_AUDIO_ENABLED
    sac_pipeline_add_processing(back_channel_accumulator_pipeline, back_channel_upsampling_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_add_processing(back_channel_accumulator_pipeline, back_channel_unpacking_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#endif
    sac_pipeline_add_processing(back_channel_accumulator_pipeline, back_channel_volume_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#if !USB_AUDIO_ENABLED
    sac_pipeline_add_processing(back_channel_accumulator_pipeline, back_channel_cdc_processing, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#endif

    /* Setup audio pipeline. */
    sac_pipeline_setup(back_channel_accumulator_pipeline, &sac_status);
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

/** @brief Initialize the audio dowsampling processing stage interface.
 *
 *  @param[out] iface  Processing interface.
 */
static void app_audio_core_downsampling_interface_init(sac_processing_interface_t *iface)
{
    iface->init = sac_src_cmsis_init;
    iface->ctrl = NULL;
    iface->process = sac_src_cmsis_process;
    iface->gate = sac_fallback_gate_is_process_active;
}

/** @brief Initialize the audio downsampling discard processing stage interface.
 *
 *  @param[out] iface  Processing interface.
 */
static void app_audio_core_downsampling_discard_interface_init(sac_processing_interface_t *iface)
{
    iface->init = NULL;
    iface->ctrl = NULL;
    iface->process = sac_src_cmsis_process_discard;
    iface->gate = sac_fallback_gate_is_process_active;
}

/** @brief Initialize the audio packing processing stage interface.
 *
 *  @param[out] iface  Processing interface.
 */
static void app_audio_core_packing_interface_init(sac_processing_interface_t *iface)
{
    iface->init = sac_packing_init;
    iface->ctrl = sac_packing_ctrl;
    iface->process = sac_packing_process;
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

/** @brief Initialize the audio compressing processing stage interface.
 *
 *  @param[out] iface  Processing interface.
 */
static void app_audio_core_compressing_interface_init(sac_processing_interface_t *iface)
{
    iface->init = sac_compression_init;
    iface->ctrl = sac_compression_ctrl;
    iface->process = sac_compression_process;
    iface->gate = sac_fallback_gate_is_process_active;
}

/** @brief Initialize the compression discard audio processing stage interface.
 *
 *  @param[out] iface  Processing interface.
 */
static void app_audio_core_compression_discard_interface_init(sac_processing_interface_t *iface)
{
    iface->init = NULL;
    iface->ctrl = sac_compression_ctrl;
    iface->process = sac_compression_process_discard;
    iface->gate = sac_fallback_gate_is_process_active;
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
    iface->gate = NULL;
}

/** @brief Initialize the audio cdc processing stage interface.
 *
 *  @param[out] iface  Processing interface.
 */
static void app_audio_core_cdc_interface_init(sac_processing_interface_t *iface)
{
    iface->init = sac_cdc_init;
    iface->ctrl = sac_cdc_ctrl;
    iface->process = sac_cdc_process;
    iface->gate = NULL;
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

/** @brief Initialize the unpacking processing stage interface.
 *
 *  @param[out] iface  Processing interface.
 */
static void app_audio_core_unpacking_interface_init(sac_processing_interface_t *iface)
{
    iface->init = sac_packing_init;
    iface->ctrl = sac_packing_ctrl;
    iface->process = sac_packing_process;
    iface->gate = NULL;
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

/** @brief Increase the audio output volume level.
 *
 *  This affects the audio pipeline that the digital volume processing stage is added to.
 */
static void volume_up(void)
{
    sac_status_t sac_status = SAC_OK;

    if (device_pairing_state != DEVICE_PAIRED) {
        return;
    }

    sac_processing_ctrl(back_channel_volume_processing, back_channel_sac_pipeline, SAC_VOLUME_INCREASE, SAC_NO_ARG,
                        &sac_status);
    ASSERT_SAC_STATUS(sac_status);
}

/** @brief Decrease the audio output volume level.
 *
 *  This affects the audio pipeline that the digital volume processing stage is added to.
 */
static void volume_down(void)
{
    sac_status_t sac_status = SAC_OK;

    if (device_pairing_state != DEVICE_PAIRED) {
        return;
    }

    sac_processing_ctrl(back_channel_volume_processing, back_channel_sac_pipeline, SAC_VOLUME_DECREASE, SAC_NO_ARG,
                        &sac_status);
    ASSERT_SAC_STATUS(sac_status);
}

/** @brief Main channel audio RX complete callback.
 *
 *  This receives audio packets from the codec. It needs to be executed every time a DMA transfer from the codec is
 *  completed in order to keep recording audio.
 */
static void main_channel_audio_rx_complete_callback(void)
{
    sac_status_t sac_status = SAC_OK;

#if SINE_INJECT_DG
    /* External I2S clocks the DMA (precise 96 kHz timing); overwrite the just-read buffer
     * with a 1 kHz sine before it enters the pipeline. Same path/format as real audio. */
    sac_facade_i2s_inject_sine();
#endif

    /* One increment per produced audio buffer: delta/sec = DG produce rate (expect 2400/s).
     * Always compiled (not just SINE_DEBUG_CAPTURE) so LINK_WATCH reports it on no-SINE builds. */
    dbg_dg_produce_cnt++;

    /* The codec produces audio samples when it receives input audio. */
    sac_pipeline_produce(main_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Trigger main channel process. */
    facade_audio_process_main_channel_timer_trigger();
}

#if USB_AUDIO_ENABLED
/** @brief SAI DMA TX complete callback.
 *
 *  This feeds the codec with audio packets. It needs to be executed every time a DMA transfer to the codec is completed
 *  in order to keep the audio playing.
 */
static void back_channel_audio_tx_complete_callback(void)
{
    sac_status_t sac_status = SAC_OK;
    uint32_t target_fifo_size;
    uint32_t usb_buf_rem = facade_app_audio_usb_get_epin_fifo_remaining();

    target_fifo_size =
        back_channel_fbk_latency_fifo_size[sac_fallback_get_current_mode(&back_channel_fallback_instance, &sac_status)];
    facade_app_audio_usb_set_epin_target_fifo_size(target_fifo_size);

    if ((sac_pipeline_get_consumer_buffer_load(back_channel_accumulator_pipeline, &sac_status) > 0) &&
        ((usb_buf_rem / BACK_CHANNEL_SWC_PAYLOAD_SIZE) > 1)) {
        sac_pipeline_consume(back_channel_accumulator_pipeline, &sac_status);
    }
}
#else
/** @brief Back channel audio TX complete callback.
 *
 *  This feeds the codec with audio packets. It needs to be executed every time a DMA transfer to the codec is
 *  completed in order to keep the audio playing.
 */
static void back_channel_audio_tx_complete_callback(void)
{
    sac_status_t sac_status = SAC_OK;

    uint32_t target_queue_size;

    /* Set audio latency based on the fallback mode. */
    target_queue_size =
        back_channel_fbk_latency_queue_size[sac_fallback_get_current_mode(&back_channel_fallback_instance,
                                                                          &sac_status)];
    sac_cdc_ctrl(&back_channel_cdc_instance, back_channel_accumulator_pipeline, SAC_CDC_SET_TARGET_QUEUE_SIZE,
                 target_queue_size, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* The codec consumes audio samples produced by the SWC (which receives them from the Node). */
    sac_pipeline_consume(back_channel_accumulator_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
}
#endif

/** @brief Callback handling the audio process triggered by the app timer.
 */
static void audio_process_main_channel_callback(void)
{
    sac_status_t sac_status = SAC_OK;
    uint32_t buffer_load = 0;

    buffer_load = sac_pipeline_get_producer_buffer_load(main_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    while (buffer_load > 0) {
        /* Processing stages of the pipeline are executed. */
        sac_pipeline_process(main_channel_sac_pipeline, &sac_status);
        ASSERT_SAC_STATUS(sac_status);
        buffer_load--;
        /* The SWC consumes audio samples produced by the codec. */
        sac_pipeline_consume(main_channel_sac_pipeline, &sac_status);
        ASSERT_SAC_STATUS(sac_status);
    }

    buffer_load = sac_pipeline_get_consumer_buffer_load(main_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    if (buffer_load > 0) {
        /* The SWC consumes audio samples produced by the codec. */
        sac_pipeline_consume(main_channel_sac_pipeline, &sac_status);
        ASSERT_SAC_STATUS(sac_status);
    }
}

/** @brief Callback handling the audio process that triggers with the app timer.
 */
static void audio_process_back_channel_callback(void)
{
    sac_status_t sac_status = SAC_OK;

    if (back_channel_trigger_count > 0) {
        back_channel_trigger_count--;
    }

    sac_pipeline_process(back_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    while (sac_pipeline_get_producer_buffer_load(back_channel_accumulator_pipeline, &sac_status) > 0) {
        sac_pipeline_process(back_channel_accumulator_pipeline, &sac_status);
        ASSERT_SAC_STATUS(sac_status);
    }

#if USB_AUDIO_ENABLED
    uint32_t buffer_load = 0;

    buffer_load = sac_pipeline_get_consumer_buffer_load(back_channel_accumulator_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Consume all nodes into the USB FIFO. */
    while (buffer_load > 0 && facade_app_audio_usb_get_epin_fifo_remaining() >= BACK_CHANNEL_SWC_PAYLOAD_SIZE) {
        /* The USB audio consumes audio coming from the SWC rx audio connection. */
        sac_pipeline_consume(back_channel_accumulator_pipeline, &sac_status);
        ASSERT_SAC_STATUS(sac_status);
        buffer_load--;
    }
#endif

    if (back_channel_trigger_count > 0) {
        /* Retrigger the processing. */
        facade_audio_process_back_channel_timer_trigger();
    }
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

#if LINK_WATCH
/** @brief DG-side link diagnostic. Prints one line every LINK_WATCH_INTERVAL_MS via
 *         facade_stats_write (board-aware: ST-Link VCP / UART4 PC10-PC11 on U535, USB CDC
 *         elsewhere). Non-asserting reads, so it keeps running through a link drop.
 *
 *  Line format (kept short: it goes out a 115200 UART every 500 ms):
 *    DG t=<ms> conn=<OK|LOST> fb=<mode> lm=<n> ack_rssi=<n> bk_rssi=<n> bk_avg=<n>
 *       bk_ok=<n> bk_miss=<n> slot=<n> nofr=<n> drop=<n> cca=<n> prod=<n>
 *    DG t=<ms> link <DROPPED|RECOVERED>      on the tick the audio connection changes state
 *
 *    conn   the audio connection is up (OK) or the SWC reports it disconnected (LOST)
 *    lm     link margin the node last reported (drives the ladder); ack_rssi / bk_rssi / bk_avg
 *           are what the DG itself measures on the node's ACKs and back-channel frames
 *    slot / nofr / drop / cca   audio TX timeslots, slots with nothing to send, frames dropped, CCA aborts
 *    prod   audio packets produced per second
 *    Not printed: the SWC state, the send-error count and the DG's RNSI. The first two never moved on
 *    any log; the RNSI still goes to the node, which prints it as dg_rnsi=.
 *
 *  How to read it against the HS log:
 *    - lm low/0 while the HS prints lm=255  => HS->DG back channel is dead; the DG
 *      never learns the link is good and keeps audio at the worst fallback. Watch bk_ok/
 *      bk_miss: if bk_miss climbs and bk_ok stalls, the node's reports are not arriving.
 *    - nofr climbing in lockstep with the HS rx_miss => the DG audio producer is
 *      starved (nothing queued to send), so the HS sees empty slots. Not an RF problem.
 *    - fb mode here is what the DG decided and transmits; the node follows it. */
static void link_watch(void)
{
    static uint32_t tick_start;
    static bool initialized;
    static bool prev_connected;
    static uint32_t produce_prev;
    static uint32_t produce_prev_tick;
    static bool produce_prev_valid;

    if (device_pairing_state != DEVICE_PAIRED || tx_audio_conn == NULL) {
        initialized = false;
        produce_prev_valid = false;
        return;
    }

    uint32_t now = facade_get_tick_ms();
    if (initialized && (now - tick_start) < LINK_WATCH_INTERVAL_MS) {
        return;
    }
    tick_start = now;

    swc_error_t conn_err = SWC_ERR_NONE;
    swc_error_t tx_err = SWC_ERR_NONE;
    swc_error_t bk_err = SWC_ERR_NONE;
    sac_status_t fb_status = SAC_OK;
    bool connected = swc_connection_get_connect_status(tx_audio_conn, &conn_err);
    swc_statistics_t *tx_stats = swc_connection_update_stats(tx_audio_conn, &tx_err);
    swc_statistics_t *bk_stats = swc_connection_update_stats(rx_data_conn, &bk_err);
    uint8_t fb_mode = sac_fallback_get_current_mode(&main_channel_fallback_instance, &fb_status);

    uint32_t tx_slot = (tx_stats != NULL) ? tx_stats->tx_timeslot_occurrence : 0;
    uint32_t tx_noframe = (tx_stats != NULL) ? tx_stats->no_packet_tranmission_count : 0;
    uint32_t tx_drop = (tx_stats != NULL) ? tx_stats->packet_dropped_count : 0;
    /* CCA aborts on the audio connection. The PA board's LNA sits in front of the receiver whenever
     * TX_EN is low, i.e. during the CCA window; if it lifts the floor past CCATHRES every frame is
     * aborted before the radio keys and the HS sees silence while tx_slot keeps counting. */
    uint32_t tx_cca_fail = (tx_stats != NULL) ? tx_stats->cca_fail_count : 0;
    uint32_t bk_ok = (bk_stats != NULL) ? bk_stats->packet_successfully_received_count : 0;
    uint32_t bk_miss = (bk_stats != NULL) ? bk_stats->no_packet_reception_count : 0;
    /* RSSI in tenths of dB: ACKs the HS returns for DG audio, and the HS->DG back-channel frames. */
    uint32_t ack_rssi = (tx_stats != NULL) ? tx_stats->rssi_inst : 0;
    uint32_t bk_rssi = (bk_stats != NULL) ? bk_stats->rssi_inst : 0;
    uint32_t bk_rssi_avg = (bk_stats != NULL) ? bk_stats->rssi_avg : 0;
    /* DG's own noise floor (receiver gain while waiting for a preamble, tenths of dB). With a FEM
     * in front of the radio the difference between bypass and RX mode is the LNA's net lift, i.e.
     * how far CCATHRES has to move for the LNA'd front end to judge the channel like a bare one. */
    uint32_t bk_rnsi = (bk_stats != NULL) ? bk_stats->rnsi_inst : 0;

    s_dg_cca_fail_lo16 = (uint16_t)tx_cca_fail;
    s_dg_rnsi = (uint16_t)bk_rnsi;

    /* DG audio production rate (buffers/s). Expect 2400 (96000/40). A sustained value below that
     * = producer starved (dead air), which is what the node records as rx_miss. Computed as the
     * delta of dbg_dg_produce_cnt over the real elapsed interval, normalized to per-second. */
    uint32_t produce_now = dbg_dg_produce_cnt;
    uint32_t prod_rate = 0;
    if (produce_prev_valid) {
        uint32_t dms = now - produce_prev_tick;
        if (dms > 0) {
            prod_rate = (uint32_t)(((uint64_t)(produce_now - produce_prev) * 1000U) / dms);
        }
    }
    produce_prev = produce_now;
    produce_prev_tick = now;
    produce_prev_valid = true;

    char line[288];

    /* Edge: announce connect<->disconnect transitions immediately. */
    if (!initialized) {
        prev_connected = connected;
        initialized = true;
    } else if (connected != prev_connected) {
        snprintf(line, sizeof(line), "DG t=%lu link %s\r\n",
                 (unsigned long)now, connected ? "RECOVERED" : "DROPPED");
        facade_stats_write(line);
        prev_connected = connected;
    }

    snprintf(line, sizeof(line),
             "DG t=%lu conn=%s fb=%u lm=%u ack_rssi=%lu bk_rssi=%lu bk_avg=%lu bk_ok=%lu bk_miss=%lu "
             "slot=%lu nofr=%lu drop=%lu cca=%lu prod=%lu\r\n",
             (unsigned long)now, connected ? "OK" : "LOST",
             (unsigned)fb_mode, (unsigned)s_node_rx_lm,
             (unsigned long)ack_rssi, (unsigned long)bk_rssi, (unsigned long)bk_rssi_avg,
             (unsigned long)bk_ok, (unsigned long)bk_miss,
             (unsigned long)tx_slot, (unsigned long)tx_noframe, (unsigned long)tx_drop,
             (unsigned long)tx_cca_fail, (unsigned long)prod_rate);
    facade_stats_write(line);
}
#endif /* LINK_WATCH */

/** @brief Print the audio and wireless statistics.
 */
static void print_stats(void)
{
    if (device_pairing_state != DEVICE_PAIRED) {
        return;
    }

    static char stats_string[STATS_ARRAY_LENGTH];
    int string_length = 0;
    sac_status_t sac_status = SAC_OK;
    swc_error_t swc_err = SWC_ERR_NONE;

    const char *device_str = "\n<   COORDINATOR   >\n\r";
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

    /* ** Audio Statistics ** */
    string_length += snprintf(stats_string + string_length, sizeof(stats_string) - string_length, audio_stats_str);
    sac_pipeline_update_stats(main_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    string_length += sac_pipeline_format_stats(main_channel_sac_pipeline, stats_string + string_length,
                                               sizeof(stats_string) - string_length, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    sac_pipeline_update_stats(back_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    string_length += sac_pipeline_format_stats(back_channel_sac_pipeline, stats_string + string_length,
                                               sizeof(stats_string) - string_length, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    sac_pipeline_update_stats(back_channel_accumulator_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    string_length += sac_pipeline_format_stats(back_channel_accumulator_pipeline, stats_string + string_length,
                                               sizeof(stats_string) - string_length, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

#if USB_AUDIO_ENABLED
    /* ** USB Audio Statistics ** */
    string_length += snprintf(stats_string + string_length, sizeof(stats_string) - string_length,
                              "USB audio TX fifo sample count: %lu\r\n",
                              facade_get_coord_usb_audio_tx_fifo_sample_count());
#else
    /* ** CDC Statistics ** */
    string_length += sac_cdc_format_stats(&back_channel_cdc_instance, stats_string + string_length,
                                          sizeof(stats_string) - string_length, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
#endif

    /* ** Audio Fallback Statistics ** */
    string_length += snprintf(stats_string + string_length, sizeof(stats_string) - string_length, fallback_stats_str);
    string_length += sac_fallback_format_stats(&main_channel_fallback_instance, stats_string + string_length,
                                               sizeof(stats_string) - string_length, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    string_length += sac_fallback_format_stats(&back_channel_fallback_instance, stats_string + string_length,
                                               sizeof(stats_string) - string_length, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* ** Wireless Statistics ** */
    string_length += snprintf(stats_string + string_length, sizeof(stats_string) - string_length, wireless_stats_str);
    swc_connection_update_stats(tx_audio_conn, &swc_err);
    ASSERT_SWC_STATUS(swc_err);

    string_length += swc_connection_format_stats(tx_audio_conn, stats_string + string_length,
                                                 sizeof(stats_string) - string_length, &swc_err);
    ASSERT_SWC_STATUS(swc_err);

    swc_connection_update_stats(rx_audio_conn, &swc_err);
    ASSERT_SWC_STATUS(swc_err);

    string_length += swc_connection_format_stats(rx_audio_conn, stats_string + string_length,
                                                 sizeof(stats_string) - string_length, &swc_err);
    ASSERT_SWC_STATUS(swc_err);

    swc_connection_update_stats(tx_data_conn, &swc_err);
    ASSERT_SWC_STATUS(swc_err);

    string_length += swc_connection_format_stats(tx_data_conn, stats_string + string_length,
                                                 sizeof(stats_string) - string_length, &swc_err);
    ASSERT_SWC_STATUS(swc_err);

    swc_connection_update_stats(rx_data_conn, &swc_err);
    ASSERT_SWC_STATUS(swc_err);

    string_length += swc_connection_format_stats(rx_data_conn, stats_string + string_length,
                                                 sizeof(stats_string) - string_length, &swc_err);
    ASSERT_SWC_STATUS(swc_err);

    facade_stats_write(stats_string);

    /* ** APP Statistics ** */
    string_length = snprintf(stats_string, sizeof(stats_string), "\r\n<< Application Statistics >>\r\n");
    string_length += snprintf(stats_string + string_length, sizeof(stats_string) - string_length, "Fallback State:");
    if (fallback_state == FALLBACK_AUTO) {
        string_length += snprintf(stats_string + string_length, sizeof(stats_string) - string_length, " AUTO\r\n");
    } else if (fallback_state == FALLBACK_96K_24BIT_UNCOMPRESSED) {
        string_length += snprintf(stats_string + string_length, sizeof(stats_string) - string_length,
                                  " 96kHz 24-bit\r\n");
    } else if (fallback_state == FALLBACK_48K_24BIT_UNCOMPRESSED) {
        string_length += snprintf(stats_string + string_length, sizeof(stats_string) - string_length,
                                  " 48kHz 24-bit\r\n");
    } else if (fallback_state == FALLBACK_48K_16BIT_UNCOMPRESSED) {
        string_length += snprintf(stats_string + string_length, sizeof(stats_string) - string_length,
                                  " 48kHz 16-bit\r\n");
    } else if (fallback_state == FALLBACK_48K_ADPCM_STEREO) {
        string_length += snprintf(stats_string + string_length, sizeof(stats_string) - string_length,
                                  " 48kHz ADPCM\r\n");
    }

    facade_stats_write(stats_string);
}

/** @brief Callback sends the button state every 10 ms.
 */
static void data_callback(void)
{
    swc_error_t swc_err = SWC_ERR_NONE;
    swc_fallback_info_t fallback_info = {0};
    user_data_t transmitted_user_data = {0};

    /* Update the link margin. Do NOT assert: this runs every 10 ms and a transient error on
     * link loss must not hang the device. Record and continue. */
    fallback_info = swc_connection_get_fallback_info(rx_audio_conn, &swc_err);
    s_last_fb_info_err = swc_err;

    /* Send the button state and the link margin to the Node. */
    transmitted_user_data.link_margin = fallback_info.link_margin;
    transmitted_user_data.button_state = facade_read_button_state();
    transmitted_user_data.dg_cca_fail = s_dg_cca_fail_lo16;
    transmitted_user_data.dg_rnsi = s_dg_rnsi;
    transmitted_user_data.dg_prod_of = s_dg_prod_of_lo16;
    transmitted_user_data.dg_cons_uf = s_dg_cons_uf_lo16;
    wireless_send_data(&transmitted_user_data, sizeof(transmitted_user_data), &swc_err);
}

/** @brief Refresh the DG-side counters the HS prints (dg_cca / dg_rnsi / dg_pof / dg_uf).
 *
 *  Runs from the main loop every DG_DIAG_TICK_MS whether or not LINK_WATCH is compiled in, so the
 *  PA-board DG (UART unreachable, LW off) still reports over the air. Non-asserting: a NULL
 *  connection or pipeline before pairing just leaves the previous value.
 */
#define DG_DIAG_TICK_MS 500
static void dg_diag_tick(void)
{
    static uint32_t last_tick;
    uint32_t now = facade_get_tick_ms();

    if ((now - last_tick) < DG_DIAG_TICK_MS) {
        return;
    }
    last_tick = now;

    if (tx_audio_conn != NULL) {
        swc_error_t err = SWC_ERR_NONE;
        swc_statistics_t *tx_stats = swc_connection_update_stats(tx_audio_conn, &err);

        if (tx_stats != NULL) {
            s_dg_cca_fail_lo16 = (uint16_t)tx_stats->cca_fail_count;
        }
    }
    if (rx_data_conn != NULL) {
        swc_error_t err = SWC_ERR_NONE;
        swc_statistics_t *bk_stats = swc_connection_update_stats(rx_data_conn, &err);

        if (bk_stats != NULL) {
            s_dg_rnsi = (uint16_t)bk_stats->rnsi_inst;
        }
    }
    if (main_channel_sac_pipeline != NULL) {
        sac_status_t st = SAC_OK;
        sac_statistics_t *q = sac_pipeline_update_stats(main_channel_sac_pipeline, &st);

        if (q != NULL) {
            s_dg_prod_of_lo16 = (uint16_t)q->producer_buffer_overflow_count;
            s_dg_cons_uf_lo16 = (uint16_t)q->consumer_buffer_underflow_count;
        }
    }
}

/** @brief Handle pairing button callback.
 */
static void pairing_button_callback(void)
{
    /* Boot auto-reconnect in progress: the state says PAIRED but the link is only
     * half-open and try_boot_reconnect() still owns the connection handles. Do NOT
     * unpair from here -- that would also wipe the discovery list and the flash
     * record. Just ask the reconnect to give up; main() then enters pairing mode,
     * which is what the press meant anyway. */
    if (s_boot_reconnect_active) {
        s_boot_reconnect_abort = true;
        return;
    }

    switch (device_pairing_state) {
    case DEVICE_PAIRED:
        /* A deliberate "forget this peer": the press means the user is removing the
         * device, so the record goes with it. Contrast at_start_pairing(). */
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
    at_cmd_core_notify_pairing_started();

    facade_notify_enter_pairing();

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
    pairing_diag_reset();
    pairing_event = pairing_coordinator_start(&app_pairing_cfg, &pairing_assigned_address, pairing_discovery_list,
                                              PAIRING_DISCOVERY_LIST_SIZE, &pairing_err);
    if (pairing_err != PAIRING_ERR_NONE) {
        facade_print_error_string("An error occured during the pairing process.");
        while (1);
    }

    /* Bench diagnostic: where the state machine stopped, on the LINK_WATCH sink. */
    {
        char diag[192];

        pairing_diag_format(pairing_event, diag, sizeof(diag));
        facade_stats_write(diag);
    }

    /* Handle the pairing events. */
    switch (pairing_event) {
    case PAIRING_EVENT_SUCCESS:
        /* Indicate that the pairing process was successful. */
        facade_notify_pairing_successful();

        app_init();
        device_pairing_state = DEVICE_PAIRED;

        /* Persist the assigned address so the next boot reconnects automatically
         * (boot auto-reconnect). Best-effort: a flash fault here only costs the
         * auto-reconnect on the next boot, not this session. */
        reconnect_store_save(&pairing_assigned_address);

        at_cmd_core_notify_pairing_result(true);
        break;
    case PAIRING_EVENT_TIMEOUT:
    case PAIRING_EVENT_INVALID_APP_CODE:
    case PAIRING_EVENT_ABORT:
    default:
        /* Indicate that the pairing process was unsuccessful. */
        facade_notify_not_paired();
        device_pairing_state = DEVICE_UNPAIRED;

        at_cmd_core_notify_pairing_result(false);
        break;
    }
}

/** @brief Attempt to reconnect to the persisted peer on boot.
 *
 *  If a valid pairing address was persisted to flash, rebuild the coordinator's
 *  discovery list from it and bring the wireless core up (same path as a fresh
 *  pairing success / at_start_connect), then wait up to RECONNECT_TIMEOUT_MS for
 *  the real SWC link to come up. On success the device stays paired and
 *  streaming. On timeout the wireless core is LEFT RUNNING (see below); the flash
 *  record is KEPT (the peer being off is not a reason to forget the pair).
 *
 *  @return BOOT_RECONNECT_OK   link re-established (paired, streaming);
 *          BOOT_RECONNECT_PAIR no usable record (never paired), or the user
 *                              aborted the attempt to pair (button / AT+UWB_PAIR)
 *                              -- caller enters pairing;
 *          BOOT_RECONNECT_IDLE a record existed but the node was not up in time --
 *                              the coordinator's core is left running so the node
 *                              can sync whenever it boots (do NOT teardown / re-pair).
 */
static boot_reconnect_result_t try_boot_reconnect(void)
{
    swc_error_t swc_err = SWC_ERR_NONE;
    uint32_t start;
    bool connected = false;

#if !BOOT_RECONNECT_ENABLE
    /* The stored record is ignored: every boot pairs. */
    return BOOT_RECONNECT_PAIR;
#endif

    /* Blank / corrupt / wrong-version flash -> no record -> never paired -> pair. */
    if (!reconnect_store_load(&pairing_assigned_address)) {
        return BOOT_RECONNECT_PAIR;
    }

    /* A valid record should never carry a zero node address, but guard defensively
     * -- treat it as no record and pair. */
    if (pairing_assigned_address.node_address == 0) {
        return BOOT_RECONNECT_PAIR;
    }

    /* Rebuild the coordinator's discovery list from the persisted addresses:
     * app_swc_core_init() reads the local (coordinator) and remote (node) node
     * addresses from it. These equal the assigned coordinator/node addresses. */
    pairing_discovery_list[PAIRING_DEVICE_ROLE_COORDINATOR].node_address =
        pairing_assigned_address.coordinator_address;
    pairing_discovery_list[PAIRING_DEVICE_ROLE_NODE].node_address =
        pairing_assigned_address.node_address;

    /* Fast-blink the status LED to show a silent reconnect is in progress. */
    facade_notify_reconnecting();

    /* Build the wireless core from the restored addresses and connect. */
    at_cmd_core_set_uwb_conn_status(AT_UWB_CONN_STATUS_CONNECTING);
    app_init();
    device_pairing_state = DEVICE_PAIRED;

    /* Poll the real SWC link status (the same tx_audio_conn indicator link_watch
     * uses on the coordinator) until the node is reachable or the timeout
     * elapses. Keep servicing buttons and AT commands meanwhile; those handlers
     * defer their teardown through s_boot_reconnect_abort. */
    s_boot_reconnect_abort = false;
    s_boot_reconnect_active = true;

    start = facade_get_tick_ms();
    while ((facade_get_tick_ms() - start) < RECONNECT_TIMEOUT_MS) {
        swc_err = SWC_ERR_NONE;
        if (swc_connection_get_connect_status(tx_audio_conn, &swc_err)) {
            connected = true;
            break;
        }
        facade_button_handling();
        at_cmd_core_process();

        if (s_boot_reconnect_abort) {
            break;
        }
        /* Belt-and-braces: every teardown path NULLs the connection handles, and
         * swc_connection_get_connect_status() would dereference that on the next
         * pass. Never poll a handle the app has already released. */
        if (tx_audio_conn == NULL) {
            break;
        }
    }

    s_boot_reconnect_active = false;

    if (connected) {
        facade_notify_pairing_successful();
        return BOOT_RECONNECT_OK;
    }

    /* The user aborted with the pairing button / AT+UWB_PAIR, or a deferred teardown
     * already released the core handles: dismantle whatever is left (also resets
     * device_pairing_state to UNPAIRED and stops the pipelines) and let the caller
     * enter pairing. The flash record is intentionally left intact. */
    if (s_boot_reconnect_abort || tx_audio_conn == NULL) {
        app_teardown();
        return BOOT_RECONNECT_PAIR;
    }

    /* Plain timeout with the core still up: the node just is not on yet. Unlike the
     * HS (battery -- it powers down and waits for an SoC-driven retry), the
     * coordinator is mains-powered and IS the timebase master, so LEAVE the wireless
     * core running. It keeps transmitting the schedule; the node syncs whenever it
     * boots and the main loop's AT status machine emits UWB_CONNECTED. Do NOT
     * teardown, do NOT re-pair. */
    return BOOT_RECONNECT_IDLE;
}

/** @brief Keep the restored link open a little longer after a boot-reconnect timeout.
 *
 *  Same contract as the polling loop in try_boot_reconnect(): the connection handles stay owned
 *  by this loop, button / AT pairing requests only raise s_boot_reconnect_abort, and the loop
 *  unwinds before anything is torn down.
 *
 *  @param[in] duration_ms  How long to wait for the node.
 *  @return true if the node came up (stay paired, nothing else to do); false on timeout, on a
 *          user abort or on a released handle -- in every false case the caller tears down and
 *          enters pairing, which is also what the abort meant.
 */
static bool boot_reconnect_idle_wait(uint32_t duration_ms)
{
    swc_error_t swc_err = SWC_ERR_NONE;
    uint32_t start = facade_get_tick_ms();
    bool connected = false;

    s_boot_reconnect_abort = false;
    s_boot_reconnect_active = true;

    while ((facade_get_tick_ms() - start) < duration_ms) {
        if (tx_audio_conn == NULL) {
            break;
        }
        swc_err = SWC_ERR_NONE;
        if (swc_connection_get_connect_status(tx_audio_conn, &swc_err)) {
            connected = true;
            break;
        }
        facade_button_handling();
        at_cmd_core_process();
        if (s_boot_reconnect_abort) {
            break;
        }
    }

    s_boot_reconnect_active = false;

    if (connected) {
        facade_notify_pairing_successful();
    }
    return connected;
}

/** @brief Start another pairing attempt once the coordinator has been UNPAIRED for a while.
 *
 *  Main-loop tick. Covers every way of ending up unpaired -- a pairing that timed out (including the
 *  one started after the boot-reconnect grace period), a never-paired boot, a button unpair. Pairing
 *  itself is blocking, so the timer simply restarts from the moment the loop sees UNPAIRED again.
 *  AT+UWB_DISCONNECT / SHUTDOWN enter Standby and never come back here, so they are not fought.
 */
static void auto_repair_tick(void)
{
    static bool armed;
    static uint32_t unpaired_since;

    if (device_pairing_state != DEVICE_UNPAIRED) {
        armed = false;
        return;
    }
    if (!armed) {
        armed = true;
        unpaired_since = facade_get_tick_ms();
        return;
    }
    if ((facade_get_tick_ms() - unpaired_since) < BOOT_RECONNECT_REPAIR_MS) {
        return;
    }
    armed = false;
    facade_stats_write("\r\nAUTO REPAIR: unpaired -> pairing again\r\n");
    enter_pairing_mode();
}

/** @brief Unpair the device. This will reset its discovery list.
 *
 *  @param[in] forget_peer  true to also erase the persisted pairing address, so the next
 *                          boot does not reconnect to the peer that was just dropped.
 *                          false to tear the link down but keep the record, which is what
 *                          re-pairing wants: see at_start_pairing().
 */
static void unpair_device(bool forget_peer)
{
    swc_error_t swc_err = SWC_ERR_NONE;
    sac_status_t sac_status = SAC_OK;

    device_pairing_state = DEVICE_UNPAIRED;

    /* Stop timers. */
    facade_audio_process_main_channel_timer_stop();
    facade_audio_process_back_channel_timer_stop();
    facade_data_timer_stop();

    /* Disconnect the Wireless Core. */
    swc_disconnect(&swc_err);
    ASSERT_SWC_STATUS(swc_err);

    tx_audio_conn = NULL;
    rx_audio_conn = NULL;
    tx_data_conn = NULL;
    rx_data_conn = NULL;

    /* Reset the pairing discovery list. */
    memset(pairing_discovery_list, 0, sizeof(pairing_discovery_list));

    if (forget_peer) {
        /* Erase the persisted pairing address so the next boot does not reconnect
         * to the device the user just removed (boot auto-reconnect). */
        reconnect_store_clear();
    }

    /* Stop the main channel audio pipeline. */
    sac_pipeline_stop(main_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Stop the back channel audio pipeline. */
    sac_pipeline_stop(back_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_stop(back_channel_accumulator_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    main_channel_sac_pipeline = NULL;
    back_channel_sac_pipeline = NULL;
    back_channel_accumulator_pipeline = NULL;

    facade_audio_deinit();

    if (forget_peer) {
        /* Tell the host the record is gone, not just the link -- the two call for opposite
         * handling. Reported from here so it tracks the erase itself: a teardown that keeps
         * the record must not claim the device was unpaired. */
        at_cmd_core_notify_unpaired();
    }

    /* Indicate that the device is unpaired. */
    facade_led_all_off();
    facade_notify_not_paired();
}

/** @brief Pairing process callback called during pairing.
 */
static void pairing_process_callback(void)
{
    /*
     * Note: The button press will only be detected when the pairing module executes the registered pairing process
     *       callback, which might take a variable amount of time.
     */
    facade_button_handling();
    at_cmd_core_process();
    pairing_diag_poll();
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
static void wireless_send_data(void *transmitted_data, uint8_t size, swc_error_t *swc_err)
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

    /* Send the payload through the Wireless Core. Do NOT assert: when the link is down the TX
     * queue fills up and this returns an error every 10 ms. Record and return; the queue drains
     * once the link is back. */
    swc_connection_send(tx_data_conn, buffer, size, swc_err);
    if (*swc_err != SWC_ERR_NONE) {
        s_last_send_err = *swc_err;
        s_send_err_count++;
    }
}

/** @brief Read data from a specific connection.
 *
 *  @param[out] received_data  Pointer to data buffer to write to.
 *  @param[in]  size           Size of the data buffer.
 *  @param[out] swc_err        Wireless Core error code.
 *
 *  @return Size of the data read.
 */
static uint16_t wireless_read_data(void *received_data, uint8_t size, swc_error_t *swc_err)
{
    uint8_t *payload = NULL;
    uint16_t payload_size = 0;

    /* Read received data. */
    payload_size = swc_connection_receive(rx_data_conn, &payload, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    if (payload_size > size) {
        return 0;
    }

    if (received_data != NULL) {
        memcpy(received_data, payload, payload_size);
    }

    /* Free the payload memory. */
    swc_connection_receive_complete(rx_data_conn, swc_err);
    ASSERT_SWC_STATUS(*swc_err);

    return payload_size;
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

    at_cmd_core_set_device_address(pairing_discovery_list[PAIRING_DEVICE_ROLE_COORDINATOR].node_address);
    /* Deliberately NOT set to CONNECTED here: swc_connect() only arms the link, it does
     * not mean the node answered. Declaring CONNECTED at this point overwrote the
     * CONNECTING state its callers had just set, so the AT_UWB_CONNECT_TIMEOUT_MS window
     * and +EVENT: UWB_CONNECT_FAIL could never fire and AT+UWB_CONN_STATUS? reported a
     * live link even when the node was absent. The status is now driven by the link poll
     * in at_cmd_core_process() via at_get_link_status(). */

    /* Initialize Audio Core. */
    app_audio_core_init();
    /* Initialize GPIOs and peripherals for audio operations. */
#if (I2S_MASTER_MODE)
    facade_audio_coord_init(true);
#else
    facade_audio_coord_init(false);
#endif

    /* Start audio pipelines. */
    sac_pipeline_start(main_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_start(back_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_start(back_channel_accumulator_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    /* Start timers used for audio processes. */
    facade_audio_process_main_channel_timer_start();
    facade_audio_process_back_channel_timer_start();

    /* Start data and statistics timer. */
    facade_data_timer_start();
}

/** @brief AT+UWB_PAIR -- re-pair: drop the current pairing (if any), then enter pairing.
 *
 *  Unlike pairing_button_callback(), which is a three-way toggle (press once to unpair,
 *  press again to pair), the AT command is a single action: the host asks for "re-pair"
 *  once and expects the module to end up discoverable. Falling through from
 *  unpair_device() to enter_pairing_mode() is what makes that one command enough.
 *
 *  Note the link being down does NOT clear device_pairing_state: a device whose peer went
 *  away still reads DEVICE_PAIRED, so this fall-through is the common case, not the rare
 *  one. Re-sending while already DEVICE_PAIRING stays a no-op, so a host that repeats the
 *  command cannot restart the pairing window.
 *
 *  The teardown passes forget_peer=false, so re-pairing is a replace rather than an
 *  erase-then-hope: the old record survives until enter_pairing_mode() overwrites it on
 *  success. Pairing needs BOTH ends inside the same window (UWB is the only channel
 *  between them, so with the link down neither can tell the other to re-pair), which makes
 *  a mistimed attempt the normal kind of failure, not an exotic one -- and erasing up front
 *  would turn every one of them into a permanently lost pairing. On PAIR_FAIL the module is
 *  simply back where it started, and AT+UWB_CONNECT resets it into boot auto-reconnect,
 *  which reloads the kept record. Same policy as try_boot_reconnect(): a peer that cannot
 *  be reached is not a reason to forget it.
 */
static void at_start_pairing(void)
{
    /* See pairing_button_callback(): during boot auto-reconnect the teardown is
     * deferred to the polling loop, which then falls through to pairing mode. */
    if (s_boot_reconnect_active) {
        s_boot_reconnect_abort = true;
        return;
    }
    if (device_pairing_state == DEVICE_PAIRING) {
        return;
    }
    if (device_pairing_state == DEVICE_PAIRED) {
        unpair_device(false); /* keep the record until the new pairing replaces it */
    }
    enter_pairing_mode();
}

/** @brief AT+UWB_CONNECT -- reconnect by resetting the MCU into boot auto-reconnect.
 *
 *  This used to re-run app_init() over the stack that at_start_disconnect() had just torn
 *  down. That crashed: swc_init()/sac_init() themselves are re-entrant (both reset their
 *  memory pool, and swc_disconnect() clears is_started), but the radio and SAI interrupts
 *  keep firing into handles being rebuilt, and the SAC pipelines cannot be restarted at
 *  all -- their lifecycle is start-once (a stopped consumer is never re-started because
 *  sac_pipeline_start() does not clear buffering_complete, and more state besides).
 *
 *  So reconnecting in place is not attempted. A reset boots into try_boot_reconnect(),
 *  which restores the link from the persisted pairing address -- the one reconnect path
 *  that is actually validated. The host sees:
 *      AT+UWB_CONNECT -> OK -> +EVENT: UWB_READY -> +EVENT: UWB_CONNECTED
 *  The OK is already on the wire when this runs: the AT core defers this callback until
 *  after the response is sent, and the expansion UART writes are blocking.
 */
static void at_start_connect(void)
{
    /* Already streaming -- nothing to reconnect, and a reset would drop a working link. */
    if (device_pairing_state == DEVICE_PAIRED) {
        return;
    }
    /* The boot-reconnect window is already bringing the link up; resetting would only
     * restart the attempt we are in the middle of. */
    if (s_boot_reconnect_active) {
        return;
    }

    facade_system_reset();
}

/** @brief Tear the wireless core and audio down in place, leaving the device UNPAIRED.
 *
 *  Only used by the boot auto-reconnect timeout, which must dismantle the half-open link
 *  before main() falls through to pairing. It is NOT what AT+UWB_DISCONNECT does: that
 *  powers the module down instead (see at_start_disconnect), precisely because this path
 *  is the unreliable one -- swc_disconnect() can report a timeout and the SAC pipelines
 *  cannot be restarted afterwards.
 */
static void app_teardown(void)
{
    swc_error_t swc_err = SWC_ERR_NONE;
    sac_status_t sac_status = SAC_OK;

    /* Called from inside the boot-reconnect polling loop: defer, so the handles
     * stay valid until the loop has unwound. It calls us again right after. */
    if (s_boot_reconnect_active) {
        s_boot_reconnect_abort = true;
        return;
    }
    if (device_pairing_state == DEVICE_UNPAIRED) {
        return;
    }
    device_pairing_state = DEVICE_UNPAIRED;

    facade_audio_process_main_channel_timer_stop();
    facade_audio_process_back_channel_timer_stop();
    facade_data_timer_stop();

    /* Deliberately NOT asserted. swc_disconnect() reports SWC_ERR_DISCONNECT_TIMEOUT when
     * the scheduler does not stop in time, which is exactly the state a user reaches for
     * disconnect in. Trapping there would wedge the device instead of tearing it down --
     * the same reason stall_auto_recover() tolerates this error. */
    swc_disconnect(&swc_err);

    tx_audio_conn = NULL;
    rx_audio_conn = NULL;
    tx_data_conn = NULL;
    rx_data_conn = NULL;

    sac_pipeline_stop(main_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_stop(back_channel_sac_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);
    sac_pipeline_stop(back_channel_accumulator_pipeline, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    main_channel_sac_pipeline = NULL;
    back_channel_sac_pipeline = NULL;
    back_channel_accumulator_pipeline = NULL;

    facade_audio_deinit();
    facade_led_all_off();
    at_cmd_core_set_uwb_conn_status(AT_UWB_CONN_STATUS_STANDBY);
}

/** @brief AT+UWB_DISCONNECT -- power the module down into Standby. Does not return.
 *
 *  No SDK teardown is attempted, deliberately. Stopping the wireless core and the audio
 *  pipelines in place is the unreliable path: swc_disconnect() can report a timeout (and
 *  asserting on it wedged the device), and a stopped SAC pipeline cannot be restarted at
 *  all. Powering the MCU off stops everything at once and makes all of that moot -- which
 *  also means there is nothing left that could quietly bring the link back up.
 *
 *  The module leaves Standby only through a reset, which runs main() from the top and so
 *  goes straight into boot auto-reconnect. On this hardware that is NRST (the SOC line or
 *  the reset button); AT+UWB_CONNECT reaches the same place via facade_system_reset().
 */
static void at_start_disconnect(void)
{
    at_cmd_core_notify_standby();

    facade_enter_standby(); /* does not return */
}

static void at_start_shutdown(void)
{
    at_start_disconnect();
}

static bool at_get_link_status(void)
{
    swc_error_t swc_err = SWC_ERR_NONE;

    /* device_pairing_state alone only says "the app believes it is paired" — it is set
     * unconditionally right after app_init(), so it reported a link that may never have
     * come up. Ask the Wireless Core instead. Non-asserting read, like link_watch(), so a
     * status poll during a drop cannot itself trap. */
    if (device_pairing_state != DEVICE_PAIRED || tx_audio_conn == NULL) {
        return false;
    }
    return swc_connection_get_connect_status(tx_audio_conn, &swc_err);
}

static int32_t at_get_link_margin(void)
{
    swc_error_t swc_err = SWC_ERR_NONE;
    swc_fallback_info_t info;

    if (device_pairing_state != DEVICE_PAIRED) {
        return 0;
    }
    info = swc_connection_get_fallback_info(rx_audio_conn, &swc_err);
    return (int32_t)info.link_margin;
}

static void at_set_vol(uint8_t vol)
{
    sac_status_t sac_status = SAC_OK;
    uint8_t steps;

    if (device_pairing_state != DEVICE_PAIRED) {
        return;
    }
    /* SAC_VOLUME_TICK = 0.1, so steps = vol/10 (rounded), max 10 steps = 100%. */
    steps = (vol + 5) / 10;
    sac_processing_ctrl(back_channel_volume_processing, back_channel_sac_pipeline,
                        SAC_VOLUME_MUTE, SAC_NO_ARG, &sac_status);
    for (uint8_t i = 0; i < steps; i++) {
        sac_processing_ctrl(back_channel_volume_processing, back_channel_sac_pipeline,
                            SAC_VOLUME_INCREASE, SAC_NO_ARG, &sac_status);
    }
}

/** @brief Emit one self-diagnosing trap line, then halt.
 *
 *  Prints "<tag> TRAP <file>:<line> code=<n>" naming the assert that tripped (captured
 *  by the ASSERT_SWC/SAC_STATUS wrappers at the top of this file), so a repro is
 *  diagnosable from the log alone. The line goes to both sinks because the DG's debug
 *  channel is board-dependent: facade_stats_write() is the ST-Link VCP / UART4 path used
 *  by LINK_WATCH on U535, facade_print_error_string() is the USB CDC path elsewhere (and
 *  lights the RGB red). Re-emitted on a slow loop rather than printed once, because the
 *  operator usually attaches the terminal only after noticing the box has wedged.
 *  The delay is a nop spin on purpose — SysTick may already be dead in a trap context.
 */
static void fatal_trap(const char *tag, int code)
{
    char buffer[ERROR_MESSAGE_BUFFER_SIZE];
    const char *file = (s_assert_file != NULL) ? (const char *)s_assert_file : "?";
    const char *base = file;

    /* Strip the directory so the log line stays short and readable. */
    for (const char *p = file; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') {
            base = p + 1;
        }
    }

    snprintf(buffer, sizeof(buffer), "\r\n%s TRAP %s:%lu code=%d\r\n",
             tag, base, (unsigned long)s_assert_line, code);

    facade_print_error_string(buffer);

    while (1) {
        facade_stats_write(buffer);
        for (volatile uint32_t i = 0; i < 8000000u; i++) {
            __asm volatile("nop");
        }
    }
}

void sac_error_handler(sac_status_t sac_status)
{
    fatal_trap("SAC", (int)sac_status);
}

void swc_error_handler(swc_error_t swc_status)
{
    fatal_trap("SWC", (int)swc_status);
}

/** @brief Return the accumulator size according to the current fallback mode.
 *
 *  @param[in] pipeline  Pipeline instance.
 *  @return  Accumulator size.
 */
static uint32_t get_accumulator_size(sac_pipeline_t *pipeline)
{
    uint32_t acc_size = 0;
    sac_status_t sac_status = SAC_OK;
    uint8_t curr_fbk_index = 0;

    curr_fbk_index = sac_fallback_get_current_mode(&main_channel_fallback_instance, &sac_status);
    ASSERT_SAC_STATUS(sac_status);

    acc_size = (pipeline->producer->cfg.audio_payload_size * main_channel_acc_mul[curr_fbk_index]) /
               main_channel_acc_div[curr_fbk_index];

    return acc_size;
}

/** @brief Iterate through fallback states.
 */
static void change_fallback_state(void)
{
    fallback_state = (fallback_state + 1) % FALLBACK_STATE_COUNT;

    sac_fallback_set_manual_mode(&main_channel_fallback_instance, (fallback_state > FALLBACK_AUTO), NULL);

    if (fallback_state > FALLBACK_AUTO) {
        sac_fallback_set_current_mode(&main_channel_fallback_instance, (fallback_state - 1), NULL);
    }
}
