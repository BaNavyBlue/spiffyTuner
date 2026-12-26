// Equal temperament against a chosen A4, and the tunings on offer.
#pragma once

#include <cmath>
#include <string>
#include <vector>

namespace spiffy
{
   constexpr double min_reference = 380, max_reference = 480, standard_reference = 440;

   struct tuning
   {
      std::string       name;
      std::vector<int>  strings;    // MIDI notes, lowest first; empty: chromatic
   };

   inline std::vector<tuning> const& tunings()
   {
      static std::vector<tuning> const all = {
         {"Chromatic",           {}}
       , {"Guitar standard",     {40, 45, 50, 55, 59, 64}}
       , {"Guitar drop D",       {38, 45, 50, 55, 59, 64}}
       , {"Guitar Eb standard",  {39, 44, 49, 54, 58, 63}}
       , {"Guitar D standard",   {38, 43, 48, 53, 57, 62}}
       , {"Guitar DADGAD",       {38, 45, 50, 55, 57, 62}}
       , {"Guitar open G",       {38, 43, 50, 55, 59, 62}}
       , {"Guitar 7-string",     {35, 40, 45, 50, 55, 59, 64}}
       , {"Bass standard",       {28, 33, 38, 43}}
       , {"Bass drop D",         {26, 33, 38, 43}}
       , {"Bass 5-string",       {23, 28, 33, 38, 43}}
       , {"Bass 6-string",       {23, 28, 33, 38, 43, 48}}
      };
      return all;
   }

   inline double note_frequency(int midi, double a4)
   {
      return a4 * std::exp2((midi - 69) / 12.0);
   }

   inline std::string note_letter(int midi, bool flats = false)
   {
      static char const* const sharp[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
      static char const* const flat[]  = {"C","Db","D","Eb","E","F","Gb","G","Ab","A","Bb","B"};
      int const i = ((midi % 12) + 12) % 12;
      return flats ? flat[i] : sharp[i];
   }

   inline int note_octave(int midi) { return midi / 12 - 1; }

   struct target
   {
      int      midi = 69;
      int      string = -1;      // index into the tuning, -1 when chromatic
      double   frequency = 440;
      double   cents = 0;        // how far the sound is above it
   };

   inline target nearest(double f, double a4, tuning const& t)
   {
      double const place = 69 + 12 * std::log2(f / a4);
      target r;
      if (t.strings.empty())
      {
         r.midi = int(std::lround(place));
      }
      else
      {
         for (int i = 0; i != int(t.strings.size()); ++i)
            if (r.string < 0 || std::abs(place - t.strings[i]) < std::abs(place - r.midi))
               r.midi = t.strings[i], r.string = i;
      }
      r.frequency = note_frequency(r.midi, a4);
      r.cents = 100 * (place - r.midi);
      return r;
   }
}
