add_library(XboxDrv STATIC
    Src/UnXboxClient.cpp
    Src/UnXboxMovie.cpp
)
target_include_directories(XboxDrv PUBLIC Inc)
target_link_libraries(XboxDrv PUBLIC Core Engine)
