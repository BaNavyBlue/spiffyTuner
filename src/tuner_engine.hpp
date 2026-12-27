// Pitch measurement for plucked strings. No audio I/O and no UI in here.
//
// Two stages. Q's BACF pitch detector finds the note: it locks within a few
// cycles and does not jump octaves, but it follows the whole waveform, whose
// upper partials a stiff string stretches, so it reads some cents sharp and
// wanders as they decay. Locking during the attack it can also settle on a
// subharmonic, or hold on to the old octave when the next note is an octave
// from the last; which partials are there settles that. The second stage takes that estimate as its starting
// point and measures each partial by how far its phase advances across the
// window, then fits the stiff-string law f_k = k f0 sqrt(1 + B k^2) through
// them. What it reports is the first partial, the pitch a strobe tuner shows.
#pragma once

#include <q/support/literals.hpp>
#include <q/pitch/pitch_detector.hpp>
#include <q/fx/biquad.hpp>
#include <q/fx/envelope.hpp>
#include <q/fx/lowpass.hpp>

#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace spiffy
{
   namespace q = cycfi::q;

   struct reading
   {
      bool           active = false;      // a note is sounding and measured
      double         frequency = 0;       // of the first partial, in Hz
      double         inharmonicity = 0;   // B in the stiff-string law
      double         level_db = -120;     // input level, dBFS
      std::uint32_t  note = 0;            // counts onsets
   };

   class tuner_engine
   {
   public:

      static constexpr double lowest  = 26;     // below a 5-string bass's B0
      static constexpr double highest = 1400;   // above a guitar's 24th fret

      explicit       tuner_engine(double sps);

      // Feed samples. True when current() has been updated.
      bool           process(float const* in, std::size_t n);
      reading const& current() const      { return _reading; }

      // The coarse estimate alone, for comparison in the tests.
      double         coarse() const       { return _coarse; }

   private:

      struct partial { double ratio, amplitude; int k; };
      struct fit     { double f1 = 0, B = 0; int used = 0; int multiple = 1; int mixture = 1; double scale = 1; bool unsure = false; };

      void           sample(float s);
      void           coarse_estimate(double f);
      void           onset();
      void           measure();
      fit            refine(std::size_t available, double f) const;
      static fit     solve(std::vector<partial> const& p, double prior_b);

      double         _sps;                // input rate
      int            _decim;
      double         _rate;               // rate of the measured history

      // Front end of the coarse stage
      q::highpass    _hp;
      q::one_pole_lowpass _lp;
      q::peak_envelope_follower _env;
      q::pitch_detector _pd;
      bool           _open = false;
      double         _noise = 0;          // envelope of the idle input
      double         _level = 0;          // envelope for show: quick up, slow down
      std::uint64_t  _count = 0;
      double         _coarse = 0;
      std::vector<double> _recent;        // latest coarse estimates
      int            _strays = 0;         // of them, in a row, on another note
      int            _misses = 0;         // measurements in a row that gave nothing
      bool           _recheck = false;    // the coarse stage has moved

      // Decimated input for the fine stage, newest last
      std::vector<double> _fir;
      std::vector<float>  _fir_line;
      std::size_t    _fir_pos = 0;
      std::vector<float>  _history;       // twice its length, so any window is contiguous
      std::size_t    _hist_len;
      std::size_t    _hist_pos = 0;
      std::size_t    _since_onset = 0;

      int            _hop, _until_measure;
      double         _prior_b;
      double         _smooth = 0;         // log2 of the reported frequency
      double         _candidate = 0;      // the same, of a new note yet to be confirmed
      reading        _reading;
      bool           _updated = false;
   };
}
