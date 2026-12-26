// Equal divisions of the octave (EDO) against a chosen A4, how their notes
// are spelled, and the tunings on offer.
#pragma once

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace spiffy
{
   constexpr double min_reference = 380, max_reference = 480, standard_reference = 440;
   constexpr int min_divisions = 5, max_divisions = 72, standard_divisions = 12;

   struct note_name
   {
      char  letter = 'A';
      int   accidental = 0;      // 1 sharp, -1 flat
      int   ups = 0;             // single steps above (or, negative, below) that
      int   octave = 4;

      bool operator==(note_name const&) const = default;
   };

   // Notes are placed as notation has them, by fifths: C G D A E B are a
   // fifth apart, F a fifth under C, and a sharp raises by seven fifths less
   // four octaves. With the EDO's own best fifth this gives 12, 17, 19, 24, 31
   // and so on their usual names. Steps without one are counted up or down
   // from a neighbour ("ups and downs" notation).
   class edo
   {
   public:

      explicit edo(int divisions = standard_divisions)
       : _n{std::clamp(divisions, min_divisions, max_divisions)}
       , _fifth{int(std::lround(_n * std::log2(1.5)))}
       , _sharp{7 * _fifth - 4 * _n}
      {}

      int      divisions() const    { return _n; }
      double   step_cents() const   { return 1200.0 / _n; }

      // One step is half a sharp: quarter tones, as in 24 and 31
      bool     has_halves() const   { return _sharp == 2; }

      // Steps above A4
      int position(note_name const& n) const
      {
         return natural(n.letter) - natural('A') + n.accidental * _sharp + n.ups + (n.octave - 4) * _n;
      }

      note_name spell(int step, bool flats = false) const
      {
         note_name best;
         int least = INT_MAX;
         int const about = 4 + int(std::floor(double(step + natural('A')) / _n));
         for (int octave = about - 1; octave <= about + 1; ++octave)
            for (char letter : {'C', 'D', 'E', 'F', 'G', 'A', 'B'})
               for (int accidental : {0, 1, -1})
               {
                  if (accidental && _sharp <= 0)
                     continue;      // sharps that do not raise only confuse
                  note_name n{letter, accidental, 0, octave};
                  n.ups = step - position(n);
                  // Fewest ups first, then naturals, then the preferred
                  // accidental, then up rather than down. E#, Fb, B# and Cb
                  // only where a sharp is the single step, as in 19.
                  bool const odd = (accidental > 0 && (letter == 'E' || letter == 'B'))
                     || (accidental < 0 && (letter == 'F' || letter == 'C'));
                  int const cost = std::abs(n.ups) * 16 + (accidental ? 4 : 0)
                     + (accidental == (flats ? 1 : -1) ? 2 : 0) + (n.ups < 0 ? 1 : 0)
                     + (odd ? _sharp == 1 ? 3 : 14 : 0);
                  if (cost < least)
                     least = cost, best = n;
               }
         return best;
      }

      // Drawn with a half sharp or half flat sign: 1 or -1
      int half(note_name const& n) const
      {
         return has_halves() && n.accidental == 0 && std::abs(n.ups) == 1 ? n.ups : 0;
      }

      std::string text(note_name const& n) const
      {
         std::string s;
         if (int const h = half(n))
            s = n.letter + std::string(h > 0 ? "\u00bd#" : "\u00bdb");
         else
            s = std::string(std::abs(n.ups), n.ups > 0 ? '^' : 'v') + n.letter
               + (n.accidental > 0 ? "#" : n.accidental < 0 ? "b" : "");
         return s + std::to_string(n.octave);
      }

      std::string name() const
      {
         return std::to_string(_n) + "-EDO" + (_n == 12 ? " (standard)" : _n == 24 ? " (quarter tones)" : "");
      }

   private:

      int natural(char letter) const      // steps above the C below
      {
         switch (letter)
         {
            case 'C': return 0;
            case 'D': return 2 * _fifth - _n;
            case 'E': return 4 * _fifth - 2 * _n;
            case 'F': return _n - _fifth;
            case 'G': return _fifth;
            case 'A': return 3 * _fifth - _n;
            default:  return 5 * _fifth - 2 * _n;
         }
      }

      int   _n, _fifth, _sharp;
   };

   struct tuning
   {
      std::string             name;
      std::vector<note_name>  strings;    // lowest first; empty: any note

      tuning() = default;
      tuning(std::string name_, std::string const& notes) : name{std::move(name_)}
      {
         std::istringstream in{notes};
         for (std::string s; in >> s;)
            strings.push_back({s[0], s[1] == 'b' ? -1 : s[1] == '#' ? 1 : 0, 0, s.back() - '0'});
      }
   };

   inline std::vector<tuning> const& tunings()
   {
      static std::vector<tuning> const all = {
         {"Chromatic",           ""}
       , {"Guitar standard",     "E2 A2 D3 G3 B3 E4"}
       , {"Guitar drop D",       "D2 A2 D3 G3 B3 E4"}
       , {"Guitar Eb standard",  "Eb2 Ab2 Db3 Gb3 Bb3 Eb4"}
       , {"Guitar D standard",   "D2 G2 C3 F3 A3 D4"}
       , {"Guitar DADGAD",       "D2 A2 D3 G3 A3 D4"}
       , {"Guitar open G",       "D2 G2 D3 G3 B3 D4"}
       , {"Guitar 7-string",     "B1 E2 A2 D3 G3 B3 E4"}
       , {"Bass standard",       "E1 A1 D2 G2"}
       , {"Bass drop D",         "D1 A1 D2 G2"}
       , {"Bass 5-string",       "B0 E1 A1 D2 G2"}
       , {"Bass 6-string",       "B0 E1 A1 D2 G2 C3"}
      };
      return all;
   }

   struct target
   {
      int         step = 0;         // above A4
      note_name   name;
      int         string = -1;      // index into the tuning, -1 when any note goes
      double      frequency = 440;
      double      cents = 0;        // how far the sound is above it
   };

   // The nearest note of the scale, or the nearest string of the tuning, whose
   // open strings are the scale's own notes of those names.
   inline target nearest(double f, double a4, edo const& scale, tuning const& t)
   {
      double const place = scale.divisions() * std::log2(f / a4);
      target r;
      if (t.strings.empty())
      {
         r.step = int(std::lround(place));
         r.name = scale.spell(r.step);
      }
      else
      {
         for (int i = 0; i != int(t.strings.size()); ++i)
         {
            int const step = scale.position(t.strings[i]);
            if (r.string < 0 || std::abs(place - step) < std::abs(place - r.step))
               r.step = step, r.string = i, r.name = t.strings[i];
         }
      }
      r.frequency = a4 * std::exp2(double(r.step) / scale.divisions());
      r.cents = scale.step_cents() * (place - r.step);
      return r;
   }
}
