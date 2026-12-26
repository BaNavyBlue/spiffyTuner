#include "audio_input.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace spiffy
{
   class audio_input::stream : public q::audio_stream
   {
   public:
      stream(audio_input& owner, q::audio_device const& device, int channels)
       : q::audio_stream(device, channels, 0), _owner{owner}, _in(channels)
      {}

      ~stream() override { stop(); }

      void process(in_channels const& in) override
      {
         for (std::size_t c = 0; c != _in.size(); ++c)
            _in[c] = in[c].begin();
         _owner.push(_in.data(), int(_in.size()), in.frames.size());
      }

   private:
      audio_input&               _owner;
      std::vector<float const*>  _in;
   };

   std::vector<input_device> input_devices()
   {
      std::vector<input_device> result;
#if defined(_WIN32)
      // Windows lists what records apart from what plays, so nothing tells an
      // interface from a webcam. The input chosen in its sound settings does.
      if (auto const d = q::audio_device::get(q::audio_device::default_id); d.input_channels() > 0)
         result.push_back({d.id(), "Windows default", int(d.input_channels())});
#endif
      for (auto const& d : q::audio_device::list())
      {
         int in = int(d.input_channels());
#if defined(__linux__)
         // PipeWire's JACK also lists, after a device's inputs, one monitor
         // for each of its outputs: what is being played, not what is played in.
         if (int const out = int(d.output_channels()); in > out)
            in -= out;
#endif
         if (in > 0)
            result.push_back({d.id(), d.name(), in});
      }
      return result;
   }

   int preferred_device(std::vector<input_device> const& devices)
   {
      if (!devices.empty() && devices.front().id == q::audio_device::default_id)
         return 0;
      for (std::size_t i = 0; i != devices.size(); ++i)
         if (devices[i].name.find("Built-in") == std::string::npos
            && q::audio_device::get(devices[i].id).output_channels() > 0)
            return int(i);
      return devices.empty() ? -1 : 0;
   }

   audio_input::audio_input() = default;
   audio_input::~audio_input() { close(); }

   std::string audio_input::open(input_device const& device)
   {
      close();
      _peaks.assign(device.channels, 0.0f);
      _heard_on = 0;
      _written = _read = 0;
      _stream = std::make_unique<stream>(*this, q::audio_device::get(device.id), device.channels);
      if (!_stream->is_valid())
      {
         std::string why = _stream->error();
         _stream.reset();
         return why.empty() ? "The input could not be opened." : why;
      }
      double const sps = _stream->sampling_rate();
      _worker = std::jthread([this, sps](std::stop_token stop) { analyse(stop, sps); });
      _stream->start();
      return {};
   }

   void audio_input::close()
   {
      _stream.reset();
      if (_worker.joinable())
      {
         _worker.request_stop();
         _worker.join();
      }
      std::lock_guard lock{_mutex};
      _latest = {};
   }

   reading audio_input::latest() const
   {
      std::lock_guard lock{_mutex};
      return _latest;
   }

   // The audio thread: no locks, no allocation
   void audio_input::push(float const* const* in, int channels, std::size_t frames)
   {
      int c = _channel;
      if (c < 0 || c >= channels)
      {
         // Listen where it is loudest, and stay there unless another input
         // is clearly louder
         float const fade = std::exp(-float(frames) / 12000);
         for (int i = 0; i != channels; ++i)
         {
            float peak = _peaks[i] * fade;
            for (std::size_t j = 0; j != frames; ++j)
               peak = std::max(peak, std::abs(in[i][j]));
            _peaks[i] = peak;
         }
         c = std::min(int(_heard_on), channels - 1);
         int const loudest = int(std::max_element(_peaks.begin(), _peaks.end()) - _peaks.begin());
         if (_peaks[loudest] > 0.001f && _peaks[loudest] > _peaks[c] * 4)
            c = loudest;
      }
      _heard_on = c;

      std::size_t const w = _written.load(std::memory_order_relaxed);
      if (w + frames - _read.load(std::memory_order_acquire) > ring_size)
         return;     // the analysis has stalled; drop rather than overwrite
      for (std::size_t j = 0; j != frames; ++j)
         _ring[(w + j) % ring_size] = in[c][j];
      _written.store(w + frames, std::memory_order_release);
   }

   void audio_input::analyse(std::stop_token stop, double sps)
   {
      tuner_engine engine{sps};
      std::array<float, 256> block;
      while (!stop.stop_requested())
      {
         std::size_t r = _read.load(std::memory_order_relaxed);
         std::size_t const ready = _written.load(std::memory_order_acquire) - r;
         if (ready < block.size())
         {
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
            continue;
         }
         for (auto& s : block)
            s = _ring[r++ % ring_size];
         _read.store(r, std::memory_order_release);
         if (engine.process(block.data(), block.size()))
         {
            std::lock_guard lock{_mutex};
            _latest = engine.current();
         }
      }
   }
}
