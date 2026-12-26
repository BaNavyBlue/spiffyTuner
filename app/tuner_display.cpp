#include "tuner_display.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace spiffy
{
   using namespace cycfi::elements;
   using canvas = cycfi::artist::canvas;

   namespace
   {
      constexpr double in_tune = 1.0;     // cents either way
      constexpr double close_by = 10.0;

      color const ink      = rgba(236, 239, 244, 255);
      color const muted    = rgba(138, 147, 161, 255);
      color const line     = rgba(58, 64, 74, 255);
      color const well     = rgba(17, 19, 23, 255);
      color const good     = rgba(82, 214, 138, 255);
      color const near_    = rgba(240, 180, 72, 255);
      color const far_     = rgba(238, 104, 88, 255);

      std::string number(char const* format, double v)
      {
         char s[48];
         std::snprintf(s, sizeof s, format, v);
         return s;
      }

      auto const& body() { return get_theme().label_font; }
      auto const& display() { return get_theme().heading_font; }
   }

   view_limits tuner_display::limits(basic_context const&) const
   {
      return {{640, 392}, {full_extent, full_extent}};
   }

   color tuner_display::state_color() const
   {
      double const off = std::abs(_target.cents);
      return off <= in_tune ? good : off <= close_by ? near_ : far_;
   }

   bool tuner_display::update(reading const& r, double a4, tuning const& t, double dt)
   {
      bool const level_moved = std::abs(r.level_db - _reading.level_db) > 0.5;
      bool const setup_changed = a4 != _a4 || t.name != _tuning.name;
      bool const fresh = r.active && (!_seen || r.note != _reading.note);
      double const held = _reading.frequency;
      double const was = _glow;

      _reading = r;
      if (!r.active && _seen)
         _reading.frequency = held;       // keep the last note on show, dimmed
      _a4 = a4;
      if (setup_changed)
         _tuning = t;
      _seen |= r.active;
      _glow = r.active ? 1.0 : std::max(0.0, _glow - dt / 0.6);

      if (_seen && _reading.frequency > 0)
      {
         _target = nearest(_reading.frequency, _a4, _tuning);
         double const goal = std::clamp(_target.cents, -50.0, 50.0);
         _needle = fresh ? goal : _needle + (goal - _needle) * (1 - std::exp(-dt / 0.05));
         // As on a real strobe: it turns by the difference in frequency, and
         // stands still when there is none
         if (r.active)
            _phase = std::fmod(_phase + (_reading.frequency - _target.frequency) * dt, 1.0);
      }
      return r.active || was > 0 || level_moved || setup_changed;
   }

   void tuner_display::draw(context const& ctx)
   {
      auto& cnv = ctx.canvas;
      auto const state = cnv.new_state();
      auto const b = ctx.bounds;
      float const h = b.height();

      cnv.fill_style(well);
      cnv.fill_round_rect(b, 8);

      rect const in = b.inset(28, 20);
      draw_note(ctx, {in.left, in.top, in.right, in.top + h * 0.40f});
      draw_strobe(ctx, {in.left, in.top + h * 0.43f, in.right, in.top + h * 0.61f});
      draw_scale(ctx, {in.left, in.top + h * 0.64f, in.right, in.top + h * 0.77f});
      draw_strings(ctx, {in.left, in.top + h * 0.79f, in.right, in.top + h * 0.86f});
      draw_level(ctx, {in.left, in.bottom - 6, in.right, in.bottom});
   }

   void tuner_display::draw_note(context const& ctx, rect area)
   {
      auto& cnv = ctx.canvas;
      float const mid = area.left + area.width() / 2, size = area.height();
      float const base = area.top + size * 0.80f;
      float const shade = 0.35f + 0.65f * float(_glow);

      if (!_message.empty() || !_seen)
      {
         cnv.text_align(canvas::center);
         cnv.font(body().size(24));
         cnv.fill_style(_message.empty() ? ink : near_);
         cnv.fill_text(_message.empty() ? "Pluck a string" : _message, {mid, area.top + size * 0.5f});
         cnv.font(body().size(14));
         cnv.fill_style(muted);
         cnv.fill_text(_message.empty() ? "One at a time, and let it ring" : "Choose another input below", {mid, area.top + size * 0.5f + 28});
         return;
      }

      // Note name, with its accidental and octave set beside it
      bool const flats = _tuning.name.find("Eb") != std::string::npos;
      std::string const name = note_letter(_target.midi, flats);
      std::string const letter = name.substr(0, 1), accidental = name.substr(1);
      cnv.fill_style(state_color().opacity(shade));
      cnv.font(display().size(size * 0.98f));
      float const w = cnv.measure_text(letter).size.x;
      cnv.text_align(canvas::center);
      cnv.fill_text(letter, {mid, base});
      cnv.text_align(canvas::left);
      cnv.font(display().size(size * 0.36f));
      cnv.fill_text(accidental, {mid + w / 2 + 6, base - size * 0.44f});
      cnv.fill_style(muted.opacity(shade));
      cnv.font(display().size(size * 0.24f));
      cnv.fill_text(std::to_string(note_octave(_target.midi)), {mid + w / 2 + 8, base});

      // Frequency on the left, cents on the right
      float const big = size * 0.24f;
      cnv.font(display().size(big));
      cnv.fill_style(ink.opacity(shade));
      cnv.text_align(canvas::left);
      cnv.fill_text(number("%.2f Hz", _reading.frequency), {area.left, base - size * 0.26f});
      cnv.text_align(canvas::right);
      double const shown = std::round(_target.cents * 10) / 10;
      cnv.fill_text(shown == 0 ? std::string("0.0 cents")
         : number(std::abs(shown) < 100 ? "%+.1f cents" : "%+.0f cents", shown), {area.right, base - size * 0.26f});

      cnv.font(body().size(15));
      cnv.fill_style(muted.opacity(shade));
      cnv.text_align(canvas::left);
      cnv.fill_text(number("target %.2f Hz", _target.frequency), {area.left, base - size * 0.26f + 24});
      cnv.text_align(canvas::right);
      cnv.fill_style(state_color().opacity(shade));
      cnv.fill_text(std::abs(_target.cents) <= in_tune ? "in tune"
         : _target.cents < 0 ? "flat: tune up" : "sharp: tune down", {area.right, base - size * 0.26f + 24});
   }

   void tuner_display::draw_strobe(context const& ctx, rect area)
   {
      auto& cnv = ctx.canvas;
      auto const state = cnv.new_state();
      cnv.add_round_rect(area, 6);
      cnv.clip();
      cnv.fill_style(rgba(10, 11, 14, 255));
      cnv.fill_rect(area);

      // Three rings, an octave apart: each turns, and is divided, twice as
      // fast as the one below. Bars drift right when sharp, left when flat.
      constexpr int rings = 3;
      float const gap = 3, ring = (area.height() - gap * (rings - 1)) / rings;
      color const c = state_color().opacity(0.10f + 0.80f * float(_glow));
      for (int i = 0; i != rings && _seen; ++i)
      {
         float const pitch = area.width() / float(6 << i);
         double const turn = _phase * (1 << i);
         float const shift = float(turn - std::floor(turn)) * pitch;
         float const top = area.bottom - (i + 1) * ring - i * gap;
         cnv.fill_style(c);
         for (float x = area.left - pitch + shift; x < area.right; x += pitch)
            cnv.fill_rect({x, top, x + pitch / 2, top + ring});
      }

      // Fade towards both ends, like the edge of a drum
      for (int side = 0; side != 2; ++side)
      {
         float const w = area.width() * 0.16f;
         float const edge = side ? area.right : area.left, inner = side ? area.right - w : area.left + w;
         canvas::linear_gradient g{point{edge, area.top}, point{inner, area.top}};
         g.add_color_stop(0, rgba(10, 11, 14, 255));
         g.add_color_stop(1, rgba(10, 11, 14, 0));
         cnv.fill_style(g);
         cnv.fill_rect({std::min(edge, inner), area.top, std::max(edge, inner), area.bottom});
      }
   }

   void tuner_display::draw_scale(context const& ctx, rect area)
   {
      auto& cnv = ctx.canvas;
      float const mid = area.left + area.width() / 2, reach = area.width() / 2 - 14;
      float const top = area.top + 4, tall = area.height() * 0.46f;
      auto at = [&](double cents) { return mid + float(cents / 50) * reach; };

      cnv.font(body().size(13));
      cnv.text_align(canvas::center);
      for (int c = -50; c <= 50; c += 5)
      {
         bool const major = c % 10 == 0;
         cnv.stroke_style(c == 0 ? muted : line);
         cnv.line_width(c == 0 ? 2 : 1);
         cnv.move_to(at(c), top + (major ? 0 : tall * 0.4f));
         cnv.line_to(at(c), top + tall);
         cnv.stroke();
         if (c == 0 || std::abs(c) % 20 == 10)      // 10, 30, 50 either way
         {
            char s[8];
            std::snprintf(s, sizeof s, c ? "%+d" : "%d", c);
            cnv.fill_style(muted);
            cnv.fill_text(s, {at(c), top + tall + 17});
         }
      }
      if (_seen)
      {
         cnv.fill_style(state_color().opacity(0.35f + 0.65f * float(_glow)));
         float const x = at(_needle);
         cnv.fill_round_rect({x - 2.5f, top - 5, x + 2.5f, top + tall + 2}, 2.5f);
      }
   }

   void tuner_display::draw_strings(context const& ctx, rect area)
   {
      auto& cnv = ctx.canvas;
      cnv.text_align(canvas::center);
      cnv.font(body().size(15));
      float const mid = area.left + area.width() / 2, y = area.top + area.height() / 2 + 5;
      if (_tuning.strings.empty())
         return;

      bool const flats = _tuning.name.find("Eb") != std::string::npos;
      float const step = std::min(64.0f, area.width() / _tuning.strings.size());
      float x = mid - step * (_tuning.strings.size() - 1) / 2;
      for (int i = 0; i != int(_tuning.strings.size()); ++i, x += step)
      {
         bool const on = _seen && i == _target.string;
         if (on)
         {
            cnv.fill_style(state_color().opacity(0.22f));
            cnv.fill_round_rect({x - 24, y - 18, x + 24, y + 7}, 12);
         }
         cnv.fill_style(on ? ink : muted);
         int const n = _tuning.strings[i];
         cnv.fill_text(note_letter(n, flats) + std::to_string(note_octave(n)), {x, y});
      }
   }

   void tuner_display::draw_level(context const& ctx, rect area)
   {
      // -70 to 0 dBFS
      auto& cnv = ctx.canvas;
      cnv.fill_style(rgba(32, 36, 43, 255));
      cnv.fill_round_rect(area, 3);
      float const part = float(std::clamp((_reading.level_db + 70) / 70, 0.0, 1.0));
      if (part > 0.01f)
      {
         cnv.fill_style(_reading.level_db > -1 ? far_ : muted);
         cnv.fill_round_rect({area.left, area.top, area.left + std::max(6.0f, area.width() * part), area.bottom}, 3);
      }
   }
}
