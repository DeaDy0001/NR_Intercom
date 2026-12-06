cmake_minimum_required(VERSION 3.16)
# Version mit Kennung "28b-": das Werkzeug erkennt daran, welches Display in einem Bodypack steckt
# (ohne --dirty: beim Exportieren sind die Binaerdateien im Arbeitsstand schon geaendert)
execute_process(COMMAND git describe --always WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}
                OUTPUT_VARIABLE NR_GIT_VER OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT NR_GIT_VER)
    set(NR_GIT_VER "0")
endif()
set(PROJECT_VER "28b-${NR_GIT_VER}")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(nr_display_28b)
