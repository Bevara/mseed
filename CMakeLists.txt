cmake_minimum_required(VERSION 3.7)
project(Filters)

include(filters.cmake)

add_definitions(-fpic)

SET(MSEED_SRC
        ${CMAKE_CURRENT_SOURCE_DIR}/dec_mseed.c
        ${CMAKE_CURRENT_SOURCE_DIR}/mseed.c
        ${CMAKE_CURRENT_SOURCE_DIR}/plot.c
)

SET(MSEED_INC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

add_filter(mseed
        "${MSEED_SRC}"
        ""
        []
        ""
        "${MSEED_INC}"
        ""
        "1")
