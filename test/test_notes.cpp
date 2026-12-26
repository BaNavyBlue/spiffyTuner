// Scales, spelling and tunings.
#include "notes.hpp"
#include <cstdio>

using namespace spiffy;
int failures = 0;

void same(std::string const& got, std::string const& want, std::string const& what)
{
   if (got != want)
      ++failures, std::printf("FAILED %s:\n   got  %s\n   want %s\n", what.c_str(), got.c_str(), want.c_str());
}

void close_to(double got, double want, double by, std::string const& what)
{
   if (!(std::abs(got - want) <= by))
      ++failures, std::printf("FAILED %s: got %.6f, want %.6f\n", what.c_str(), got, want);
}

// One octave up from C4
std::string octave(int n, bool flats = false)
{
   edo const e{n};
   std::string s;
   int const c = e.position({'C', 0, 0, 4});
   for (int i = 0; i != n; ++i)
   {
      auto name = e.text(e.spell(c + i, flats));
      s += (i ? " " : "") + name.substr(0, name.size() - 1);
   }
   return s;
}

int main()
{
   // The names these scales go by
   same(octave(12), "C C# D D# E F F# G G# A A# B", "12");
   same(octave(12, true), "C Db D Eb E F Gb G Ab A Bb B", "12 in flats");
   same(octave(24), "C C½# C# D½b D D½# D# E½b E E½# F F½# F# G½b G G½# G# A½b A A½# A# B½b B B½#", "24");
   same(octave(19), "C C# Db D D# Eb E E# F F# Gb G G# Ab A A# Bb B B#", "19");
   same(octave(17), "C Db C# D Eb D# E F Gb F# G Ab G# A Bb A# B", "17");
   same(octave(31), "C C½# C# Db D½b D D½# D# Eb E½b E E½# F½b F F½# F# Gb G½b G G½# G# Ab A½b A A½# A# Bb B½b B B½# C½b", "31");
   same(octave(26), "C C# ^C# Db D D# ^D# Eb E E# Fb F F# ^F# Gb G G# ^G# Ab A A# ^A# Bb B B# Cb", "26");
   same(octave(53).substr(0, 41), "C ^C ^^C vDb Db C# ^C# vvD vD D ^D ^^D vE", "53, the first steps");
   same(edo{53}.text(edo{53}.spell(edo{53}.position({'C', 0, 0, 4}) + 3)), "vDb4", "53, step 3");

   // Frequencies known from elsewhere: quarter tones above A4, 19-EDO's E
   auto const& any = tunings().front();
   close_to(nearest(452.9, 440, edo{24}, any).frequency, 440 * std::pow(2, 1 / 24.0), 1e-9, "A half sharp");
   same(edo{24}.text(nearest(452.9, 440, edo{24}, any).name), "A½#4", "A half sharp's name");
   close_to(nearest(452.9, 440, edo{24}, any).cents, 1200 * std::log2(452.9 / 452.8929841), 1e-4, "cents off a quarter tone");

   for (auto const& t : tunings())
      for (auto const& s : t.strings)
      {
         // In 12 and 24 the strings are where they always were
         int const midi = 69 + edo{12}.position(s);
         for (int n : {12, 24})
         {
            auto const r = nearest(442 * std::exp2((midi - 69) / 12.0), 442, edo{n}, t);
            close_to(r.cents, 0, 1e-9, t.name + " in " + std::to_string(n));
            same(edo{n}.text(r.name), edo{n}.text(s), t.name + " string name");
         }
      }
   {
      // Fourths between a guitar's strings are the scale's own: 8 steps of 19
      auto const& guitar = tunings()[1];
      same(guitar.name, "Guitar standard", "tuning order");
      close_to(nearest(82, 440, edo{19}, guitar).frequency, 110 * std::pow(2, -8 / 19.0), 1e-9, "19-EDO low E");
      close_to(nearest(146, 440, edo{19}, guitar).frequency, 110 * std::pow(2, 8 / 19.0), 1e-9, "19-EDO D");
   }

   // In every scale each step has a name that leads back to it, unlike its
   // neighbours' names, and no sound is further than half a step from a note
   for (int n = min_divisions; n <= max_divisions; ++n)
   {
      edo const e{n};
      for (int step = -5 * n; step <= 2 * n; ++step)
      {
         auto const name = e.spell(step);
         std::string const where = std::to_string(n) + "-EDO step " + std::to_string(step);
         close_to(e.position(name), step, 0, where);
         if (e.text(name) == e.text(e.spell(step + 1)))
            same("two steps called " + e.text(name), "one", where);
         double const f = 440 * std::exp2((step + 0.49) / n);
         auto const r = nearest(f, 440, e, any);
         close_to(r.step, step, 0, where + " and a bit");
         close_to(r.cents, 0.49 * 1200 / n, 1e-6, where + ", cents");
      }
   }
   std::puts(failures ? "FAILED" : "ok");
   return failures != 0;
}
