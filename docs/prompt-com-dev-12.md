# Nachtrag 12 für den NR_Com-Chat: grüner Sprechpunkt des Bodypacks fehlt im Dashboard

Den Block unten in den Chat des Com-Devs kopieren.

```text
Rückmeldung vom echten Test (Server f4857522, Bodypack-Firmware danach): Die Direkt-Knöpfe funktionieren
grundsätzlich. Danke auch für die vollen Knopfdaten und das teilweise Ändern. Das Bodypack nutzt jetzt beim
"Taste belegen" nur noch {id, key}.

Problem: Der grüne Sprechpunkt des Bodypacks erscheint im Dashboard NIE, egal ob und wie laut man spricht, auch
mit Talk an und verschiedenen Gate-Einstellungen. Der Ton kommt an, es geht nur um die Anzeige.

Was das Bodypack schickt:
- talk 1/0 je Kanal wie bisher (der Ton kommt an, also stimmt Talk).
- Zusätzlich POST /device/v1/cmd {"token","cmd":"speaking","value":1|0} OHNE channel, sobald bei offenem Talk
  das Gate auf- bzw. zugeht (mit 500 ms Nachlauf, also höchstens ein paar Befehle pro Sekunde).
  Euer cmd-Handler kennt "speaking" nicht: parseInt(channel) ist NaN -> 400 {"error":"channel"}.
  Daraufhin schickt das Bodypack "speaking" bis zum nächsten Login nicht mehr (gedacht für alte Server).

Was ich im Code sehe: setDeviceUser() führt das Gerät als Sprecher, shouldShowSpeaking() zeigt den Punkt beim
Gerät nur, wenn getMicMuteState(userId, channelId) === false ist (Talk an). Theoretisch müsste der Punkt also
bei Talk an leuchten, praktisch kommt er nicht.

Bitte:
1) Prüfen, warum der Punkt bei einem Gerät mit Talk an nicht erscheint. Möglich wäre:
   - getMicMuteState liefert beim Gerät undefined (zählt als aus),
   - refreshSpeakingIndicators läuft nach dem talk-Befehl des Geräts nicht,
   - der Benutzer im Dashboard ist derselbe Benutzer im Nur-Steuern-Modus und bekommt die Events des
     Kanalraums (io.to('channel-<id>')) nicht, weil sein Browser den Räumen nicht mehr beitritt.
   Bitte beide Fälle testen: Dashboard als anderer Benutzer UND als derselbe Benutzer (PC nur steuern).
2) cmd "speaking" (ohne channel) unterstützen: {"cmd":"speaking","value":1|0} -> 200 {"ok":true}.
   Wirkung wie speakingStatusChanged beim Browser: Der Punkt leuchtet, solange Talk im Kanal an ist UND
   speaking = 1. Hat das Gerät in der Sitzung noch nie "speaking" geschickt, wie heute: Talk an = spricht.
   Dann folgt der Punkt dem Gate am Bodypack wie beim Browser und leuchtet nicht dauerhaft, solange Talk an ist.
   Bei Logout/Zeitüberschreitung speaking zurücksetzen.
3) In /state für die anderen Geräte (speaker/talkers/members flag 1) dasselbe verwenden.

Test: Bodypack in Kanal "Regie", Talk an, still -> kein Punkt. Sprechen -> Punkt im Dashboard (anderer Benutzer
und derselbe Benutzer im Nur-Steuern-Modus) und am zweiten Bodypack (speaker). Talk aus -> Punkt weg.
```
