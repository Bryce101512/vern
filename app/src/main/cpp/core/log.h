// Logging. On the headset, read it with:  adb logcat -s VERN
#pragma once

#ifdef __ANDROID__
#include <android/log.h>
#define VLOGI(...) __android_log_print(ANDROID_LOG_INFO, "VERN", __VA_ARGS__)
#define VLOGW(...) __android_log_print(ANDROID_LOG_WARN, "VERN", __VA_ARGS__)
#define VLOGE(...) __android_log_print(ANDROID_LOG_ERROR, "VERN", __VA_ARGS__)
#else
#include <cstdio>
#define VLOGI(...) (std::printf("I VERN: "), std::printf(__VA_ARGS__), std::printf("\n"))
#define VLOGW(...) (std::printf("W VERN: "), std::printf(__VA_ARGS__), std::printf("\n"))
#define VLOGE(...) (std::printf("E VERN: "), std::printf(__VA_ARGS__), std::printf("\n"))
#endif
