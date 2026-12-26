// Captures from an interface through q_io and runs the engine on it, on a
// thread of its own. The audio callback only copies samples.
#pragma once

#include "tuner_engine.hpp"
#include <q_io/audio_device.hpp>
#include <q_io/audio_stream.hpp>

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace spiffy
{
   struct input_device
   {
      int            id;
      std::string    name;
      int            channels;      // real inputs, not playback monitors
   };

   std::vector<input_device> input_devices();

   // Where to start when nothing is saved: an outboard interface, if any.
   int preferred_device(std::vector<input_device> const& devices);

   class audio_input
   {
   public:

      static constexpr int auto_channel = -1;

                     audio_input();
                     ~audio_input();
                     audio_input(audio_input const&) = delete;
      audio_input&   operator=(audio_input const&) = delete;

      // Empty when all is well, else what went wrong
      std::string    open(input_device const& device);
      void           close();

      void           channel(int c)       { _channel = c; }
      int            channel() const      { return _channel; }
      int            heard_on() const     { return _heard_on; }
      reading        latest() const;

   private:

      class stream;

      void           push(float const* const* in, int channels, std::size_t frames);
      void           analyse(std::stop_token stop, double sps);

      static constexpr std::size_t ring_size = 1 << 16;

      std::unique_ptr<stream>       _stream;
      std::jthread                  _worker;
      std::array<float, ring_size>  _ring{};
      std::atomic<std::size_t>      _written{0};
      std::atomic<std::size_t>      _read{0};
      std::atomic<int>              _channel{auto_channel};
      std::atomic<int>              _heard_on{0};
      std::vector<float>            _peaks;        // the callback's own
      mutable std::mutex            _mutex;
      reading                       _latest;
   };
}
