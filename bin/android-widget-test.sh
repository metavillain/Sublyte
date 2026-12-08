#!/usr/bin/env bash
# rules.md "Home-screen widget and playing in the background", on a running
# Android emulator with Sublyte installed (CI runs it after
# bin/android-smoke-test.sh; .github/workflows/build.yml, job "android"):
#
#   - a widget's Play starts the loop with Sublyte closed, in the widget's mood,
#     with a media notification, and keeps playing out of sight;
#   - Play on another mood's widget switches the playing loop to that mood;
#   - opening the app while the loop plays shares the one engine;
#   - Stop takes the notification away; the audio output is let go later;
#   - a widget's Roll with Sublyte closed makes no sound and is kept.
#
# It presses the widget's buttons the way the widget does (the same intents to
# the same components), as root: placing a real widget needs a launcher, which
# a test can't drive reliably. Screenshots go to dist/.
#
#   bash bin/android-widget-test.sh
#   bash bin/android-widget-test.sh --self-test   # its checks can fail (no emulator)
set -uo pipefail

pkg="com.sublyte.sublyte"
fails=0
pass() { echo "PASS: $1"; }
fail() { echo "FAIL: $1"; fails=$((fails + 1)); }
check() { if eval "$1"; then pass "$2"; else fail "$2"; fi; }

pid_now() { adb shell pidof "$pkg" | tr -d '\r'; }
# Sublyte not running at all (it is in the background, so Android may end it)
close_sublyte() {
    adb shell input keyevent KEYCODE_HOME
    sleep 2
    adb shell am kill "$pkg"
    sleep 3
    [ -z "$(pid_now)" ]
}
# the widget's Play (a foreground service start), and its Roll and Stop (a broadcast)
play() { adb shell am start-foreground-service -n "$pkg/.SublytePlayer" -a "$pkg.PLAY" --ei mood "$1" > /dev/null; }
roll() { adb shell am broadcast -n "$pkg/.SublyteControls" -a "$pkg.PRESS" --ei action 0 --ei mood "$1" > /dev/null; }
stop() { adb shell am broadcast -n "$pkg/.SublyteControls" -a "$pkg.PRESS" --ei action 2 --ei mood "$1" > /dev/null; }
# Every check reads a whole dump into a variable, then looks in it. With
# pipefail, a pipe that stops reading early (grep -q, awk's exit, head) kills
# the command still writing into it (SIGPIPE, exit 141), which fails the pipe:
# "the notification says Dark" failed while it said Dark, and a check with "!"
# in front passes. And an adb that fails fails the check, never passes it.
#
# dump <service...>: Android's "dumpsys" of it, or a failure (never empty)
dump() {
    local out
    out="$(adb shell dumpsys "$@")" || return 1
    out="${out//$'\r'/}"
    [ -n "$out" ] || return 1
    printf '%s\n' "$out"
}
playing_service() { local d; d="$(dump activity services "$pkg")" || return 1; [[ "$d" == *"isForeground=true"* ]]; }
not_playing_service() { local d; d="$(dump activity services "$pkg")" || return 1; [[ "$d" != *"isForeground=true"* ]]; }
# the text line of Sublyte's notification; empty when it has none
notification_text() {
    local d
    d="$(dump notification --noredact)" || return 1
    printf '%s\n' "$d" | awk -v p="pkg=$pkg" 'index($0, p) { found = 1 } found && /android.text=/ && !shown { print; shown = 1 }'
}
notification_says() { local t; t="$(notification_text)" || return 1; [[ "$t" == *"$1"* ]]; }
no_notification() { local t; t="$(notification_text)" || return 1; [ -z "$t" ]; }
session_active() {
    local d
    d="$(dump media_session)" || return 1
    [[ "$(printf '%s\n' "$d" | grep -A15 "package=$pkg")" == *"active=true"* ]]
}
sublyte_log() { adb logcat -d -s Sublyte:I | tr -d '\r'; }
log_says() { local l; l="$(sublyte_log)" || return 1; [[ "$l" == *"$1"* ]]; }
# within <seconds> <command...>: true once the command is, checked every second
within() {
    local secs="$1" i
    shift
    for ((i = 0; i < secs; i++)); do
        "$@" && return 0
        sleep 1
    done
    "$@"
}

# --self-test: the helpers above, unmodified, against a stand-in adb that serves
# dumps as long as Android's (so a pipe that stops reading early would be cut
# off), and an adb that fails. Every verdict must be right. No emulator needed.
self_test() {
    local adb_fails=0 notification="" services="" session="" log="" wrong=0
    filler() { seq 1 200000 | sed 's/^/    filler line /'; }
    adb() {
        [ "$adb_fails" = 1 ] && return 1
        case "$*" in
            "shell dumpsys notification --noredact")
                printf 'Current Notification Manager state\r\n  Notification List:\r\n'
                if [ -n "$notification" ]; then
                    printf '    NotificationRecord(0x1: pkg=%s user=0 id=1)\r\n' "$pkg"
                    printf '        android.title=String (Sublyte)\r\n        android.text=String (%s)\r\n' "$notification"
                fi
                filler ;;
            "shell dumpsys activity services $pkg")
                printf 'ACTIVITY MANAGER SERVICES (dumpsys activity services)\r\n%s\r\n' "$services"
                filler ;;
            "shell dumpsys media_session")
                printf 'MEDIA SESSION SERVICE\r\n      package=%s\r\n      active=%s\r\n' "$pkg" "$session"
                filler ;;
            "logcat -d -s Sublyte:I") printf '%s\r\n' "$log"; filler ;;
            *) return 0 ;;
        esac
    }
    expect() {   # expect <true|false> <what> <command...>
        local want="$1" what="$2" got=true
        shift 2
        "$@" > /dev/null 2>&1 || got=false
        if [ "$got" = "$want" ]; then echo "right: $what is $got"
        else echo "WRONG: $what is $got"; wrong=$((wrong + 1)); fi
    }

    notification="Dark · D minor"
    expect true  "the notification says Dark, while it does" within 1 notification_says "Dark"
    expect false "... says Dreamy" notification_says "Dreamy"
    expect false "... is gone" no_notification
    notification=""
    expect false "no notification says Dark" notification_says "Dark"
    expect true  "no notification is gone" no_notification
    services="  * ServiceRecord{ $pkg/.SublytePlayer} isForeground=true foregroundId=1"
    expect true  "playing: playing_service" playing_service
    expect false "playing: not_playing_service" not_playing_service
    services="  (nothing)"
    expect false "stopped: playing_service" playing_service
    expect true  "stopped: not_playing_service" not_playing_service
    session=true
    expect true  "an active session" session_active
    session=false
    expect false "an inactive session" session_active
    log="I Sublyte : audio output let go"
    expect true  "the log says it let go, while it does" log_says "audio output let go"
    log="I Sublyte : engine made"
    expect false "... while it doesn't" log_says "audio output let go"
    adb_fails=1
    expect false "adb failing: playing_service" playing_service
    expect false "adb failing: not_playing_service" not_playing_service
    expect false "adb failing: no_notification" no_notification
    expect false "adb failing: notification_says" notification_says "Dark"
    expect false "adb failing: session_active" session_active
    expect false "adb failing: log_says" log_says "engine made"

    unset -f adb filler expect
    if [ "$wrong" -gt 0 ]; then echo "FAIL: $wrong wrong verdict(s)"; return 1; fi
    echo "PASS: every helper gives the right verdict"
}
if [ "${1:-}" = "--self-test" ]; then
    self_test
    exit $?
fi

adb root > /dev/null
sleep 3
adb wait-for-device
adb logcat -G 16M   # room for the whole test's log, printed if a check fails
mkdir -p dist

echo "--- Play on the Dreamy widget, with Sublyte closed"
check close_sublyte "Sublyte is closed for the test"
adb logcat -c
play 2
sleep 12
pid="$(pid_now)"
echo "pid: ${pid:-none}"
check '[ -n "$pid" ]' "the widget's Play starts Sublyte"
check playing_service "it plays as a foreground service (it keeps playing out of sight)"
text="$(notification_text)"
echo "notification: $text"
check '[[ "$text" == *Dreamy* ]]' "the notification says the widget's mood"
check session_active "it is a media notification (an active media session), shown without any permission"
adb shell cmd statusbar expand-notifications
sleep 3
adb exec-out screencap -p > dist/android-notification.png
adb shell cmd statusbar collapse

echo "--- Play on the Dark widget while Dreamy plays"
play 4
check 'within 10 notification_says "Dark"' "the playing loop switches to Dark"
echo "notification: $(notification_text)"

echo "--- Sublyte opened while the loop plays"
activity="$(adb shell cmd package resolve-activity --brief -c android.intent.category.LAUNCHER "$pkg" | tr -d '\r' | tail -1)"
adb shell am start -W -n "$activity" > /dev/null
sleep 10
adb exec-out screencap -p > dist/android-app-while-playing.png
check '[ "$(pid_now)" = "$pid" ]' "the app opens in the process that plays"
sublyte_log
check '[ "$(sublyte_log | grep -c "engine made")" = 1 ] && [ "$(sublyte_log | grep -c "window opened")" = 1 ]' \
      "the window and the widget share one engine (made once)"
uid="$(adb shell pm list packages -U "$pkg" | tr -d '\r' | sed -n 's/.*uid:\([0-9]*\).*/\1/p' | head -1)"
echo "audio players of uid $uid:"
adb shell dumpsys audio | tr -d '\r' | grep "u/pid:$uid/" || true
check playing_service "it is still playing"

echo "--- Out of sight"
adb shell input keyevent KEYCODE_HOME
sleep 20
check 'playing_service && [ "$(pid_now)" = "$pid" ]' "on the home screen, the loop keeps playing (20 s)"

echo "--- The notification's Roll, then Stop"
roll -1
sleep 3
check playing_service "the notification's Roll keeps the loop playing"
stop 4
sleep 4
check not_playing_service "Stop ends the foreground service"
check no_notification "... and takes the notification away"
sleep 18
check 'log_says "audio output let go"' "stopped and out of sight, Sublyte lets go of the audio output after the loop's tail"

echo "--- Roll on the Hopeful widget, with Sublyte closed"
check close_sublyte "Sublyte is closed"
roll 1
sleep 8
check 'not_playing_service && no_notification' "a roll while stopped plays nothing and shows no notification"
check close_sublyte "Sublyte is closed again"
play -1   # Play in the mood Sublyte is in
sleep 12
text="$(notification_text)"
echo "notification: $text"
check '[[ "$text" == *Hopeful* ]]' "the roll was kept: started again, Sublyte plays in the widget's mood (Hopeful)"
stop -1
sleep 3

if [ "$fails" -gt 0 ]; then
    echo "--- Sublyte's own log, with any Java errors:"
    adb logcat -d -v threadtime -s Sublyte:V AndroidRuntime:E System.err:W | tr -d '\r' || true
    echo "--- Android's notification service about Sublyte:"
    adb logcat -d -v threadtime | tr -d '\r' | grep -E "NotificationService|NotificationManager" | grep -i "sublyte" | tail -40 || true
    echo "--- Android's other lines about Sublyte (the last 80):"
    adb logcat -d -v threadtime | tr -d '\r' | grep -E "Sublyte|sublyte|AndroidRuntime|ActivityManager" | tail -80 || true
    echo "FAIL: $fails widget check(s) failed"
    exit 1
fi
echo "PASS: the widget's buttons and playing in the background"
