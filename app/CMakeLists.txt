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
endif()
set(ELEMENTS_APP_TITLE "spiffyTuner")
set(ELEMENTS_APP_VERSION "${PROJECT_VERSION}")
include("${ELEMENTS_ROOT}/cmake/ElementsConfigApp.cmake")

if (TARGET render)
   add_test(NAME ui_renders COMMAND render "${CMAKE_CURRENT_BINARY_DIR}"
      WORKING_DIRECTORY "$<TARGET_FILE_DIR:render>")
endif()
