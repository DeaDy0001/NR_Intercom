# Nachtrag 9 für den NR_Com-Chat: Anmelden mit Passwort und eigenes Profil am Bodypack

Den Block unten in den Chat des Com-Devs kopieren.

```text
Neue Funktion am Bodypack-Display: oben links steht jetzt der Name des angemeldeten Benutzers. Antippen öffnet
"Mein Profil": Name, PIN und Passwort ändern, Passwort entfernen, Abmelden. Nach dem Abmelden gibt man am Display
die 4-stellige PIN ein; hat der Benutzer zur PIN ein Passwort hinterlegt, fragt das Display danach.
Die Firmware ist fertig und gegen tools/mock_gateway.py getestet. Am Server fehlen dafür drei Dinge
(Spezifikation: docs/device-gateway-api.md im Bodypack-Repo, Abschnitte login und profile):

1) POST /device/v1/login mit optionalem Passwort
   Body: { "pin": "1234", "password": "…" (optional), "deviceId", "deviceName", "rtpPort", "ssrc" }
   Bitte authenticateWithPin(project.id, String(pin), password) mit dem Passwort aufrufen (heute ohne).
   Fehler bitte unterscheidbar zurückgeben:
     401 {"error":"pin"}                PIN unbekannt
     401 {"error":"password-required"}  PIN stimmt, Benutzer hat ein Passwort, keins geschickt
                                         (authenticateWithPin liefert requiresPassword:true)
     401 {"error":"password"}           Passwort falsch ('Invalid password')
   Heute kommt bei einem Benutzer mit Passwort immer {"error":"pin"}; das Display meldet dann "PIN falsch",
   obwohl die PIN stimmt.

2) Antwort des Logins: user um role und hasPassword ergänzen
   "user": { "id": 7, "name": "Michael", "role": "Regie", "hasPassword": true }
   role = Anzeigename der Rolle (oder weglassen). hasPassword = ob ein Passwort hinterlegt ist.

3) Neuer Endpunkt POST /device/v1/profile (wie PUT /api/projects/users/:userId/self, für den Benutzer des Tokens)
   Genau ein Feld je Anfrage:
     { "token", "name": "…" } | { "token", "pin": "4711" } | { "token", "password": "…" } | { "token", "removePassword": true }
   200 {"ok":true,"user":{"id","name","role","hasPassword"}}
   400 {"error":"pin-taken"}  (eure Meldung "Diese PIN ist bereits vergeben")
   400 {"error":"pin"} / {"error":"name"} / {"error":"password"}  ungültig
   403 {"error":"forbidden"}  Benutzer darf sein Profil nicht selbst ändern
   401                         Token unbekannt
   Die Geräte-Sitzung soll nach einer PIN-/Passwortänderung bestehen bleiben. Ein neuer Name bitte auch in
   /state ("user") und in den Teilnehmerlisten anderer Geräte/Browser (Name-Änderung wie im Browser verteilen).

Solange 3) fehlt, meldet das Display beim Ändern "Der Server kann das noch nicht (Update nötig)" (bei 404 ohne
JSON-Fehler). Abmelden (POST /device/v1/logout) und PIN-Eingabe funktionieren schon mit dem heutigen Server,
nur Benutzer mit Passwort können sich noch nicht anmelden.

Offen von früher: Prompt 6 (POST /device/v1/resume) ist am Server noch nicht umgesetzt.
```
