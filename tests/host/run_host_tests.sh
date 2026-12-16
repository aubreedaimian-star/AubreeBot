#!/usr/bin/env bash
# Compiles the hardware-independent firmware modules with g++ against tests/host/shim and runs
# the unit tests. Also syntax-checks every firmware file. Needs g++ (Linux, macOS, WSL, MSYS2).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
fw="$here/../../firmware/CompanionRobot"
shim="$here/shim"
out="${TMPDIR:-/tmp}/companion_host_tests"
mkdir -p "$out"
flags="-std=gnu++17 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-missing-field-initializers -I$shim -I$fw"

echo "== syntax check of all firmware sources =="
for f in "$fw"/*.cpp; do g++ $flags -fsyntax-only "$f"; done
g++ $flags -fsyntax-only -x c++ "$fw/CompanionRobot.ino"
echo "ok"

echo "== unit tests =="
g++ $flags -DHOST_TEST -o "$out/test_firmware" \
  "$here/test_firmware.cpp" "$shim/stubs.cpp" \
  "$fw/environment.cpp" "$fw/switchbot.cpp" "$fw/alarm.cpp" "$fw/web_helpers.cpp" "$fw/audio.cpp" \
  "$fw/touch.cpp" "$fw/motor.cpp" "$fw/eventlog.cpp" "$fw/voice_client.cpp" "$fw/netclient.cpp" "$fw/sounds.cpp" "$fw/insight.cpp" "$fw/wakelog.cpp"
"$out/test_firmware"

echo "== alarm state machine (real alarm/settings/switchbot modules) =="
g++ $flags -o "$out/test_alarm_ring" \
  "$here/test_alarm_ring.cpp" "$shim/stubs.cpp" "$fw/alarm.cpp" "$fw/settings.cpp" "$fw/eventlog.cpp" \
  "$fw/netclient.cpp" "$fw/switchbot.cpp" "$fw/environment.cpp" "$fw/heater_node.cpp"
"$out/test_alarm_ring"

g++ $flags -o "$out/test_motion_policy" "$here/test_motion_policy.cpp"
"$out/test_motion_policy"

g++ $flags -o "$out/test_remote" "$here/test_remote.cpp" "$fw/motor.cpp" "$fw/eventlog.cpp" "$shim/stubs.cpp"
"$out/test_remote"

echo "== proximity logic (obstacle, presence, wake gate, greeting rules) =="
g++ $flags -o "$out/test_proximity" "$here/test_proximity.cpp"
"$out/test_proximity"

echo "== heater node client (HTTP + status JSON parsing) =="
g++ $flags -o "$out/test_node_client" "$here/test_node_client.cpp"
"$out/test_node_client"

echo "== sprite player timeline (pure logic) =="
g++ $flags -o "$out/test_sprite_player" "$here/test_sprite_player.cpp"
"$out/test_sprite_player"

echo "== bitmap sprite pipeline (importer rules + byte-exact through the real display.cpp) =="
python3 "$here/test_sprites.py"

echo "== personality & behaviour engine (priority, context, cooldown, random idle, touch bursts, blink jitter) =="
g++ $flags -o "$out/test_personality" "$here/test_personality.cpp"
"$out/test_personality"

echo "== personality glue (real personality.cpp + display.cpp + art: events -> faces) =="
g++ -I"$here/preview" $flags -o "$out/test_personality_glue" "$here/test_personality_glue.cpp" "$fw/personality.cpp" "$fw/display.cpp" "$fw/sprites.cpp" "$fw/eventlog.cpp" "$shim/stubs.cpp"
"$out/test_personality_glue" | grep -v '^\[PERSONA\]\|^\[OLED\]'

echo "== delivered V2.1 art == PNG == package header == firmware data (byte-exact) =="
python3 "$here/test_v21_assets.py"

echo "== offline phrase table matches firmware =="
python3 "$here/check_phrases.py"
