set(LAUNCH_SOURCES Src/Launch.cpp Src/XboxLinearMaps.cpp Src/XboxCopyFile.cpp Src/XboxMain.cpp)

if(VITA)
    include("${VITASDK}/share/vita.cmake" REQUIRED)
    add_executable(deltasquad ${LAUNCH_SOURCES})
    # whole archives, so every module's classes register even when nothing references them directly
    target_link_libraries(deltasquad PRIVATE
        -Wl,--whole-archive Core Karma Engine Gameplay CTGame CTMarkers IpDrv XGame XInterface XInterfaceLive PortDrv
        -Wl,--no-whole-archive SceNetCtl_stub SceNet_stub SceSysmodule_stub
        # whole, so libstdc++ sees pthread and its threads and mutexes work instead of being no-ops
        -Wl,--whole-archive pthread -Wl,--no-whole-archive)
    # the larger memory budget: 365 MB of main memory instead of 256
    set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=12")
    vita_create_self(eboot.bin deltasquad UNSAFE)
    vita_create_vpk(deltasquad.vpk DLTA00001 eboot.bin VERSION 01.00 NAME "Delta Squad")
    return()
endif()

add_executable(deltasquad ${LAUNCH_SOURCES})
# whole archives, so every module's classes register even when nothing references them directly
target_link_libraries(deltasquad PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,Core,Karma,Engine,Gameplay,CTGame,CTMarkers,IpDrv,XGame,XInterface,XInterfaceLive,PortDrv>")
