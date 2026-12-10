// Android only: tools/make-android-project.py compiles it into the app (with
// JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1); CMake never sees it.
// rules.md "Home-screen widget and playing in the background".
//
// JUCE makes an Android app's JUCEApplication only when its activity (the
// window) starts, and ends the process when that activity goes. The widget and
// the notification must work with no activity at all, so the engine belongs to
// the process, not to the window:
//
//   Playback  the processor with its audio output and MIDI inputs (JUCE's
//             StandalonePluginHolder), made at the first need: the app opening,
//             or a widget button pressed while Sublyte is closed. It tells the
//             Java side whenever what the widget and the notification show
//             changes, keeps the loop saved, and lets go of the audio output
//             while nothing plays and the app is out of sight.
//   App       JUCE's app: the window, around the same engine.
//   JNI       the calls to and from platform/android/java/.../SublyteBridge.java.
//
// Everything here runs on Android's main thread, which is JUCE's message thread.

#include <android/log.h>
#include <jni.h>

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/juce_audio_plugin_client.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

#include "../plugin/PluginProcessor.h"
#include "../plugin/QuickControls.h"

namespace
{
using juce::StandalonePluginHolder;

// For bin/android-widget-test.sh, which reads Android's log ("adb logcat -s Sublyte")
void logLine (const char* what) { __android_log_print (ANDROID_LOG_INFO, "Sublyte", "%s", what); }

// SublyteBridge.onState (int playingMood, String nowPlaying), cached by nativeStart
JavaVM* javaVm = nullptr;
jclass bridgeClass = nullptr;
jmethodID onStateMethod = nullptr;

class Playback final : private juce::Timer
{
public:
    // Never deleted: the process ends with System.exit, or is killed.
    static Playback& get()
    {
        static auto* playback = new Playback();
        return *playback;
    }

    // A widget or notification button.
    void press (int action, int mood)
    {
        if (action < (int) quick::Action::roll || action > (int) quick::Action::stop) return;
        logLine (("press: action " + juce::String (action) + ", mood " + juce::String (mood)).toRawUTF8());
        quick::press (processor(), (quick::Action) action, mood);
        save();
        report (true);
    }

    // The app's window takes the engine, and keeps it until the process ends.
    std::unique_ptr<StandalonePluginHolder> holderForWindow()
    {
        if (holder() == nullptr) owned = makeHolder();
        wake();
        jassert (owned != nullptr);   // one window per process
        return std::move (owned);
    }

    void setAppInSight (bool inSight)
    {
        appInSight = inSight;
        if (inSight) wake();
        else save();
    }

    // Where JUCE's own standalone app keeps it, so a loop saved before this
    // version opens too.
    void save()
    {
        if (auto* h = holder())
        {
            h->savePluginState();
            properties.saveIfNeeded();
        }
    }

    // The app is ending; its window takes the engine with it.
    void shutdown()
    {
        save();
        stopTimer();
        owned.reset();
    }

private:
    Playback()
    {
        juce::PropertiesFile::Options options;   // as JUCE's standalone app sets them
        options.applicationName = "Sublyte";
        options.filenameSuffix = ".settings";
        options.osxLibrarySubFolder = "Application Support";
        properties.setStorageParameters (options);
        startTimer (250);
    }

    static StandalonePluginHolder* holder() { return StandalonePluginHolder::getInstance(); }

    static SublyteProcessor* current()
    {
        auto* h = holder();
        return h != nullptr ? dynamic_cast<SublyteProcessor*> (h->processor.get()) : nullptr;
    }

    // As JUCE's standalone app makes it on a phone: the saved loop, no audio
    // input, every MIDI input opened.
    std::unique_ptr<StandalonePluginHolder> makeHolder()
    {
        auto made = std::make_unique<StandalonePluginHolder> (properties.getUserSettings(), false);
        logLine ("engine made");
        return made;
    }

    SublyteProcessor& processor()
    {
        if (holder() == nullptr) owned = makeHolder();
        wake();
        return *current();
    }

    // The audio output is open while the loop plays or the app is in sight,
    // and let go (it saves the battery) once neither has been true for longer
    // than the loop's tail, unless a MIDI keyboard or controller is plugged
    // in: its notes play over the loop, stopped or not.
    void wake()
    {
        quietTicks = 0;
        if (auto* h = holder(); h != nullptr && h->deviceManager.getCurrentAudioDevice() == nullptr)
        {
            h->deviceManager.restartLastAudioDevice();
            logLine ("audio output opened again");
        }
    }

    void timerCallback() override
    {
        report (false);
        auto* h = holder();
        auto* p = current();
        if (h == nullptr || p == nullptr || appInSight || p->isOwnTransportPlaying())
        {
            quietTicks = 0;
            return;
        }
        if (h->deviceManager.getCurrentAudioDevice() == nullptr || ++quietTicks < ticksBeforeLettingGo)
            return;
        quietTicks = 0;
        if (! juce::MidiInput::getAvailableDevices().isEmpty())
            return;   // asked again after the same wait
        h->deviceManager.closeAudioDevice();
        logLine ("audio output let go");
    }

    static constexpr int ticksPerSecond = 4;
    static constexpr int ticksBeforeLettingGo = 15 * ticksPerSecond;   // getTailLengthSeconds() is 12

    // What the widgets and the notification show; told to Java when it changes
    // (a button here, the app, or a MIDI controller).
    void report (bool always)
    {
        int mood = -1;
        juce::String text;
        if (auto* p = current())
        {
            mood = quick::playingMood (*p);
            if (mood >= 0) text = quick::nowPlaying (*p);
        }
        if (! always && mood == shownMood && text == shownText) return;
        if (shownMood >= 0 && mood < 0) save();   // the loop stopped
        shownMood = mood;
        shownText = text;
        tellJava (mood, text);
    }

    static void tellJava (int mood, const juce::String& text)
    {
        JNIEnv* env = nullptr;
        if (javaVm == nullptr || onStateMethod == nullptr
            || javaVm->GetEnv (reinterpret_cast<void**> (&env), JNI_VERSION_1_6) != JNI_OK || env == nullptr)
            return;
        jstring javaText = env->NewStringUTF (text.toRawUTF8());
        env->CallStaticVoidMethod (bridgeClass, onStateMethod, (jint) mood, javaText);
        if (env->ExceptionCheck())
        {
            env->ExceptionDescribe();
            env->ExceptionClear();
        }
        env->DeleteLocalRef (javaText);
    }

    juce::ScopedJuceInitialiser_GUI juceGui;   // the message thread, before any activity exists
    juce::ApplicationProperties properties;
    std::unique_ptr<StandalonePluginHolder> owned;   // until the window takes it
    bool appInSight = false;
    int quietTicks = 0, shownMood = -1;
    juce::String shownText;
};

class App final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Sublyte"; }
    const juce::String getApplicationVersion() override
    {
       #ifdef JucePlugin_VersionString
        return JucePlugin_VersionString;
       #else
        return {};
       #endif
    }
    bool moreThanOneInstanceAllowed() override { return true; }
    void anotherInstanceStarted (const juce::String&) override {}

    void initialise (const juce::String&) override
    {
        auto& playback = Playback::get();
        window = std::make_unique<juce::StandaloneFilterWindow> (
            getApplicationName(),
            juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId),
            playback.holderForWindow());
        window->setVisible (true);
        playback.setAppInSight (true);
        logLine ("window opened");
    }

    void shutdown() override
    {
        Playback::get().shutdown();
        window = nullptr;
    }

    void suspended() override { Playback::get().setAppInSight (false); }
    void resumed() override { Playback::get().setAppInSight (true); }

    void systemRequestedQuit() override
    {
        Playback::get().save();
        quit();
    }

private:
    std::unique_ptr<juce::StandaloneFilterWindow> window;
};
}   // namespace

JUCE_CREATE_APPLICATION_DEFINE (App)

// ---------------------------------------------------------------------------
// JNI: SublyteBridge's native methods

extern "C" JNIEXPORT void JNICALL Java_com_sublyte_sublyte_SublyteBridge_nativeStart (JNIEnv*, jclass);
extern "C" JNIEXPORT void JNICALL Java_com_sublyte_sublyte_SublyteBridge_nativePress (JNIEnv*, jclass, jint, jint);

// From SublyteApp.onCreate, once JUCE is loaded: cheap, the engine waits for a need.
extern "C" JNIEXPORT void JNICALL Java_com_sublyte_sublyte_SublyteBridge_nativeStart (JNIEnv* env, jclass bridge)
{
    env->GetJavaVM (&javaVm);
    bridgeClass = static_cast<jclass> (env->NewGlobalRef (bridge));
    onStateMethod = env->GetStaticMethodID (bridge, "onState", "(ILjava/lang/String;)V");
}

// action: quick::Action's number; mood: 0..numMoods-1, or quick::currentMood
extern "C" JNIEXPORT void JNICALL Java_com_sublyte_sublyte_SublyteBridge_nativePress (JNIEnv*, jclass, jint action, jint mood)
{
    Playback::get().press ((int) action, (int) mood);
}
