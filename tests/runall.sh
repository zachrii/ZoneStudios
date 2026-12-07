#!/bin/bash
# build + run every Zone Studios test
cd /home/claude/e2e
B="g++ -O2 -std=c++17 -I/tmp/juce/modules -I. -I/home/claude/zonestudios/Source -I/usr/include/freetype2 -DNDEBUG"
L="obj/*.o $(pkg-config --libs freetype2 fontconfig) -lpthread -ldl -lrt"
T="${@:-sampler_test e2e fltest ui_sampler ui_browser index_test pads_test lanes_test takes_test app_test fx2_test synth_test env808_test plugload_test wm_test app_wm_test ui_tokens_test plugin_state_test hidpi_test typing_test nav_test roundtrip_test fl_pitch_test vocal_test safety_test quality_test voice_test}"
rm -f $T
echo $T | tr " " "\n" | xargs -P 3 -I{} sh -c "$B {}.cpp $L -o {} 2>&1 | grep -m3 -E \"error|Killed\""
(cd /home/claude/zonestudios/server && PORT=8790 node server.js > /tmp/srv.log 2>&1 &); sleep 1.5
for t in $T; do printf "%-14s %s\n" $t "$(timeout 300 ./$t 2>&1 | tail -1)"; done
pkill -f "node server.js"; true
