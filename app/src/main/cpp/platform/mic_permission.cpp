#include "mic_permission.h"

namespace vern {
namespace {

constexpr const char* kPermission = "android.permission.RECORD_AUDIO";

// The caller is always the game thread, which is attached for its whole life.
JNIEnv* envOf(JavaVM* vm) {
    JNIEnv* env = nullptr;
    return vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_OK ? env : nullptr;
}

}  // namespace

bool micAllowed(JavaVM* vm, jobject activity) {
    JNIEnv* env = envOf(vm);
    if (!env) return false;
    env->PushLocalFrame(8);
    const jmethodID check = env->GetMethodID(env->GetObjectClass(activity), "checkSelfPermission", "(Ljava/lang/String;)I");
    const bool allowed = check && env->CallIntMethod(activity, check, env->NewStringUTF(kPermission)) == 0;
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->PopLocalFrame(nullptr);
    return allowed;
}

void askForMic(JavaVM* vm, jobject activity) {
    JNIEnv* env = envOf(vm);
    if (!env) return;
    env->PushLocalFrame(8);
    const jobjectArray list = env->NewObjectArray(1, env->FindClass("java/lang/String"), env->NewStringUTF(kPermission));
    const jmethodID request = env->GetMethodID(env->GetObjectClass(activity), "requestPermissions", "([Ljava/lang/String;I)V");
    if (request) env->CallVoidMethod(activity, request, list, 1);
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->PopLocalFrame(nullptr);
}

}  // namespace vern
