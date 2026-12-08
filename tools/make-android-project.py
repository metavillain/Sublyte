#!/usr/bin/env python3
"""Writes android/Sublyte.jucer: the Android app's Projucer project.

JUCE's CMake API does not build for Android, so the Android app is made by the
Projucer (JUCE's project generator), which needs a .jucer file. This script
writes that file from CMakeLists.txt, so the Android app always compiles the
same sources and embeds the same recordings as the desktop and iOS builds:
nothing to keep in step by hand. CI runs it, then

    Projucer --resave android/Sublyte.jucer      (writes android/Builds/Android)
    cd android/Builds/Android && ./gradlew assembleRelease_Release

android/ is generated and never committed (CLAUDE.md, Toolchain).
rules.md "Phones and tablets": held sideways, no permissions, id com.sublyte.sublyte.

    python3 tools/make-android-project.py
"""

import pathlib
import re
import sys
from xml.sax.saxutils import quoteattr

ROOT = pathlib.Path(__file__).resolve().parent.parent
CMAKE = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")

# Everything below must agree with juce_add_plugin(Sublyte ...) in CMakeLists.txt.
BUNDLE_ID = "com.sublyte.sublyte"
COMPANY = "Sublyte"

MODULES = [
    "juce_audio_basics", "juce_audio_devices", "juce_audio_formats", "juce_audio_plugin_client",
    "juce_audio_processors", "juce_audio_processors_headless", "juce_audio_utils", "juce_core",
    "juce_data_structures", "juce_events", "juce_graphics", "juce_gui_basics", "juce_gui_extra",
]


def cmake_list(name):
    """The items of set(<name> ...) in CMakeLists.txt."""
    match = re.search(r"set\(" + name + r"\s+(.*?)\)", CMAKE, re.S)
    if not match:
        sys.exit(f"make-android-project: set({name} ...) not found in CMakeLists.txt")
    return [item for item in match.group(1).split() if not item.startswith("#")]


def cmake_value(pattern, what):
    match = re.search(pattern, CMAKE)
    if not match:
        sys.exit(f"make-android-project: {what} not found in CMakeLists.txt")
    return match.group(1)


version = cmake_value(r"project\(Sublyte VERSION ([0-9]+\.[0-9]+\.[0-9]+)", "the version")
major, minor, patch = (int(n) for n in version.split("."))
version_code = major * 10000 + minor * 100 + patch   # 0.3.0 -> 300: Android needs it to only ever go up
manufacturer_code = cmake_value(r"PLUGIN_MANUFACTURER_CODE (\w+)", "PLUGIN_MANUFACTURER_CODE")
plugin_code = cmake_value(r"PLUGIN_CODE (\w+)", "PLUGIN_CODE")
description = cmake_value(r'DESCRIPTION "([^"]+)"', "DESCRIPTION")
if cmake_value(r"BUNDLE_ID ([\w.]+)", "BUNDLE_ID") != BUNDLE_ID:
    sys.exit("make-android-project: BUNDLE_ID in CMakeLists.txt differs from this script's")

sources = cmake_list("SUBLYTE_ENGINE_SOURCES") + cmake_list("SUBLYTE_PLUGIN_SOURCES")
headers = sorted(str(p.relative_to(ROOT)).replace("\\", "/") for p in (ROOT / "src").rglob("*.h"))
options = dict(item.split("=", 1) for item in cmake_list("SUBLYTE_JUCE_OPTIONS"))
options.pop("JUCE_USE_WINDOWS_MEDIA_FORMAT", None)   # Windows only

samples_dir = ROOT / "assets" / "samples"
samples = ["assets/samples/manifest.txt"] + sorted(
    f"assets/samples/{p.name}" for p in samples_dir.glob("*.ogg"))
if len(samples) < 2:
    sys.exit("make-android-project: no recordings in assets/samples")
# The Projucer's icon.png (Android 7), and the adaptive icon that fills the
# launcher's shape on Android 8+ (both drawn by tools/IconBuilder.cpp)
for icon in ("assets/icon/icon.png", "assets/icon/icon-small.png",
             "assets/icon/android/res/drawable-anydpi-v26/icon.xml",
             "assets/icon/android/res/drawable-nodpi/sublyte_icon_foreground.png",
             "assets/icon/android/res/drawable-nodpi/sublyte_icon_background.png"):
    if not (ROOT / icon).is_file():
        sys.exit(f"make-android-project: {icon} is missing")

lines = []
add = lines.append
file_id = 0


def file_entry(path, compile_it, resource):
    global file_id
    file_id += 1
    add(f'      <FILE id="F{file_id:04d}" name={quoteattr(pathlib.PurePosixPath(path).name)} '
        f'compile="{1 if compile_it else 0}" resource="{1 if resource else 0}" file={quoteattr("../" + path)}/>')


add('<?xml version="1.0" encoding="UTF-8"?>')
add("")
add("<!-- Written by tools/make-android-project.py from CMakeLists.txt: do not edit, re-run it. -->")
add(f'<JUCERPROJECT id="SbAnd1" name="Sublyte" projectType="audioplug" version="{version}"')
add(f'              companyName="{COMPANY}" companyCopyright="{COMPANY}" bundleIdentifier="{BUNDLE_ID}"')
add(f'              pluginFormats="buildStandalone" pluginName="Sublyte" pluginDesc={quoteattr(description)}')
add(f'              pluginManufacturerCode="{manufacturer_code}" pluginCode="{plugin_code}"')
add('              pluginCharacteristicsValue="pluginIsSynth,pluginWantsMidiIn"')
add('              cppLanguageStandard="20" addUsingNamespaceToJuceHeader="0" useAppConfig="0"')
add('              binaryDataNamespace="SublyteData" includeBinaryInJuceHeader="0"')
add('              jucerFormatVersion="1">')
add('  <MAINGROUP id="SbG001" name="Sublyte">')
add('    <GROUP id="SbG002" name="src">')
for path in sources:
    file_entry(path, True, False)
for path in headers:
    file_entry(path, False, False)
add("    </GROUP>")
add('    <GROUP id="SbG003" name="assets">')
for path in samples:
    file_entry(path, False, True)
add('      <FILE id="SbIcon" name="icon.png" compile="0" resource="0" file="../assets/icon/icon.png"/>')
add('      <FILE id="SbIcoS" name="icon-small.png" compile="0" resource="0" file="../assets/icon/icon-small.png"/>')
add("    </GROUP>")
add("  </MAINGROUP>")
add("  <JUCEOPTIONS " + " ".join(f'{k}="{v}"' for k, v in options.items()) + "/>")
add("  <MODULES>")
for module in MODULES:
    add(f'    <MODULE id="{module}" showAllCode="1"/>')
add("  </MODULES>")
add("  <EXPORTFORMATS>")
# Sideways only; no permissions at all (no internet, storage, microphone, Bluetooth or notifications)
add(f'    <ANDROIDSTUDIO targetFolder="Builds/Android" androidMinimumSDK="24" androidTargetSDK="36"')
add(f'                   androidScreenOrientation="landscape" androidVersionCode="{version_code}"')
add('                   bigIcon="SbIcon" smallIcon="SbIcoS" androidAdditionalResourceFolders="../assets/icon/android/res"')
add('                   microphonePermissionNeeded="0" cameraPermissionNeeded="0" androidInternetNeeded="0"')
add('                   androidBluetoothScanNeeded="0" androidBluetoothAdvertiseNeeded="0" androidBluetoothConnectNeeded="0"')
add('                   androidReadMediaAudioPermission="0" androidReadMediaImagesPermission="0"')
add('                   androidReadMediaVideoPermission="0" androidExternalWriteNeeded="0"')
add('                   androidVibratePermissionNeeded="0" androidPushNotifications="0">')
add("      <CONFIGURATIONS>")
# arm64 for phones; x86_64 for the emulator CI tests on
add('        <CONFIGURATION name="Debug" isDebug="1" optimisation="1" androidArchitectures="arm64-v8a x86_64"/>')
add('        <CONFIGURATION name="Release" isDebug="0" optimisation="3" linkTimeOptimisation="1"')
add('                       androidArchitectures="arm64-v8a x86_64"/>')
add("      </CONFIGURATIONS>")
add("      <MODULEPATHS>")
for module in MODULES:
    add(f'        <MODULEPATH id="{module}" path="../external/JUCE/modules"/>')
add("      </MODULEPATHS>")
add("    </ANDROIDSTUDIO>")
add("  </EXPORTFORMATS>")
add("</JUCERPROJECT>")

out = ROOT / "android" / "Sublyte.jucer"
out.parent.mkdir(exist_ok=True)
out.write_text("\n".join(lines) + "\n", encoding="utf-8")
print(f"wrote {out.relative_to(ROOT)}: Sublyte {version} (Android version {version_code}), "
      f"{len(sources)} sources, {len(samples)} recordings")
