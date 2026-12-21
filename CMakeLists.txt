cmake_minimum_required(VERSION 3.16)
set(IDF_TARGET esp32s3)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(klanktuin VERSION 0.1.0)

if(NOT CONFIG_BOOTLOADER_CACHE_32BIT_ADDR_QUAD_FLASH)
    message(FATAL_ERROR "Mapped content crosses 16 MiB. Enable CONFIG_IDF_EXPERIMENTAL_FEATURES and CONFIG_BOOTLOADER_CACHE_32BIT_ADDR_QUAD_FLASH in sdkconfig as in sdkconfig.defaults.")
endif()

# Keep both asset images out of the executable.
if(TARGET flash)
    esptool_py_flash_to_partition(flash "content" "${CMAKE_CURRENT_LIST_DIR}/generated/content.bin")
    esptool_py_flash_to_partition(flash "music" "${CMAKE_CURRENT_LIST_DIR}/generated/music.bin")
endif()

# The second-stage bootloader reads flash with 24-bit addresses, so every byte
# of the app image must live below 0x1000000. Fail the build instead of
# producing an image the watch cannot boot.
if(TARGET gen_project_binary)
    idf_build_get_property(python PYTHON)
    idf_build_get_property(build_dir BUILD_DIR)
    add_custom_target(check_image ALL
        COMMAND ${python} ${CMAKE_CURRENT_LIST_DIR}/tools/check_image.py
                --image ${build_dir}/${PROJECT_NAME}.bin
                --flash-args ${build_dir}/flash_args
        DEPENDS gen_project_binary
        VERBATIM)
    if(TARGET flash)
        add_dependencies(flash check_image)
    endif()
endif()
