// Asks Android for the microphone. The system shows its own question; nothing
// is recorded unless the player says yes there.
#pragma once

#include <jni.h>

namespace vern {

bool micAllowed(JavaVM* vm, jobject activity);
void askForMic(JavaVM* vm, jobject activity);

}  // namespace vern
