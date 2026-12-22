# the launcher window (Windows only): Play, Mods, Help, Exit. plain Win32 and GDI+, no engine code, so it builds on its own.
add_executable(deltasquad_launcher WIN32 Launcher.cpp ${CMAKE_SOURCE_DIR}/src/Port/Win/deltasquad.rc)
# the program icon, which the launcher also loads (as icon 1) for its window
target_include_directories(deltasquad_launcher PRIVATE ${CMAKE_SOURCE_DIR}/src/Port/Win)
set_source_files_properties(${CMAKE_SOURCE_DIR}/src/Port/Win/deltasquad.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_SOURCE_DIR}/src/Port/Win/deltasquad.ico)
target_link_libraries(deltasquad_launcher PRIVATE gdiplus gdi32 user32 shell32)
target_link_options(deltasquad_launcher PRIVATE -static-libgcc -static-libstdc++)
