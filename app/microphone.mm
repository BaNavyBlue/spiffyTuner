#include "microphone.hpp"
#import <AVFoundation/AVFoundation.h>

namespace spiffy
{
   microphone microphone_access()
   {
      switch ([AVCaptureDevice authorizationStatusForMediaType : AVMediaTypeAudio])
      {
         case AVAuthorizationStatusAuthorized:     return microphone::allowed;
         case AVAuthorizationStatusNotDetermined:  return microphone::undecided;
         default:                                  return microphone::refused;
      }
   }

   void ask_for_microphone(std::function<void()> answered)
   {
      // The answer arrives on a thread of the system's own
      [AVCaptureDevice requestAccessForMediaType : AVMediaTypeAudio completionHandler : ^(BOOL)
      {
         dispatch_async(dispatch_get_main_queue(), ^{ answered(); });
      }];
   }
}
