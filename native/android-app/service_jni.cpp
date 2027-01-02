// What TncService calls. Only the service starts and stops the modem (the
// UI asks the service), so the modem belongs to the one thing whose lifetime
// Android guarantees. Called on Android's main thread: everything here
// returns at once (modem.hpp).

#include <QString>
#include <jni.h>

#include "modem.hpp"

using qrqdelta::androidapp::Modem;
using qrqdelta::androidapp::State;

extern "C" {

JNIEXPORT void JNICALL Java_io_github_korniza_qrqdelta_TncService_nativeStart(JNIEnv*, jclass) { Modem::instance().post_start(); }

JNIEXPORT void JNICALL Java_io_github_korniza_qrqdelta_TncService_nativeStop(JNIEnv*, jclass) { Modem::instance().post_stop(); }

// The one call here that waits (3 s at most): the activity is being destroyed for good.
JNIEXPORT void JNICALL Java_io_github_korniza_qrqdelta_TncService_nativeStopNow(JNIEnv*, jclass) { Modem::instance().stop_now(); }

// 0 stopped, 1 starting, 2 running.
JNIEXPORT jint JNICALL Java_io_github_korniza_qrqdelta_TncService_nativeState(JNIEnv*, jclass) {
    switch (Modem::instance().state()) {
        case State::Starting: return 1;
        case State::Running: return 2;
        default: return 0;
    }
}

JNIEXPORT jstring JNICALL Java_io_github_korniza_qrqdelta_TncService_nativeStatusLine(JNIEnv* env, jclass) {
    // UTF-16: NewStringUTF() wants its own sort of UTF-8, and a contact can be called anything
    const QString line = QString::fromStdString(Modem::instance().notification_line());
    return env->NewString(reinterpret_cast<const jchar*>(line.utf16()), static_cast<jsize>(line.size()));
}

}  // extern "C"
