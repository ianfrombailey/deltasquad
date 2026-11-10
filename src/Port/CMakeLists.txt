enable_language(OBJCXX)

add_library(MacDrv STATIC
    Mac/UnMacClient.cpp
    Mac/MacAutoTest.cpp
    Mac/UnMacAudio.cpp
    Mac/MacAudio.cpp
    Mac/UnMacMovie.cpp
    Movie/XmvMovie.cpp
    Audio/I3DL2Reverb.cpp
    Mac/UnMacRenderDevice.cpp
    Mac/HardwareShaderMsl.cpp
    Mac/MacApp.mm
    Mac/MetalGfx.mm
)
target_include_directories(MacDrv PUBLIC Inc Movie Audio)
target_compile_options(MacDrv PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
target_link_libraries(MacDrv PUBLIC Core Engine "-framework Cocoa" "-framework Metal" "-framework QuartzCore" "-framework GameController" "-framework AudioToolbox")
