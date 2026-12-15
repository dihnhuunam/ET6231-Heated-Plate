cmake_minimum_required(VERSION 3.19)

project(ET6231HeatedPlate LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(OpenMP REQUIRED COMPONENTS CXX)
find_package(OpenCL REQUIRED)

add_executable(${PROJECT_NAME}
    main.cpp
    heated_plate.cpp
    heat_plate_serial.cpp
    heat_plate_openmp.cpp
    heated_plate_opencl.cpp
)
target_link_libraries(${PROJECT_NAME} PRIVATE OpenMP::OpenMP_CXX OpenCL::OpenCL)

# Optional helpers for reproducing the report. They are not part of the default build; build them by name.
add_executable(count_iterations EXCLUDE_FROM_ALL
    tools/count_iterations.cpp
    heated_plate.cpp
    heat_plate_serial.cpp
)
target_include_directories(count_iterations PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

add_library(pocl_cpu_name SHARED EXCLUDE_FROM_ALL tools/pocl_cpu_name.cpp)
