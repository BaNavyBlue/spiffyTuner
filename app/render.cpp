// Draws the window to PNG files with Elements' headless host, so the UI can be
// looked at, and tested, with no display, and clicks through the scale
// controls.   render <output folder>
#include "tuner_panel.hpp"
#include <elements/headless.hpp>
#include <artist/image.hpp>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

namespace el = cycfi::elements;
namespace art = cycfi::artist;

namespace
{
   el::extent const size{900, 630};

   void save(el::view& view, std::filesystem::path const& file)
   {
      art::image picture{size, 2};      // sharp on dense screens, and in the README
      {
         art::offscreen_image target{picture};
         art::canvas canvas{target.context()};
         view.draw(canvas);
      }
      picture.save_png(file.string());
   }

   void click(el::view& view, el::point at)
   {
      el::headless::cursor_pos(view, at);
      view.cursor(at, el::cursor_tracking::hovering);
      for (bool down : {true, false})
      {
         view.click({down, 1, el::mouse_button::left, 0, at});
         view.poll();
      }
   }

   // The buttons either side of the scale, and a choice from its menu
   int click_through(std::filesystem::path const& out)
   {
      int failures = 0;
      spiffy::settings set;
      el::view view{size};
      spiffy::tuner_panel panel{view, set, {{"Focusrite Scarlett 6i6", 3}}, 0};
      el::headless::open(view);
      save(view, out / "clicks.png");     // drawing lays it out

      auto expect = [&](int divisions, char const* after)
      {
         int const saved = spiffy::settings::load().divisions;
         if (set.divisions != divisions || saved != divisions)
            ++failures, std::printf("FAILED: %s gave %d-EDO, saved %d, not %d\n", after, set.divisions, saved, divisions);
      };
      el::point const less{341, 537}, menu{465, 537}, more{589, 537};
      click(view, more);
      expect(13, "+1");
      click(view, less);
      click(view, less);
      expect(11, "-1 twice");
      for (int i = 0; i != 10; ++i)
         click(view, less);
      expect(spiffy::min_divisions, "-1 past the least");
      click(view, menu);
      save(view, out / "scale_menu.png");
      click(view, {463, 304});
      expect(24, "the menu's quarter tones");
      return failures;
   }
}

int main(int argc, char** argv)
{
   if (argc < 2)
      return std::puts("usage: render folder"), 2;
   std::filesystem::path const out = argv[1];
   el::init_resources();

   // Not the user's own settings
#ifdef _WIN32
   _putenv_s("XDG_CONFIG_HOME", out.string().c_str());
#else
   setenv("XDG_CONFIG_HOME", std::filesystem::absolute(out).c_str(), 1);
#endif

   struct shot { char const* name; double a4; char const* tuning; double hz; bool sounding; int divisions = 12; };
   int failures = 0;
   for (shot const& s : {
         shot{"idle", 440, "Chromatic", 0, false}
       , shot{"in_tune", 440, "Guitar standard", 110.02, true}
       , shot{"flat_bass", 432, "Bass 5-string", 30.10, true}
       , shot{"sharp_chromatic", 442.5, "Chromatic", 187.2, true}
       , shot{"faded_eb", 440, "Guitar Eb standard", 155.3, false}
       , shot{"quarter_sharp", 440, "Chromatic", 226.6, true, 24}
       , shot{"quarter_flat", 440, "Chromatic", 142.7, true, 24}
       , shot{"edo19_guitar", 440, "Guitar standard", 82.0, true, 19}
       , shot{"edo53_ups", 440, "Chromatic", 268.9, true, 53}
      })
   {
      spiffy::settings set;
      set.reference = s.a4;
      set.tuning = s.tuning;
      set.divisions = s.divisions;
      el::view view{size};
      spiffy::tuner_panel panel{view, set, {{"Focusrite Scarlett 6i6 Analog Surround 2.1", 3}}, 0};
      el::headless::open(view);

      spiffy::reading r;
      r.level_db = s.hz ? -18 : -65;
      r.frequency = s.hz;
      r.active = s.hz > 0;
      r.note = 1;
      for (int i = 0; i != 30; ++i)
         panel.update(r, 0.016);
      if (!s.sounding)
         for (r.active = false; r.level_db > -60; r.level_db -= 1)
            panel.update(r, 0.016);

      auto const file = out / (std::string(s.name) + ".png");
      save(view, file);
      if (!std::filesystem::exists(file) || std::filesystem::file_size(file) < 5000)
         ++failures, std::printf("FAILED: %s\n", file.string().c_str());
   }
   failures += click_through(out);
   return failures != 0;
}
