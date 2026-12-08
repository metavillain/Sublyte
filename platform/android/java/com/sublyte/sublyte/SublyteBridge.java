package com.sublyte.sublyte;

import android.content.Context;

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

    // From the engine: what plays changed (or a button was pressed).
    static void onState (int mood, String text)
    {
        playingMood = mood;
        nowPlaying = text;
        MoodWidget.updateAll (app);
        SublytePlayer.follow (app, mood >= 0);
    }

    private static native void nativeStart();
    private static native void nativePress (int action, int mood);

    private SublyteBridge() {}
}
