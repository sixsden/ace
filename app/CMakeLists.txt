cmake_minimum_required(VERSION 3.24)
project(Ace LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(VISE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../ref/vise" CACHE PATH "VISE source checkout")

# The file with connect_actions. src/connect_none.cpp makes a build that can only look.
set(ACE_CONNECT src/connect_actions.cpp CACHE STRING "Source with connect_actions and kDemo")
set(ACE_LIBS "${CMAKE_CURRENT_SOURCE_DIR}/.." CACHE PATH "Where live, swap, hash, codes, catalog and facetest are")

set(ACE_CODES_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${ACE_LIBS}/swap" swap EXCLUDE_FROM_ALL)     # people
add_subdirectory("${ACE_LIBS}/live" live EXCLUDE_FROM_ALL)     # the game
add_subdirectory("${ACE_LIBS}/hash" hash EXCLUDE_FROM_ALL)     # single pieces
add_subdirectory("${ACE_LIBS}/codes" codes EXCLUDE_FROM_ALL)   # the texts of codes
add_subdirectory(../share share EXCLUDE_FROM_ALL)              # what a code does
add_subdirectory(../actions actions EXCLUDE_FROM_ALL)          # every action, Undo, and the truth about saving
add_subdirectory("${ACE_LIBS}/preview" preview EXCLUDE_FROM_ALL)  # films the played character beside the menu
add_library(ace_items STATIC "${ACE_LIBS}/catalog/items.cpp")
target_include_directories(ace_items PUBLIC "${ACE_LIBS}/catalog")
target_compile_options(ace_items PRIVATE /W4 /WX /permissive- /utf-8 /EHsc)
target_include_directories(ace_hash PUBLIC "${ACE_LIBS}/catalog")
add_subdirectory("${ACE_LIBS}/maker" maker EXCLUDE_FROM_ALL)      # makes pieces with other patterns
set(ACE_PATTERNS "${ACE_LIBS}/patterns" CACHE PATH "Where patterns.cpp is")
add_library(ace_patterns STATIC "${ACE_PATTERNS}/patterns.cpp")   # which pattern goes on which piece
target_include_directories(ace_patterns PUBLIC "${ACE_PATTERNS}")
target_compile_options(ace_patterns PRIVATE /W4 /WX /permissive- /utf-8 /EHsc)

set(ACE_MENU src/plugin.cpp src/menu.cpp src/ui.cpp src/painter.cpp src/art.cpp src/pictures.cpp src/input.cpp src/engine.cpp src/loader.cpp src/log.cpp
             src/patterns_page.cpp src/pattern_rows.cpp src/pattern_code.cpp)
function(ace_plugin name)
    add_library(${name} MODULE ${ACE_MENU} ${ARGN})
    target_include_directories(${name} PRIVATE src "${VISE_ROOT}/sdk/include")
    target_compile_definitions(${name} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
    target_compile_options(${name} PRIVATE /W4 /WX /permissive- /utf-8 /EHsc)
    target_link_libraries(${name} PRIVATE user32 gdi32 normaliz ace_patterns ace_maker)
    set_target_properties(${name} PROPERTIES PREFIX "" SUFFIX ".asi")
endfunction()
function(ace_lists name) # what needs the item list, the people or the hashes
    target_link_libraries(${name} PRIVATE ace_actions ace_hash ace_items ace_swap ace_patterns)
endfunction()
function(ace_game name) # what changes the character
    target_link_libraries(${name} PRIVATE ace_actions ace_share ace_live_vise ace_hash ace_items ace_swap ace_preview ace_maker_menu ace_maker_vise)
    target_sources(${name} PRIVATE src/pattern_work.cpp)
endfunction()
set(ACE_LISTS src/connect_lists.cpp src/hash_check.cpp)
ace_plugin(ace ${ACE_LISTS} ${ACE_CONNECT})
ace_game(ace)

option(ACE_TESTS "Build the fake game" OFF)
if(ACE_TESTS)
    ace_plugin(ace-demo test/connect_demo.cpp src/hash_check.cpp) # invented data, marked DEMO on the screen; hashes are really checked
    ace_plugin(ace-empty test/connect_empty.cpp src/connect_none.cpp) # nothing connected at all
    ace_plugin(ace-lists ${ACE_LISTS} src/connect_none.cpp)       # the real lists, and no action connected
    ace_plugin(ace-real ${ACE_LISTS} src/connect_actions.cpp)     # ace.asi with the test's hooks
    ace_lists(ace-demo)
    ace_lists(ace-lists)
    ace_game(ace-real)
    foreach(t ace-demo ace-empty ace-lists ace-real)
        target_compile_definitions(${t} PRIVATE ACE_TEST)
    endforeach()
    add_executable(lists_test test/lists_test.cpp test/soft_draw.cpp src/painter.cpp ${ACE_LISTS})
    target_include_directories(lists_test PRIVATE src "${VISE_ROOT}/sdk/include")
    target_compile_definitions(lists_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
    target_compile_options(lists_test PRIVATE /W4 /permissive- /utf-8 /EHsc)
    target_link_libraries(lists_test PRIVATE gdi32 user32 windowscodecs ole32)
    ace_lists(lists_test)
    # the page Patterns: what needs no game, and its game side on the pretend game of maker/
    add_executable(patterns_test test/patterns_test.cpp src/pattern_rows.cpp src/pattern_code.cpp)
    add_executable(pattern_work_test test/pattern_work_test.cpp "${ACE_LIBS}/maker/test/pretend.cpp" src/pattern_work.cpp src/pattern_rows.cpp src/pattern_code.cpp ${ACE_LISTS})
    add_executable(together_test test/together_test.cpp "${ACE_LIBS}/maker/test/pretend.cpp" src/pattern_work.cpp src/pattern_rows.cpp src/pattern_code.cpp ${ACE_LISTS}) # with faces, skin and nails
    add_executable(complete_test test/complete_test.cpp "${ACE_LIBS}/maker/test/pretend.cpp" src/pattern_work.cpp src/pattern_rows.cpp src/pattern_code.cpp ${ACE_LISTS}) # complete_clothes in ace.ini
    target_link_libraries(complete_test PRIVATE ace_actions)
    target_link_libraries(pattern_work_test PRIVATE ace_actions)
    target_link_libraries(together_test PRIVATE ace_actions)
    foreach(t patterns_test pattern_work_test together_test complete_test)
        target_include_directories(${t} PRIVATE src "${ACE_LIBS}/maker/test" "${ACE_LIBS}/maker/src")
        target_compile_definitions(${t} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
        target_compile_options(${t} PRIVATE /W4 /permissive- /utf-8 /EHsc)
        target_link_libraries(${t} PRIVATE ace_maker_menu ace_patterns)
        ace_lists(${t})
    endforeach()
    set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(VISE_BUILD_CORE ON CACHE BOOL "" FORCE)
    set(VISE_ENABLE_IMGUI_OVERLAY OFF CACHE BOOL "" FORCE)
    add_subdirectory("${VISE_ROOT}" "${CMAKE_BINARY_DIR}/vise" EXCLUDE_FROM_ALL)
    add_executable(fake_game test/fake_game.cpp test/soft_draw.cpp)
    # ace.asi with the pretend game of the face test behind the natives: the whole way from a key to a save
    add_executable(chain_test test/chain_test.cpp test/soft_draw.cpp src/log.cpp ../actions/test/world.cpp "${ACE_LIBS}/preview/test/stage.cpp")
    target_include_directories(chain_test PRIVATE "${ACE_LIBS}/facetest/test" "${ACE_LIBS}/preview/test" "${ACE_LIBS}/preview/src")
    target_link_libraries(chain_test PRIVATE ace_preview ace_actions ace_share ace_hash ace_items ace_swap)
    # ace.asi with the pretend game of the preview behind the natives: opening, turning, cars, crashes
    add_executable(film_test test/film_test.cpp test/soft_draw.cpp "${ACE_LIBS}/preview/test/stage.cpp")
    target_include_directories(film_test PRIVATE "${ACE_LIBS}/preview/test" "${ACE_LIBS}/preview/src")
    target_link_libraries(film_test PRIVATE ace_preview ace_live)
    # ace.asi with the pretend game of the maker behind the natives: the page Patterns from a key to a save
    add_executable(pattern_page_test test/pattern_page_test.cpp test/soft_draw.cpp src/pattern_code.cpp src/pattern_rows.cpp "${ACE_LIBS}/maker/test/pretend.cpp" ${ACE_LISTS})
    target_include_directories(pattern_page_test PRIVATE src "${ACE_LIBS}/maker/test" "${ACE_LIBS}/maker/src")
    target_link_libraries(pattern_page_test PRIVATE ace_maker_menu ace_patterns ace_actions ace_hash ace_items ace_swap)
    add_dependencies(pattern_page_test ace-real)
    foreach(t fake_game chain_test film_test pattern_page_test)
        target_include_directories(${t} PRIVATE "${VISE_ROOT}/sdk/include")
        target_link_libraries(${t} PRIVATE vise::offline_core gdi32 user32 windowscodecs ole32)
        target_link_options(${t} PRIVATE /STACK:8388608) # one VISE core per section, all on the stack
        target_compile_definitions(${t} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
        target_compile_options(${t} PRIVATE /W4 /permissive- /utf-8 /EHsc)
    endforeach()
    add_library(fake_vise_core MODULE test/fake_vise_core.cpp)
    set_target_properties(fake_vise_core PROPERTIES PREFIX "" OUTPUT_NAME vise_core)
    add_library(fake_vicehook MODULE test/fake_vicehook.cpp)
    set_target_properties(fake_vicehook PROPERTIES PREFIX "" OUTPUT_NAME ViceHook)
    target_compile_features(fake_vicehook PRIVATE cxx_std_20)
    add_dependencies(fake_game ace-demo ace-empty ace-lists ace-real fake_vise_core fake_vicehook lists_test)
    add_dependencies(chain_test ace-real fake_vise_core)
    add_dependencies(film_test ace-real)
endif()
