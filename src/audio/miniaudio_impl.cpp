// Dedicated translation unit for miniaudio implementation.
// When third_party/miniaudio/miniaudio.h is added, CMake defines PROSOUND_HAVE_MINIAUDIO=1.

#if defined(PROSOUND_HAVE_MINIAUDIO)
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#endif
