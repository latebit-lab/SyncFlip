# SyncFlip core: plain C99, no dependencies.
#  - ESP-IDF: put this repository in your project's components/ (e.g. as a git
#    submodule named "syncflip"); it registers itself as a component.
#  - Any other CMake project: add_subdirectory(syncflip) and link the `syncflip` target.
set(SYNCFLIP_SRCS
    src/syncflip_event.c
    src/syncflip_tricks.c
    src/syncflip_line.c
    src/syncflip_log.c
    src/syncflip_control.c
)

if(ESP_PLATFORM)
    idf_component_register(SRCS ${SYNCFLIP_SRCS} INCLUDE_DIRS "include")
else()
    cmake_minimum_required(VERSION 3.16)
    project(syncflip VERSION 1.0.0 LANGUAGES C)
    add_library(syncflip STATIC ${SYNCFLIP_SRCS})
    target_include_directories(syncflip PUBLIC include)
    set_target_properties(syncflip PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
endif()
