// Draws the window to PNG files with Elements' headless host, so the UI can be
// looked at, and tested, with no display.   render <output folder>
#include "tuner_panel.hpp"
#include <elements/headless.hpp>
#include <artist/image.hpp>
#include <cstdio>
#include <filesystem>

namespace el = cycfi::elements;
namespace art = cycfi::artist;

int main(int argc, char** argv)
{
   if (argc < 2)
      return std::puts("usage: render folder"), 2;
   std::filesystem::path const out = argv[1];
   el::init_resources();

   struct shot { char const* name; double a4; char const* tuning; double hz; bool sounding; };
   int failures = 0;
   for (shot const& s : {
         shot{"idle", 440, "Chromatic", 0, false}
       , shot{"in_tune", 440, "Guitar standard", 110.02, true}
       , shot{"flat_bass", 432, "Bass 5-string", 30.10, true}
       , shot{"sharp_chromatic", 442.5, "Chromatic", 187.2, true}
       , shot{"faded_eb", 440, "Guitar Eb standard", 155.3, false}
      })
   {
      el::extent const size{900, 560};
      spiffy::settings set;
      set.reference = s.a4;
      set.tuning = s.tuning;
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

      art::image picture{size, 1};
      {
         art::offscreen_image target{picture};
         art::canvas canvas{target.context()};
         view.draw(canvas);
      }
      auto const file = out / (std::string(s.name) + ".png");
      picture.save_png(file.string());
      if (!std::filesystem::exists(file) || std::filesystem::file_size(file) < 5000)
         ++failures, std::printf("FAILED: %s\n", file.string().c_str());
   }
   return failures != 0;
}
