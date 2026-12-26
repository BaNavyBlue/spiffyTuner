#include "audio_input.hpp"
#include "tuner_panel.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

#if defined(_WIN32)
#include <io.h>
#include <windows.h>
#elif defined(__APPLE__)
#include "microphone.hpp"
#endif

namespace el = cycfi::elements;
using namespace std::chrono_literals;

namespace
{
#if defined(_WIN32)
   // A windowed program is given no terminal. Borrow the one it was started
   // from, unless the output already goes to a file or a pipe.
   class terminal
   {
   public:
      terminal()
      {
         if (_fileno(stdout) >= 0 || !AttachConsole(ATTACH_PARENT_PROCESS))
            return;
         _was = GetConsoleOutputCP();
         SetConsoleOutputCP(CP_UTF8);        // device names
         std::freopen("CONOUT$", "w", stdout);
         std::puts("");                      // off the prompt's line
      }

      ~terminal()
      {
         std::fflush(stdout);
         if (_was)
            SetConsoleOutputCP(_was);
      }

   private:
      UINT _was = 0;
   };
#else
   struct terminal { terminal() {} };
#endif

   int index_of(std::vector<spiffy::input_device> const& devices, std::string const& name)
   {
      auto i = std::find_if(devices.begin(), devices.end(), [&](auto const& d) { return d.name == name; });
      return i == devices.end() ? spiffy::preferred_device(devices) : int(i - devices.begin());
   }

   // Without a window: readings on the terminal, for checking a setup
   int run_in_terminal(double seconds)
   {
      auto const saved = spiffy::settings::load();
      auto const devices = spiffy::input_devices();
      for (auto const& d : devices)
         std::printf("input: %s, %d channel(s)\n", d.name.c_str(), d.channels);
      int const chosen = index_of(devices, saved.device);
      if (chosen < 0)
         return std::puts("no audio input found"), 1;
#if defined(__APPLE__)
      // The terminal is what macOS holds to account here, not the tuner
      if (auto const mic = spiffy::microphone_access(); mic == spiffy::microphone::refused)
         return std::puts("macOS keeps the microphone from this terminal: allow it in System Settings, Privacy & Security, Microphone"), 1;
      else if (mic == spiffy::microphone::undecided)
         std::puts("macOS is asking whether this terminal may use the microphone"), std::fflush(stdout);
#endif
      static spiffy::audio_input input;
      input.channel(saved.channel);
      if (auto const error = input.open(devices[chosen]); !error.empty())
         return std::printf("%s\n", error.c_str()), 1;
      spiffy::edo const scale{saved.divisions};
      std::printf("listening to %s, A4 = %.1f Hz, %s\n", devices[chosen].name.c_str(), saved.reference, scale.name().c_str());
      for (double t = 0; t < seconds; t += 0.25)
      {
         std::this_thread::sleep_for(250ms);
         auto const r = input.latest();
         if (r.active)
         {
            auto const n = spiffy::nearest(r.frequency, saved.reference, scale, spiffy::tunings().front());
            std::printf("input %d  %6.1f dBFS  %-6s  %9.3f Hz  %+7.2f cents\n", input.heard_on() + 1, r.level_db,
               scale.text(n.name).c_str(), r.frequency, n.cents);
         }
         else
            std::printf("input %d  %6.1f dBFS\n", input.heard_on() + 1, r.level_db);
         std::fflush(stdout);
      }
      return 0;
   }

   class tuner_app : public el::app
   {
   public:

      tuner_app()
       : el::app{"spiffyTuner"}
       , _settings{spiffy::settings::load()}
       , _devices{spiffy::input_devices()}
       , _window{name(), el::window::standard, el::rect{40, 40, 960, 670}}
       , _view{_window}
       , _panel{_view, _settings, sources(), index_of(_devices, _settings.device)}
      {
         _window.on_close = [this] { stop(); };
         _panel.on_source = [this](int i) { listen(i); };
         _panel.on_channel = [this](int c) { _input.channel(c); };
         listen(index_of(_devices, _settings.device));
         _then = std::chrono::steady_clock::now();
         tick();
      }

   private:

      std::vector<spiffy::tuner_panel::source> sources() const
      {
         std::vector<spiffy::tuner_panel::source> s;
         for (auto const& d : _devices)
            s.push_back({d.name, d.channels});
         return s;
      }

      void listen(int device)
      {
         if (device < 0)
            return _panel.message("No audio input found");
#if defined(__APPLE__)
         _wanted = device;
         switch (spiffy::microphone_access())
         {
            case spiffy::microphone::allowed:
               break;
            case spiffy::microphone::undecided:
               _panel.message("May spiffyTuner listen?", "macOS is asking");
               return spiffy::ask_for_microphone([this] { listen(_wanted); });
            case spiffy::microphone::refused:
               return _panel.message("macOS is not letting spiffyTuner listen"
                , "Allow it in System Settings, under Privacy & Security, Microphone");
         }
#endif
         _input.channel(_settings.channel);
         _panel.message(_input.open(_devices[device]));
      }

      void tick()
      {
         auto const now = std::chrono::steady_clock::now();
         double const dt = std::chrono::duration<double>(now - _then).count();
         _then = now;
         _panel.update(_input.latest(), std::min(dt, 0.1));
         _panel.heard_on(_input.heard_on());
         _view.post(frame, [this] { tick(); });
      }

      // Elements looks at its timers every 15.6 ms on Windows, so a wait of 16
      // would last two looks, and halve the frame rate
#if defined(_WIN32)
      static constexpr auto frame = 8ms;
#else
      static constexpr auto frame = 16ms;
#endif

      spiffy::settings                    _settings;
      std::vector<spiffy::input_device>   _devices;
      el::window                          _window;
      el::view                            _view;
      spiffy::tuner_panel                 _panel;
      spiffy::audio_input                 _input;
#if defined(__APPLE__)
      int                                 _wanted = -1;     // once macOS allows it
#endif
      std::chrono::steady_clock::time_point _then;
   };
}

int main(int argc, char** argv)
{
   if (argc > 1)
   {
      terminal const out;
      if (!std::strcmp(argv[1], "--listen"))
         return run_in_terminal(argc > 2 ? std::atof(argv[2]) : 30);
      return std::puts("usage: spiffyTuner [--listen [seconds]]"), 2;
   }
   el::init_resources();
   tuner_app app;
   app.run();
   return 0;
}
