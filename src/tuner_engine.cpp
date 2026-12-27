#include "tuner_engine.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <numeric>

namespace spiffy
{
   using namespace q::literals;
   using cpx = std::complex<double>;

   namespace
   {
      constexpr double two_pi = 2 * std::numbers::pi;
      constexpr double open_level   = 0.0010;     // -60 dBFS
      constexpr double typical_b    = 1.0e-4;     // a wound guitar or bass string
      constexpr double largest_b    = 2.0e-3;
      constexpr int    max_partials = 8;

      double cents(double a, double b) { return 1200 * std::log2(a / b); }

      double median(std::vector<double> v)
      {
         auto mid = v.begin() + v.size() / 2;
         std::nth_element(v.begin(), mid, v.end());
         return *mid;
      }

      // How long to look: long enough to separate a low string's partials and
      // to average, short enough that turning a peg shows at once.
      double window_seconds(double f)
      {
         return std::clamp(0.2 + 10 / f, 0.2, 0.5);
      }
   }

   tuner_engine::tuner_engine(double sps)
    : _sps{sps}
    , _decim{std::max(1, int(sps / 12000))}
    , _rate{sps / _decim}
    , _hp{q::frequency{lowest * 0.7}, float(sps)}
    , _lp{q::frequency{1200.0}, float(sps)}
    , _env{60_ms, float(sps)}
    , _pd{q::frequency{lowest}, q::frequency{highest}, float(sps), -40_dB}
    , _hist_len{std::size_t(_rate * 0.6)}
    , _hop{int(sps / 40)}
    , _until_measure{_hop}
    , _prior_b{typical_b}
   {
      // Windowed-sinc decimator. Linear phase, so it cannot bias a frequency.
      if (_decim > 1)
      {
         int const taps = 16 * _decim + 1;
         double const fc = 0.42 / _decim, mid = (taps - 1) / 2.0;
         double sum = 0;
         for (int i = 0; i != taps; ++i)
         {
            double const t = i - mid, w = two_pi * i / (taps - 1);
            double const sinc = t == 0 ? 2 * fc : std::sin(two_pi * fc * t) / (std::numbers::pi * t);
            _fir.push_back(sinc * (0.42 - 0.5 * std::cos(w) + 0.08 * std::cos(2 * w)));
            sum += _fir.back();
         }
         for (auto& c : _fir)
            c /= sum;
      }
      else
      {
         _fir = {1.0};
      }
      _fir_line.assign(_fir.size() * 2, 0.0f);
      _history.assign(_hist_len * 2, 0.0f);
   }

   bool tuner_engine::process(float const* in, std::size_t n)
   {
      _updated = false;
      for (std::size_t i = 0; i != n; ++i)
         sample(in[i]);
      return _updated;
   }

   void tuner_engine::sample(float s)
   {
      // ---- History for the fine stage
      _fir_line[_fir_pos] = _fir_line[_fir_pos + _fir.size()] = s;
      _fir_pos = (_fir_pos + 1) % _fir.size();
      if (_count++ % _decim == 0)
      {
         double acc = 0;
         for (std::size_t i = 0; i != _fir.size(); ++i)
            acc += _fir[i] * _fir_line[_fir_pos + i];
         _history[_hist_pos] = _history[_hist_pos + _hist_len] = float(acc);
         _hist_pos = (_hist_pos + 1) % _hist_len;
         ++_since_onset;
      }

      // ---- Gate. The idle level is learned, so hum that is always there does
      // not count as a note: it falls at once and rises half a dB a second.
      float x = _lp(_hp(s));
      double const env = _env(std::abs(x));
      if (_count < std::uint64_t(_sps * 0.2))
         _noise = env;
      else if (env < _noise)
         _noise = env;
      else if (!_open)
         _noise = std::min(0.01, std::max(_noise, 1e-7) * (1 + 0.058 / _sps));

      _level = std::max(env, _level * (1 - 2.3 / _sps));     // 20 dB a second

      double const threshold = std::max(open_level, _noise * 4);
      bool const was_open = _open;
      _open = env > (_open ? threshold * 0.4 : threshold);
      if (_open && !was_open)
         onset();

      // ---- Coarse stage, on a signal brought to a steady level
      if (_pd(_open ? float(x * 0.5 / env) : 0.0f) && _open
         && _pd.get_frequency() > 0
         && _pd.periodicity() > q::pitch_detector::min_periodicity)
         coarse_estimate(_pd.get_frequency());

      if (--_until_measure == 0)
      {
         _until_measure = _hop;
         _reading.level_db = 20 * std::log10(std::max(_level, 1e-6));
         if (_open)
            measure();
         else
            _reading.active = false;
         _updated = true;
      }
   }

   void tuner_engine::onset()
   {
      _recent.clear();
      _strays = 0;
      _misses = 0;
      _recheck = false;
      _since_onset = 0;
      _coarse = 0;
      _smooth = 0;
      _candidate = 0;
      _prior_b = typical_b;
      _pd.reset();
      _reading.active = false;
      ++_reading.note;
   }

   void tuner_engine::coarse_estimate(double f)
   {
      // Another string or fret without a gap in between, or a change of mind
      // about the octave. measure() tells which from the partials.
      if (_coarse > 0 && std::abs(cents(f, _coarse)) > 70)
      {
         if (++_strays < 4)
            return;
         _recent.clear();
         _recheck = true;
      }
      _strays = 0;
      _recent.push_back(f);
      if (_recent.size() > 9)
         _recent.erase(_recent.begin());
      _coarse = median(_recent);
   }

   void tuner_engine::measure()
   {
      if (_coarse <= 0)
         return;

      // Leave the pick's own noise out of the window
      std::size_t const skip = std::size_t(_rate * 0.012);
      if (_since_onset <= skip)
         return;
      std::size_t n = std::min(_since_onset - skip, _hist_len);
      if (n < _rate * std::max(0.06, 5 / _coarse))
         return;

      if (_recheck)
      {
         // Look at the latest moment alone. If the note is still the one on
         // show, only the coarse stage moved; otherwise measure from here on.
         std::size_t const latest = std::min(n, std::size_t(_rate * std::max(0.08, 5 / _coarse)));
         auto const now = refine(latest, _coarse);
         if (now.used == 0)
            return;
         _recheck = false;
         if (_smooth != 0 && std::abs(std::log2(now.f1) - _smooth) * 1200 > 70)
         {
            _since_onset = skip + latest;
            _smooth = 0;
            _prior_b = typical_b;
            ++_reading.note;
            n = latest;
         }
      }

      auto const r = refine(n, _coarse);
      if (r.used == 0 || std::abs(cents(r.f1, _coarse * r.scale)) > 60)
      {
         // The coarse stage takes a new note near a third of the old one, say,
         // for the old one still. When nothing fits for 0.2 s it starts afresh.
         if (++_misses == 8)
         {
            _misses = 0;
            _pd.reset();
         }
         return;
      }
      _misses = 0;
      if (r.used >= 4)
         _prior_b += 0.2 * (r.B - _prior_b);
      double const now = std::log2(r.f1);

      // A new note shows once two measurements in a row agree on it
      if (_smooth == 0 || std::abs(now - _smooth) * 1200 > 70)
      {
         bool const confirmed = std::abs(now - _candidate) * 1200 < 50;
         _candidate = now;
         if (!confirmed)
            return;
         if (_smooth != 0)
            ++_reading.note;
         _smooth = 0;
      }

      // Settle small movements, follow large ones
      double const step = std::abs(now - _smooth) * 1200;
      double const alpha = std::clamp(0.3 + 0.35 * step, 0.3, 1.0);
      _smooth = (_smooth == 0) ? now : _smooth + alpha * (now - _smooth);

      _reading.active = true;
      _reading.frequency = std::exp2(_smooth);
      _reading.inharmonicity = r.B;
   }

   ////////////////////////////////////////////////////////////////////////////
   // Fine stage
   ////////////////////////////////////////////////////////////////////////////
   tuner_engine::fit tuner_engine::refine(std::size_t available, double f) const
   {
      float const* const newest = _history.data() + _hist_pos + _hist_len;
      float const* x = newest;
      std::size_t n = 0;
      auto look_at = [&](double seconds)
      {
         n = std::min(available, std::size_t(_rate * seconds));
         x = newest - n;
      };
      look_at(window_seconds(f));

      // The phasor at `freq` in `len` samples from `p`, under a Hann window
      auto phasor = [&](float const* p, std::size_t len, double freq)
      {
         cpx const turn = std::polar(1.0, -two_pi * freq / _rate), bend = std::polar(1.0, two_pi / len);
         cpx osc{1, 0}, win{1, 0}, acc{0, 0};
         for (std::size_t i = 0; i != len; ++i)
         {
            acc += double(p[i]) * (0.5 - 0.5 * win.real()) * osc;
            osc *= turn;
            win *= bend;
         }
         return acc / double(len);
      };

      // Frequency near `guess`, from the phase advance between two Hann
      // windows `shift` samples apart. Unambiguous within rate/(2 shift).
      auto measure_at = [&](double guess, std::size_t shift, double& amplitude)
      {
         std::size_t const len = n - shift;
         double const w = two_pi * guess / _rate;
         cpx const before = phasor(x, len, guess), after = phasor(x + shift, len, guess);
         amplitude = std::abs(after);
         double const advance = std::arg(after * std::conj(before) * std::polar(1.0, -w * double(shift)));
         return guess + advance * _rate / (two_pi * shift);
      };

      // Whether a partial is a peak, or the slope of something beside it
      auto stands_out = [&](double freq, double amplitude)
      {
         double const side = 2.5 * _rate / n;
         return std::max(std::abs(phasor(x, n, freq - side)), std::abs(phasor(x, n, freq + side))) <= amplitude / 3;
      };

      // The coarse estimate can be tens of cents out, which for an upper
      // partial is many Hz. So: a short shift first, which cannot be fooled
      // by a whole turn, then a long one, which is precise.
      double explained = 0;      // share of the window's power the partials carry
      auto pass = [&](fit const& from, double fc, std::size_t shift, int count)
      {
         std::vector<partial> found;
         std::array<double, max_partials + 1> heard{};
         double strongest = 0, power = 0;
         for (int k = 1; k <= count; ++k)
         {
            double const guess = from.used
               ? k * from.f1 * std::sqrt((1 + from.B * k * k) / (1 + from.B)) : k * fc;
            if (guess > 0.36 * _rate)
               break;
            double a = 0;
            double const fk = measure_at(guess, shift, a);
            strongest = std::max(strongest, a);
            found.push_back({fk / k, a, k});
            if (k <= max_partials)
               heard[k] = a;
         }
         std::erase_if(found, [&](partial const& p)
            { return p.amplitude < 0.03 * strongest || std::abs(cents(p.ratio, fc)) > 60; });

         // Counted after the rejects are out: were the strongest among them,
         // the estimate is off and what is left says nothing.
         double total = 0;
         for (auto const& p : found)
            power += 8 * p.amplitude * p.amplitude;   // the window halves a phasor of A/2
         for (std::size_t i = 0; i != n; ++i)
            total += x[i] * x[i];
         explained = power * n / std::max(total, 1e-30);

         // Energy at every m-th partial only means f is a subharmonic, and
         // the note is m times higher. A string never lacks all the others.
         auto r = solve(found, _prior_b);

         // Two strings ringing together repeat at a common, lower pitch: a
         // fifth looks like partials 2, 3, 4 and 6, a fourth like 3, 4, 6 and
         // 8. One string has a 1st, or else a 5th or 7th. They can fade a
         // long way as it rings, but in a mixture they are not there at all.
         // Without them, take the stronger of the two series. A note already
         // on show has proved itself and is not questioned.
         //
         // A partial close by, or a pluck inside the window, spreads far enough
         // to look like one of those. If what is there does not stand out from
         // its surroundings it proves nothing yet, and the reading waits.
         auto shows = [&](bool clearly)
         {
            auto there = [&](int k, double least)
            {
               return heard[k] > least * strongest && (!clearly || stands_out(k * fc, heard[k]));
            };
            return there(1, 0.02) || (heard[2] > 0.03 * strongest && heard[3] > 0.03 * strongest
               && (there(5, 0.005) || there(7, 0.005)));
         };
         bool const known = _smooth != 0 && std::abs(std::log2(fc) - _smooth) * 1200 < 70;
         bool const whole = known || shows(false);
         r.unsure = whole && !known && !shows(true);
         if (r.multiple == 1 && !found.empty() && !whole)
         {
            // The string itself must be heard, not only what the two share
            double best = 0;
            bool const any = std::max({heard[2], heard[3], heard[4]}) > 0.03 * strongest;
            for (int part = 2; part <= 4; ++part)
            {
               if (any && heard[part] < 0.03 * strongest)
                  continue;
               double sum = 0;
               for (auto const& p : found)
                  if (p.k % part == 0)
                     sum += p.amplitude * p.amplitude;
               if (sum > best * 0.95)     // 4 over 2 when they say the same
                  best = std::max(best, sum), r.mixture = part;
            }
         }
         return r;
      };

      auto brief = [&] { return std::max<std::size_t>(n / 10, 1); };
      constexpr double enough = 0.25;

      auto rough = pass({}, f, brief(), max_partials);
      if (explained < enough)
      {
         // The sound is somewhere above these partials: f is a deep
         // subharmonic, as the coarse stage can give for the highest frets.
         look_at(0.08);
         rough = pass({}, f, brief(), int(highest * 1.1 / f));
         if (explained < enough || rough.multiple == 1)
            return {};
      }
      double const needed = rough.multiple > 1 ? 0.6 : rough.mixture > 1 ? 0.3 : 0.35;
      double scale = rough.multiple * rough.mixture;
      if (scale > 1)
      {
         f *= scale;
         if (f > highest * 1.05)
            return {};
         look_at(window_seconds(f));
         rough = pass({}, f, brief(), max_partials);

         // Three quarters of the pitch, say, also lines up with one partial
         // in three. The real note accounts for most of what is heard.
         if (explained < needed)
            return {};
      }
      else if (rough.used)
      {
         // The other way round: energy half way, or a third of the way,
         // between the partials means they are every second or third of a
         // lower note's. The window must be long enough to tell them apart.
         double on = 0;
         for (int k = 1; k <= max_partials && k * f < 0.36 * _rate; ++k)
         {
            double a = 0;
            measure_at(k * f, brief(), a);
            on += a * a;
         }
         for (int part : {2, 3})
         {
            double const low = f / part;
            if (low < lowest || n < _rate * (part + 3) / f)
               continue;
            double between = 0;
            int step = 0;
            for (int j = 1; j <= 3 * part; ++j)
               if (double a = 0; j % part && j * low < 0.36 * _rate)
               {
                  measure_at(j * low, brief(), a);
                  between += a * a;
                  if (a * a > 0.01 * on)
                     step = std::gcd(step, j);
               }

            // Two strings ringing together can pass for a lower one: E2 and
            // B2 are the 2nd and 3rd partials of an E1. But then what lies
            // between is a series of its own, every third partial or so.
            if (between > 0.08 * on && step == 1)
            {
               scale = 1.0 / part;
               f = low;
               look_at(window_seconds(f));
               rough = pass({}, f, brief(), max_partials);
               break;
            }
         }
      }
      if (!rough.used || rough.unsure || rough.multiple > 1 || rough.mixture > 1 || explained < needed)
         return {};
      auto r = pass(rough, f, n / 3, max_partials);
      r.scale = scale;
      return r;
   }

   // Weighted line through (f_k/k)^2 = f0^2 + f0^2 B k^2. The prior on B only
   // matters when few partials are left to tell stretch from pitch.
   tuner_engine::fit tuner_engine::solve(std::vector<partial> const& p, double prior_b)
   {
      if (p.empty())
         return {};

      // Another string may have lent some of these, even the strongest. So
      // start from the pitch most of them agree on, and let the rest say little.
      auto pitch = [&](partial const& q) { return q.ratio / std::sqrt(1 + prior_b * q.k * q.k); };
      auto agrees = [&](partial const& q, double f)
      {
         double const off = cents(pitch(q), f) / (3 + 0.05 * q.k * q.k);
         return 1 / (1 + off * off);
      };
      // Where those that agree are all multiples of some m, it is the m-th
      // partial of this pitch that is a string's own.
      double most = 0, common = 0;
      int multiple = 1;
      for (auto const& q : p)
      {
         double sum = 0;
         for (auto const& other : p)
            sum += other.amplitude * agrees(other, pitch(q));
         int m = 0;
         for (auto const& other : p)
            if (other.amplitude * agrees(other, pitch(q)) > 0.04 * sum)
               m = std::gcd(m, other.k);
         if (sum > most)
            most = sum, common = pitch(q), multiple = m;
      }
      std::vector<double> trust;
      for (auto const& q : p)
         trust.push_back(std::pow(agrees(q, common), 2));
      double a = 0, b = 0;
      for (int pass = 0; pass != 3; ++pass)
      {
         double s0 = 0, s1 = 0, s2 = 0, t0 = 0, t1 = 0;
         for (std::size_t i = 0; i != p.size(); ++i)
         {
            double const X = p[i].k * p[i].k, Y = p[i].ratio * p[i].ratio;
            double const w = trust[i] * p[i].amplitude * p[i].amplitude * X;
            s0 += w; s1 += w * X; s2 += w * X * X; t0 += w * Y; t1 += w * X * Y;
         }
         double const slope = prior_b * t0 / s0;      // the prior's b
         double const lambda = 0.3 * s0;
         s2 += lambda;
         t1 += lambda * slope;
         b = (s0 * t1 - s1 * t0) / (s0 * s2 - s1 * s1);
         a = (t0 - b * s1) / s0;
         if (b < 0 || b > largest_b * a)
         {
            double const B = b < 0 ? 0 : largest_b;
            a = (t0 / s0) / (1 + B * s1 / s0);
            b = a * B;
         }
         // A partial that disagrees, for one with mains hum next to it, loses its say
         for (std::size_t i = 0; i != p.size(); ++i)
         {
            double const off = cents(p[i].ratio, std::sqrt(a + b * p[i].k * p[i].k));
            trust[i] = 1 / (1 + off * off / 2.25);
         }
      }
      return {std::sqrt(a + b), b / a, int(p.size()), multiple};
   }
}
