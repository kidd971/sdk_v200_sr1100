target_link_libraries(bsp_validator_backend PRIVATE hardware)
target_sources(bsp_validator_backend PRIVATE bsp_validator_backend.c)

# Bench variants, both off by default.
#   VALIDATOR_LOOP    repeat the whole suite forever, 1 s between passes
#   VALIDATOR_LOG_CDC log over the USB CDC instead of the AT command UART
option(VALIDATOR_LOOP "BSP validator: repeat the tests every 1 s" OFF)
option(VALIDATOR_LOG_CDC "BSP validator: log over USB CDC instead of the AT UART" OFF)
if (VALIDATOR_LOOP)
    target_compile_definitions(bsp_validator_backend PUBLIC VALIDATOR_LOOP=1)
endif()
if (VALIDATOR_LOG_CDC)
    target_compile_definitions(bsp_validator_backend PUBLIC VALIDATOR_LOG_CDC=1)
    target_link_libraries(bsp_validator_backend PRIVATE module_tinyusb_baremetal middleware_tinyusb)
endif()
