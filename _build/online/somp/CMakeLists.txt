cmake_minimum_required(VERSION 3.20)
project(rb4_somp CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# It must run on a PC without Visual Studio's runtime.
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
set(RAKNET ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/raknet)

# RakNet 4.081 as the game has it: secure mode on.
file(GLOB RAKNET_SOURCES ${RAKNET}/Source/*.cpp)
add_library(raknet STATIC ${RAKNET_SOURCES})
target_include_directories(raknet PUBLIC ${RAKNET}/Source ${RAKNET}/DependentExtensions)
target_compile_definitions(raknet PUBLIC LIBCAT_SECURITY=1 _RAKNET_LIB)
# libcat and RakNet predate C++17 (register, dynamic exception specifications).
set_target_properties(raknet PROPERTIES CXX_STANDARD 14)
if(WIN32)
    target_compile_definitions(raknet PUBLIC _CRT_SECURE_NO_WARNINGS
                               _WINSOCK_DEPRECATED_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE)
    target_compile_options(raknet PRIVATE -w PUBLIC -Wno-c++11-narrowing)
    # big_x64.lib: the handshake's arithmetic, as RakNet ships it for Windows.
    target_link_libraries(raknet PUBLIC ws2_32 iphlpapi advapi32 bcrypt
                          ${RAKNET}/DependentExtensions/cat/lib/cat/big_x64.lib)
else()
    target_compile_options(raknet PRIVATE -w)
    target_link_libraries(raknet PUBLIC pthread)
endif()

add_library(somp_common STATIC src/common.cpp src/messages.cpp src/band_state.cpp)
target_include_directories(somp_common PUBLIC src)
target_link_libraries(somp_common PUBLIC raknet)
target_compile_definitions(somp_common PUBLIC NOMINMAX)

add_executable(somp_server src/server.cpp src/room.cpp src/song_choice.cpp
               src/song_play.cpp)
target_link_libraries(somp_server PRIVATE somp_common)
