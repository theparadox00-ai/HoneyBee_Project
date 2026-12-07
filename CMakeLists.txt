cmake_minimum_required(VERSION 3.16)

# Secrets live in a gitignored file, never in the source tree.
# Copy secrets.defaults.example to secrets.defaults and fill it in.
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/secrets.defaults")
    set(SDKCONFIG_DEFAULTS "sdkconfig.defaults;secrets.defaults")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(sentinel_node)
