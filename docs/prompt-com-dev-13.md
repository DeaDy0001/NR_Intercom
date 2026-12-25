# Nachtrag 13 für den NR_Com-Chat: Teilnehmerzahl je Kanal für die Übersicht am Bodypack

Den Block unten in den Chat des Com-Devs kopieren.

```text
Kleine Ergänzung im Device-Gateway (server/src/services/deviceGatewayService.js):
Das Bodypack zeigt in der Kanalübersicht jetzt bei JEDEM Kanal, wie viele Teilnehmer drin sind. Bisher kommt die
Teilnehmerliste ("members") nur für den einen beobachteten Kanal, für die Übersicht fehlt die Zahl.

Bitte:
1) In buildState() bekommt jeder normale Kanal das Feld "count": Anzahl der Benutzer, die gerade in diesem Kanal sind,
   einschließlich des Geräts selbst, wenn es im Kanal ist. userIds ist dort schon vorhanden:
     count: userIds.length
   (dieselbe Menge wie bei "members", aber ohne die Grenze von 20). Direktverbindungen brauchen kein "count".
2) onChannelChange(): Bisher weckt kind "users" (jemand kommt oder geht) nur die Geräte, die genau diesen Kanal
   beobachten. Weil sich "count" in allen Kanälen ändern kann, bitte bei "users" ALLE Sitzungen wecken:
     if (kind === 'speaking' || kind === 'users') { scheduleWake(session); continue; }
   "mic" und "headset" weiterhin nur für die Beobachter. rev steigt ohnehin nur, wenn sich der Inhalt ändert.
3) Sonst nichts ändern. Ältere Bodypacks ignorieren das neue Feld.

Beispiel /device/v1/state:
  { "id": 3, "name": "Regie", "joined": true, "talk": false, "volume": 80, "talkers": 1, "speaker": "Anna", "count": 5 }

Test: Zwei Browser und ein Bodypack in "Regie" -> count 3. Ein Browser verlässt den Kanal -> das Bodypack zeigt sofort 2,
auch wenn am Bodypack gerade die Übersicht offen ist (kein Kanal beobachtet). Die Zahl stimmt mit der
Benutzerliste im Browser überein.
```
