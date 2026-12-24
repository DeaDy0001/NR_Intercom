#!/bin/sh
# Legt die Firmware fuer die Server-Seite "Bodypack-Updates" im Ordner Server-Update ab, Datum und Version im Dateinamen:
#   C5_<Datum>_<Version>-app.bin        Bodypack (ESP32-C5)
#   Display_<Datum>_<Version>-app.bin   Display 2.8B (ESP32-S3)
# Es liegt immer nur die neueste Datei je Geraet dort, aeltere stehen in der Git-Historie.
# Wird von export_bins.sh automatisch aufgerufen. Einzeln:  sh tools/server_update.sh [nr-bodypack-c5] [nr-display-28b]
set -e
cd "$(dirname "$0")/.."
mkdir -p Server-Update
[ $# -gt 0 ] || set -- nr-bodypack-c5 nr-display-28b
for name in "$@"; do
    case "$name" in
        nr-bodypack-c5) label=C5 ;;
        nr-display-28b) label=Display ;;
        *) continue ;;                                  # das alte AMOLED-Display wird nicht mehr verteilt
    esac
    src="firmware/bin/$name-app.bin"
    ver=$(dd if="$src" bs=1 skip=48 count=32 2>/dev/null | tr -d '\000')      # steht so auch am Server
    hash=${ver#28b-}
    case "$ver" in ''|*dirty*) echo "FEHLER: $name hat keine saubere Version ('$ver'): zuerst committen, dann neu exportieren" >&2; exit 1 ;; esac
    day=$(git show -s --format=%cs "$hash")
    rm -f "Server-Update/${label}_"*-app.bin
    cp "$src" "Server-Update/${label}_${day}_${ver}-app.bin"
    echo "Server-Update/${label}_${day}_${ver}-app.bin"
done
