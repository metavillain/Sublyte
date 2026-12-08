<img src="assets/icon/icon.png" width="112" align="right" alt="">

# Sublyte: a calm loop synth for jamming

[![Build](https://github.com/metavillain/Sublyte/actions/workflows/build.yml/badge.svg)](https://github.com/metavillain/Sublyte/actions/workflows/build.yml)

Sublyte makes slow, mellow string, orchestral and ambient chord loops to play
along with on guitar, piano or anything else. Pick a mood, roll the dice, press
play: the loop repeats for as long as you jam, gently changing on each pass so
it never feels stuck.

> **⬇️ [Download Sublyte 0.3.0](https://github.com/metavillain/Sublyte/releases/tag/v0.3.0)** for Windows or Mac
> · **🎧 [Hear the demos](#-listen)**, one for each mood.
>
> **Early days (0.3).** It plays and passes its tests on Windows and Mac. The
> moods, sounds and controls are first drafts. New in 0.3: more strings, and
> choose your instruments. Coming next: Sublyte for Android phones.

![Sublyte](docs/screenshot.png)

## What it does

- **Nine moods** (Calm, Hopeful, Dreamy, Wistful, Dark, Floating, Nocturne,
  Ancient, Glow), each with its own scale, chord colours, tempo and space; the
  key is shown and can be changed. **Mood knobs** shape every layer at once:
  Brightness, Softness, Motion and Density.
- **Roll a chord loop and its sounds**: 2 to 8 chords, 1, 2 or 4
  bars each. Click any chord to change it. **Lock** the chords or any layer's
  sound to keep it while you roll the rest, and **Back** undoes a roll.
- **Made for playing along**: every chord shows its notes, the scale's notes
  are listed for soloing, and the next chord glows just before it arrives.
- **Four layers**, each with its own switch, sound and volume: the chords, a
  low drone, a slow arpeggio, and a floating violin melody.
- **Real recordings blended with synthesis**: string section, solo violin,
  upright piano and harp, each layered with a synth sound (pads, plucks, bells,
  and a modelled *biwa*). One knob moves between real and synth.
- **More strings** *(new in 0.3.0)*: viola section, cello section and solo cello, the
  Chinese *erhu*, the Vietnamese *đàn tranh* (the guzheng's cousin), a bowed
  psaltery, a medieval lyre, a Hungarian zither, and a modelled *sitar*.
- **The Instruments panel** *(new in 0.3.0)*: press *Instruments* at the top right and
  switch any instrument on or off. Off, the dice never roll it and the layer
  menus leave it out; a layer playing it changes at once. Kept on your
  computer, for the app and every project.
- **Fine-tune** any layer: tone, attack, release, width, movement, air, shape,
  space, octave.
- **In a DAW** it follows the DAW's tempo and play/stop. MIDI notes play live
  over the loop.
- **Play it from a MIDI controller** *(new in 0.2.0)*: right-click any
  control, choose *Learn MIDI*, and move a knob or press a pad.
  Roll, Back, the locks and play / stop can be pads too, and a DAW can press
  them (they are parameters). While the loop plays, a roll lands on the next
  bar. Assignments are kept on your computer, for the app and every project.
- Windows (VST3 + app) and Mac (AU + VST3 + app).
- **Phones and tablets** *(coming in the next release)*: an Android app, and an
  iPhone / iPad app with an AUv3 plugin for music apps like GarageBand and AUM.
  Held sideways and laid out for fingers: the loop on one page, a swipe to the
  layers and the mix; press and hold a control for its MIDI menu. A tablet gets
  the full window. On Android, **home-screen widgets**, one per mood, roll and
  play without opening Sublyte, and the loop keeps playing when you leave, with
  a notification.

## 🎧 Listen

One demo for each mood, straight out of Sublyte: a minute of the loop, then
stop and the reverb's tail. Nothing added afterwards. (MP3, 1.6 MB each.)
Rendered with 0.1.0; 0.2.0 renders every one of them bit for bit the same,
and 0.3.0 to within the smallest step of the 16-bit file.

| Mood | Key, tempo | Sounds (chords, drone, arpeggio, melody) |
|---|---|---|
| [Calm](https://github.com/metavillain/Sublyte/releases/download/v0.1.0/demo-1-calm.mp3) | D major, 64 BPM | Strings, Cello Drone, Harp, Solo Violin |
| [Hopeful](https://github.com/metavillain/Sublyte/releases/download/v0.1.0/demo-2-hopeful.mp3) | D mixolydian, 72 BPM | Strings, Cello Drone, Piano, Solo Violin |
| [Dreamy](https://github.com/metavillain/Sublyte/releases/download/v0.1.0/demo-3-dreamy.mp3) | D lydian, 60 BPM | Glass Pad, Deep Pad, Glass Bells, Violin + Air |
| [Wistful](https://github.com/metavillain/Sublyte/releases/download/v0.1.0/demo-4-wistful.mp3) | D dorian, 66 BPM | Warm Pad, Cello Drone, Piano, Solo Violin |
| [Dark](https://github.com/metavillain/Sublyte/releases/download/v0.1.0/demo-5-dark.mp3) | D minor, 58 BPM | Warm Pad, Deep Pad, Biwa, Solo Violin |
| [Floating](https://github.com/metavillain/Sublyte/releases/download/v0.1.0/demo-6-floating.mp3) | D major, 56 BPM | Glass Pad, Sub Hum, Glass Bells, Violin + Air |
| [Nocturne](https://github.com/metavillain/Sublyte/releases/download/v0.1.0/demo-7-nocturne.mp3) | D minor, 60 BPM | Piano, Deep Pad, Piano, Soft Lead |
| [Ancient](https://github.com/metavillain/Sublyte/releases/download/v0.1.0/demo-8-ancient.mp3) | D phrygian, 62 BPM | Warm Pad, Cello Drone, Biwa, Biwa |
| [Glow](https://github.com/metavillain/Sublyte/releases/download/v0.1.0/demo-9-glow.mp3) | D major, 68 BPM | Strings, Deep Pad, Harp, Violin + Air |

## ⬇️ Download

**Sublyte 0.3.0 is out:** [release page and notes](https://github.com/metavillain/Sublyte/releases/tag/v0.3.0).
Download the zip for your computer, unzip it, and open *READ ME FIRST.txt*. No other software needed.

| Platform | Download | What you get |
|---|---|---|
| **Windows** 10 / 11 (64-bit) | [Sublyte-0.3.0-Windows.zip](https://github.com/metavillain/Sublyte/releases/download/v0.3.0/Sublyte-0.3.0-Windows.zip) (37 MB) | app + VST3 plugin |
| **Mac** (Apple Silicon + Intel, macOS 10.13+) | [Sublyte-0.3.0-macOS.zip](https://github.com/metavillain/Sublyte/releases/download/v0.3.0/Sublyte-0.3.0-macOS.zip) (85 MB) | app + Audio Unit + VST3 |
| **Android** 7.0 or newer | from the next release: *Sublyte-…-Android.apk* | app |

**Android:** open the APK on the phone and allow your browser or file app to
install apps when it asks (Android calls them "unknown apps"). Sublyte asks for
nothing. Not on Google Play yet. **iPhone and iPad** cannot install from
a download page: until Sublyte is on the App Store, build it with Xcode (below).

Newer versions, when there are some, are always at
**[the latest release](https://github.com/metavillain/Sublyte/releases/latest)**.

Not from a big company, so Windows and macOS warn the first time:
**Windows:** *More info → Run anyway*. **Mac:** *System Settings → Privacy &
Security → Open Anyway* (macOS 14 and older: right-click → *Open*).

## Building it yourself

You need Visual Studio 2022 (Windows) or Xcode (Mac), CMake 3.22 or newer, and
Git.

```
git clone --recursive https://github.com/metavillain/Sublyte.git
cd Sublyte
cmake -B build
cmake --build build --config Release
```

On Windows, `powershell -ExecutionPolicy Bypass -File bin\check.ps1` builds and
runs every check: the audio tests through the real plugin, pluginval and UI
snapshots.

**iPhone and iPad** (on a Mac, with Xcode): `cmake -B build-ios -G Xcode
-DCMAKE_SYSTEM_NAME=iOS`, then open `build-ios/Sublyte.xcodeproj`, choose your
team for signing, and run the *Sublyte_Standalone* scheme on your device (the
AUv3 plugin comes inside the app).

**Android:** JUCE builds Android apps through its Projucer, so
`python3 tools/make-android-project.py` writes `android/Sublyte.jucer` from
`CMakeLists.txt`; `Projucer --resave android/Sublyte.jucer` makes an Android
Studio project in `android/Builds/Android`. The `android` job in
`.github/workflows/build.yml` is the whole recipe.

## Credits

**Recordings:** [VSCO 2 Community Edition](https://github.com/sgossner/VSCO-2-CE)
by **Versilian Studios**, recorded by Sam Gossner and Simon Dalzell, sample
cutting by Elan Hickler (Soundemote). The đàn tranh and the bowed psaltery are
from the [Versilian Community Sample Library](https://github.com/sgossner/VCSL),
also by Versilian Studios. From the [sfzinstruments](https://github.com/sfzinstruments)
collection: the Karoryfer x bigcat cello, played by Kamila Borowiak; the
Aliexpress erhu; Cithara Barbarica (the medieval lyre); and the Hungarian
zither. All released into the public domain (CC0). Thank you. Sublyte uses
trimmed, looped and compressed excerpts; the original recordings are at those
links, and `tools/fetch-samples.ps1` lists exactly which ones.

Built with [JUCE](https://juce.com).

## License

GNU Affero General Public License v3 (see `LICENSE`). The recordings keep their
own CC0 dedication.
