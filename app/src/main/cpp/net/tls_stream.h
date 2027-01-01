// Encrypted connection that uses the operating system's own TLS through JNI.
// The system keeps it patched and knows which certificates to trust, and VERN
// does not have to ship a cryptography library.
#pragma once

#include <jni.h>

#include <memory>

#include "stream.h"

namespace vern {

std::unique_ptr<Stream> makeTlsStream(JavaVM* vm);

}  // namespace vern
