package com.sublyte.sublyte;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.graphics.drawable.Icon;
import android.media.MediaMetadata;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.os.Build;
import android.os.Bundle;
import android.os.IBinder;
import android.util.Log;

// rules.md "Home-screen widget and playing in the background": while the loop
// plays, this foreground service keeps Sublyte playing wherever you go, with
// the notification Android requires for it: "Sublyte", the mood and key, Roll
// and Stop; touching it opens Sublyte. It is a media notification (it has a
// media session), which Android shows without asking for any permission.
public final class SublytePlayer extends Service
{
    private static final String PLAY = "com.sublyte.sublyte.PLAY";   // a widget's Play
    private static final String KEEP = "com.sublyte.sublyte.KEEP";   // the loop started elsewhere
    private static final String ROLL = "roll";                       // the session's Roll button
    private static final String CHANNEL = "playing";
    private static final int NOTIFICATION = 1;

    private static SublytePlayer running;
    private MediaSession session;

    // A widget's Play: Android lets a widget start this even while Sublyte is
    // not running, and Sublyte must then show the notification at once.
    static PendingIntent playIntent (Context context, int mood)
    {
        Intent i = new Intent (context, SublytePlayer.class).setAction (PLAY).putExtra ("mood", mood);
        final int code = 2000 + mood + 1;
        final int flags = PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT;
        return Build.VERSION.SDK_INT >= 26 ? PendingIntent.getForegroundService (context, code, i, flags)
                                           : PendingIntent.getService (context, code, i, flags);
    }

    // The engine says whether the loop plays; the notification follows it.
    static void follow (Context context, boolean playing)
    {
        if (running != null)
        {
            if (playing) running.show();
            else running.finish();
            return;
        }
        if (! playing) return;

        // started in the app, or by a MIDI controller: keep playing out of sight
        Intent i = new Intent (context, SublytePlayer.class).setAction (KEEP);
        try
        {
            if (Build.VERSION.SDK_INT >= 26) context.startForegroundService (i);
            else context.startService (i);
        }
        catch (RuntimeException e)
        {
            // Android refuses while Sublyte is out of sight (a MIDI controller
            // started the loop): it plays on for as long as Android lets it.
        }
    }

    @Override
    public void onCreate()
    {
        super.onCreate();
        running = this;
        session = new MediaSession (this, "Sublyte");
        session.setCallback (new MediaSession.Callback()
        {
            // Android 13 and later draw the notification's buttons from the
            // session: Roll, and its pause button, which stops (Sublyte has no pause).
            @Override public void onPause() { SublyteBridge.press (SublyteBridge.STOP, SublyteBridge.CURRENT_MOOD); }
            @Override public void onStop() { SublyteBridge.press (SublyteBridge.STOP, SublyteBridge.CURRENT_MOOD); }
            @Override public void onCustomAction (String action, Bundle extras)
            {
                if (ROLL.equals (action)) SublyteBridge.press (SublyteBridge.ROLL, SublyteBridge.CURRENT_MOOD);
            }
        });
    }

    @Override
    public int onStartCommand (Intent intent, int flags, int startId)
    {
        running = this;
        show();   // first: Android wants the notification within seconds of the start
        if (intent != null && PLAY.equals (intent.getAction()))
            SublyteBridge.press (SublyteBridge.PLAY, intent.getIntExtra ("mood", SublyteBridge.CURRENT_MOOD));
        if (SublyteBridge.playingMood < 0) finish();
        return START_NOT_STICKY;
    }

    @Override
    public void onDestroy()
    {
        session.release();
        if (running == this) running = null;
        super.onDestroy();
    }

    @Override
    public IBinder onBind (Intent intent)
    {
        return null;
    }

    private void show()
    {
        session.setPlaybackState (new PlaybackState.Builder()
            .setActions (PlaybackState.ACTION_PAUSE | PlaybackState.ACTION_PLAY_PAUSE | PlaybackState.ACTION_STOP)
            .setState (PlaybackState.STATE_PLAYING, PlaybackState.PLAYBACK_POSITION_UNKNOWN, 1.0f)
            .addCustomAction (new PlaybackState.CustomAction.Builder (ROLL, "Roll", R.drawable.sublyte_dice).build())
            .build());
        session.setMetadata (new MediaMetadata.Builder()
            .putString (MediaMetadata.METADATA_KEY_TITLE, SublyteBridge.nowPlaying)
            .putString (MediaMetadata.METADATA_KEY_ARTIST, "Sublyte")
            .build());
        session.setActive (true);

        Notification n = notification();
        if (Build.VERSION.SDK_INT >= 29) startForeground (NOTIFICATION, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK);
        else startForeground (NOTIFICATION, n);
        Log.i (SublyteBridge.TAG, "notification: \"" + SublyteBridge.nowPlaying + "\"");
    }

    private void finish()
    {
        if (running == this) running = null;
        session.setActive (false);
        stopForeground (STOP_FOREGROUND_REMOVE);
        stopSelf();
    }

    private Notification notification()
    {
        Notification.Builder b;
        if (Build.VERSION.SDK_INT >= 26)
        {
            NotificationManager manager = getSystemService (NotificationManager.class);
            if (manager.getNotificationChannel (CHANNEL) == null)
            {
                NotificationChannel channel = new NotificationChannel (CHANNEL, "Playing", NotificationManager.IMPORTANCE_LOW);
                channel.setShowBadge (false);
                manager.createNotificationChannel (channel);
            }
            b = new Notification.Builder (this, CHANNEL);
        }
        else
        {
            b = new Notification.Builder (this);
        }

        Intent open = getPackageManager().getLaunchIntentForPackage (getPackageName());
        b.setSmallIcon (R.drawable.sublyte_notification)
         .setContentTitle ("Sublyte")
         .setContentText (SublyteBridge.nowPlaying)
         .setContentIntent (PendingIntent.getActivity (this, 1, open, PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT))
         .setOngoing (true)
         .setShowWhen (false)
         .setVisibility (Notification.VISIBILITY_PUBLIC)
         .setCategory (Notification.CATEGORY_TRANSPORT)
         .addAction (new Notification.Action.Builder (Icon.createWithResource (this, R.drawable.sublyte_dice), "Roll",
                         SublyteControls.intent (this, SublyteBridge.ROLL, SublyteBridge.CURRENT_MOOD)).build())
         .addAction (new Notification.Action.Builder (Icon.createWithResource (this, R.drawable.sublyte_stop), "Stop",
                         SublyteControls.intent (this, SublyteBridge.STOP, SublyteBridge.CURRENT_MOOD)).build())
         .setStyle (new Notification.MediaStyle().setMediaSession (session.getSessionToken()).setShowActionsInCompactView (0, 1));
        if (Build.VERSION.SDK_INT >= 31) b.setForegroundServiceBehavior (Notification.FOREGROUND_SERVICE_IMMEDIATE);
        return b.build();
    }
}
