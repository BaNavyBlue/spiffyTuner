add_executable(test_engine test_engine.cpp)
target_link_libraries(test_engine PRIVATE tuner_engine)
find_package(Threads REQUIRED)
target_link_libraries(test_engine PRIVATE Threads::Threads)

# Separate entries, so ctest -j runs them side by side
foreach (group accuracy hum notes gate)
   add_test(NAME engine_${group} COMMAND test_engine ${group})
endforeach()

add_executable(test_notes test_notes.cpp)
target_include_directories(test_notes PRIVATE "${PROJECT_SOURCE_DIR}/src")
add_test(NAME notes_and_scales COMMAND test_notes)
