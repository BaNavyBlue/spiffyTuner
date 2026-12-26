#include "tuner_panel.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace spiffy
{
   using namespace cycfi::elements;

   namespace
   {
      std::string hertz(double v)
      {
         char s[32];
         std::snprintf(s, sizeof s, "%.1f Hz", v);
         return s;
      }

      // As much of a device's name as fits without widening the window
      std::string brief(std::string name)
      {
#if defined(__linux__)
         // "Focusrite Scarlett 6i6 Analog Surround 2.1": the end is PipeWire's
         // name for a profile
         for (char const* tail : {" Analog ", " Digital ", " Multichannel", " Pro"})
            if (auto const at = name.find(tail); at != std::string::npos && at > 0)
               name.erase(at);
         std::size_t const most = 28;
#else
         // "Line In (Blackmagic DeckLink 8K Pro Mini (1) Audio)": what tells
         // two apart can be near the end
         std::size_t const most = 56;
#endif
         if (name.size() > most)
         {
            std::size_t at = most - 1;
            while (at > 0 && (name[at] & 0xC0) == 0x80)     // not inside a UTF-8 character
               --at;
            name = name.substr(0, at) + "\u2026";
         }
         return name;
      }

      struct choice { std::string text; std::function<void()> chosen; };

      // A menu button showing `current`. Unlike Elements' selection_menu it
      // tells items apart by position, so two devices may share a name.
      std::pair<element_ptr, std::shared_ptr<basic_label>>
      choice_menu(std::string current, std::vector<choice> choices, bool upward = true)
      {
         auto [button, label] = selection_menu(std::move(current));
         vtile_composite list;
         for (auto& c : choices)
         {
            auto item = share(menu_item(c.text));
            item->on_click = [label = label, c] { label->set_text(c.text); c.chosen(); };
            list.push_back(item);
         }
         button.menu(layer(list, panel{}));
         button.position(upward ? menu_position::top_right : menu_position::bottom_right);
         return {share(std::move(button)), label};
      }

      template <typename E>
      auto titled(char const* title, E&& e)
      {
         return vtile(
            align_left(margin({2, 0, 0, 5}, label(title).font_size(12).font_color(rgba(138, 147, 161, 255))))
          , std::forward<E>(e)
         );
      }
   }

   tuner_panel::tuner_panel(view& view_, settings& s, std::vector<source> sources, int current)
    : _view{view_}
    , _settings{s}
    , _sources{std::move(sources)}
    , _source{current}
    , _display{std::make_shared<tuner_display>()}
   {
      build();
   }

   void tuner_panel::build()
   {
      _view.content(
         margin({14, 14, 14, 14},
            vtile(
               hold(_display)
             , vsize(66, margin({4, 14, 4, 0},
                  htile(
                     hsize(286, titled("Reference, A4", hold(reference_controls())))
                   , hspace(16)
                   , hsize(290, titled("Scale", hold(scale_controls())))
                   , hspace(16)
                   , titled("Tuning", hold(tuning_menu()))
                  )))
             , vsize(66, margin({4, 14, 4, 0},
                  htile(
                     titled("Input", hold(source_menu()))
                   , hspace(16)
                   , hsize(160, titled("Channel", hold(channel_menu())))
                  )))
            ))
       , box(rgba(30, 33, 39, 255))
      );
   }

   element_ptr tuner_panel::reference_controls()
   {
      auto nudge = [this](char const* text, double by)
      {
         auto b = button(text);
         b.on_click = [this, by](bool) { reference(_settings.reference + by); };
         return hsize(42, std::move(b));
      };

      std::vector<choice> presets;
      for (double a4 : {415.0, 430.0, 432.0, 435.0, 438.0, 440.0, 441.0, 442.0, 443.0, 444.0, 446.0, 466.0})
         presets.push_back({hertz(a4), [this, a4] { reference(a4); }});
      auto [menu, text] = choice_menu(hertz(_settings.reference), std::move(presets));
      _reference_label = text;

      return share(htile(
         nudge("-1", -1), hspace(3), nudge("-.1", -0.1), hspace(3)
       , hold(menu)
       , hspace(3), nudge("+.1", 0.1), hspace(3), nudge("+1", 1)
      ));
   }

   element_ptr tuner_panel::scale_controls()
   {
      auto nudge = [this](char const* text, int by)
      {
         auto b = button(text);
         b.on_click = [this, by](bool) { divisions(_settings.divisions + by); };
         return hsize(42, std::move(b));
      };

      std::vector<choice> items;
      for (int n : {12, 24, 5, 7, 10, 15, 17, 19, 22, 31, 41, 53, 72})
         items.push_back({edo{n}.name(), [this, n] { divisions(n); }});
      auto [menu, text] = choice_menu(edo{_settings.divisions}.name(), std::move(items));
      _scale_label = text;
      return share(htile(nudge("-1", -1), hspace(3), hold(menu), hspace(3), nudge("+1", 1)));
   }

   void tuner_panel::divisions(int n)
   {
      _settings.divisions = std::clamp(n, min_divisions, max_divisions);
      _settings.save();
      _scale_label->set_text(edo{_settings.divisions}.name());
      _view.refresh();
   }

   element_ptr tuner_panel::tuning_menu()
   {
      std::vector<choice> items;
      for (auto const& t : tunings())
         items.push_back({t.name, [this, name = t.name] { _settings.tuning = name; _settings.save(); }});
      return choice_menu(_settings.tuning, std::move(items)).first;
   }

   element_ptr tuner_panel::source_menu()
   {
      std::vector<choice> items;
      for (int i = 0; i != int(_sources.size()); ++i)
         items.push_back({brief(_sources[i].name), [this, i]
         {
            // The channel menu depends on the source. Rebuilt once this
            // click is over, since the menu clicked is part of the content.
            _view.post([this, i]
            {
               _source = i;
               _settings.device = _sources[i].name;
               _settings.channel = -1;
               _settings.save();
               _heard_on = -1;
               build();
               if (on_source)
                  on_source(i);
            });
         }});
      return choice_menu(_source < 0 ? "None found" : brief(_sources[_source].name), std::move(items)).first;
   }

   element_ptr tuner_panel::channel_menu()
   {
      auto pick = [this](int c)
      {
         return [this, c]
         {
            _settings.channel = c;
            _settings.save();
            _heard_on = -1;
            if (on_channel)
               on_channel(c);
         };
      };
      int const channels = _source < 0 ? 0 : _sources[_source].channels;
      if (_settings.channel >= channels)
         _settings.channel = -1;
      std::vector<choice> items{{"Automatic", pick(-1)}};
      for (int c = 0; c != channels; ++c)
         items.push_back({"Input " + std::to_string(c + 1), pick(c)});
      auto const now = _settings.channel < 0 ? 0 : _settings.channel + 1;
      auto const text = items[now].text;
      auto [menu, label] = choice_menu(text, std::move(items));
      _channel_label = label;
      return menu;
   }

   void tuner_panel::reference(double a4)
   {
      _settings.reference = std::clamp(std::round(a4 * 10) / 10, min_reference, max_reference);
      _settings.save();
      _reference_label->set_text(hertz(_settings.reference));
      _view.refresh();
   }

   void tuner_panel::message(std::string text, std::string hint)
   {
      _display->message(std::move(text), std::move(hint));
      _view.refresh();
   }

   void tuner_panel::heard_on(int channel)
   {
      if (_settings.channel >= 0 || channel == _heard_on)
         return;
      _heard_on = channel;
      _channel_label->set_text("Auto (" + std::to_string(channel + 1) + ")");
      _view.refresh(*_channel_label);
   }

   void tuner_panel::update(reading const& r, double dt)
   {
      auto const& all = tunings();
      auto t = std::find_if(all.begin(), all.end(), [&](auto const& x) { return x.name == _settings.tuning; });
      if (_display->update(r, _settings.reference, edo{_settings.divisions}, t == all.end() ? all.front() : *t, dt))
         _view.refresh(*_display);
   }
}
