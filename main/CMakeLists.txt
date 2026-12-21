get_filename_component(CONTENT_DIR "${CMAKE_CURRENT_LIST_DIR}/../generated" ABSOLUTE)
if(NOT EXISTS "${CONTENT_DIR}/content.cpp")
    message(FATAL_ERROR "Generate content first: .venv/bin/python tools/build_content.py")
endif()
idf_component_register(
    SRCS "main.cpp" "model.cpp" "ui.cpp" "image_cache.cpp" "maze.cpp" "arcade.cpp" "grand_prix.cpp" "penalty.cpp" "speech.cpp" "display.cpp" "${CONTENT_DIR}/content.cpp" "${CONTENT_DIR}/music.cpp"
    INCLUDE_DIRS "."
    REQUIRES board engine esp_codec_dev driver esp_timer nvs_flash app_update esp_system
    EMBED_FILES "${CONTENT_DIR}/content.bin"
)
