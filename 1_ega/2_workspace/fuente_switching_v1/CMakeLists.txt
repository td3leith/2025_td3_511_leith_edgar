# Generated Cmake Pico project file

cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Initialise pico_sdk from installed location
# (note this can come from environment, CMake cache etc)

# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.1.1)
set(toolchainVersion 14_2_Rel1)
set(picotoolVersion 2.1.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
set(PICO_BOARD pico CACHE STRING "Board type")

# Pull in Raspberry Pi Pico SDK (must be before project)
include(pico_sdk_import.cmake)

project(fuente_switching_v1 C CXX ASM)

# Initialise the Raspberry Pi Pico SDK
pico_sdk_init()

# Define tu EJECUTABLE PRINCIPAL
add_executable(fuente_switching_v1
    fuente_switching_v1.c
    src/lcd.c
)

# Configuración para el EJECUTABLE PRINCIPAL
pico_set_program_name(fuente_switching_v1 "fuente_switching_v1")
pico_set_program_version(fuente_switching_v1 "0.1")

# Habilitar salida sobre UART y USB
pico_enable_stdio_uart(fuente_switching_v1 1)
pico_enable_stdio_usb(fuente_switching_v1 1)

# Enlaza las LIBRERIAS DEL SDK necesarias al ejecutable
target_link_libraries(fuente_switching_v1
    pico_stdlib
    hardware_i2c
    hardware_adc
    hardware_pwm
)

# Añade las rutas de inclusión para el EJECUTABLE PRINCIPAL
target_include_directories(fuente_switching_v1 PUBLIC
    ${PICO_SDK_PATH}/src/common/pico_base_headers/include
    ${PICO_SDK_PATH}/src/common/pico_stdlib_headers/include
    ${PICO_SDK_PATH}/src/rp2_common/hardware_lib/include
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# Genera los archivos de salida .uf2
pico_add_extra_outputs(fuente_switching_v1)