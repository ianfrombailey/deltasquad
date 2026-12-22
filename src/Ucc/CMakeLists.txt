# the script compiler. it loads packages through the engine and saves them with the engine's own saver.
add_executable(ucc Src/Ucc.cpp Src/ScriptLexer.cpp Src/ScriptDisasm.cpp Src/ScriptTypes.cpp Src/ScriptCompiler.cpp)
if(WIN32)
    target_link_options(ucc PRIVATE -static-libgcc -static-libstdc++)
endif()
target_link_libraries(ucc PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,Core,Karma,Engine,Gameplay,CTGame,CTMarkers,IpDrv,XGame,XInterface,XInterfaceLive>")

# the port's scripts become packages in game/PortSystem, which the game searches before game/System. only when the
# game's files are there, since the compiler builds on the game's own packages.
set(GAME_SYSTEM_DIR ${CMAKE_SOURCE_DIR}/game/System)
if(EXISTS ${GAME_SYSTEM_DIR}/Core.u)
    file(GLOB_RECURSE PORT_SCRIPTS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/Port/Script/*.uc)
    set(PORT_PACKAGES ${CMAKE_SOURCE_DIR}/game/PortSystem/XInterfaceCTMenus.u)
    set(PORT_INI_DEPENDS)
    if(WIN32)
        # ucc reads WinPort.ini for the game's search paths, so it has to exist first
        find_package(Python3 COMPONENTS Interpreter)
        if(Python3_FOUND)
            add_custom_command(
                OUTPUT ${GAME_SYSTEM_DIR}/WinPort.ini
                COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/make_port_ini.py --port Win ${GAME_SYSTEM_DIR}
                DEPENDS ${CMAKE_SOURCE_DIR}/tools/make_port_ini.py ${CMAKE_SOURCE_DIR}/src/Port/Win/WinPort.ini ${GAME_SYSTEM_DIR}/System.ini
                COMMENT "Making WinPort.ini")
            set(PORT_INI_DEPENDS ${GAME_SYSTEM_DIR}/WinPort.ini)
        elseif(NOT EXISTS ${GAME_SYSTEM_DIR}/WinPort.ini)
            message(WARNING "game/System/WinPort.ini is missing and Python was not found: install Python "
                "(pacman -S mingw-w64-ucrt-x86_64-python), then run: python3 tools/make_port_ini.py --port Win")
        endif()
    endif()
    add_custom_command(
        OUTPUT ${PORT_PACKAGES}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_SOURCE_DIR}/game/PortSystem
        COMMAND ucc BASEDIR=${GAME_SYSTEM_DIR}/ make ${CMAKE_SOURCE_DIR}/src/Port/Script ${CMAKE_SOURCE_DIR}/game/PortSystem
        DEPENDS ucc ${PORT_SCRIPTS} ${PORT_INI_DEPENDS}
        COMMENT "Compiling the port's scripts")
    add_custom_target(PortScripts ALL DEPENDS ${PORT_PACKAGES})
endif()
