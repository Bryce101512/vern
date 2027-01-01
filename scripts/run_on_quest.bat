@echo off
rem Installs VERN on a connected Quest, starts it and shows its log.
rem Usage: scripts\run_on_quest.bat [path\to\VERN.apk]
pushd "%~dp0.."
set "APK=%~1"
if "%APK%"=="" set "APK=app\build\outputs\apk\release\app-release.apk"
if not exist "%APK%" (
    echo APK not found: %APK%   Build it first, or pass its path.
    popd
    exit /b 1
)
adb install -r "%APK%" || (popd & exit /b 1)
adb logcat -c
adb shell am start -n com.vern.game/android.app.NativeActivity
echo Put the headset on. Log follows; press Ctrl+C to stop watching.
adb logcat -s VERN OpenXR-Loader AndroidRuntime DEBUG
popd
