set(LAUNCH_SOURCES Src/Launch.cpp Src/XboxLinearMaps.cpp Src/XboxCopyFile.cpp Src/XboxMain.cpp)

if(VITA)
    include("${VITASDK}/share/vita.cmake" REQUIRED)
    add_executable(deltasquad ${LAUNCH_SOURCES})
if(WIN32)
    # fewer dlls to carry beside the program; SDL2.dll and libwinpthread-1.dll are still needed
    target_link_options(deltasquad PRIVATE -static-libgcc -static-libstdc++)
endif()
    # whole archives, so every module's classes register even when nothing references them directly
    target_link_libraries(deltasquad PRIVATE
        -Wl,--whole-archive Core Karma Engine Gameplay CTGame CTMarkers IpDrv XGame XInterface XInterfaceLive PortDrv
        -Wl,--no-whole-archive SceNetCtl_stub SceNet_stub SceSysmodule_stub ScePower_stub
        # whole, so libstdc++ sees pthread and its threads and mutexes work instead of being no-ops
        -Wl,--whole-archive pthread -Wl,--no-whole-archive)
    # room after the code for the sce data vita-elf-create adds there; without it a build whose code ends just short
    # of a page fails with "segment 1 overlaps"
    target_link_options(deltasquad PRIVATE -Wl,--defsym,__sce_headroom=0x2000)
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
    set(LIVEAREA ${CMAKE_SOURCE_DIR}/src/Port/Vita/LiveArea)
    # compiled shaders made in vita3k (scratch genall.sh), copied to the card's shader cache on first boot
    set(SHADER_CACHE ${CMAKE_SOURCE_DIR}/game/PortSystem/ShaderCache)
    file(GLOB_RECURSE SHADER_FILES CONFIGURE_DEPENDS RELATIVE ${SHADER_CACHE} ${SHADER_CACHE}/*.gxp)
    set(SHADER_VPK)
    foreach(Name ${SHADER_FILES})
        list(APPEND SHADER_VPK FILE ${SHADER_CACHE}/${Name} shader_cache/${Name})
    endforeach()
    list(LENGTH SHADER_FILES SHADER_COUNT)
    file(WRITE ${VPK_FILES}/shader_count.txt "${SHADER_COUNT}")
    list(APPEND SHADER_VPK FILE ${VPK_FILES}/shader_count.txt shader_cache/count.txt)
    # program keys built ahead of their first draw (VitaGfx.cpp)
    list(APPEND SHADER_VPK FILE ${CMAKE_SOURCE_DIR}/src/Port/Vita/ProgramKeys.txt shader_cache/keys.txt)
    vita_create_vpk(deltasquad.vpk DLTA00001 eboot.bin VERSION 01.00 NAME "Delta Squad"
        FILE ${VPK_FILES}/System/VitaPort.ini System/VitaPort.ini
        FILE ${PORT_PACKAGE} PortSystem/XInterfaceCTMenus.u
        ${BUTTON_VPK}
        ${SHADER_VPK}
        # bubble and livearea, palette pngs as the vita requires
        FILE ${LIVEAREA}/icon0.png sce_sys/icon0.png
        FILE ${LIVEAREA}/bg.png sce_sys/livearea/contents/bg.png
        FILE ${LIVEAREA}/startup.png sce_sys/livearea/contents/startup.png
        FILE ${LIVEAREA}/template.xml sce_sys/livearea/contents/template.xml)
    return()
endif()

add_executable(deltasquad ${LAUNCH_SOURCES})
if(WIN32)
    # the program icon: deltasquad.rc names deltasquad.ico, found through the include directory
    target_sources(deltasquad PRIVATE ${CMAKE_SOURCE_DIR}/src/Port/Win/deltasquad.rc)
    target_include_directories(deltasquad PRIVATE ${CMAKE_SOURCE_DIR}/src/Port/Win)
    set_source_files_properties(${CMAKE_SOURCE_DIR}/src/Port/Win/deltasquad.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_SOURCE_DIR}/src/Port/Win/deltasquad.ico)
endif()
# whole archives, so every module's classes register even when nothing references them directly
target_link_libraries(deltasquad PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,Core,Karma,Engine,Gameplay,CTGame,CTMarkers,IpDrv,XGame,XInterface,XInterfaceLive,PortDrv>")
