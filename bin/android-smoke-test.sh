#!/usr/bin/env bash
# Installs the Sublyte APK on a running Android emulator, launches it, checks it
# is still running 15 s later (no crash) and saves a screenshot to dist/.
# CI runs it (.github/workflows/build.yml, job "android").
#
#   bash bin/android-smoke-test.sh dist/Sublyte-<version>-Android.apk
set -euo pipefail

apk="$1"
pkg="com.sublyte.sublyte"

adb install -r "$apk"
adb logcat -c

# Ask Android which activity launches the app (its class name differs between JUCE versions)
activity="$(adb shell cmd package resolve-activity --brief -c android.intent.category.LAUNCHER "$pkg" | tr -d '\r' | tail -1)"
echo "Launching $activity"
case "$activity" in
    */*) ;;
    *) echo "FAIL: no launcher activity found for $pkg"; exit 1 ;;
esac

# A freshly booted emulator is still busy with its own start-up jobs for a while and can
# drop a launch on the floor: let it settle, and try the launch up to 3 times
sleep 20
pid=""
for attempt in 1 2 3; do
    adb shell am start -W -n "$activity"
    sleep 5
    pid="$(adb shell pidof "$pkg" | tr -d '\r' || true)"
    [ -n "$pid" ] && break
    echo "Sublyte isn't running yet (launch attempt $attempt): the emulator may still be starting up"
    sleep 10
done
echo "Sublyte pid after launch: ${pid:-none}"
sleep 10   # then it must still be running (a crash or quit fails the test below)

mkdir -p dist
adb exec-out screencap -p > dist/android-screenshot.png

if adb shell pidof "$pkg" > /dev/null; then
    echo "PASS: Sublyte is running on Android"
else
    echo "FAIL: Sublyte crashed or quit."
    echo "--- everything Sublyte logged (pid ${pid:-?}), plus why Android closed it:"
    adb logcat -d -v threadtime \
        | grep -E "(^.{18} +${pid:-NOPID} )|ActivityTaskManager|ActivityManager|WindowManager|AndroidRuntime|DEBUG|libc|JUCE|sublyte" \
        | grep -vE "ModernMediaScanner|CarrierSvc" | tail -200 || true
    exit 1
fi
