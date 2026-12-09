cmake_minimum_required(VERSION 3.25)

project(ET6231HeatedPlate LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(OpenMP REQUIRED COMPONENTS CXX)
find_package(OpenCL QUIET)

add_executable(${PROJECT_NAME}
    main.cpp
    heated_plate.cpp
    heat_plate_serial.cpp
    heat_plate_openmp.cpp
    heated_plate_opencl.cpp
)
target_link_libraries(${PROJECT_NAME} PRIVATE OpenMP::OpenMP_CXX)

if(OpenCL_FOUND)
    target_link_libraries(${PROJECT_NAME} PRIVATE OpenCL::OpenCL)
    target_compile_definitions(${PROJECT_NAME} PRIVATE HEAT_PLATE_HAS_OPENCL CL_TARGET_OPENCL_VERSION=120)
    set(HEAT_PLATE_OPENCL_ICD_DIR "" CACHE PATH "Optional local OpenCL ICD vendor directory")
    if(HEAT_PLATE_OPENCL_ICD_DIR)
        target_compile_definitions(${PROJECT_NAME} PRIVATE HEAT_PLATE_OPENCL_ICD_DIR="${HEAT_PLATE_OPENCL_ICD_DIR}")
    endif()
    set(HEAT_PLATE_POCL_CACHE_DIR "" CACHE PATH "Optional writable PoCL kernel cache directory")
    if(HEAT_PLATE_POCL_CACHE_DIR)
        target_compile_definitions(${PROJECT_NAME} PRIVATE HEAT_PLATE_POCL_CACHE_DIR="${HEAT_PLATE_POCL_CACHE_DIR}")
    endif()
endif()
