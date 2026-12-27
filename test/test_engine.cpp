// The engine against strings whose pitch is known exactly.
//   test_engine accuracy|hum|notes|gate      checks, used by ctest
//   test_engine file.f32 rate [all]          readings from a raw recording
#include "tuner_engine.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <thread>
#include <utility>

using spiffy::tuner_engine;
constexpr double two_pi = 6.283185307179586;
double cents(double a, double b) { return 1200 * std::log2(a / b); }

// The standard's own distributions differ from one library to the next. These
// draw the same everywhere, so every platform is tested on the same strings;
// the numbers are those libstdc++ gives.
struct uniform
{
   double operator()(std::mt19937& g)
   {
      double const low = g(), high = g();
      return (low + high * 0x1p32) / 0x1p64;
   }
};

struct gaussian
{
   double operator()(std::mt19937& g)
   {
      if (std::exchange(ready, false))
         return spare;
      double x, y, r;
      do
      {
         x = 2 * u(g) - 1;
         y = 2 * u(g) - 1;
         r = x * x + y * y;
      }
      while (r > 1 || r == 0);
      double const m = std::sqrt(-2 * std::log(r) / r);
      spare = x * m;
      ready = true;
      return y * m;
   }

   uniform  u;
   double   spare = 0;
   bool     ready = false;
};

struct string_model { char const* name; double f, B; };
string_model const strings[] = {
   {"B0 bass", 30.868, 1.5e-4}, {"E1 bass", 41.203, 1.2e-4}, {"A1 bass", 55.000, 1.0e-4}
 , {"D2 bass", 73.416, 1.0e-4}, {"G2 bass", 97.999, 1.2e-4}, {"B1 7str", 61.735, 1.8e-4}
 , {"E2 gtr", 82.407, 1.2e-4}, {"A2 gtr", 110.00, 0.9e-4}, {"D3 gtr", 146.83, 0.8e-4}
 , {"G3 gtr", 196.00, 2.0e-4}, {"B3 gtr", 246.94, 1.0e-4}, {"E4 gtr", 329.63, 0.5e-4}
 , {"E6 fret24", 1318.5, 2.0e-4}
};

struct tone { std::vector<float> x; double truth; };

tone pluck(string_model const& s, double sps, double secs, double snr, double hum_db, double level, unsigned seed)
{
   std::mt19937 g(seed);
   uniform u;
   gaussian gauss;
   double const f0 = s.f * std::exp2((u(g) - 0.5) * 60 / 1200);
   double const pick = 0.10 + 0.14 * u(g), coil = 0.08 + 0.15 * u(g);
   std::vector<double> x(std::size_t(sps * secs));
   for (int k = 1; k <= 30; ++k)
   {
      double const f = k * f0 * std::sqrt(1 + s.B * k * k);
      if (f > 7000)
         break;
      double const a = std::sin(two_pi / 2 * k * pick) * std::sin(two_pi / 2 * k * coil) / k;
      double const tau = 4 / (1 + 0.25 * k), ph = two_pi * u(g);
      for (std::size_t i = 0; i != x.size(); ++i)
         x[i] += a * std::exp(-(i / sps) / tau) * std::sin(two_pi * f * i / sps + ph);
   }
   double peak = 0;
   for (double v : x) peak = std::max(peak, std::abs(v));
   std::size_t const lead = std::size_t(sps * 0.3);      // idle first
   double const nz = level * std::pow(10, -snr / 20), hum = level * std::pow(10, hum_db / 20);
   tone t{std::vector<float>(lead + x.size()), f0 * std::sqrt(1 + s.B)};
   for (std::size_t i = 0; i != t.x.size(); ++i)
      t.x[i] = float((i < lead ? 0 : x[i - lead] * level / peak) + nz * gauss(g)
         + hum * std::sin(two_pi * 60 * i / sps));
   return t;
}

struct result { double mean = 0, rms = 0, worst = 0, coarse_rms = 0, first = -1; int n = 0, silent = 0; };

// Errors from half a second after the pick to three seconds after
result run(tone const& t, double sps)
{
   tuner_engine e{sps};
   result r;
   for (std::size_t i = 0; i + 256 <= t.x.size(); i += 256)
   {
      if (!e.process(t.x.data() + i, 256))
         continue;
      double const at = (i + 256) / sps - 0.3;
      bool const ok = e.current().active;
      double const err = ok ? cents(e.current().frequency, t.truth) : 0;
      if (ok && r.first < 0 && std::abs(err) < 2)
         r.first = at;
      if (at < 0.5 || at > 3)
         continue;
      if (!ok) { ++r.silent; continue; }
      ++r.n; r.mean += err; r.rms += err * err; r.worst = std::max(r.worst, std::abs(err));
      double const c = cents(e.coarse(), t.truth); r.coarse_rms += c * c;
   }
   if (r.n) { r.mean /= r.n; r.rms = std::sqrt(r.rms / r.n); r.coarse_rms = std::sqrt(r.coarse_rms / r.n); }
   return r;
}

int failures = 0;
void check(bool ok, std::string const& what) { if (!ok) { ++failures; std::printf("FAILED: %s\n", what.c_str()); } }

template <typename F>
void in_parallel(std::size_t jobs, F&& job)
{
   std::atomic<std::size_t> next{0};
   std::vector<std::thread> pool;
   for (int i = 0; i != 4; ++i)
      pool.emplace_back([&] { for (std::size_t j; (j = next++) < jobs;) job(j); });
   for (auto& t : pool) t.join();
}

// limits, in cents, are for the worst single reading of all takes of a string
void table(char const* title, double snr, double hum, double level, double sps, double limit_low, double limit)
{
   constexpr int takes = 6;
   std::size_t const count = std::size(strings);
   std::vector<result> all(count * takes);
   in_parallel(all.size(), [&](std::size_t j)
   {
      all[j] = run(pluck(strings[j / takes], sps, 3.2, snr, hum, level, unsigned(j + 1)), sps);
   });

   std::printf("\n%s\n%-10s %8s %8s %8s %9s %8s %7s\n", title, "string", "mean c", "rms c", "worst c", "BACF rms", "first s", "gaps");
   for (std::size_t s = 0; s != count; ++s)
   {
      result m; int gaps = 0; double first = 0; bool locked = true;
      for (int k = 0; k != takes; ++k)
      {
         auto const& r = all[s * takes + k];
         m.mean += r.mean / takes; m.rms += r.rms * r.rms / takes; m.coarse_rms += r.coarse_rms * r.coarse_rms / takes;
         m.worst = std::max(m.worst, r.worst); gaps += r.silent; first = std::max(first, r.first); locked &= r.first >= 0;
      }
      std::printf("%-10s %8.3f %8.3f %8.3f %9.2f %8.2f %7d\n", strings[s].name, m.mean, std::sqrt(m.rms), m.worst, std::sqrt(m.coarse_rms), first, gaps);
      double const lim = strings[s].f < 70 ? limit_low : limit;
      check(locked && gaps == 0, std::string(strings[s].name) + " did not hold its reading");
      check(m.worst <= lim, std::string(strings[s].name) + " off by more than " + std::to_string(lim) + " cents");
   }
}

int main(int argc, char** argv)
{
   std::string const what = argc > 1 ? argv[1] : "";
   if (what == "accuracy")
   {
      table("clean, 60 dB SNR, 48 kHz", 60, -200, 0.3, 48000, 0.25, 0.1);
      table("quiet: peaks at -40 dBFS, 50 dB SNR, 44.1 kHz", 50, -200, 0.01, 44100, 0.5, 0.2);
   }
   else if (what == "hum")
      table("40 dB SNR and 60 Hz hum 40 dB down, 48 kHz", 40, -40, 0.3, 48000, 2.0, 0.5);
   else if (what == "notes")
   {
      // Six strings in a row, each picked while the last still rings a little
      double const sps = 48000; std::vector<float> x; std::vector<std::pair<double, double>> marks;
      for (int s : {6, 7, 8, 9, 10, 11})
      {
         auto t = pluck(strings[s], sps, 1.2, 60, -200, 0.3, 50 + s);
         std::size_t const from = x.size(), lead = std::size_t(0.3 * sps);
         x.insert(x.end(), t.x.begin() + (marks.empty() ? 0 : lead), t.x.end());
         marks.push_back({(from + (marks.empty() ? lead : 0)) / sps, t.truth});
      }
      tuner_engine e{sps}; std::vector<double> err(marks.size(), 1e9);
      for (std::size_t i = 0; i + 256 <= x.size(); i += 256)
      {
         e.process(x.data() + i, 256);
         for (std::size_t m = 0; m != marks.size(); ++m)
            if (std::abs((i + 256) / sps - (marks[m].first + 0.6)) < 0.003 && e.current().active)
               err[m] = cents(e.current().frequency, marks[m].second);
      }
      for (std::size_t m = 0; m != marks.size(); ++m)
      {
         std::printf("%s 0.6 s after its pick: %.3f cents\n", strings[6 + m].name, err[m]);
         check(std::abs(err[m]) < 0.5, "string change not followed");
      }

      // Jumps by an octave and a twelfth with no gap, where the coarse stage
      // holds on to the octave it was in. The second set of plucks has a low
      // note it takes for the old one, 24 cents away from a third of it.
      double const steps[][3] = {
         {82.0, 41.5, 82.3}, {110.2, 55.1, 110.4}, {61.5, 30.9, 61.9}
       , {329.0, 164.9, 330.0}, {196.5, 65.4, 196.0}, {98.1, 196.4, 98.2}
      };
      for (unsigned seed : {90, 35}) for (auto const& s : steps)
      {
         std::vector<float> y; double truth[3];
         for (int i = 0; i != 3; ++i)
         {
            auto t = pluck({"", s[i], 1.2e-4}, sps, 1.5, 60, -200, 0.3, seed + i);
            truth[i] = t.truth;
            y.insert(y.end(), t.x.begin() + (i ? int(0.3 * sps) : 0), t.x.end());
         }
         tuner_engine e2{sps}; double at[3] = {1e9, 1e9, 1e9};
         for (std::size_t i = 0; i + 256 <= y.size(); i += 256)
         {
            e2.process(y.data() + i, 256);
            for (int k = 0; k != 3; ++k)
               if (std::abs((i + 256) / sps - (0.3 + 1.5 * k + 0.9)) < 0.003 && e2.current().active)
                  at[k] = cents(e2.current().frequency, truth[k]);
         }
         std::printf("%.1f, %.1f, %.1f Hz without a gap: %.3f, %.3f, %.3f cents\n", s[0], s[1], s[2], at[0], at[1], at[2]);
         for (double c : at)
            check(std::abs(c) < 0.5, "octave jump not followed");
      }

      // A low E left to ring until its 1st, 5th and 7th partials have all but
      // gone, at levels taken from a recording: still a low E
      {
         double const level[] = {0.06, 0.9, 1.0, 0.28, 0.006, 0.02, 0.0016, 0.0025};
         tuner_engine e4{sps}; int strays = 0, shown = 0;
         std::mt19937 g(5); gaussian gauss;
         for (int b = 0; b != int(4 * sps / 256); ++b)
         {
            float x[256];
            for (int i = 0; i != 256; ++i)
            {
               double const t = (b * 256.0 + i) / sps - 0.3; double v = 0;
               for (int k = 1; t > 0 && k <= 8; ++k)
                  v += level[k - 1] * std::sin(two_pi * k * 82 * std::sqrt(1 + 1.2e-4 * k * k) * t);
               x[i] = float(0.01 * v + 1e-5 * gauss(g));
            }
            if (e4.process(x, 256) && e4.current().active)
               ++shown, strays += std::abs(cents(e4.current().frequency, 82 * std::sqrt(1 + 1.2e-4))) > 5;
         }
         std::printf("faded low E: %d readings, %d wrong\n", shown, strays);
         check(shown > 100 && strays == 0, "a faded string misread");
      }

      // A string plucked while another still rings: whichever is read, not a
      // note neither of them is playing. How the partials fall differs from one
      // pluck to the next, so many are tried, and a rare slip is allowed.
      double const pairs[][2] = {
         {82.41, 110}, {110, 146.83}, {146.83, 196}, {196, 246.94}, {246.94, 329.63}, {82.41, 123.47}, {41.2, 55}, {55, 73.42}
       , {30.87, 41.2}, {73.42, 98}, {110, 82.41}
      };
      constexpr int takes = 12;
      struct tally { int shown = 0, strays = 0; };
      std::vector<tally> tallies(std::size(pairs) * takes);
      in_parallel(tallies.size(), [&](std::size_t job)
      {
         auto const& p = pairs[job / takes]; unsigned const seed = 31 + 2 * (job % takes);
         auto a = pluck({"", p[0], 1.2e-4}, sps, 3, 60, -200, 0.3, seed), b = pluck({"", p[1], 1.2e-4}, sps, 2, 60, -200, 0.3, seed + 1);
         std::size_t const from = std::size_t(sps);
         for (std::size_t i = 0; i != b.x.size(); ++i)
            a.x[from + i] += b.x[i];
         tuner_engine e3{sps}; auto& [shown, strays] = tallies[job];
         for (std::size_t i = 0; i + 256 <= a.x.size(); i += 256)
            if (e3.process(a.x.data() + i, 256) && e3.current().active)
            {
               ++shown;
               double const f = e3.current().frequency;
               if (std::min(std::abs(cents(f, a.truth)), std::abs(cents(f, b.truth))) > 25)
                  ++strays;
            }
      });
      for (std::size_t i = 0; i != std::size(pairs); ++i)
      {
         int shown = 0, strays = 0;
         for (int k = 0; k != takes; ++k)
            shown += tallies[i * takes + k].shown, strays += tallies[i * takes + k].strays;
         std::printf("%.1f Hz ringing under %.1f Hz: %d readings, %d of neither\n", pairs[i][0], pairs[i][1], shown, strays);
         check(shown > 40 * takes && strays * 100 < shown, "a note neither string is playing");
      }
   }
   else if (what == "gate")
   {
      // Nothing but noise and steady hum: no note may appear
      for (double hum : {0.0, 0.0005, 0.003})
      {
         std::mt19937 g(7); gaussian gauss;
         tuner_engine e{48000}; int shown = 0;
         for (int b = 0; b != 48000 * 10 / 256; ++b)
         {
            float x[256];
            for (int i = 0; i != 256; ++i)
               x[i] = float(3e-5 * gauss(g) + hum * std::sin(two_pi * 60 * (b * 256.0 + i) / 48000));
            if (e.process(x, 256) && e.current().active) ++shown;
         }
         std::printf("idle input, hum amplitude %.4f: %d readings shown\n", hum, shown);
         check(shown == 0, "a reading appeared with nothing playing");
      }
   }
   else if (argc > 2)
   {
      std::ifstream f(argv[1], std::ios::binary);
      std::vector<char> raw((std::istreambuf_iterator<char>(f)), {});
      std::vector<float> x(raw.size() / 4); std::memcpy(x.data(), raw.data(), x.size() * 4);
      double const sps = std::atof(argv[2]); tuner_engine e{sps};
      for (std::size_t i = 0, n = 0; i + 256 <= x.size(); i += 256)
         if (e.process(x.data() + i, 256) && n++ % (argc > 3 ? 1 : 8) == 0 && e.current().active)
            std::printf("%6.2f s  %9.3f Hz  BACF %9.3f  B %.1e  %6.1f dBFS\n", i / sps, e.current().frequency, e.coarse(), e.current().inharmonicity, e.current().level_db);
   }
   else { std::puts("usage: test_engine accuracy|hum|notes|gate | file.f32 rate"); return 2; }
   std::puts(failures ? "\nFAILED" : "\nok");
   return failures != 0;
}
