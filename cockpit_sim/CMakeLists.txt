add_executable(cockpit_sim src/main.cpp)
target_link_libraries(cockpit_sim PRIVATE sim_core)