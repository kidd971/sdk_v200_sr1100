cmake_minimum_required(VERSION 3.31)
message(STATUS "Configuring the IDP Master CMakeLists.txt")

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Default to RELEASE_MODE ON so that public release can work without this flag. SPARK devs should use `RELEASE_MODE OFF` flag to run from source.
option(RELEASE_MODE "Use prebuilt SWC/SR_PHY libraries when available" ON)

if (TRANSCEIVER STREQUAL "SR1100")
    add_compile_definitions(SR1100=1)
    add_compile_definitions(SR1000=0)
else()
    add_compile_definitions(SR1000=1)
    add_compile_definitions(SR1100=0)
endif()

if (NOT BUILD_TESTS)
    if(NOT DEFINED RPC_ENABLED)
        set(RPC_ENABLED false)
    endif()

    include(toolchain/gcc-arm-compiler.cmake)

    # Supply the compiler with system-wide processor definitions for the count of radios associated with a given CMAKE configuration.
    if (MULTI_TRANSCEIVER STREQUAL "DUAL_TRANSCEIVER")
        message(STATUS "SWC_RADIO_COUNT = 2")
        add_compile_definitions(SWC_RADIO_COUNT=2)
    else()
        message(STATUS "SWC_RADIO_COUNT = 1")
        add_compile_definitions(SWC_RADIO_COUNT=1)
    endif()

    # Physical transceiver bound to the single-radio slot (1 or 2). Default 1.
    # Only meaningful for a single-radio build; ignored when SWC_RADIO_COUNT == 2.
    # Set to 2 to run single-radio firmware electrically on radio 2 (board bring-up /
    # isolating a radio-2-line x supply interaction). Requires RADIO_INTERFACE_QSPI=OFF.
    if (NOT DEFINED SWC_SINGLE_RADIO_ID)
        set(SWC_SINGLE_RADIO_ID 1)
    endif()
    message("SWC_SINGLE_RADIO_ID = ${SWC_SINGLE_RADIO_ID}")
    add_compile_definitions(SWC_SINGLE_RADIO_ID=${SWC_SINGLE_RADIO_ID})

    # Force the app into a fixed certification mode at boot, without the USER_2 button
    # (for ST-Link-only cert benches). When defined, facade_*_get_certification_mode()
    # returns this enum value directly, bypassing the button selection:
    #   1=96k24  2=48k24  3=48k16  4=ADPCM  5=DATA  (0=NONE i.e. normal, never forced).
    # Leave undefined for normal/shipping builds -> button selection is unchanged.
    if (DEFINED CERTIF_FORCE_MODE)
        message("CERTIF_FORCE_MODE = ${CERTIF_FORCE_MODE}")
        add_compile_definitions(CERTIF_FORCE_MODE=${CERTIF_FORCE_MODE})
    endif()

    if (RTOS_ENABLED STREQUAL "ON")
        add_compile_definitions(RTOS_ENABLED=1)
    else()
        add_compile_definitions(RTOS_ENABLED=0)
    endif()

    if (USB_AUDIO_ENABLED)
        add_compile_definitions(USB_AUDIO_ENABLED=1)
    else()
        add_compile_definitions(USB_AUDIO_ENABLED=0)
    endif()

    # Board name as a string, for anything that identifies itself to a human -- boot banners,
    # log prefixes. QUASAR_U535 exists but is a PUBLIC define on the hardware target, and the
    # chain from there to the application targets is broken by a PRIVATE link somewhere, so an
    # application asking #if defined(QUASAR_U535) silently gets the wrong answer. That is worse
    # than having nothing: a banner naming the wrong board is read as proof of what was
    # flashed, and the u5a5-coordinator / u535-node pairing is a normal bench setup.
    if (MCU_VARIANT STREQUAL U535)
        add_compile_definitions(BOARD_NAME="u535")
    else()
        add_compile_definitions(BOARD_NAME="u5a5")
    endif()

    # Which radio(s) this binary drives, for the boot banner. A board can be built three ways
    # -- radio 1 only, radio 2 only, or both -- and the three are indistinguishable once
    # flashed. That matters when they are being compared against each other to find out which
    # RF chain is healthy: flashing the wrong one does not fail, it quietly answers a different
    # question than the one being asked.
    if (MULTI_TRANSCEIVER STREQUAL "DUAL_TRANSCEIVER")
        if (MULTI_RADIO_FORCE)
            add_compile_definitions(RADIO_TAG="dual-f${MULTI_RADIO_FORCE}")
        else()
            add_compile_definitions(RADIO_TAG="dual")
        endif()
    else()
        add_compile_definitions(RADIO_TAG="r${SWC_SINGLE_RADIO_ID}")
    endif()

    if (DEFINED I2S_MASTER_MODE)
        add_compile_definitions(I2S_MASTER_MODE=${I2S_MASTER_MODE})
    endif()

    if (DEFINED I2S_FMT_DEFAULT)
        add_compile_definitions(I2S_FMT_DEFAULT=${I2S_FMT_DEFAULT})
    endif()

    # Board pin/behavior overrides (orthogonal, self-documenting).
    if (DEFINED LED_USER1_PD7)
        add_compile_definitions(LED_USER1_PD7=1)
    endif()

    if (DEFINED LED_RGB_BLUE_PA1)
        add_compile_definitions(LED_RGB_BLUE_PA1=1)
    endif()

    if (DEFINED BYPASS_BOARD_REV_CHECK)
        add_compile_definitions(BYPASS_BOARD_REV_CHECK=1)
    endif()

    if (DEFINED SINE_DEBUG_CAPTURE)
        add_compile_definitions(SINE_DEBUG_CAPTURE=1)
    endif()

    # I2S slave without MCLK output (0) for a host that drives MCLK itself; default 1 keeps the
    # slave-plus-MCLK the u5a5 codec and the existing presets rely on. Ignored when I2S_MASTER_MODE=1.
    if (DEFINED SAI_SLAVE_MCLK_OUT)
        add_compile_definitions(SAI_SLAVE_MCLK_OUT=${SAI_SLAVE_MCLK_OUT})
    endif()

    if (DEFINED NO_CODEC)
        add_compile_definitions(NO_CODEC=1)
    endif()

    # HS clock drift compensation by resampling instead of PLL2 trim. The node defaults it from
    # NO_CODEC + I2S slave; this forces it either way (e.g. a u5a5 with I2S muxed to a host).
    if (DEFINED HS_CDC_RESAMPLE)
        add_compile_definitions(HS_CDC_RESAMPLE=${HS_CDC_RESAMPLE})
    endif()
    if (DEFINED HS_CDC_MAX_DRIFT_PPM)
        add_compile_definitions(HS_CDC_MAX_DRIFT_PPM=${HS_CDC_MAX_DRIFT_PPM})
    endif()

    # Send the console to the USB CDC port instead of the expansion UART. Not a default in
    # either direction: the backend picks one per board -- ON for u5a5, OFF for u535 -- and
    # this overrides that choice. Asking for it on the u535 is refused there, not honoured.
    #
    # For boards where the expansion pads are not reachable and the ST-Link VCP is not
    # populated -- u5a5 in particular, where the console otherwise has nowhere to go and the
    # board can only be judged by ear and by LED.
    #
    # The USB device stack is already up on every baremetal build: common_backend.c calls
    # tinyusb_baremetal_setup() with no USB_AUDIO_ENABLED guard, which is how the
    # puretone_headset line already prints on u5a5. So this routes output rather than
    # bringing anything new up.
    #
    # Only the unidirectional app implements it. A build that asks for it elsewhere is
    # refused rather than quietly ignored -- a binary that accepted the flag and printed
    # nowhere would look exactly like a board that never started.
    if (DEFINED CONSOLE_ON_CDC)
        if (NOT APP STREQUAL "Puretone-Unidirectional")
            message(FATAL_ERROR "CONSOLE_ON_CDC is only implemented for APP=Puretone-Unidirectional (got '${APP}')")
        endif()
        message("CONSOLE_ON_CDC = ${CONSOLE_ON_CDC}")
        add_compile_definitions(CONSOLE_ON_CDC=${CONSOLE_ON_CDC})
    endif()

    # Silence the u535 console (statistics, banner, fatal-error trace). AT is untouched.
    # Refused anywhere else: on a u5a5 the console is USB CDC, a binary that accepted the flag
    # and still printed would look like the flag worked on the wrong board.
    if (DEFINED CONSOLE_SILENT)
        if (NOT APP STREQUAL "Puretone-Unidirectional")
            message(FATAL_ERROR "CONSOLE_SILENT is only implemented for APP=Puretone-Unidirectional (got '${APP}')")
        endif()
        if (NOT "${MCU_VARIANT}" STREQUAL "U535")
            message(FATAL_ERROR "CONSOLE_SILENT is only implemented for the u535 (MCU_VARIANT='${MCU_VARIANT}')")
        endif()
        message("CONSOLE_SILENT = ${CONSOLE_SILENT}")
        add_compile_definitions(CONSOLE_SILENT=${CONSOLE_SILENT})
    endif()

    # Opt-in automatic re-pairing: after a boot reconnect that times out, and whenever the device
    # has sat unpaired, wait this many ms and enter pairing (puretone_unidirectional_{coord,node}.c).
    # Unset or 0 is the shipping wait-forever behaviour. Both ends must be built the same way --
    # see the macro's comment in the coordinator. Refused for other apps: the headset line in this
    # tree does not implement it, and a flag that is accepted and does nothing reads as a failed test.
    if (DEFINED BOOT_RECONNECT_REPAIR_MS)
        if (NOT APP STREQUAL "Puretone-Unidirectional")
            message(FATAL_ERROR "BOOT_RECONNECT_REPAIR_MS is only implemented for APP=Puretone-Unidirectional (got '${APP}')")
        endif()
        message("BOOT_RECONNECT_REPAIR_MS = ${BOOT_RECONNECT_REPAIR_MS}")
        add_compile_definitions(BOOT_RECONNECT_REPAIR_MS=${BOOT_RECONNECT_REPAIR_MS})
    endif()

    # How long after a pairing attempt ends without a peer the next one starts, ms; 0 = never, the
    # box then waits for a button or AT+LE_UWB_PAIR (puretone_unidirectional_{coord,node}.c).
    # Unset is 2000. Unlike the knob above this retries pairing only -- a boot reconnect that times
    # out still waits for the stored peer. Refused for other apps for the same reason.
    if (DEFINED PAIR_RETRY_MS)
        if (NOT APP STREQUAL "Puretone-Unidirectional")
            message(FATAL_ERROR "PAIR_RETRY_MS is only implemented for APP=Puretone-Unidirectional (got '${APP}')")
        endif()
        message("PAIR_RETRY_MS = ${PAIR_RETRY_MS}")
        add_compile_definitions(PAIR_RETRY_MS=${PAIR_RETRY_MS})
    endif()

    # 0 skips the boot reconnect entirely: every boot pairs, the stored record is not read
    # (puretone_unidirectional_{coord,node}.c). Both ends must be built the same way. Refused for
    # other apps for the same reason as the knob above.
    if (DEFINED BOOT_RECONNECT_ENABLE)
        if (NOT APP STREQUAL "Puretone-Unidirectional")
            message(FATAL_ERROR "BOOT_RECONNECT_ENABLE is only implemented for APP=Puretone-Unidirectional (got '${APP}')")
        endif()
        message("BOOT_RECONNECT_ENABLE = ${BOOT_RECONNECT_ENABLE}")
        add_compile_definitions(BOOT_RECONNECT_ENABLE=${BOOT_RECONNECT_ENABLE})
    endif()

    # How long a boot reconnect waits for the stored peer, ms (puretone_unidirectional_{coord,node}.c,
    # default 3000). Both ends must be built with the same value, or one gives up first. Refused
    # for other apps: the headset line has its own constant and would ignore this.
    if (DEFINED RECONNECT_TIMEOUT_MS)
        if (NOT APP STREQUAL "Puretone-Unidirectional")
            message(FATAL_ERROR "RECONNECT_TIMEOUT_MS is only implemented for APP=Puretone-Unidirectional (got '${APP}')")
        endif()
        message("RECONNECT_TIMEOUT_MS = ${RECONNECT_TIMEOUT_MS}")
        add_compile_definitions(RECONNECT_TIMEOUT_MS=${RECONNECT_TIMEOUT_MS})
    endif()

    # How much longer the restored link is kept open after RECONNECT_TIMEOUT_MS before pairing, ms.
    # Unset or 0 pairs the moment the reconnect times out. Both ends
    # the same. Refused for other apps for the same reason as the knobs above.
    if (DEFINED BOOT_RECONNECT_GRACE_MS)
        if (NOT APP STREQUAL "Puretone-Unidirectional")
            message(FATAL_ERROR "BOOT_RECONNECT_GRACE_MS is only implemented for APP=Puretone-Unidirectional (got '${APP}')")
        endif()
        message("BOOT_RECONNECT_GRACE_MS = ${BOOT_RECONNECT_GRACE_MS}")
        add_compile_definitions(BOOT_RECONNECT_GRACE_MS=${BOOT_RECONNECT_GRACE_MS})
    endif()

    # 1 hands link start-up to the host: boot stops after LE_UWB_READY and the module waits for
    # AT+LE_UWB_CONNECT or AT+LE_UWB_PAIR (puretone_unidirectional_{coord,node}.c). Unset or 0 is
    # the shipping reconnect-then-pair. Refused together with the BOOT_RECONNECT_* knobs: those
    # tune the automatic start-up this turns off, so the pair would be a setting that is accepted
    # and ignored.
    if (DEFINED HOST_LINK_CONTROL)
        if (NOT APP STREQUAL "Puretone-Unidirectional")
            message(FATAL_ERROR "HOST_LINK_CONTROL is only implemented for APP=Puretone-Unidirectional (got '${APP}')")
        endif()
        if (HOST_LINK_CONTROL AND (DEFINED BOOT_RECONNECT_ENABLE OR DEFINED BOOT_RECONNECT_REPAIR_MS OR DEFINED PAIR_RETRY_MS OR
            DEFINED BOOT_RECONNECT_GRACE_MS OR DEFINED RECONNECT_TIMEOUT_MS))
            message(FATAL_ERROR "HOST_LINK_CONTROL=1 turns the automatic boot reconnect off; do not combine it with BOOT_RECONNECT_ENABLE / BOOT_RECONNECT_REPAIR_MS / PAIR_RETRY_MS / BOOT_RECONNECT_GRACE_MS / RECONNECT_TIMEOUT_MS")
        endif()
        message("HOST_LINK_CONTROL = ${HOST_LINK_CONTROL}")
        add_compile_definitions(HOST_LINK_CONTROL=${HOST_LINK_CONTROL})
    endif()

    # Radio-tuning knobs whose headers guard them with #ifndef, so that a comparison arm is a
    # -D on the configure line instead of an edit that has to be remembered and undone. Both
    # take their value through rather than being turned into a flag: NODE_ISI_MITIG is an
    # enumerator, and the CCA count is a number.
    if (DEFINED NODE_ISI_MITIG)
        add_compile_definitions(NODE_ISI_MITIG=${NODE_ISI_MITIG})
    endif()

    if (DEFINED MAIN_CHANNEL_SWC_CCA_AUDIO_TRY_COUNT)
        add_compile_definitions(MAIN_CHANNEL_SWC_CCA_AUDIO_TRY_COUNT=${MAIN_CHANNEL_SWC_CCA_AUDIO_TRY_COUNT})
    endif()

    if (DEFINED MULTI_RADIO_FORCE)
        add_compile_definitions(MULTI_RADIO_FORCE=${MULTI_RADIO_FORCE})
    endif()

    # Both of these have #ifndef defaults in headers, so the shipped value works whether or
    # not they are forwarded -- which is exactly why the omission was invisible. Only the -D
    # override was broken, and both are documented as the way to answer a specific question:
    # ALLOW_96K=1 to retest the 96 kHz drop, PULSE_WIDTH_MAX=0 to back out the level-4 width
    # if near-field regresses. An escape hatch that silently does nothing is worse than none.
    if (DEFINED MAIN_CHANNEL_ALLOW_96K)
        add_compile_definitions(MAIN_CHANNEL_ALLOW_96K=${MAIN_CHANNEL_ALLOW_96K})
    endif()

    if (DEFINED TX_PULSE_WIDTH_MAX)
        add_compile_definitions(TX_PULSE_WIDTH_MAX=${TX_PULSE_WIDTH_MAX})
    endif()

    if (DEFINED FALLBACK_PIN_AT_BOTTOM)
        add_compile_definitions(FALLBACK_PIN_AT_BOTTOM=${FALLBACK_PIN_AT_BOTTOM})
    endif()

    # Disables the ladder outright and holds one rung, so a latency figure can be attributed to
    # a mode. A measurement instrument -- see the note in sac_cfg.h before shipping anything
    # built with it.
    if (DEFINED FALLBACK_FORCE_MODE)
        message("FALLBACK_FORCE_MODE = ${FALLBACK_FORCE_MODE}")
        add_compile_definitions(FALLBACK_FORCE_MODE=${FALLBACK_FORCE_MODE})
    endif()

    # Release suffix stamped into every version the firmware reports -- the boot banner,
    # AT+VER, AT+FW_VERSION and +MODULE_INFO all come from it. fw_version.h has documented
    # this as overridable per build since it was written, but nothing ever forwarded it, so
    # the -D was accepted and silently ignored: the same omission recorded above for
    # MAIN_CHANNEL_ALLOW_96K, and invisible for the same reason -- the header's #ifndef
    # default keeps producing a correct-looking build.
    #
    # Pass it WITHOUT the quotes; they are added here so the value reaches the compiler as a
    # C string literal. -DFW_VERSION_RELEASE=_rc3 gives "v2.4.1_rc3". The suffix is always
    # "_rcN" -- see fw_version.h for why there is no bare-release or patch spelling.
    if (DEFINED FW_VERSION_RELEASE)
        message("FW_VERSION_RELEASE = ${FW_VERSION_RELEASE}")
        add_compile_definitions(FW_VERSION_RELEASE="${FW_VERSION_RELEASE}")
    endif()

    if (DEFINED HEARTBEAT_DOT)
        message("HEARTBEAT_DOT = ${HEARTBEAT_DOT}")
        add_compile_definitions(HEARTBEAT_DOT=${HEARTBEAT_DOT})
    endif()

    # 1 has the headset report why it last reset and its uptime, and the DG print it once per
    # link-up (puretone_unidirectional_{coord,node}.c). Lab arm; both ends, and not together with
    # HEARTBEAT_DOT -- the sources refuse that pair. Refused for other apps: none of them reads it.
    if (DEFINED RESET_CAUSE_REPORT)
        if (NOT APP STREQUAL "Puretone-Unidirectional")
            message(FATAL_ERROR "RESET_CAUSE_REPORT is only implemented for APP=Puretone-Unidirectional (got '${APP}')")
        endif()
        message("RESET_CAUSE_REPORT = ${RESET_CAUSE_REPORT}")
        add_compile_definitions(RESET_CAUSE_REPORT=${RESET_CAUSE_REPORT})
    endif()
    if (DEFINED STATS_VERBOSE)
        add_compile_definitions(STATS_VERBOSE=${STATS_VERBOSE})
    endif()

    if (DEFINED FBK4_TX_POWER_REF)
        add_compile_definitions(FBK4_TX_POWER_REF=${FBK4_TX_POWER_REF})
    endif()

    # Level-4 audio power and the node's audio ACK, one (width, gain) pair; both or neither.
    if (DEFINED FB4_PWR_WIDTH OR DEFINED FB4_PWR_GAIN)
        if (NOT (DEFINED FB4_PWR_WIDTH AND DEFINED FB4_PWR_GAIN))
            message(FATAL_ERROR "FB4_PWR_WIDTH and FB4_PWR_GAIN come as a pair: define both or neither.")
        endif()
        message("FB4_PWR_WIDTH = ${FB4_PWR_WIDTH}, FB4_PWR_GAIN = ${FB4_PWR_GAIN}")
        add_compile_definitions(FB4_PWR_WIDTH=${FB4_PWR_WIDTH} FB4_PWR_GAIN=${FB4_PWR_GAIN})
    endif()

    if (DEFINED RADIO_USE_SAVED_CALIB)
        add_compile_definitions(RADIO_USE_SAVED_CALIB=${RADIO_USE_SAVED_CALIB})
    endif()

    if (DEFINED ACK_TX_POWER_MAX)
        add_compile_definitions(ACK_TX_POWER_MAX=${ACK_TX_POWER_MAX})
    endif()

    # Coordinator only: data connection built first, at the top priority. Experiment arm.
    if (DEFINED DG_DATA_FIRST)
        message("DG_DATA_FIRST = ${DG_DATA_FIRST}")
        add_compile_definitions(DG_DATA_FIRST=${DG_DATA_FIRST})
    endif()

    # Length of every timeslot in the schedule, both roles -- both ends must be flashed together.
    if (DEFINED SWC_TIMESLOT_US)
        message("SWC_TIMESLOT_US = ${SWC_TIMESLOT_US}")
        add_compile_definitions(SWC_TIMESLOT_US=${SWC_TIMESLOT_US})
    endif()

    # Pulses per symbol, every connection, both roles -- both ends must be flashed together.
    if (DEFINED SR1100_PULSE_COUNT)
        message("SR1100_PULSE_COUNT = ${SR1100_PULSE_COUNT}")
        add_compile_definitions(SR1100_PULSE_COUNT=${SR1100_PULSE_COUNT})
    endif()

    # Every TX power table on both roles at width 7 / gain 0 -- the whole-link ceiling arm. Does
    # not set the pulse count; pass SR1100_PULSE_COUNT beside it. Both ends, lab only.
    if (DEFINED TX_POWER_ALL_MAX)
        message("TX_POWER_ALL_MAX = ${TX_POWER_ALL_MAX}")
        add_compile_definitions(TX_POWER_ALL_MAX=${TX_POWER_ALL_MAX})
    endif()

    # Profiler sweep: timeslot length, top payload, and how many doublings reach it from 2 bytes.
    # DUT and helper must be built with the same three -- the helper follows the same sweep and a
    # pair out of step never finishes a payload size. Refused elsewhere: no other app reads them.
    if (DEFINED PROFILER_TIMESLOT_US OR DEFINED PROFILER_MAX_PAYLOAD OR DEFINED PROFILER_PAYLOAD_SIZE_COUNT)
        if (NOT APP STREQUAL "Profiler")
            message(FATAL_ERROR "PROFILER_* knobs are only read by APP=Profiler (got '${APP}')")
        endif()
    endif()
    foreach (PROFILER_KNOB PROFILER_TIMESLOT_US PROFILER_MAX_PAYLOAD PROFILER_PAYLOAD_SIZE_COUNT)
        if (DEFINED ${PROFILER_KNOB})
            message("${PROFILER_KNOB} = ${${PROFILER_KNOB}}")
            add_compile_definitions(${PROFILER_KNOB}=${${PROFILER_KNOB}})
        endif()
    endforeach()

    if (DEFINED SINE_INJECT_DG)
        add_compile_definitions(SINE_INJECT_DG=1)
    endif()

    if (DEFINED SINE_INJECT_HS)
        add_compile_definitions(SINE_INJECT_HS=1)
    endif()

    if (U535_PWR_LDO)
        add_compile_definitions(U535_PWR_LDO=1)
    endif()

    # Scope marker on the expansion debug IO (PA4 -- u5a5 J802 pin 2, and the only debug IO the
    # u535 still defines). Pulses high once per audio frame so the FW's frame timing can be
    # overlaid with the radio module's own SYNC_TXEN pin (SR1120 pin 5, module test point TP1).
    # Bench instrumentation only: leave it out of release builds.
    if (DEFINED DEBUG_IO_TXEN)
        add_compile_definitions(DEBUG_IO_TXEN=${DEBUG_IO_TXEN})
    endif()

    project(IDP CXX C ASM)
    add_subdirectory(library)
    add_subdirectory(third-party)
    add_subdirectory(bsp)
    add_subdirectory(driver)
    add_subdirectory(core)
    if(IS_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/middleware")
        add_subdirectory(middleware)
    endif()
    if(IS_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/module")
        add_subdirectory(module)
    endif()
    add_subdirectory(app)
    if(IS_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/dev_tool")
        add_subdirectory(dev_tool)
    endif()
    add_subdirectory(backend)
    if(${MCU_DRIVER} STREQUAL STMG4XX)
        include(toolchain/gcc-arm-flags-stm32g4.cmake)
    elseif(${MCU_DRIVER} STREQUAL STMU5XX)
        include(toolchain/gcc-arm-flags-stm32u5.cmake)
    endif()
else ()
    add_compile_definitions(SWC_RADIO_COUNT=1)
    project(unit_tests)
    include(toolchain/gcc-x86-compiler.cmake)
    enable_testing()
    set(RTOS_ENABLED false)
    add_subdirectory(tests)
    if(IS_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/module")
        add_subdirectory(module/spark_pairing)
    endif()
    add_subdirectory(backend)
    add_subdirectory(dev_tool/sdk_validator_helper)
endif()
