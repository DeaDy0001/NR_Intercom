# Nachtrag 7 für den NR_Com-Chat: Wer spricht, und Teilnehmerliste eines Kanals für das Bodypack

Den Block unten in den Chat des Com-Devs kopieren, die aktualisierte `device-gateway-api.md` mitschicken
(neu: „Wer spricht: `speaker`“, „Teilnehmer eines Kanals: `members`“, „Wann sich `rev` erhöht“ und der Befehl `watch`).

Hintergrund: Am großen Display des Bodypacks zeigt jede Kanal-Kachel, wer gerade spricht. Hebt man einen Kanal
hervor, stehen alle Teilnehmer untereinander, mit grünem Sprechpunkt und Symbolen für „Mikrofon zu“ und
„Headset stumm“. Display und Bodypack sind fertig, es fehlen nur die Daten vom Server.

```text
Das Bodypack soll sehen, wer gerade spricht, und für EINEN ausgewählten Kanal alle Teilnehmer mit ihrem
Zustand (spricht / Mikrofon zu / Headset stumm). Bisher liefert GET /device/v1/state nur "talkers" (eine Zahl).
Bitte im Device-Gateway ergänzen (Details und Beispiele in device-gateway-api.md):

1) Neues Feld "speaker" in JEDEM Kanal von GET /state
   Anzeigename eines ANDEREN Benutzers, der gerade in diesem Kanal spricht, sonst "".
   Bedingung genau wie bei "talkers" heute: socketService.isUserSpeakingInChannel(uid, ch.id), uid != Gerät.
   Sprechen mehrere: einer davon (am besten der, der zuerst begonnen hat). "talkers" bleibt unverändert.

2) Neuer Befehl  POST /device/v1/cmd  {"token", "cmd":"watch", "channel":<id>, "value":1}
   bzw. zum Beenden                   {"token", "cmd":"watch", "value":0}
   - Merkt in der Sitzung EINEN beobachteten Kanal (session.watchChannel). Neues watch ersetzt das alte.
   - Bleibt bis zum Logout erhalten, auch über /resume und über einen Login mit derselben deviceId hinweg.
   - Das Gerät wiederholt den Befehl etwa alle 10 s. Unverändert = nichts tun und rev NICHT erhöhen.
     Bei einer Änderung: rev erhöhen und wartenden Long-Poll wecken (bumpRev(session.userId)).
   - Antwort wie bei den anderen Befehlen: 200 {"ok":true,"rev":…}, unbekannter Kanal 404 {"error":"channel"}.
   - Der Kanal muss NICHT betreten sein (man darf auch in Kanäle schauen, in denen das Gerät nicht ist).

3) Nur der beobachtete Kanal bekommt in GET /state zusätzlich
     "members": [ { "name": "Anna", "flags": 1 }, ... ]
   - Inhalt: alle Benutzer, die gerade in diesem Kanal sind (socketService.getChannelUserIds(ch.id)),
     einschließlich des Geräts selbst, wenn es drin ist.
   - name: Anzeigename wie im Browser.
   - Nach Namen sortiert (ohne Groß/Klein), höchstens 20 Einträge.
   - flags ist eine Summe:
        1  = spricht gerade in diesem Kanal: socketService.isUserSpeakingInChannel(uid, ch.id)
        2  = Mikrofon in diesem Kanal zu:    !audioMixerService.isUserMicOpen(uid, ch.id)
        4  = Headset in diesem Kanal stumm   (siehe 4)
        8  = dieser Eintrag ist das abfragende Gerät selbst (uid == session.userId)
        16 = Gerät/Bodypack (deviceUsers), kein Browser
   Alle anderen Kanäle bleiben ohne "members". So bleibt die Antwort klein: das Bodypack hat nur wenige KB
   Arbeitsspeicher frei, eine Liste für alle Kanäle würde es nicht verkraften.

4) Headset-Mute merken
   setChannelHeadsetMute wird heute nur als userHeadsetMuteChanged an die Browser weitergereicht, der Server
   merkt sich den Zustand nicht. Bitte je (userId, channelId) speichern (z. B. Map in socketService), beim
   Verlassen des Kanals und beim Trennen löschen, und eine Abfrage dafür exportieren
   (z. B. isUserHeadsetMuted(userId, channelId)). Unbekannt = nicht stumm.
   Falls der Browser den Zustand nach einem Reload nicht von selbst neu sendet: bitte beim Beitritt mitsenden,
   sonst stimmt die Anzeige am Bodypack nach einem Reload nicht.

5) Änderungen sofort ausliefern (das ist der wichtige Teil)
   Heute merkt das Gateway eine Sprecher-Änderung erst beim nächsten /state-Aufruf (refreshTalkers), ein
   wartender Long-Poll wird dadurch nicht geweckt. Am Bodypack erscheint der Sprechpunkt deshalb bis zu 5 s
   zu spät. Bitte rev erhöhen UND wartende Long-Polls sofort beantworten (bumpRev), wenn
     a) sich in irgendeinem Kanal der Sprechpunkt ändert (dort, wo refreshSpeakingIndicators
        user-speaking-in-channel bzw. user-stopped-speaking-in-channel sendet)
        -> betrifft alle Geräte-Sitzungen (speaker/talkers stehen in jedem Kanal),
     b) sich im beobachteten Kanal einer Sitzung etwas ändert: Benutzer kommt/geht/trennt sich/wird umbenannt,
        userMicMuteChanged, userHeadsetMuteChanged
        -> betrifft nur Sitzungen, die diesen Kanal beobachten. Einfach alle Sitzungen wecken ist auch ok.
   Damit schnelles Sprechen/Pausieren kein Dauerfeuer auslöst: je Sitzung höchstens etwa 10 Antworten pro
   Sekunde, Änderungen dazwischen bündeln (z. B. den Weckruf um bis zu 100 ms verzögern und zusammenfassen).
   refreshTalkers kann als Sicherheitsnetz bleiben, sollte aber speaker und members in seine Signatur aufnehmen.

6) GET /hello bleibt bei "api": 1. Ältere Bodypack-Firmware ignoriert "speaker" und schickt nie "watch",
   für sie ändert sich nichts (die Antwort wird nur um "speaker" je Kanal größer, das passt in ihren Puffer).

Bitte nichts an Audio, Login, /resume oder den bestehenden Befehlen ändern.

Test ohne Bodypack (Token aus einem /login):
  curl -X POST http://<server>:<port>/device/v1/cmd -H "Content-Type: application/json" \
       -d '{"token":"<token>","cmd":"watch","channel":<id>,"value":1}'
  curl "http://<server>:<port>/device/v1/state?token=<token>&since=0&wait=0"
  -> jeder Kanal hat "speaker", genau der beobachtete Kanal hat "members".
     Im Browser sprechen / Mikro bzw. Headset stumm schalten -> speaker und flags ändern sich.
  curl ".../state?token=<token>&since=<rev>&wait=5000"   (wartet)
  -> im Browser in einem Kanal sprechen: die Antwort muss in unter 200 ms kommen, nicht erst nach 5 s.
```

Zum Vergleich gibt es den nachgestellten Server `tools/mock_gateway.py` im NR_Intercom-Repo: Er kennt `watch`,
liefert `speaker` und `members` genau in diesem Format und lässt zufällig Benutzer sprechen und stumm schalten.
