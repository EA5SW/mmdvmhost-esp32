#!/bin/bash
# Compila el firmware con Docker. "compilar.sh" hace el de las placas R2 (Super Mini) y "compilar.sh r8" el de las R8.
# Detras se pide lo que se quiera incluir: usb (modem por USB) y oled (pantalla OLED por I2C). Por ejemplo: compilar.sh r8 usb oled.
# Resultado, en build[-r8][-usb][-oled]/: NOMBRE.bin (actualizar) y NOMBRE-completo.bin (grabar por USB desde 0x0).
set -e; cd "$(dirname "$0")"
R=; U=; O=; for a in "$@"; do case $a in r8) R=-r8;; usb) U=-usb;; oled) O=-oled;; *) echo "Uso: $0 [r8] [usb] [oled]"; exit 1;; esac; done; V=$R$U$O
B=build$V; N=mmdvmhost-esp32$V; D=sdkconfig.defaults; [ -z "$R" ] || D="$D;sdkconfig.octal"; [ -z "$U" ] || D="$D;sdkconfig.usb"; [ -z "$O" ] || D="$D;sdkconfig.oled"
mkdir -p $B/cache
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD/$B/cache:/opt/esp/root_managed_components" -v "$PWD:/p" -w /p espressif/idf:v5.5.7 sh -c "idf.py -B $B -D SDKCONFIG=$B/sdkconfig -D 'SDKCONFIG_DEFAULTS=$D' build && idf.py -B $B -D SDKCONFIG=$B/sdkconfig merge-bin -o $N-completo.bin"
[ -z "$V" ] || cp $B/mmdvmhost-esp32.bin $B/$N.bin
