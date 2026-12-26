# With -DELEMENTS_HOST_UI_LIBRARY=headless this builds `render`, which draws
# the window to files; otherwise the tuner itself.
set(ELEMENTS_ROOT "${cycfi_elements_SOURCE_DIR}")
set(ui tuner_display.cpp tuner_panel.cpp)

if (ELEMENTS_HOST_UI_LIBRARY STREQUAL "headless")
   set(ELEMENTS_APP_PROJECT "render")
   set(ELEMENTS_APP_SOURCES render.cpp ${ui})
   set(ELEMENTS_APP_DEPENDENCIES tuner_engine)
else()
   set(ELEMENTS_APP_PROJECT "spiffyTuner")
   set(ELEMENTS_APP_SOURCES main.cpp audio_input.cpp ${ui})
   set(ELEMENTS_APP_DEPENDENCIES tuner_engine q_audio)
   if (APPLE)
      set(mac "${CMAKE_CURRENT_SOURCE_DIR}/../packaging/macos")
      list(APPEND ELEMENTS_APP_SOURCES microphone.mm)
      set(ELEMENTS_APP_RESOURCES "${mac}/spiffyTuner.icns")
   endif()
endif()
set(ELEMENTS_APP_TITLE "spiffyTuner")
set(ELEMENTS_APP_VERSION "${PROJECT_VERSION}")
set(ELEMENTS_APP_ID "io.github.banavyblue.spiffyTuner")
set(ELEMENTS_APP_COPYRIGHT "Copyright (c) 2026 Antone Bajor")
include("${ELEMENTS_ROOT}/cmake/ElementsConfigApp.cmake")

if (APPLE AND TARGET spiffyTuner)
   # Elements' own plist lacks the reason for listening, without which macOS
   # ends a program that opens an input
   set_target_properties(spiffyTuner PROPERTIES
      MACOSX_BUNDLE_INFO_PLIST "${mac}/Info.plist.in")
   target_link_libraries(spiffyTuner PRIVATE "-framework AVFoundation")

   # Apple's libc++ still counts std::jthread as experimental
   target_compile_options(spiffyTuner PRIVATE -fexperimental-library)
   target_link_options(spiffyTuner PRIVATE -fexperimental-library)

   # Elements also copies the fonts beside the program, as other systems need.
   # Here they are in Resources, and a copy in MacOS cannot be signed.
   add_custom_command(TARGET spiffyTuner POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E rm -rf "$<TARGET_FILE_DIR:spiffyTuner>/resources")
endif()

if (TARGET render)
   add_test(NAME ui_renders COMMAND render "${CMAKE_CURRENT_BINARY_DIR}"
      WORKING_DIRECTORY "$<TARGET_FILE_DIR:render>")
endif()
