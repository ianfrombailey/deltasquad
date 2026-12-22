# the engine side every port shares: client, viewports, render device, audio and movies. it reaches the host only
# through PortApp.h, PortGfx.h and PortAudio.h, which each host implements below.
set(PORT_COMMON
    Common/UnPortClient.cpp
    Common/PortAutoTest.cpp
    Common/PortAiTrace.cpp
    Common/UnPortAudio.cpp
    Common/UnPortMovie.cpp
    Common/UnPortRenderDevice.cpp
    Movie/XmvMovie.cpp
    Audio/I3DL2Reverb.cpp
)

if(VITA)
    add_library(PortDrv STATIC
        ${PORT_COMMON}
        Vita/VitaApp.cpp
        Vita/VitaAudio.cpp
        Vita/VitaGfx.cpp
        Vita/VitaGfxThread.cpp
        Vita/VitaLog.cpp
        Vita/HardwareShaderGlsl.cpp
    )
    target_include_directories(PortDrv PUBLIC Inc Movie Audio)
    target_link_libraries(PortDrv PUBLIC Core Engine vitaGL vitashark SceShaccCgExt mathneon taihen_stub SceShaccCg_stub
        SceKernelDmacMgr_stub SceGxm_stub SceDisplay_stub SceCommonDialog_stub SceAppMgr_stub SceCtrl_stub SceRtc_stub SceAudio_stub SceTouch_stub)
    return()
endif()

if(WIN32)
    # the windows host: window, input and sound through SDL2 (MSYS2: pacman -S mingw-w64-ucrt-x86_64-SDL2)
    find_package(SDL2 REQUIRED)
    # the windows graphics: Vulkan 1.3 and Direct3D 11 are both built, and the video options' render device picks one at start
    add_library(PortDrv STATIC
        ${PORT_COMMON}
        Movie/AvMovie.cpp
        Win/WinApp.cpp
        Win/WinAudio.cpp
        Win/GfxDispatch.cpp
        Win/VulkanGfx.cpp
        Win/D3D11Gfx.cpp
        Win/HardwareShaderHlsl.cpp
    )
    target_include_directories(PortDrv PUBLIC Inc Movie Audio Win)
    target_link_libraries(PortDrv PUBLIC Core Engine)
    if(TARGET SDL2::SDL2)
        target_link_libraries(PortDrv PUBLIC SDL2::SDL2)
    else()
        target_include_directories(PortDrv PUBLIC ${SDL2_INCLUDE_DIRS})
        target_link_libraries(PortDrv PUBLIC ${SDL2_LIBRARIES})
    endif()
    # the pc game's music is ogg vorbis (MSYS2: pacman -S mingw-w64-ucrt-x86_64-libvorbis). without it the port builds, silent in music.
    find_path(VORBISFILE_INCLUDE_DIR vorbis/vorbisfile.h)
    find_library(VORBISFILE_LIBRARY vorbisfile)
    find_library(VORBIS_LIBRARY vorbis)
    find_library(OGG_LIBRARY ogg)
    if(VORBISFILE_INCLUDE_DIR AND VORBISFILE_LIBRARY AND VORBIS_LIBRARY AND OGG_LIBRARY)
        target_compile_definitions(PortDrv PRIVATE PORT_VORBIS=1)
        target_include_directories(PortDrv PRIVATE ${VORBISFILE_INCLUDE_DIR})
        target_link_libraries(PortDrv PUBLIC ${VORBISFILE_LIBRARY} ${VORBIS_LIBRARY} ${OGG_LIBRARY})
        message(STATUS "libvorbis found: pc music enabled")
    else()
        message(WARNING "libvorbis not found, so there will be no music: pacman -S mingw-w64-ucrt-x86_64-libvorbis")
    endif()
    # the pc game's movies (.avi, .mpg) are decoded by ffmpeg (MSYS2: pacman -S mingw-w64-ucrt-x86_64-ffmpeg). without it the
    # port builds and skips those movies.
    find_path(FFMPEG_INCLUDE_DIR libavformat/avformat.h)
    find_library(FFMPEG_AVFORMAT avformat)
    find_library(FFMPEG_AVCODEC avcodec)
    find_library(FFMPEG_SWSCALE swscale)
    find_library(FFMPEG_SWRESAMPLE swresample)
    find_library(FFMPEG_AVUTIL avutil)
    if(FFMPEG_INCLUDE_DIR AND FFMPEG_AVFORMAT AND FFMPEG_AVCODEC AND FFMPEG_SWSCALE AND FFMPEG_SWRESAMPLE AND FFMPEG_AVUTIL)
        target_compile_definitions(PortDrv PRIVATE PORT_FFMPEG=1)
        target_include_directories(PortDrv PRIVATE ${FFMPEG_INCLUDE_DIR})
        target_link_libraries(PortDrv PUBLIC ${FFMPEG_AVFORMAT} ${FFMPEG_AVCODEC} ${FFMPEG_SWSCALE} ${FFMPEG_SWRESAMPLE} ${FFMPEG_AVUTIL})
        message(STATUS "ffmpeg found: pc movies enabled")
    else()
        message(WARNING "ffmpeg not found, so the pc movies are skipped: pacman -S mingw-w64-ucrt-x86_64-ffmpeg")
    endif()
    # Vulkan headers and the loader (vulkan-1.dll comes with the graphics driver), and shaderc, which turns the shaders' HLSL
    # into SPIR-V when the game starts. MSYS2: pacman -S mingw-w64-ucrt-x86_64-vulkan-headers
    # mingw-w64-ucrt-x86_64-vulkan-loader mingw-w64-ucrt-x86_64-shaderc
    find_package(Vulkan REQUIRED)
    find_path(SHADERC_INCLUDE_DIR shaderc/shaderc.h)
    find_library(SHADERC_LIBRARY NAMES shaderc_shared shaderc)
    if(NOT SHADERC_INCLUDE_DIR OR NOT SHADERC_LIBRARY)
        message(FATAL_ERROR "shaderc not found: pacman -S mingw-w64-ucrt-x86_64-shaderc")
    endif()
    target_include_directories(PortDrv PRIVATE ${SHADERC_INCLUDE_DIR})
    # Direct3D 11, DXGI and the HLSL compiler ship with Windows; dxgi is also asked whether windows has hdr on for Vulkan
    target_link_libraries(PortDrv PUBLIC Vulkan::Vulkan ${SHADERC_LIBRARY} d3d11 dxgi d3dcompiler_47)
    message(STATUS "windows graphics: Vulkan and Direct3D 11")
    return()
endif()

enable_language(OBJCXX)

add_library(PortDrv STATIC
    ${PORT_COMMON}
    Mac/MacAudio.cpp
    Mac/HardwareShaderMsl.cpp
    Mac/MacApp.mm
    Mac/MetalGfx.mm
)
target_include_directories(PortDrv PUBLIC Inc Movie Audio)
target_compile_options(PortDrv PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
target_link_libraries(PortDrv PUBLIC Core Engine "-framework Cocoa" "-framework Metal" "-framework QuartzCore" "-framework GameController" "-framework AudioToolbox")
