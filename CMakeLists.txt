cmake_minimum_required(VERSION 3.31)
message("Configuring the IDP Master CMakeLists.txt")

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if (NOT BUILD_TESTS)
    if(NOT DEFINED RPC_ENABLED)
        set(RPC_ENABLED false)
    endif()

    include(toolchain/gcc-arm-compiler.cmake)

    # Supply the compiler with system-wide processor definitions for the count of radios associated with a given CMAKE configuration.
    if (MULTI_TRANSCEIVER STREQUAL "DUAL_TRANSCEIVER")
        message("SWC_RADIO_COUNT = 2")
        add_compile_definitions(SWC_RADIO_COUNT=2)
    else()
        message("SWC_RADIO_COUNT = 1")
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

    # What the SR1100 drives on its SYNC_TXEN pin (pin 5), through the MAINDEBUG field of
    # register 0x2D. Undefined keeps the default of 4 (TX status only on SYNC, RX status on S_IN),
    # which is what an external PA TX enable wants. The SDK's old default was 5.
    #   0 = chip reset value, no debug output on SYNC (idle level is undocumented)
    #   4 = TX status on SYNC, RX status on S_IN
    #   5 = RX and TX status both on SYNC
    # The register is not in the public datasheet.
    if (DEFINED WPS_DEFAULT_RADIO_MAIN_DEBUG)
        message("WPS_DEFAULT_RADIO_MAIN_DEBUG = ${WPS_DEFAULT_RADIO_MAIN_DEBUG}")
        add_compile_definitions(WPS_DEFAULT_RADIO_MAIN_DEBUG=${WPS_DEFAULT_RADIO_MAIN_DEBUG})
    endif()

    # CCA energy threshold written to CCATHRES before every frame (swc_api.c #ifndef default 80;
    # the chip reads "higher = more sensitive"). swc_connection_init() turns CCA on for every
    # connection, pairing included (LOW_PERFORMANCE = 1 try, ABORT_TX), so this is the only knob
    # that reaches the pairing frames. 0xFF is WPS_DISABLE_CCA_THRESHOLD: the PHY then writes
    # CCATHRES 0 and no frame is ever aborted. PA bench use: with an LNA ahead of the receiver the
    # CCA window sees the floor through +13 dB; -DWPS_DEFAULT_CCA_THRESHOLD=0xFF is the arm that
    # says whether "RX_EN floating = silence" is CCA aborting every TX or the FEM not being keyed.
    if (DEFINED WPS_DEFAULT_CCA_THRESHOLD)
        message("WPS_DEFAULT_CCA_THRESHOLD = ${WPS_DEFAULT_CCA_THRESHOLD}")
        add_compile_definitions(WPS_DEFAULT_CCA_THRESHOLD=${WPS_DEFAULT_CCA_THRESHOLD})
    endif()

    # Coordinator grace period after a boot-reconnect timeout before it enters pairing by itself
    # (puretone_dongle.c). 3000 on the u535 DG unless given explicitly; everywhere else the header's 0
    # keeps the wait-forever behaviour. Decided here because the app TU sees no board macro.
    if (NOT DEFINED BOOT_RECONNECT_REPAIR_MS AND "${MCU_VARIANT}" STREQUAL "U535")
        set(BOOT_RECONNECT_REPAIR_MS 3000)
    endif()
    # 0 = never reconnect to the stored peer: every boot goes straight to pairing, and the headset
    # retries a pairing that timed out (the dongle's retry is BOOT_RECONNECT_REPAIR_MS). Flash both sides.
    if (DEFINED BOOT_RECONNECT_ENABLE)
        message("BOOT_RECONNECT_ENABLE = ${BOOT_RECONNECT_ENABLE}")
        add_compile_definitions(BOOT_RECONNECT_ENABLE=${BOOT_RECONNECT_ENABLE})
    endif()
    if (DEFINED BOOT_RECONNECT_REPAIR_MS)
        message("BOOT_RECONNECT_REPAIR_MS = ${BOOT_RECONNECT_REPAIR_MS}")
        add_compile_definitions(BOOT_RECONNECT_REPAIR_MS=${BOOT_RECONNECT_REPAIR_MS})
    endif()

    # Package tag stamped into the boot banner (AT_CMD_CORE_BUILD_ID). The header's #ifndef default
    # ("rc07") still produces a good-looking build, so an un-forwarded -D would be accepted and
    # silently dropped -- forward it here or the banner lies about which package a board runs.
    if (DEFINED AT_CMD_CORE_RELEASE_TAG)
        message("AT_CMD_CORE_RELEASE_TAG = ${AT_CMD_CORE_RELEASE_TAG}")
        add_compile_definitions(AT_CMD_CORE_RELEASE_TAG="${AT_CMD_CORE_RELEASE_TAG}")
    endif()

    # PA bench: fixed SR1100 TX power for audio and ACK frames (puretone headset only).
    # TX_PA_LEVEL picks a row of (pulse count, pulse width, pulse gain); measured at 7.5 GHz.
    # Undefined keeps the per-band tables in swc_cfg_coord.h / swc_cfg_node.h.
    if (DEFINED TX_PA_LEVEL)
        set(_pa_default "1;6;1")   # -2.8 dBm
        set(_pa_dec1    "1;3;1")   # -5.4 dBm
        set(_pa_dec2    "1;1;2")   # -8.0 dBm
        set(_pa_dec3    "1;1;7")   # -11.5 dBm
        set(_pa_inc1    "2;6;1")   #  1.8 dBm
        set(_pa_inc2    "2;7;0")   #  3.6 dBm
        set(_pa_inc3    "3;7;0")   #  5.1 dBm
        if (NOT DEFINED _pa_${TX_PA_LEVEL})
            message(FATAL_ERROR "TX_PA_LEVEL must be one of default dec1 dec2 dec3 inc1 inc2 inc3, got '${TX_PA_LEVEL}'")
        endif()
        list(GET _pa_${TX_PA_LEVEL} 0 _pa_count)
        list(GET _pa_${TX_PA_LEVEL} 1 _pa_width)
        list(GET _pa_${TX_PA_LEVEL} 2 _pa_gain)
        message("TX_PA_LEVEL = ${TX_PA_LEVEL} (count ${_pa_count}, width ${_pa_width}, gain ${_pa_gain})")
        add_compile_definitions(TX_PA_PULSE_COUNT=${_pa_count} TX_PA_PULSE_WIDTH=${_pa_width} TX_PA_PULSE_GAIN=${_pa_gain})
        # A PA power comparison also boots on one audio fallback rung with automatic fallback off,
        # so a range difference is down to power, not to the rung. TX_PA_FB_MODE picks it (default 3).
        if (NOT DEFINED TX_PA_FB_MODE)
            set(TX_PA_FB_MODE 3)
        endif()
        set(FBK_LOCK_MODE ${TX_PA_FB_MODE})
    endif()

    # TX power ladder for the DG audio frames only, ~2 dB per step (-3..3); ACK/data/node tables and
    # the pulse count stay stock, so one HS image serves every step. See swc_cfg_pa_step.h.
    if (DEFINED TX_PA_STEP)
        if (DEFINED TX_PA_LEVEL)
            message(FATAL_ERROR "TX_PA_STEP and TX_PA_LEVEL are exclusive")
        endif()
        add_compile_definitions(TX_PA_STEP=${TX_PA_STEP})
        message("TX_PA_STEP = ${TX_PA_STEP}")
    endif()

    # Node-side mirror: everything the HS transmits (audio uplink, ACK, data, data-ACK) by ~2 dB per step
    # (-3..3), pulse count 1, DG untouched. See swc_cfg_pa_step_node.h.
    if (DEFINED TX_PA_STEP_NODE)
        if (DEFINED TX_PA_LEVEL)
            message(FATAL_ERROR "TX_PA_STEP_NODE and TX_PA_LEVEL are exclusive")
        endif()
        add_compile_definitions(TX_PA_STEP_NODE=${TX_PA_STEP_NODE})
        message("TX_PA_STEP_NODE = ${TX_PA_STEP_NODE}")
    endif()

    # Boot pinned on one main-channel fallback rung (0..3) with automatic fallback off, and nothing
    # else changed -- stock power tables, stock CCA. Flash both sides. The HS->DG back channel only
    # has 0 (16-bit) and 1 (ADPCM), so it takes 1 for mode 3 and 0 otherwise. Used to test what a
    # rung does on its own, e.g. whether ISI 2 is clean on the 24 kHz rung when it cannot fit mode 0.
    if (DEFINED FBK_LOCK_MODE)
        if (FBK_LOCK_MODE EQUAL 3)
            set(_fb_lock_back 1)
        else()
            set(_fb_lock_back 0)
        endif()
        message("FBK_LOCK_MODE = ${FBK_LOCK_MODE} (back channel ${_fb_lock_back})")
        add_compile_definitions(TX_PA_LOCK_FB_MODE=${FBK_LOCK_MODE} TX_PA_LOCK_FB_BACK_MODE=${_fb_lock_back})
    endif()

    if (TRANSCEIVER STREQUAL "SR1100")
        add_compile_definitions(SR1100=1)
        add_compile_definitions(SR1000=0)
    else()
        add_compile_definitions(SR1000=1)
        add_compile_definitions(SR1100=0)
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

    if (DEFINED NO_CODEC)
        add_compile_definitions(NO_CODEC=1)
    endif()

    if (DEFINED SINE_INJECT_DG)
        add_compile_definitions(SINE_INJECT_DG=1)
    endif()

    if (DEFINED SINE_INJECT_HS)
        add_compile_definitions(SINE_INJECT_HS=1)
    endif()

    # Bottom rung of the audio fallback ladder: 1 = 24 kHz (1:4 SRC), 0 = 48 kHz (1:2 SRC).
    # Takes a value rather than being a presence flag, so both arms of the A/B are explicit.
    # ISI mitigation level of the audio link (swc_cfg.h, default SWC_ISI_MITIG_2). Air format: both
    # sides must match. Takes the SWC enumerator name, e.g. -DNODE_ISI_MITIG=SWC_ISI_MITIG_0.
    if (DEFINED NODE_ISI_MITIG)
        message("NODE_ISI_MITIG = ${NODE_ISI_MITIG}")
        add_compile_definitions(NODE_ISI_MITIG=${NODE_ISI_MITIG})
    endif()

    # Accumulator ratio of the bottom rung as mul/10 (default 46 = 4.6x in sac_cfg.h). Sets how often a mode 3
    # packet leaves: 46 -> every 1.92 ms (522 pkt/s), 20 -> every 0.83 ms (1200 pkt/s). Flash both sides:
    # the HS interpolator rejects a sample count that does not match. Must keep 40*mul/10 divisible by 4.
    if (DEFINED FBK3_ACC_MUL)
        message("FBK3_ACC_MUL = ${FBK3_ACC_MUL} (/10)")
        add_compile_definitions(MAIN_CHANNEL_FBK_3_ACC_MUL=${FBK3_ACC_MUL})
    endif()

    # Bottom rung queue depth in ms (default 40 in sac_cfg.h, the v241 value; 15 was the v231 value). Flash both sides.
    if (DEFINED MAIN_QUEUE_CAP_MS)
    message("MAIN_QUEUE_CAP_MS = ${MAIN_QUEUE_CAP_MS}")
    add_compile_definitions(MAIN_QUEUE_CAP_MS=${MAIN_QUEUE_CAP_MS})
endif()
    # Seconds of good link margin before the ladder climbs off fb3 / fb2 (stock 2 / 4). DG only.
    foreach (_fbk_wait FBK3_UP_WAIT_SEC FBK2_UP_WAIT_SEC)
        if (DEFINED ${_fbk_wait})
            message("${_fbk_wait} = ${${_fbk_wait}}")
            add_compile_definitions(${_fbk_wait}=${${_fbk_wait}})
        endif()
    endforeach()
if (DEFINED FBK1_LATENCY_MS)
        message("FBK1_LATENCY_MS = ${FBK1_LATENCY_MS}")
        add_compile_definitions(FBK1_LATENCY_MS=${FBK1_LATENCY_MS})
    endif()
    if (DEFINED FBK3_LATENCY_MS)
        message("FBK3_LATENCY_MS = ${FBK3_LATENCY_MS}")
        add_compile_definitions(FBK3_LATENCY_MS=${FBK3_LATENCY_MS})
    endif()

    if (DEFINED SWC_CCA_ENABLED)
    message("SWC_CCA_ENABLED = ${SWC_CCA_ENABLED}")
    add_compile_definitions(SWC_CCA_ENABLED=${SWC_CCA_ENABLED})
endif()
if (DEFINED CRASH_DUMP_COMPACT)
    message("CRASH_DUMP_COMPACT = ${CRASH_DUMP_COMPACT}")
    add_compile_definitions(CRASH_DUMP_COMPACT=${CRASH_DUMP_COMPACT})
endif()
if (DEFINED LINK_WATCH)
    message("LINK_WATCH = ${LINK_WATCH}")
    add_compile_definitions(LINK_WATCH=${LINK_WATCH})
endif()
if (DEFINED FBK3_RUNG_24K)
        add_compile_definitions(FBK3_RUNG_24K=${FBK3_RUNG_24K})
    endif()

    if (U535_PWR_LDO)
        add_compile_definitions(U535_PWR_LDO=1)
    endif()

    project(IDP CXX C ASM)
    add_subdirectory(library)
    add_subdirectory(third-party)
    add_subdirectory(bsp)
    add_subdirectory(core)
    add_subdirectory(driver)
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
    add_subdirectory(backend)
endif()
