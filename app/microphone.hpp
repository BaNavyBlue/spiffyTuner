// macOS lets a program record, from any interface, only once the user has
// agreed. Opening an input before that stops the thread that opens it until
// the question is answered, and after a refusal gives only silence.
#pragma once

#include <functional>

namespace spiffy
{
   enum class microphone { allowed, refused, undecided };

   microphone  microphone_access();

   // Has macOS put the question. `answered` is called on the main thread.
   void        ask_for_microphone(std::function<void()> answered);
}
