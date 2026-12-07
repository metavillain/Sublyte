#!/usr/bin/env bash
# Boots an iPhone and an iPad simulator in turn, installs the Sublyte app built for
# the simulator (the AUv3 plugin is inside it), launches it, checks it is still
# running 15 s later and saves a screenshot of each to dist/.
# CI runs it (.github/workflows/build.yml, job "ios") after building into build-ios/.
#
#   bash bin/ios-smoke-test.sh
set -euo pipefail

bundle_id="com.sublyte.sublyte"
# JUCE puts it in build-ios/Sublyte_artefacts/<config>/Standalone/ (the AUv3 lives inside it)
app="$(find build-ios -path '*Standalone*' -name 'Sublyte.app' -type d -not -path '*/PlugIns/*' | head -1)"
[ -n "$app" ] || { echo "FAIL: no simulator Sublyte.app found in build-ios"; exit 1; }
echo "App: $app"
if [ -d "$app/PlugIns" ] && find "$app/PlugIns" -maxdepth 1 -name '*.appex' | grep -q .; then
    echo "PASS: the AUv3 plugin is inside the app: $(find "$app/PlugIns" -maxdepth 1 -name '*.appex' | xargs -n1 basename)"
else
    echo "FAIL: no AUv3 plugin (.appex) inside the app"; exit 1
fi

# the newest iOS runtime installed with this Xcode
runtime="$(xcrun simctl list runtimes -j | python3 -c 'import json,sys; r=[x for x in json.load(sys.stdin)["runtimes"] if x["platform"]=="iOS" and x["isAvailable"]]; print(r[-1]["identifier"])')"

# A device of this kind (iPhone or iPad) that the runtime supports: an old model
# in the full device list is refused ("Incompatible device"), so pick from the
# runtime's own list, newest last.
device_type() {
    python3 - "$1" "$runtime" <<'PY'
import json, subprocess, sys
kind, runtime = sys.argv[1], sys.argv[2]
runtimes = json.loads(subprocess.check_output(["xcrun", "simctl", "list", "runtimes", "-j"]))["runtimes"]
supported = next(r for r in runtimes if r["identifier"] == runtime).get("supportedDeviceTypes", [])
types = [t["identifier"] for t in supported if t.get("productFamily") == kind]
if not types:
    sys.exit("no %s device type for %s" % (kind, runtime))
print(types[-1])
PY
}

mkdir -p dist
failed=0

for kind in iPhone iPad; do
    devtype="$(device_type "$kind")"
    echo "== $kind simulator: $devtype / $runtime"
    udid="$(xcrun simctl create "sublyte-$kind" "$devtype" "$runtime")"
    xcrun simctl boot "$udid"
    xcrun simctl bootstatus "$udid" -b
    xcrun simctl install "$udid" "$app"
    xcrun simctl launch "$udid" "$bundle_id"
    sleep 15
    xcrun simctl io "$udid" screenshot "dist/ios-$kind.png"
    if xcrun simctl spawn "$udid" launchctl list | grep -q "$bundle_id"; then
        echo "PASS: Sublyte is running on the $kind simulator"
    else
        echo "FAIL: Sublyte crashed or quit on the $kind simulator"
        failed=1
    fi
    xcrun simctl shutdown "$udid" || true
done
exit $failed
