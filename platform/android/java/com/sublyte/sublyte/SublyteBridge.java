package com.sublyte.sublyte;

import android.content.Context;
import android.util.Log;

// rules.md "Home-screen widget and playing in the background": the calls
// between the Java side (the widgets, the notification and its service) and
// the engine (src/android/SublyteAndroid.cpp). Everything runs on the main
// thread, which is also JUCE's message thread.
final class SublyteBridge
{
    // quick::Action in src/plugin/QuickControls.h
    static final int ROLL = 0, PLAY = 1, STOP = 2;
    static final int CURRENT_MOOD = -1;   // quick::currentMood: the mood that plays

    static Context app;

    // As the engine last told: the mood the loop plays in (-1: stopped), and
    // the notification's line. A new process plays nothing until told.
    static int playingMood = -1;
    static String nowPlaying = "";

    static void start (Context context)
    {
        app = context.getApplicationContext();
        nativeStart();
    }

    static void press (int action, int mood)
    {
        nativePress (action, mood);
    }

    // From the engine: what plays changed (or a button was pressed). Called
    // from C++, which can't report a Java exception: one is logged here, and a
    // widget that fails to update can't keep the notification from following.
    static void onState (int mood, String text)
    {
        playingMood = mood;
        nowPlaying = text;
        Log.i (TAG, "state: mood " + mood + ", \"" + text + "\"");
        try { MoodWidget.updateAll (app); }
        catch (RuntimeException e) { Log.e (TAG, "the widgets did not update", e); }
        try { SublytePlayer.follow (app, mood >= 0); }
        catch (RuntimeException e) { Log.e (TAG, "the notification did not follow", e); }
    }

    // bin/android-widget-test.sh reads this tag ("adb logcat -s Sublyte")
    static final String TAG = "Sublyte";

    private static native void nativeStart();
    private static native void nativePress (int action, int mood);

    private SublyteBridge() {}
}
