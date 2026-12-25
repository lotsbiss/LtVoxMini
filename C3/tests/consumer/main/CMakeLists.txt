idf_component_register(SRCS "consumer.c" PRIV_REQUIRES ltvox_mini esp_timer esp_rom heap
    EMBED_TXTFILES "../../../examples/dialogue.txt" "../../../examples/weather.txt")
