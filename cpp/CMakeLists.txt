cmake_minimum_required(VERSION 3.10)
project(OscilloscopeBackend)
set(CMAKE_CXX_STANDARD 17)

find_package(Threads REQUIRED)
find_package(Boost REQUIRED COMPONENTS system thread)
find_package(nlohmann_json 3.2.0 REQUIRED)

include_directories(include)

add_executable(osc_server main.cpp src/OscilloscopeServer.cpp)
target_link_libraries(osc_server PRIVATE Threads::Threads Boost::system Boost::thread nlohmann_json::nlohmann_json)