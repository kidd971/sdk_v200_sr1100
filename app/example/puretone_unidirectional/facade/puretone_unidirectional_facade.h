/** @file  puretone_unidirectional_facade.h
 *  @brief Facades for low-level platform-specific features required by the puretone unidirectional example.
 *
 *  @note This header defines the interfaces for various hardware features used by the puretone unidirectional example.
 *
 *  These facades abstract the underlying platform-specific implementations of features like SPI communication, IRQ
 *  handling, timer functions, and context switching mechanisms. The actual implementations are selected at compile time
 *  based on the target platform, allowing for flexibility and portability across different hardware. The facade is
 *  designed to be a compile-time dependency only, with no support for runtime polymorphism. This ensures tight
 *  integration with the build system and minimal overhead.
 *
 *  @copyright Copyright (C) 2026 SPARK Microsystems International Inc. All rights reserved.
 *  @license   This source code is proprietary and subject to the SPARK Microsystems
 *             Software EULA found in this package in file EULA.txt.
 *  @author    SPARK FW Team.
 */
#ifndef PURETONE_UNIDIRECTIONAL_FACADE_H_
#define PURETONE_UNIDIRECTIONAL_FACADE_H_

/* INCLUDES *******************************************************************/
#include <stdbool.h>
#include <stdint.h>
#include "common_facade.h"

#ifdef __cplusplus
extern "C" {
#endif

/* TYPES **********************************************************************/
/** @brief Certification modes.
 */
typedef enum facade_certification_mode {
    /*! No certification mode. */
    FACADE_CERTIF_NONE,
    /*! Audio certification mode at 96kHz 24-bit. */
    FACADE_CERTIF_AUDIO_96k_24_BIT,
    /*! Audio certification mode at 48kHz 24-bit. */
    FACADE_CERTIF_AUDIO_48k_24_BIT,
    /*! Audio certification mode at 48kHz 16-bit. */
    FACADE_CERTIF_AUDIO_48k_16_BIT,
    /*! Audio certification mode at 48kHz ADPCM. */
    FACADE_CERTIF_AUDIO_48k_ADPCM,
    /*! Data certification mode. */
    FACADE_CERTIF_DATA,
} facade_certification_mode_t;

/** @brief Function callbacks for button presses.
 */
typedef struct facade_button_callbacks {
    /*! Function callback to pair/unpair the device. */
    void (*pairing_callback)(void);
    /*! Function callback to switch the I2S between the on-board codec and the external header.
     *  Button 2. Up to v2.4.1 this slot cycled the coordinator through forced fallback rungs;
     *  that left the button in v2.4.2 -- FALLBACK_FORCE_MODE pins a rung for a bench run. */
    void (*i2s_mux_callback)(void);
    /*! Function callback to increase the playback volume. */
    void (*volume_up_callback)(void);
    /*! Function callback to decrease the playback volume. */
    void (*volume_down_callback)(void);
} facade_button_callbacks_t;

/* PUBLIC FUNCTIONS ***********************************************************/
/** @brief Initialize the Coordinator's audio peripherals.
 *
 *  @note Configure the serial audio interface to Mono or Stereo.
 */
void facade_audio_coord_init(void);

/** @brief Initialize the Node's audio peripherals.
 *
 *  @note Configure the serial audio interface to Mono or Stereo.
 */
void facade_audio_node_init(void);

/** @brief Deinitialize the audio peripherals.
 */
void facade_audio_deinit(void);

/** @brief Set the serial audio interface transfer complete callbacks.
 *
 *  @note Set NULL in place of unused callback.
 *
 *  @param[in] tx_callback  Audio i2s tx complete callback.
 *  @param[in] rx_callback  Audio i2s rx complete callback.
 */
void facade_set_audio_complete_callback(void (*tx_callback)(void), void (*rx_callback)(void));

/** @brief Set button function callbacks.
 *
 *  @param[in] button_callbacks  Button function callback structure.
 */
void facade_set_button_callbacks(facade_button_callbacks_t button_callbacks);

/** @brief Poll for button presses and execute function callback.
 */
void facade_button_handling(void);

/** @brief Read button state to define if certification mode for the Coordinator is required.
 *
 *  @return The certification mode to be applied.
 */
facade_certification_mode_t facade_get_coord_certification_mode(void);

/** @brief Read button state to define if certification mode for the Node is required.
 *
 *  @return The certification mode to be applied.
 */
facade_certification_mode_t facade_get_node_certification_mode(void);

/** @brief Toggle the certification-mode heartbeat LED once.
 *
 *  Non-blocking, unlike the button-selection blink: the caller supplies the cadence from the
 *  certification while-loop, so a board that has no button and no console on the bench (a
 *  CERTIF_FORCE_MODE build) still shows that it is running. Toggles the RGB: green for the
 *  coordinator, blue for the node, so the two can be told apart. On u535 only blue can be
 *  driven, so both are blue there.
 *
 *  @param[in] coordinator  true from the coordinator's loop, false from the node's.
 */
void facade_certification_led_toggle(bool coordinator);

/** @brief Notify user of the wireless Audio TX connection status.
 *
 *  @note This function is intended only for the Coordinator, which is responsible for sending audio packets.
 */
void facade_tx_audio_conn_status(void);

/** @brief Notify user of the wireless Data TX connection status.
 */
void facade_tx_data_conn_status(void);

/** @brief Notify user of the wireless Audio RX connection status.
 *
 *  @note This function is intended only for the Node, which is responsible for receiving audio packets.
 */
void facade_rx_audio_conn_status(void);

/** @brief Notify user of the wireless Data RX connection status.
 */
void facade_rx_data_conn_status(void);

/** @brief Notify user of the fallback status.
 *
 *  @param[in] on  Fallback status indicator.
 */
void facade_fallback_status(bool on);

/** @brief Show whether the link is up, for someone looking at the device.
 *
 *  Driven by at_cmd_core's link edge, so it follows the same debounced state as
 *  +EVENT: LE_UWB_CONNECTED / LE_UWB_DISCONNECTED. Called from main-loop context.
 *
 *  @param[in] connected  true on the connected edge, false on the disconnected one.
 */
void facade_link_status(bool connected);

/** @brief Why this MCU last came out of reset, as the hardware recorded it.
 *
 *  One bit per cause, bit 0 upward: option-byte load, NRST pin, brown-out, software, independent
 *  watchdog, window watchdog, low power. The pin bit accompanies every other cause; only the pin
 *  bit by itself means NRST was pulled from outside. 0 means the board does not record it.
 *  Fixed for the life of the boot. See RESET_CAUSE_REPORT in puretone_unidirectional_coord.c.
 *
 *  @return The cause bits, or 0.
 */
uint8_t facade_get_reset_cause(void);

/** @brief Kinds of fatal stop facade_fault_reset() can leave a record of. 0 is "none". */
#define FACADE_FAULT_NONE      0
#define FACADE_FAULT_SWC       1 /* swc_error_handler(): code is the swc_error_t */
#define FACADE_FAULT_SAC       2 /* sac_error_handler(): code is the sac_status_t */
#define FACADE_FAULT_PAIRING   3 /* pairing module error: code is the pairing_error_t */
#define FACADE_FAULT_HARDFAULT 4 /* code: bit0 MemManage, bit1 BusFault, bit2 UsageFault, bit3 forced */

/** @brief Leave a record of a fatal stop where the next boot can find it, then reset the MCU.
 *
 *  For the places that used to end in while (1). A stopped MCU and an unpowered one look the same
 *  from outside; one that restarts and says why does not. Does not return. On a board without
 *  somewhere to keep the record it halts as before.
 *
 *  @param[in] kind  One of FACADE_FAULT_*.
 *  @param[in] code  The error code that goes with it.
 *  @param[in] pc    Where it happened -- for a handler, the address it was called from.
 */
void facade_fault_reset(uint8_t kind, int32_t code, uint32_t pc);

/** @brief The record the previous boot left through facade_fault_reset(), if any.
 *
 *  Read once at boot and then fixed, so every call returns the same answer; the stored record is
 *  cleared on that first read so that it describes one boot only.
 *
 *  @param[out] kind  FACADE_FAULT_NONE if the previous boot did not end in a recorded fault.
 *  @param[out] code  Its error code.
 *  @param[out] pc    Its location.
 */
void facade_fault_last(uint8_t *kind, int32_t *code, uint32_t *pc);

/** @brief Start the independent watchdog, about 4 s. It cannot be stopped again.
 *
 *  For the stops that go through no error handler at all. Not to be combined with anything that
 *  parks the MCU on purpose (AT+LE_UWB_SHUTDOWN): the watchdog keeps counting there.
 */
void facade_watchdog_start(void);

/** @brief Reload the watchdog. Harmless when it was never started. */
void facade_watchdog_feed(void);

/** @brief Initialize the audio process timer.
 *
 *  @param[in] callback  Callback function to execute on timer event.
 */
void facade_audio_process_timer_init(void (*callback)(void));

/** @brief Start the audio process timer.
 */
void facade_audio_process_timer_start(void);

/** @brief Generate an event for the audio process timer.
 */
void facade_audio_process_timer_trigger(void);

/** @brief Stop the audio process timer.
 */
void facade_audio_process_timer_stop(void);

/** @brief Initialize and set the data timer period which include statistics and data transmitted to the other device.
 *
 *  @param[in] period_ms  Timer period in ms.
 */
void facade_data_timer_init(uint32_t period_ms);

/** @brief Set the data timer callback.
 *
 *  @param[in] callback  Callback when timer expires.
 */
void facade_data_timer_set_callback(void (*callback)(void));

/** @brief Start the data timer.
 */
void facade_data_timer_start(void);

/** @brief Stop the data timer.
 */
void facade_data_timer_stop(void);

/** @brief Notify user of payload present in frame.
 */
void facade_payload_received_status(void);

/** @brief Notify user of no payload present in frame.
 */
void facade_empty_payload_received_status(void);

/** @brief Read the state of the button that will set the other device's LED state.
 *
 *  @return Returns true if the button is pressed, false otherwise.
 */
bool facade_read_button_state(void);

#if USB_AUDIO_ENABLED
/** @brief Configure the coordinator's USB audio.
 */
void facade_configure_coord_usb_audio(void);

/** @brief Configure the node's USB audio.
 */
void facade_configure_node_usb_audio(void);

/** @brief Get the current number of samples in the Node's USB audio TX fifo.
 *
 *  @return Number of samples in the USB audio TX fifo.
 */
uint32_t facade_get_node_usb_audio_tx_fifo_sample_count(void);

/** @brief Get the remaining number of bytes in the IN endpoint fifo.
 *
 *  @return The remaining number of bytes in the IN endpoint fifo.
 */
uint32_t facade_app_audio_usb_get_epin_fifo_remaining(void);

/** @brief Set the target fifo size for the input endpoint.
 *
 *  @param[in] target_fifo_size  Target fifo size in bytes.
 */
void facade_app_audio_usb_set_epin_target_fifo_size(uint16_t target_fifo_size);
#endif

/* **** Diagnostics ****
 *
 * All four report state the BSP keeps regardless of whether anyone reads it, and all four return
 * false on boards that do not keep it, leaving the outputs untouched -- so a caller can ignore the
 * return and print zeros, or use it to omit the line entirely.
 */

/** @brief Read the per-radio IRQ and DMA counters.
 *
 *  One radio's counters freezing while the other keeps moving is the dual-radio wedge signature,
 *  and it cannot be seen in the packet statistics: the connection simply goes quiet either way.
 *
 *  @param[out] r1_irq  Radio 1 interrupt count.
 *  @param[out] r2_irq  Radio 2 interrupt count.
 *  @param[out] r1_dma  Radio 1 DMA transfer count.
 *  @param[out] r2_dma  Radio 2 DMA transfer count.
 *  @retval true   Counters available on this board.
 *  @retval false  Board keeps no per-radio counters; outputs untouched.
 */
bool facade_get_radio_hw_counters(uint32_t *r1_irq, uint32_t *r2_irq, uint32_t *r1_dma, uint32_t *r2_dma);

/** @brief Read the scheduler liveness signals.
 *
 *  Compare across two reads: mrt frozen means the wireless core's scheduler stopped; mrt moving
 *  while the radio counters are frozen means the scheduler is alive but the radios are not being
 *  serviced. The two cases have different causes and different fixes.
 *
 *  @param[out] mrt   Multi-radio (TIM4) scheduler tick count.
 *  @param[out] frt   Free-running millisecond tick. Same counter facade_get_tick_ms() returns.
 *  @param[out] irq1  Radio 1 IRQ pin level.
 *  @param[out] irq2  Radio 2 IRQ pin level.
 *  @retval true   Signals available on this board.
 *  @retval false  Board exposes none; outputs untouched.
 */
bool facade_get_sched_liveness(uint32_t *mrt, uint32_t *frt, bool *irq1, bool *irq2);

/** @brief Read the raw multi-radio scheduler timer registers, to pin down WHY mrt froze.
 *
 *  cen=0 means the timer was stopped; cen=1 with arr=0 means the period was programmed to zero
 *  and the timer stalled; cen=1 with a sane arr and a counter that advances means the timer is
 *  not the problem. A single-radio board never starts this timer, so all-zero is normal there.
 *
 *  @param[out] cr1   Control register 1.
 *  @param[out] arr   Auto-reload register.
 *  @param[out] cnt   Counter register.
 *  @param[out] dier  DMA/interrupt enable register.
 *  @retval true   Timer readable on this board.
 *  @retval false  No such timer here; outputs untouched.
 */
bool facade_get_multi_radio_timer_regs(uint32_t *cr1, uint32_t *arr, uint32_t *cnt, uint32_t *dier);

/** @brief Read the last captured HardFault register snapshot.
 *
 *  All-zero means no HardFault has been taken, which is the normal case. A non-zero cfsr says the
 *  board faulted rather than hanging in a while(1) somewhere -- the two look identical from the
 *  outside and are worth separating before looking for a cause. Cross-reference pc and lr against
 *  the .elf.
 *
 *  @param[out] cfsr  Configurable Fault Status Register at the time of the fault.
 *  @param[out] hfsr  HardFault Status Register.
 *  @param[out] pc    Program counter of the faulting instruction.
 *  @param[out] lr    Link register at the fault.
 *  @retval true   Snapshot available on this board.
 *  @retval false  Board captures none; outputs untouched.
 */
bool facade_get_hardfault_snapshot(uint32_t *cfsr, uint32_t *hfsr, uint32_t *pc, uint32_t *lr);

/** @brief Set the I2S MUX selection.
 *
 *  Drives the board's MUX_SEL line, which decides whether the SAI reaches the on-board codec or
 *  the external codec header. Only u5a5 brings that line out; on u535 the pin is not connected
 *  and the BSP call underneath is a documented no-op, so this is safe to wire on both.
 *
 *  @param[in] use_ext  true = external codec port, false = on-board codec.
 */
void facade_set_i2s_mux(bool use_ext);

/** @brief Show which I2S the device is on, for someone looking at the board.
 *
 *  Two LEDs, exactly one lit, so "on the on-board codec" is never confused with "not powered":
 *    - on-board codec: the LED beside the jack this role actually uses -- LINE IN on the
 *      coordinator, HP JACK on the node;
 *    - external header: the USB LED, the one audio-source LED left over. Nothing else drives
 *      any of the three in this app.
 *  They are not among the LEDs facade_led_all_off() clears, so the indication survives pairing
 *  and unpairing, which is right: the selection does too. Only a board with a mux shows it --
 *  on u535 the I2S always goes to the header and there is nothing to tell apart.
 *
 *  @param[in] use_ext      true = external header, false = on-board codec.
 *  @param[in] coordinator  true from the coordinator, false from the node.
 */
void facade_i2s_mux_status(bool use_ext, bool coordinator);

/** @brief Initialize the TX-activity debug IO used to correlate FW timing with the radio.
 *
 *  Drives QUASAR_DEBUG_IO_1 (PA4), the only debug IO wired on both u5a5 and u535. On the u5a5
 *  EVK it lands on expansion header J802 pin 2; on u535 it is the single expansion debug pin.
 *
 *  @note This does NOT go through quasar_debug_init(): that call also claims the ST-Link UART,
 *        which these apps deliberately leave free (quasar_config.debug_enabled is false in
 *        common_backend.c). Only the GPIO is brought up here.
 */
void facade_debug_txen_io_init(void);

/** @brief Drive the TX-activity debug IO high.
 */
void facade_debug_txen_io_set(void);

/** @brief Drive the TX-activity debug IO low.
 */
void facade_debug_txen_io_clear(void);

#ifdef __cplusplus
}
#endif

#endif /* PURETONE_UNIDIRECTIONAL_FACADE_H_ */
