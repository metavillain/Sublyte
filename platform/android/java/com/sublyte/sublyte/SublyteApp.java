package com.sublyte.sublyte;

// The app's process: JUCE first (JuceApp loads it), then the bridge to the
// engine, before any widget button, notification button or window arrives.
public class SublyteApp extends com.rmsl.juce.JuceApp
{
    @Override
    public void onCreate()
    {
        super.onCreate();
        SublyteBridge.start (this);
    }
}
