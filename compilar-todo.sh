#!/bin/bash
# Compila las 16 variantes (R2 y R8, con y sin USB, OLED y Nextion) y las deja en firmware/.
set -e; cd "$(dirname "$0")"; mkdir -p firmware
for r in "" r8; do for u in "" usb; do for o in "" oled; do for x in "" nextion; do
	./compilar.sh $r $u $o $x
	v=${r:+-r8}${u:+-usb}${o:+-oled}${x:+-nextion}
	cp build$v/mmdvmhost-esp32.bin firmware/mmdvmhost-esp32$v.bin; cp build$v/mmdvmhost-esp32$v-completo.bin firmware/
done; done; done; done
ls -l firmware
