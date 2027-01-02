// The sound card backend this build uses (CMake QRQDELTA_AUDIO_BACKEND, or the
// platform's on Android): audio::card is audio::qt, audio::ma or
// audio::android, which have the same interface.
#pragma once

#if defined(QRQDELTA_AUDIO_ANDROID)
#include "audio/android/androidaudio.hpp"
namespace qrqdelta::audio {
namespace card = android;
}
#elif defined(QRQDELTA_AUDIO_MINIAUDIO)
#include "audio/miniaudio/maaudio.hpp"
namespace qrqdelta::audio {
namespace card = ma;
}
#else
#include "audio/qt/qtaudio.hpp"
namespace qrqdelta::audio {
namespace card = qt;
}
#endif
