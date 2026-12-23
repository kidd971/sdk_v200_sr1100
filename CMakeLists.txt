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
    if (DEFINED FBK_LOCK_MODE)
        if (FBK_LOCK_MODE EQUAL 3)
            set(_fb_lock_back 1)
        else()
            set(_fb_lock_back 0)
        endif()
        message("FBK_LOCK_MODE = ${FBK_LOCK_MODE} (back channel ${_fb_lock_back})")
        add_compile_definitions(TX_PA_LOCK_FB_MODE=${FBK_LOCK_MODE} TX_PA_LOCK_FB_BACK_MODE=${_fb_lock_back})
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
