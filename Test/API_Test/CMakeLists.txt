
include_directories(${CMAKE_SOURCE_DIR}/Rtxpt/API)

add_executable(API_Test main.cpp)
target_link_libraries(API_Test Rtxpt)
