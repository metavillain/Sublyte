package com.sublyte.sublyte;

import android.appwidget.AppWidgetManager;
import android.appwidget.AppWidgetProvider;
import android.content.ComponentName;
import android.content.Context;
import android.widget.RemoteViews;

// rules.md "Home-screen widget": one mood per widget, with Roll and
// Play / Stop and nothing else. Android's widget list offers one per mood:
// MoodWidgets, which tools/make-android-project.py writes from the moods in
// src/engine/Theory.cpp.
public abstract class MoodWidget extends AppWidgetProvider
{
    private final int mood;

    protected MoodWidget (int mood)
    {
        this.mood = mood;
    }

    @Override
    public void onUpdate (Context context, AppWidgetManager manager, int[] ids)
    {
        manager.updateAppWidget (ids, views (context, mood));
    }

    // Stop while the loop plays in this widget's mood, Play otherwise (in
    // another mood, Play switches to this one).
    static RemoteViews views (Context context, int mood)
    {
        final boolean playsHere = SublyteBridge.playingMood == mood;
        final String name = MoodWidgets.NAMES[mood];
        RemoteViews v = new RemoteViews (context.getPackageName(), R.layout.sublyte_widget);
        v.setTextViewText (R.id.sublyte_widget_mood, name);
        v.setOnClickPendingIntent (R.id.sublyte_widget_roll, SublyteControls.intent (context, SublyteBridge.ROLL, mood));
        v.setContentDescription (R.id.sublyte_widget_roll, "Roll a new " + name + " loop");
        v.setImageViewResource (R.id.sublyte_widget_play, playsHere ? R.drawable.sublyte_stop : R.drawable.sublyte_play);
        v.setContentDescription (R.id.sublyte_widget_play, playsHere ? "Stop" : "Play " + name);
        v.setOnClickPendingIntent (R.id.sublyte_widget_play,
                                   playsHere ? SublyteControls.intent (context, SublyteBridge.STOP, mood)
                                             : SublytePlayer.playIntent (context, mood));
        return v;
    }

    static void updateAll (Context context)
    {
        AppWidgetManager manager = AppWidgetManager.getInstance (context);
        for (int m = 0; m < MoodWidgets.CLASSES.length; ++m)
        {
            int[] ids = manager.getAppWidgetIds (new ComponentName (context, MoodWidgets.CLASSES[m]));
            if (ids != null && ids.length > 0)
                manager.updateAppWidget (ids, views (context, m));
        }
    }
}
