package com.sublyte.sublyte;

import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

// Roll and Stop, from a widget or the notification: a broadcast, which Android
// delivers whether or not Sublyte is running, and which needs no notification
// (Roll while stopped makes no sound). Play goes to SublytePlayer instead:
// playing out of sight needs its notification.
public final class SublyteControls extends BroadcastReceiver
{
    private static final String PRESS = "com.sublyte.sublyte.PRESS";

    static PendingIntent intent (Context context, int action, int mood)
    {
        Intent i = new Intent (context, SublyteControls.class)
                       .setAction (PRESS)
                       .putExtra ("action", action)
                       .putExtra ("mood", mood);
        // one PendingIntent per button and mood: the request code tells them apart
        return PendingIntent.getBroadcast (context, 1000 + action * 100 + mood + 1, i,
                                           PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
    }

    @Override
    public void onReceive (Context context, Intent intent)
    {
        if (PRESS.equals (intent.getAction()))
            SublyteBridge.press (intent.getIntExtra ("action", -1),
                                 intent.getIntExtra ("mood", SublyteBridge.CURRENT_MOOD));
    }
}
