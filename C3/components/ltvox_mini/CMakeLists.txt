idf_component_register(
  SRCS "src/ltvox_mini.c" "src/assets.S" "src/core/normalize.cpp"
       "src/core/tts.c" "src/core/frontend.c" "src/core/ltg2p.c"
       "src/core/s64_flash.c" "src/core/neural.c" "src/core/vocoder.c"
  INCLUDE_DIRS "include" PRIV_INCLUDE_DIRS "src/core"
  PRIV_REQUIRES heap esp_timer freertos esp_rom
  REQUIRED_IDF_TARGETS esp32c3)
target_compile_definitions(${COMPONENT_LIB} PRIVATE S64_WIDTH=24
    LT_CN6 LT_CN7 LT_PHRASE_MODEL LT_CN51 LT_CONTEXT_FOLLOWUP)
target_compile_options(${COMPONENT_LIB} PRIVATE -fwrapv -fno-strict-aliasing)
set(assets "${CMAKE_CURRENT_LIST_DIR}/models")
set(speakers "${assets}/fast")
set_source_files_properties(src/assets.S PROPERTIES
    COMPILE_OPTIONS "-Wa,-I${assets}"
    OBJECT_DEPENDS "${assets}/voice.s64;${speakers}/01.lva;${speakers}/02.lva;${speakers}/03.lva")
option(LT_MINI_FAST "Enable ESP32-C3 RV32IMC kernels" ON)
if(LT_MINI_FAST)
    target_sources(${COMPONENT_LIB} PRIVATE src/c3_kernels.S)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LT_MINI_FAST)
    set_source_files_properties(src/core/neural.c src/core/vocoder.c PROPERTIES COMPILE_OPTIONS "-O3")
endif()
option(LT_MINI_HOT "Keep frequently used band weights and the current speaker in internal SRAM" ON)
option(LT_MINI_DIRECT_PHASE "Read the phase filter directly from flash to save 40960 B SRAM" OFF)
if(LT_MINI_HOT AND LT_MINI_FAST)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LT_MINI_HOT)
endif()
if(LT_MINI_DIRECT_PHASE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LT_MINI_DIRECT_PHASE)
endif()
option(LTVOX_MINI_RESIDUAL03 "Enable the trained residual for voice 03" ON)
if(LTVOX_MINI_RESIDUAL03)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LTVOX_MINI_RESIDUAL03=1)
endif()
