#!/usr/bin/env bash
# Builds the Mac download: dist/Sublyte-<version>-macOS.zip
# (Apple Silicon + Intel, macOS 10.13+). Needs a Release build first; run on a
# Mac (CI runs it on a tag).
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"

version="$(sed -n 's/^project(Sublyte VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)"
name="Sublyte-$version-macOS"
rel="$root/build/Sublyte_artefacts/Release"
pkg="$root/dist/$name"

rm -rf "$pkg" "$root/dist/$name.zip"
mkdir -p "$pkg/Source"

# --- the app, the plugins -------------------------------------------------------
cp -R "$rel/Standalone/Sublyte.app" "$rel/AU/Sublyte.component" "$rel/VST3/Sublyte.vst3" "$pkg/"

# Ad-hoc signature: Apple Silicon Macs refuse to run completely unsigned code.
# (A paid Apple Developer ID + notarisation would remove the first-run warning.)
for bundle in "$pkg/Sublyte.app" "$pkg/Sublyte.component" "$pkg/Sublyte.vst3"; do
    codesign --force --deep --sign - "$bundle"
done

# --- licences, source -----------------------------------------------------------
cp LICENSE "$pkg/LICENSE.txt"
sed "s/{{VERSION}}/$version/" bin/package-credits.txt > "$pkg/CREDITS.txt"
git archive --format=zip -o "$pkg/Source/Sublyte-$version-source.zip" HEAD

# --- installer --------------------------------------------------------------------
cat > "$pkg/Install Sublyte.command" <<'EOF'
#!/bin/bash
# Installs Sublyte for your user account (no admin password needed).
cd "$(dirname "$0")"

AU="$HOME/Library/Audio/Plug-Ins/Components"
VST3="$HOME/Library/Audio/Plug-Ins/VST3"
APPS="$HOME/Applications"
mkdir -p "$AU" "$VST3" "$APPS"

rm -rf "$AU/Sublyte.component" "$VST3/Sublyte.vst3" "$APPS/Sublyte.app"
cp -R Sublyte.component "$AU/"
cp -R Sublyte.vst3 "$VST3/"
cp -R Sublyte.app "$APPS/"

# Clear the "downloaded from the internet" flag so macOS lets Sublyte run
xattr -dr com.apple.quarantine "$AU/Sublyte.component" "$VST3/Sublyte.vst3" "$APPS/Sublyte.app" 2>/dev/null

# Make GarageBand / Logic notice the new Audio Unit
killall -9 AudioComponentRegistrar 2>/dev/null

echo
echo "  Sublyte is installed!"
echo
echo "  App:     ~/Applications/Sublyte.app"
echo "  Plugins: ~/Library/Audio/Plug-Ins (Audio Unit + VST3)"
echo
echo "  In GarageBand or Logic: AU Instruments > Sublyte > Sublyte."
echo
open "$APPS/Sublyte.app"
EOF
chmod +x "$pkg/Install Sublyte.command"

# --- read me ------------------------------------------------------------------------
cat > "$pkg/READ ME FIRST.txt" <<EOF
Sublyte $version for Mac - a calm loop synth for jamming
========================================================

Works on Apple Silicon and Intel Macs, macOS 10.13 or newer.


1) INSTALL (one double-click)
-----------------------------
- Double-click "Install Sublyte.command".
- macOS will probably say it "can't be verified" or "cannot be opened",
  because Sublyte isn't from the App Store or a paid Apple developer. To allow it:
    macOS 15 (Sequoia) and newer:
        click "Done", open System Settings > Privacy & Security, scroll down,
        click "Open Anyway" next to "Install Sublyte.command", then confirm.
    macOS 14 and older:
        right-click (or Control-click) the file > Open > Open.
- A Terminal window says "Sublyte is installed!" and the app opens.

  Prefer Terminal? This does the same, then double-click the installer:
      xattr -dr com.apple.quarantine ~/Downloads/$name


2) JUST PLAY
------------
- Open Sublyte from the Applications folder in your home folder.
- Pick your speakers or headphones (and a MIDI keyboard, if you have one) under
  "Options" at the top-left of the window.
- Pick a mood, press Roll, press Play, and play along.


3) USE IT IN GARAGEBAND, LOGIC OR ANOTHER DAW
---------------------------------------------
- GarageBand / Logic: make a Software Instrument track, click the instrument
  slot > AU Instruments > Sublyte > Sublyte.
- Ableton, REAPER, Bitwig ...: re-scan plugins, then add Sublyte (VST3 or AU).
- Sublyte plays when your DAW plays, at your DAW's tempo.


4) PLAYING ALONG
----------------
- Each chord card shows its notes; the notes of the scale are listed under the loop.
- The next chord glows just before it arrives.
- Roll changes the chords and the sounds. Click a padlock to keep the chords, or
  one layer's sound, while you roll the rest. Back undoes a roll.
- Click any chord to change it. Variation sets how much each pass changes.
- Fine-tune on any layer shapes its sound; hover over anything and the bar at the
  bottom says what it does.
- Instruments (top right) lists every instrument with an on / off switch. Off,
  the dice never roll it and the layer menus leave it out.


Sublyte is free software (GNU AGPLv3, see LICENSE.txt); its source code is in
the Source folder. Recordings: Versilian Studios and the sfzinstruments
collection, public domain (see CREDITS.txt).
EOF

# --- zip (ditto keeps the app and plugin bundles intact) -------------------------
cd "$root/dist"
ditto -c -k --sequesterRsrc --keepParent "$name" "$name.zip"
echo "Created dist/$name.zip ($(du -h "$name.zip" | cut -f1))"
