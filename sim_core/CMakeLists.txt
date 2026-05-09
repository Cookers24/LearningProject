add_library(sim_core STATIC
    src/logging.cpp
    src/config.cpp
)

target_include_directories(sim_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(sim_core PUBLIC cxx_std_17)

target_link_libraries(sim_core PUBLIC Threads::Threads)