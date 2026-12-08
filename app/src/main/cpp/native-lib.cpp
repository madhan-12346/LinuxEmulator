#include <jni.h>
#include "emulator_core.h"

#include <memory>
#include <mutex>
#include <string>

namespace {

JavaVM* gJvm = nullptr;
std::mutex gBridgeMutex;
jobject gCallbackObj = nullptr;
jmethodID gOnOutputMethod = nullptr;
std::unique_ptr<EmulatorCore> gEmulator;

void forwardOutputToKotlin(const std::string& text) {
    std::lock_guard<std::mutex> lock(gBridgeMutex);
    if (!gJvm || !gCallbackObj || !gOnOutputMethod) {
        return;
    }

    JNIEnv* env = nullptr;
    bool attached = false;
    if (gJvm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_EDETACHED) {
        // Already attached
    } else {
        if (gJvm->AttachCurrentThread(&env, nullptr) != JNI_OK) {
            return;
        }
        attached = true;
    }

    jstring jText = env->NewStringUTF(text.c_str());
    env->CallVoidMethod(gCallbackObj, gOnOutputMethod, jText);
    env->DeleteLocalRef(jText);

    if (attached) {
        gJvm->DetachCurrentThread();
    }
}

}  // namespace

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*) {
    gJvm = vm;
    gEmulator = std::make_unique<EmulatorCore>();
    return JNI_VERSION_1_6;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_agy_linuxemulator_EmulatorBridge_nativeLoadIso(JNIEnv* env, jobject, jstring isoPath) {
    const char* pathChars = env->GetStringUTFChars(isoPath, nullptr);
    std::string path(pathChars ? pathChars : "");
    if (pathChars) {
        env->ReleaseStringUTFChars(isoPath, pathChars);
    }

    IsoBootInfo info = gEmulator->loadIso(path);
    std::string summary;
    if (!info.validIso) {
        summary = "ERROR:" + info.error;
    } else {
        summary = "OK|" + info.volumeId + "|" +
                  std::to_string(info.fileSizeBytes) + "|" +
                  (info.bootable ? "bootable" : "non-bootable");
    }
    return env->NewStringUTF(summary.c_str());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_agy_linuxemulator_EmulatorBridge_nativeStart(JNIEnv* env, jobject thiz, jint ramMb) {
    {
        std::lock_guard<std::mutex> lock(gBridgeMutex);
        if (gCallbackObj) {
            env->DeleteGlobalRef(gCallbackObj);
        }
        gCallbackObj = env->NewGlobalRef(thiz);
        jclass cls = env->GetObjectClass(thiz);
        gOnOutputMethod = env->GetMethodID(cls, "onNativeOutput", "(Ljava/lang/String;)V");
    }
    return gEmulator->start(static_cast<uint32_t>(ramMb), forwardOutputToKotlin) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_agy_linuxemulator_EmulatorBridge_nativeSendInput(JNIEnv* env, jobject, jstring input) {
    const char* chars = env->GetStringUTFChars(input, nullptr);
    if (chars) {
        gEmulator->sendInput(std::string(chars));
        env->ReleaseStringUTFChars(input, chars);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_agy_linuxemulator_EmulatorBridge_nativeStop(JNIEnv*, jobject) {
    gEmulator->stop();
}
