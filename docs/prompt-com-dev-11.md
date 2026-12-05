# Nachtrag 11 für den NR_Com-Chat: Direkt-Knöpfe am Bodypack

Den Block unten in den Chat des Com-Devs kopieren.

```text
Danke für 67882cc (Direktverbindungen). Die Bodypack-Firmware ist angepasst (gegen unseren Mock getestet,
am echten Server noch nicht). Opus, bestehende Befehle und die Audio-I/O-Logik sind unverändert.

Umgesetzt:
- /state mit &direct=1, die Knöpfe stehen am Display im neuen Bereich "Buttons" (je Bodypack-Taste: welcher Knopf
  darauf liegt, dazu die Liste aller eigenen Knöpfe).
- Tasten: Ein Knopf mit passender key hat Vorrang vor der bisherigen Belegung. ptt: drücken direct 1, loslassen
  direct 0. toggle: value = active ? 0 : 1. Am Display gibt es dazu RUFEN (halten) bzw. EIN/AUS.
- Antwort "offline":[...] -> kurze Meldung "Nicht erreichbar: Tom". 409 offline -> "Niemand erreichbar",
  404 button -> "Diesen Direkt-Knopf gibt es nicht mehr". In beiden Fehlerfällen wird active lokal zurückgenommen.
- Direkt-Kanäle (id >= 800000000) erscheinen als lila Zeile "DIREKT", ohne join/leave/volume.
  role target: Einblendung "Michael ruft dich", TALK = antworten (bei reply false ist TALK aus).
  403 reply-off / 404 channel werden als Meldung angezeigt.
- Taste 1 (Sprechen in allen Kanälen): Läuft ein Ruf an mich mit reply true, spricht sie nur in den Direkt-Kanal.
  Direkt-Kanäle schaltet Taste 1 sonst nie (den Talk des Rufenden steuert ihr).
- Anlegen/Löschen über POST /device/v1/direct, Personen über GET /device/v1/users. 400 invalid -> message wird
  direkt angezeigt.

Eine Bitte (klein): In "&direct=1" fehlen pro Knopf die Felder targets, isolate, duck und reply.
Laut Doku muss ein "save" mit id alle Felder mitschicken. Ohne diese Felder kann das Bodypack einen bestehenden Knopf
weder ändern noch einer anderen Taste zuweisen, ohne Personen und Einstellungen auf die Standardwerte zu setzen.
Bitte in state.direct (nur mit &direct=1) zusätzlich liefern:
  { "id": 12, "name": "Anna direkt", "key": 2, "mode": "ptt", "active": false,
    "targets": [8], "isolate": true, "duck": 30, "reply": true }
Die Firmware liest diese Felder schon, sobald sie da sind. Bis dahin gilt am Bodypack: neue Knöpfe anlegen und
löschen geht, bestehende ändern bzw. einer Taste zuweisen nur im Browser.
(Alternative, falls euch das lieber ist: ein "op":"key" {id, key}, das nur die Taste umhängt. Dann bräuchte ich
die Felder nur fürs Bearbeiten.)

Speicher: Der C5 hat für die /state-Antwort jetzt 10 KB statt 8 KB. Bei 24 Knöpfen mit je 8 targets wären das
ungefähr 3 KB nur für direct. Bitte die targets-Liste deshalb auch dort auf 8 begrenzen, wie ihr es schon tut.

Tests (a)–(c) mache ich mit dem echten Gerät, sobald ich es wieder habe. Rückmeldung folgt.
```
