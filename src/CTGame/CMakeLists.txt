add_library(CTGame STATIC
    Src/CTBot.cpp
    Src/CTPawn.cpp
    Src/CTFactory.cpp
    Src/CTSquad.cpp
    Src/CTMarker.cpp
    Src/CTPlayer.cpp
    Src/CTGoals.cpp
    Src/CTStates.cpp
    Src/CTMoveMode.cpp
    Src/CTAttack.cpp
    Src/CTGameClasses.cpp
    Src/CTGameNativeStubs.cpp
)
target_include_directories(CTGame PUBLIC Inc)
target_link_libraries(CTGame PUBLIC Gameplay)
