add_library(XGame STATIC
    Src/XGameClasses.cpp
    Src/XGameNativeStubs.cpp
    Src/xUtil.cpp
    Src/XContent.cpp
    Src/DecoText.cpp
    Src/DumpCommandlets.cpp
)
target_include_directories(XGame PUBLIC Inc)
target_link_libraries(XGame PUBLIC Engine)
