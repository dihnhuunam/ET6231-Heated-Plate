cmake_minimum_required(VERSION 3.25)

project(ET6231HeatedPlate LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(OpenMP REQUIRED COMPONENTS CXX)

set(local_opencl_prefix "${CMAKE_CURRENT_SOURCE_DIR}/.opencl/usr")
if(IS_DIRECTORY "${local_opencl_prefix}")
    list(APPEND CMAKE_PREFIX_PATH "${local_opencl_prefix}")
endif()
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

    set(default_icd_dir "")
    set(default_pocl_cache "")
    cmake_path(IS_PREFIX local_opencl_prefix "${OpenCL_LIBRARY}" NORMALIZE using_local_opencl)
    if(using_local_opencl AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(default_icd_dir "${CMAKE_CURRENT_SOURCE_DIR}/.opencl/vendors")
        set(default_pocl_cache "${CMAKE_CURRENT_SOURCE_DIR}/.opencl/cache")
        # The local ICD loads PoCL and its shared-library dependencies at runtime.
        get_filename_component(local_opencl_lib_dir "${OpenCL_LIBRARY}" DIRECTORY)
        set_property(TARGET ${PROJECT_NAME} APPEND PROPERTY BUILD_RPATH "${local_opencl_lib_dir}")
        target_link_options(${PROJECT_NAME} PRIVATE "LINKER:--disable-new-dtags")
    endif()

    set(HEAT_PLATE_OPENCL_ICD_DIR "${default_icd_dir}" CACHE PATH "Optional local OpenCL ICD vendor directory")
    if(HEAT_PLATE_OPENCL_ICD_DIR)
        target_compile_definitions(${PROJECT_NAME} PRIVATE HEAT_PLATE_OPENCL_ICD_DIR="${HEAT_PLATE_OPENCL_ICD_DIR}")
    endif()
    set(HEAT_PLATE_POCL_CACHE_DIR "${default_pocl_cache}" CACHE PATH "Optional writable PoCL kernel cache directory")
    if(HEAT_PLATE_POCL_CACHE_DIR)
        target_compile_definitions(${PROJECT_NAME} PRIVATE HEAT_PLATE_POCL_CACHE_DIR="${HEAT_PLATE_POCL_CACHE_DIR}")
    endif()
endif()
