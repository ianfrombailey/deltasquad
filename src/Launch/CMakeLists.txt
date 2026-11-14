set(LAUNCH_SOURCES Src/Launch.cpp Src/XboxLinearMaps.cpp Src/XboxCopyFile.cpp Src/XboxMain.cpp)

if(VITA)
    include("${VITASDK}/share/vita.cmake" REQUIRED)
    add_executable(deltasquad ${LAUNCH_SOURCES})
    # whole archives, so every module's classes register even when nothing references them directly
    target_link_libraries(deltasquad PRIVATE
        -Wl,--whole-archive Core Karma Engine Gameplay CTGame CTMarkers IpDrv XGame XInterface XInterfaceLive PortDrv
        -Wl,--no-whole-archive SceNetCtl_stub SceNet_stub SceSysmodule_stub ScePower_stub
        # whole, so libstdc++ sees pthread and its threads and mutexes work instead of being no-ops
        -Wl,--whole-archive pthread -Wl,--no-whole-archive)
    # the larger memory budget: 365 MB of main memory instead of 256
    set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=12")
    vita_create_self(eboot.bin deltasquad UNSAFE)

    # the port's own files go in the vpk; the player supplies only the game's iso in ux0:data/deltasquad
    set(VPK_FILES ${CMAKE_CURRENT_BINARY_DIR}/vpk)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_custom_command(
        OUTPUT ${VPK_FILES}/System/VitaPort.ini
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/make_port_ini.py --port Vita ${CMAKE_SOURCE_DIR}/game/System
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/game/System/VitaPort.ini ${VPK_FILES}/System/VitaPort.ini
        DEPENDS ${CMAKE_SOURCE_DIR}/tools/make_port_ini.py ${CMAKE_SOURCE_DIR}/src/Port/Vita/VitaPort.ini
        COMMENT "Making VitaPort.ini")
    set(BUTTON_NAMES AButton BButton Blackbutton Dpad_blue Dpad_mono GameBack GameDDown GameDLeft GameDRight GameDUp
        GameLStick GameLTrig GameRStick GameRTrig GameStart Whitebutton XButton Ybutton)
    set(BUTTON_FILES)
    set(BUTTON_VPK)
    foreach(Name ${BUTTON_NAMES})
        list(APPEND BUTTON_FILES ${VPK_FILES}/PortSystem/Buttons/Vita/${Name}.bgra)
        list(APPEND BUTTON_VPK FILE ${VPK_FILES}/PortSystem/Buttons/Vita/${Name}.bgra PortSystem/Buttons/Vita/${Name}.bgra)
    endforeach()
    file(GLOB BUTTON_PICTURES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/Port/Vita/Buttons/*.png)
    add_custom_command(
        OUTPUT ${BUTTON_FILES}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/make_button_icons.py ${VPK_FILES}/PortSystem/Buttons/Vita
        DEPENDS ${CMAKE_SOURCE_DIR}/tools/make_button_icons.py ${BUTTON_PICTURES}
        COMMENT "Making the Vita button pictures")
    # the port's script package is compiled by the mac build's ucc
    set(PORT_PACKAGE ${CMAKE_SOURCE_DIR}/game/PortSystem/XInterfaceCTMenus.u)
    if(NOT EXISTS ${PORT_PACKAGE})
        message(WARNING "${PORT_PACKAGE} is missing: build the mac tree first, which compiles the port's scripts")
    endif()
    vita_create_vpk(deltasquad.vpk DLTA00001 eboot.bin VERSION 01.00 NAME "Delta Squad"
        FILE ${VPK_FILES}/System/VitaPort.ini System/VitaPort.ini
        FILE ${PORT_PACKAGE} PortSystem/XInterfaceCTMenus.u
        ${BUTTON_VPK})
    return()
endif()

add_executable(deltasquad ${LAUNCH_SOURCES})
# whole archives, so every module's classes register even when nothing references them directly
target_link_libraries(deltasquad PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,Core,Karma,Engine,Gameplay,CTGame,CTMarkers,IpDrv,XGame,XInterface,XInterfaceLive,PortDrv>")
