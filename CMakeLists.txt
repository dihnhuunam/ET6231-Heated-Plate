cmake_minimum_required(VERSION 3.25)

project(ET6231HeatedPlate LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(thirdparty)

add_executable(${PROJECT_NAME} main.cpp heated_plate.cpp heated_plate_logger.cpp)
target_link_libraries(${PROJECT_NAME} PRIVATE thirdparty::csv)
