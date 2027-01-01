#!/usr/bin/env bash
set -euo pipefail
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
flags=(-std=c11 -Wall -Wextra -Werror -Icommon -Itests/peers -Ihitbox-nrf52840/src)
cc "${flags[@]}" tests/protocol_test.c -o "$build/wire"
cc "${flags[@]}" tests/aircfg_test.c -o "$build/aircfg"
cc "${flags[@]}" hitbox-nrf52840/src/{engine,config,effects}.c tests/engine_test.c -o "$build/engine"
cc "${flags[@]}" hitbox-nrf52840/src/{engine,config,effects,display}.c tests/effects_test.c -o "$build/effects"
cc "${flags[@]}" hitbox-nrf52840/src/{engine,config,effects,display}.c tests/oled_golden.c -o "$build/golden"
cc "${flags[@]}" -Itests/fake_flash hitbox-nrf52840/src/{engine,effects,store}.c tests/store_test.c -o "$build/store"
common=(common/{transmitter,source}.c tests/peers/receiver.c)
cc "${flags[@]}" "${common[@]}" tests/full_test.c -o "$build/pc"
cc "${flags[@]}" "${common[@]}" tests/peers/{console_pad,console_usb,link}.c tests/console_test.c -o "$build/console"
cc "${flags[@]}" "${common[@]}" common/uplink.c hitbox-nrf52840/src/{engine,effects}.c tests/peers/{link,console_pad}.c tests/single_test.c -o "$build/single"
for test in wire aircfg engine effects store pc console single; do "$build/$test"; done
"$build/golden" | node tests/oled_parity.mjs
node tests/web_test.mjs

cc "${flags[@]}" tests/survey_test.c -o "$build/survey"
"$build/survey"
cc "${flags[@]}" tests/controls_test.c hitbox-nrf52840/src/{effects,engine}.c -o "$build/controls"
"$build/controls"
cc "${flags[@]}" hitbox-nrf52840/src/ble_map.c tests/ble_map_test.c -o "$build/ble_map"
"$build/ble_map"

# Receiver-side host tests (usb-rx): report parsing, multi-slot hub, ESB session.
rx=(-std=c11 -Wall -Wextra -Werror -pedantic)
cc "${rx[@]}" -Icommon -Iusb-rx/src tests/xinput_test.c usb-rx/src/reports.c -o "$build/xinput"
"$build/xinput"
cc "${rx[@]}" -Icommon -Iusb-rx/src tests/multislot_test.c usb-rx/src/receiver.c -o "$build/multislot"
"$build/multislot"
cc "${rx[@]}" -Icommon -Iusb-rx/src tests/esb_test.c usb-rx/src/receiver.c common/transmitter.c -o "$build/esb"
"$build/esb"
cc "${rx[@]}" -Icommon -Iusb-rx/src -Itests/zephyr_stubs tests/tunnel_test.c usb-rx/src/tunnel.c -o "$build/tunnel"
"$build/tunnel"
