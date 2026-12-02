# Nachtrag 7 für den NR_Com-Chat: Teilnehmerliste je Kanal für das Bodypack

Den Block unten in den Chat des Com-Devs kopieren, die aktualisierte `device-gateway-api.md` mitschicken
(neuer Abschnitt „Teilnehmer je Kanal (`&members=1`)“ unter `GET /device/v1/state`).

Hintergrund: Am großen Display des Bodypacks kann man einen Kanal hervorheben und sieht dann alle Teilnehmer
untereinander, mit grünem Sprechpunkt und Symbolen für „Mikrofon zu“ und „Headset stumm“. Dazu zeigt jede
Kanal-Kachel, wer gerade spricht. Display und Bodypack sind fertig, es fehlen nur die Daten vom Server.

```text
Das Bodypack soll je Kanal sehen, wer drin ist, wer gerade spricht und wer Mikrofon bzw. Headset stumm hat.
Bisher liefert GET /device/v1/state nur "talkers" (eine Zahl). Bitte im Device-Gateway ergänzen
(Details und Beispiel in device-gateway-api.md, Abschnitt "Teilnehmer je Kanal"):

1) Neuer optionaler Parameter  GET /device/v1/state?...&members=1
   Nur mit members=1 bekommt JEDER Kanal zusätzlich:
     "members": [ { "name": "Anna", "flags": 1 }, ... ]
   Ohne den Parameter bleibt die Antwort exakt wie heute (ältere Bodypack-Firmware hat nur 4 KB Puffer).
   - Inhalt: alle Benutzer, die gerade in diesem Kanal sind (socketService.getChannelUserIds(ch.id)),
     auch für Kanäle, in denen das Gerät selbst nicht ist, und einschließlich des Geräts selbst.
   - name: Anzeigename wie im Browser.
   - Nach Namen sortiert (ohne Groß/Klein), höchstens 20 Einträge je Kanal.
   - flags ist eine Summe:
        1  = spricht gerade in diesem Kanal. Bitte genau dieselbe Bedingung wie der grüne Sprechpunkt im
             Browser: socketService.isUserSpeakingInChannel(uid, ch.id)  (= shouldShowSpeaking).
        2  = Mikrofon in diesem Kanal zu:  !audioMixerService.isUserMicOpen(uid, ch.id)
        4  = Headset in diesem Kanal stumm (siehe 2)
        8  = dieser Eintrag ist das abfragende Gerät selbst (uid == session.userId)
        16 = Gerät/Bodypack (deviceUsers), kein Browser

2) Headset-Mute merken
   setChannelHeadsetMute wird heute nur als userHeadsetMuteChanged an die Browser weitergereicht, der Server
   merkt sich den Zustand nicht. Bitte je (userId, channelId) speichern (z. B. Map in socketService), beim
   Verlassen des Kanals und beim Trennen löschen, und eine Abfrage dafür exportieren
   (z. B. isUserHeadsetMuted(userId, channelId)). Unbekannt = nicht stumm.
   Falls der Browser den Zustand nach einem Reload nicht von selbst neu sendet: bitte beim Beitritt mitsenden,
   sonst stimmt die Anzeige am Bodypack nach einem Reload nicht.

3) Änderungen sofort ausliefern (das ist der wichtige Teil)
   Heute merkt das Gateway eine Sprecher-Änderung erst beim nächsten /state-Aufruf (refreshTalkers), ein
   wartender Long-Poll wird dadurch nicht geweckt. Am Bodypack erscheint der Sprechpunkt deshalb bis zu 5 s
   zu spät. Bitte bei jeder dieser Änderungen die rev der betroffenen Sitzungen erhöhen UND deren wartende
   Long-Polls sofort beantworten (bumpRev):
     - Sprechpunkt an/aus (dort, wo refreshSpeakingIndicators user-speaking-in-channel bzw.
       user-stopped-speaking-in-channel sendet)
     - Mikrofon-Mute geändert (userMicMuteChanged)
     - Headset-Mute geändert (userHeadsetMuteChanged)
     - Benutzer betritt oder verlässt einen Kanal, verbindet oder trennt sich, wird umbenannt
   Betroffen sind alle Geräte-Sitzungen (ein Bodypack zeigt auch Kanäle, in denen es nicht ist). Einfach für
   alle Sitzungen wecken ist in Ordnung.
   Damit schnelles Sprechen/Pausieren kein Dauerfeuer auslöst: je Sitzung höchstens etwa 10 Antworten pro
   Sekunde, Änderungen dazwischen bündeln (z. B. Weckruf um bis zu 100 ms verzögern und zusammenfassen).
   refreshTalkers kann bleiben (als Sicherheitsnetz), sollte aber members in seine Signatur aufnehmen.

4) "talkers" bleibt unverändert. GET /hello bleibt bei "api": 1 (die Erweiterung ist rein optional).

Bitte nichts an Audio, Login, /resume oder den Befehlen ändern.

Test ohne Bodypack:
  curl "http://<server>:<port>/device/v1/state?token=<token>&since=0&wait=0&members=1"
  -> jeder Kanal hat "members"; im Browser sprechen / Mikro bzw. Headset stumm schalten -> flags ändern sich.
  curl ".../state?token=<token>&since=<rev>&wait=5000&members=1"  (wartet)
  -> im Browser in einem Kanal sprechen: die Antwort muss in unter 200 ms kommen, nicht erst nach 5 s.
```

Zum Vergleich gibt es den nachgestellten Server `tools/mock_gateway.py` im NR_Intercom-Repo: Er liefert `members`
schon genau in diesem Format und lässt zufällig Benutzer sprechen und stumm schalten.
