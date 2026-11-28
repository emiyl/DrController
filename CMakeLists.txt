cmake_minimum_required(VERSION 3.20)
project(DrController LANGUAGES C)

add_subdirectory(dependencies/DSU-Touch/dsu)
add_subdirectory(dependencies/sdp-player)

if(NINTENDO_SWITCH)
    if(NINTENDO_SWITCH2)
        set(DRCONTROLLER_TARGET dr-controller-switch2)
        set(DRCONTROLLER_PLATFORM_NAME "Nintendo Switch 2")
    else()
        set(DRCONTROLLER_TARGET dr-controller-switch1)
        set(DRCONTROLLER_PLATFORM_NAME "Nintendo Switch")
    endif()

    add_executable(${DRCONTROLLER_TARGET}
        src/main.c
        src/display.c
        src/platform_switch.c
    )
    target_compile_definitions(${DRCONTROLLER_TARGET} PRIVATE
        DRCONTROLLER_PLATFORM_NAME="${DRCONTROLLER_PLATFORM_NAME}")
    target_include_directories(${DRCONTROLLER_TARGET} PRIVATE
        src
        dependencies/DSU-Touch/dsu/include
        dependencies/sdp-player/include
    )
    if(NINTENDO_SWITCH2)
        target_include_directories(${DRCONTROLLER_TARGET} PRIVATE
            "${DEVKITPRO}/portlibs/switch/include"
            "${DEVKITPRO}/portlibs/switch/include/SDL2")
    else()
        target_include_directories(${DRCONTROLLER_TARGET} PRIVATE
            "${DEVKITPRO}/portlibs/switch/include"
            "${DEVKITPRO}/portlibs/switch/include/SDL2")
    endif()
    target_compile_options(${DRCONTROLLER_TARGET} PRIVATE -Wall -Wextra -Werror)
    target_link_libraries(${DRCONTROLLER_TARGET} PRIVATE
        dsu::server sdp-player-core nx SDL2 EGL drm_nouveau glapi
        pthread stdc++
    )
    if(NINTENDO_SWITCH2)
        target_link_libraries(${DRCONTROLLER_TARGET} PRIVATE
            avformat avcodec avutil swscale swresample bz2 z dav1d)
    endif()
    nx_create_nro(${DRCONTROLLER_TARGET}
        OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${DRCONTROLLER_TARGET}.nro")
else()
    find_package(SDL2 REQUIRED CONFIG)

    add_executable(dr-controller
        src/main.c
        src/display.c
        src/platform_desktop.c
    )
    target_include_directories(dr-controller PRIVATE
        src
        dependencies/DSU-Touch/dsu/include
        dependencies/sdp-player/include
    )
    target_compile_options(dr-controller PRIVATE -Wall -Wextra -Werror)
    target_compile_features(dr-controller PRIVATE c_std_11)
    target_link_libraries(dr-controller PRIVATE
        dsu::server sdp-player-core SDL2::SDL2 SDL2::SDL2main)
endif()
