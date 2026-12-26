// What is remembered between runs, as key=value lines.
#pragma once

#include "notes.hpp"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace spiffy
{
   struct settings
   {
      double         reference = standard_reference;
      int            divisions = standard_divisions;     // of the octave
      std::string    tuning = "Chromatic";
      std::string    device;
      int            channel = -1;        // automatic

      static std::filesystem::path path()
      {
         namespace fs = std::filesystem;
         if (char const* p = std::getenv("XDG_CONFIG_HOME"); p && *p)
            return fs::path(p) / "spiffyTuner" / "settings";
         if (char const* p = std::getenv("APPDATA"); p && *p)
            return fs::path(p) / "spiffyTuner" / "settings";
         if (char const* p = std::getenv("HOME"); p && *p)
            return fs::path(p) / ".config" / "spiffyTuner" / "settings";
         return {};
      }

      static settings load()
      {
         settings s;
         std::ifstream in(path());
         for (std::string l; std::getline(in, l);)
         {
            auto const eq = l.find('=');
            if (eq == std::string::npos)
               continue;
            std::string const key = l.substr(0, eq), value = l.substr(eq + 1);
            try
            {
               if (key == "reference")
                  s.reference = std::clamp(std::stod(value), min_reference, max_reference);
               else if (key == "divisions")
                  s.divisions = std::clamp(std::stoi(value), min_divisions, max_divisions);
               else if (key == "tuning")
                  s.tuning = value;
               else if (key == "device")
                  s.device = value;
               else if (key == "channel")
                  s.channel = std::stoi(value);
            }
            catch (std::exception const&) {}    // a damaged line keeps its default
         }
         return s;
      }

      void save() const
      {
         auto const p = path();
         if (p.empty())
            return;
         std::error_code ignored;
         std::filesystem::create_directories(p.parent_path(), ignored);
         std::ofstream(p) << "reference=" << reference << "\ndivisions=" << divisions << "\ntuning=" << tuning
            << "\ndevice=" << device << "\nchannel=" << channel << '\n';
      }
   };
}
