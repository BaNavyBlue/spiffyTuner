# Everything Cycfi, pinned to releases. Q's repository carries hundreds of
# megabytes of test audio, so only its two library folders are checked out.
# Artist, which Elements brings along, supplies the infra headers all share.
include(FetchContent)
find_package(Git REQUIRED)
set(BUILD_SHARED_LIBS OFF)

# ---- Elements ---------------------------------------------------------------
set(ELEMENTS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(cycfi_elements
   GIT_REPOSITORY https://github.com/cycfi/elements.git
   GIT_TAG v1.0.2
   GIT_SHALLOW TRUE
   GIT_SUBMODULES_RECURSE TRUE
)
FetchContent_MakeAvailable(cycfi_elements)

# ---- RtAudio ----------------------------------------------------------------
# On Linux only JACK by default: PipeWire provides it, each interface input
# arrives on its own port, and nothing is remixed or resampled on the way.
if (UNIX AND NOT APPLE)
   option(SPIFFY_JACK  "Capture through JACK (or PipeWire's JACK)" ON)
   option(SPIFFY_PULSE "Capture through PulseAudio" OFF)
   option(SPIFFY_ALSA  "Capture through ALSA directly" OFF)
   set(RTAUDIO_API_JACK  ${SPIFFY_JACK}  CACHE BOOL "" FORCE)
   set(RTAUDIO_API_PULSE ${SPIFFY_PULSE} CACHE BOOL "" FORCE)
   set(RTAUDIO_API_ALSA  ${SPIFFY_ALSA}  CACHE BOOL "" FORCE)
   set(RTAUDIO_API_OSS   OFF CACHE BOOL "" FORCE)
endif()
# On Windows WASAPI alone, RtAudio's own default. Listing ASIO devices starts
# every ASIO driver installed, and a faulty one (ASIO4ALL's, for one) takes the
# program down with it.
set(RTAUDIO_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)     # heed BUILD_SHARED_LIBS
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)     # heed CMAKE_MSVC_RUNTIME_LIBRARY
FetchContent_Declare(rtaudio
   GIT_REPOSITORY https://github.com/thestk/rtaudio.git
   GIT_TAG 6.0.1
   GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(rtaudio)
unset(CMAKE_DEBUG_POSTFIX CACHE)

# ---- Q ----------------------------------------------------------------------
set(SPIFFY_Q_DIR "" CACHE PATH "Use this Q checkout instead of downloading one")
set(q_dir "${SPIFFY_Q_DIR}")
if (NOT q_dir)
   set(q_dir "${CMAKE_BINARY_DIR}/_deps/q-src")
   if (NOT EXISTS "${q_dir}/q_io/CMakeLists.txt")
      message(STATUS "Fetching Q v1.5.5")
      file(REMOVE_RECURSE "${q_dir}")
      execute_process(COMMAND ${GIT_EXECUTABLE} clone -q --depth 1
            --filter=blob:none --sparse --branch v1.5.5
            -c advice.detachedHead=false
            https://github.com/cycfi/Q.git "${q_dir}"
         COMMAND_ERROR_IS_FATAL ANY)
      execute_process(COMMAND ${GIT_EXECUTABLE} sparse-checkout set q_lib q_io
         WORKING_DIRECTORY "${q_dir}" COMMAND_ERROR_IS_FATAL ANY)
   endif()
endif()
add_subdirectory("${q_dir}/q_lib" q_lib)

# Q opens a device by its name alone. Windows gives an interface's inputs and
# outputs the same name and lists the outputs first, so Q would record what is
# being played. Build a copy that asks for the right direction as well.
file(READ "${q_dir}/q_io/src/audio_stream.cpp" q_stream)
set(q_by_name "if (_audio.getDeviceInfo(id).name == name)")
string(FIND "${q_stream}" "${q_by_name}" at)
if (at EQUAL -1)
   message(WARNING "Q looks devices up differently now: check that the fix in cmake/deps.cmake is still needed")
endif()
string(REPLACE "${q_by_name}"
   "if (auto const info = _audio.getDeviceInfo(id); info.name == name && (output? info.outputChannels : info.inputChannels))"
   q_stream "${q_stream}")
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/q_audio_stream.cpp" CONTENT "${q_stream}" @ONLY)

# q_io's audio half. Its own CMakeLists also builds the MIDI half, which a
# tuner has no use for and which downloads a further library.
add_library(q_audio STATIC
   "${q_dir}/q_io/src/audio_device.cpp"
   "${CMAKE_BINARY_DIR}/q_audio_stream.cpp"
)
target_include_directories(q_audio PUBLIC "${q_dir}/q_io/include")
target_link_libraries(q_audio PUBLIC libq PRIVATE rtaudio)
