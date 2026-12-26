// The face of the tuner: note, strobe, cent scale, strings and input level,
// drawn as one Elements element.
#pragma once

#include "notes.hpp"
#include "tuner_engine.hpp"
#include <elements.hpp>

#include <array>
#include <string>

namespace spiffy
{
   namespace el = cycfi::elements;

   class tuner_display : public el::element
   {
   public:

      el::view_limits   limits(el::basic_context const& ctx) const override;
      void              draw(el::context const& ctx) override;

      // Advance by dt seconds. True when it needs drawing again.
      bool              update(reading const& r, double a4, edo const& scale, tuning const& t, double dt);
      void              message(std::string text, std::string hint)
                        { _message = std::move(text); _hint = std::move(hint); }

   private:

      void              draw_note(el::context const& ctx, el::rect area);
      void              draw_strobe(el::context const& ctx, el::rect area);
      void              draw_scale(el::context const& ctx, el::rect area);
      void              draw_strings(el::context const& ctx, el::rect area);
      void              draw_level(el::context const& ctx, el::rect area);
      el::color         state_color() const;
      double            reach_cents() const;     // cents either way on the scale

      reading           _reading;
      target            _target;
      edo               _edo;
      tuning            _tuning;
      std::string       _message, _hint;
      double            _a4 = standard_reference;
      bool              _seen = false;    // there has been a note
      double            _glow = 0;        // 1 while a note sounds, fading after
      double            _needle = 0;      // cents, eased
      double            _phase = 0;       // of the strobe's first band, in turns
   };
}
