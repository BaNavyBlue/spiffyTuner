// The window's content: the display, and the controls under it.
#pragma once

#include "settings.hpp"
#include "tuner_display.hpp"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace spiffy
{
   class tuner_panel
   {
   public:

      struct source { std::string name; int channels; };

                        tuner_panel(el::view& view_, settings& s, std::vector<source> sources, int current);

      void              update(reading const& r, double dt);
      void              message(std::string text, std::string hint = "Choose another input below");
      void              heard_on(int channel);

      // The user chose another input or channel (-1: automatic)
      std::function<void(int source)>  on_source;
      std::function<void(int channel)> on_channel;

   private:

      el::element_ptr   reference_controls();
      el::element_ptr   scale_controls();
      el::element_ptr   tuning_menu();
      el::element_ptr   source_menu();
      el::element_ptr   channel_menu();
      void              reference(double a4);
      void              divisions(int n);
      void              build();

      el::view&                        _view;
      settings&                        _settings;
      std::vector<source>              _sources;
      int                              _source;
      std::shared_ptr<tuner_display>   _display;
      std::shared_ptr<el::basic_label> _reference_label;
      std::shared_ptr<el::basic_label> _scale_label;
      std::shared_ptr<el::basic_label> _channel_label;
      int                              _heard_on = -1;
   };
}
