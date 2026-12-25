idf_component_register(
    SRCS "src/ltvox_mini.c"
         "src/assets.S"
         "src/normalize.cpp"
         "src/core/tts.c"
         "src/core/frontend.c"
         "src/core/ltg2p.c"
         "src/core/s64_flash.c"
         "src/core/neural.c"
         "src/core/vocoder.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "src/core"
    PRIV_REQUIRES esp_timer heap freertos esp_psram
    REQUIRED_IDF_TARGETS esp32s3
)
target_compile_definitions(${COMPONENT_LIB} PRIVATE S64_WIDTH=24 LT_CN51 LT_CONTEXT_FOLLOWUP)
# Keep floating-point evaluation in time_block() consistent with the host renderer.
target_compile_options(${COMPONENT_LIB} PRIVATE -fwrapv -fno-strict-aliasing -ffp-contract=off)

# Optional prosody correction for the third voice.
option(LTVOX_MINI_RESIDUAL03 "Enable the trained residual for voice 03" ON)
if(LTVOX_MINI_RESIDUAL03)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC LTVOX_MINI_RESIDUAL03=1)
endif()
option(LTVOX_MINI_S3_OPT "Enable Xtensa S3 vector and fixed-point kernels" ON)
option(LTVOX_MINI_INTERNAL_BAND_CACHE "Keep band weights in internal RAM when using PSRAM" OFF)
if(LTVOX_MINI_S3_OPT)
    if(LTVOX_MINI_INTERNAL_BAND_CACHE)
        target_compile_definitions(${COMPONENT_LIB} PRIVATE LTVOX_MINI_INTERNAL_BAND_CACHE=1)
    endif()
    target_sources(${COMPONENT_LIB} PRIVATE "src/s3_kernels.S")
    set(LTVOX_MINI_BATCH_FRAMES 8 CACHE STRING "Max frames per S3 band pass (1-8)")
    if(NOT LTVOX_MINI_BATCH_FRAMES MATCHES "^[1-8]$")
        message(FATAL_ERROR "LTVOX_MINI_BATCH_FRAMES must be an integer from 1 to 8")
    endif()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LTVOX_MINI_S3_OPT=1
        LTVOX_MINI_BATCH_FRAMES=${LTVOX_MINI_BATCH_FRAMES})
    set_source_files_properties(src/core/neural.c src/core/vocoder.c
                                PROPERTIES COMPILE_OPTIONS "-O3")
endif()

set(assets "${CMAKE_CURRENT_LIST_DIR}/models")
set(voice_dir "${assets}/fast")
set_source_files_properties(src/assets.S PROPERTIES
    COMPILE_OPTIONS "-Wa,-I${CMAKE_CURRENT_LIST_DIR}/models"
    OBJECT_DEPENDS "${assets}/voice.s64;${voice_dir}/01.lva;${voice_dir}/02.lva;${voice_dir}/03.lva")

# Optional precomputed tables for the Xtensa kernels.
option(LTVOX_MINI_FLASH_LOOKUP "Store decoded band scales and paired IFFT rotations in flash" ON)
if(LTVOX_MINI_S3_OPT AND LTVOX_MINI_FLASH_LOOKUP)
    idf_build_get_property(lt_py PYTHON)
    set(lt_tables "${CMAKE_CURRENT_LIST_DIR}/fast_tables.py")
    set(lt_sine "${CMAKE_CURRENT_LIST_DIR}/src/core/twiddle.inc")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${lt_tables}" "${lt_sine}" "${assets}/voice.s64")
    execute_process(COMMAND "${lt_py}" "${lt_tables}" "${assets}/voice.s64" "${lt_sine}" "${CMAKE_CURRENT_BINARY_DIR}"
                    RESULT_VARIABLE lt_generated)
    if(NOT lt_generated EQUAL 0)
        message(FATAL_ERROR "LtVoxMini table generation failed")
    endif()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LTVOX_MINI_FLASH_LOOKUP=1)
    target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
endif()

option(LTVOX_MINI_MIDPOINT "Refine interpolated acoustic frames with the trained model" ON)
if(LTVOX_MINI_MIDPOINT)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC LTVOX_MINI_MIDPOINT=1)
endif()
