add_library(csv INTERFACE)
add_library(thirdparty::csv ALIAS csv)

target_include_directories(csv SYSTEM INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
