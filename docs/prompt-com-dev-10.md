# Nachtrag 10 für den NR_Com-Chat: Rückmeldung Login/Profil/ein Gerät je Benutzer, dazu Prompt 6 (resume)

Den Block unten in den Chat des Com-Devs kopieren.

```text
Danke für 1220216 / c32f84b / 9c2f903. Die Bodypack-Firmware ist angepasst (gegen unseren Mock getestet,
am echten Server noch nicht):
- Login mit Passwort, role/hasPassword und POST /device/v1/profile: wie spezifiziert, genutzt im Display unter
  "Mein Profil".
- 409 in-use: Das Display fragt "Bodypack 1 nutzt schon deine PIN. Dort abmelden und hier weitermachen?".
  Bei Ja geht derselbe Login mit "force": true raus, bei Nein vergisst das Gerät die PIN (Ziffernblock).
- 401 replaced: kein automatischer Neu-Login. Das Display zeigt "Angemeldet auf <by>" mit "Hier wieder anmelden"
  (Login mit force) und "Abmelden". Das gilt für /state, /cmd, /profile und /resume.
- 401 token: wie bisher ein neuer Login.
- PC steuert das Gerät: Die Firmware übernimmt joined/volume aus /state, dafür war am Gerät nichts nötig.

Eine Frage: Laut eurer Doku sind PINs 4–8 Ziffern lang. Das Display nimmt beim Anmelden genau 4 Ziffern an
(Anmeldung nach der 4. Ziffer). Sind längere PINs bei euch üblich oder möglich? Dann baue ich eine OK-Taste ein.

Offen: Prompt 6, POST /device/v1/resume. Hier die Spezifikation (auch in docs/device-gateway-api.md im
Bodypack-Repo, Abschnitte "POST /device/v1/resume" und "Gnadenfrist und Übernahme"):

Wichtige Anforderung aus dem Livebetrieb: Ein Bodypack darf sich bei einem Netzwechsel NIE ab- und wieder
anmelden. Sonst sehen und hören alle anderen bei jedem kurzen Funkloch, AP-Wechsel oder beim Einstecken in
die geplante Basisstation (Wechsel WLAN -> LAN, neue IP) "verlässt Kanal / tritt bei", inkl. Töne.

1) Neuer Endpunkt  POST /device/v1/resume  {token, rtpPort, ssrc}
   - Token bekannt (auch wenn die Sitzung gerade "ruht", siehe 2): neue Geräte-Adresse übernehmen
     (IP aus req.socket.remoteAddress, rtpPort aus dem Body) und das Audio umleiten.
   - Kanäle, Talk-/Mute-Zustand, Lautstärken, watch, Ein-/Ausgänge und Online-Status bleiben unverändert.
     KEINE Events an die Browser (kein leave/join, kein channel-users-update, kein Offline/Online, keine Töne).
   - Antwort 200 wie /login ({token, user, rtp:{port}, pollMs}) plus "resumed": true.
     Token gleich lassen oder neu ausgeben, beides ok. rtp.port darf sich ändern.
   - Token unbekannt / Gnadenfrist vorbei: 401 {"error":"token"} -> Gerät macht einen normalen /login.
   - Token wurde mit force abgelöst: 401 {"error":"replaced","by":"..."} (wie bei /state).
   - Unbekannter Endpunkt (alter Server): Das Gerät nimmt 404 wie 401 token, ihr müsst dafür nichts tun.
   mediasoup-Hinweis: PlainTransport mit comedia:false kann connect() nur einmal. Bei neuer Adresse also
   intern einen neuen PlainTransport + Producer (gleiche ssrc/rtpParameters) + Consumer für den Mix
   anlegen und die alten erst danach schließen. Den neuen Producer in den Mixern so austauschen, dass
   für die anderen Benutzer KEIN Beitritt erkennbar ist (ohne producerAddedToChannel-Broadcast an die UI).
   Bei unveränderter Adresse: nichts neu anlegen.

2) Gnadenfrist statt sofortigem Aufräumen
   - 15 s ohne Gateway-Aufruf: Die Sitzung "ruht" (RTP darf stehen), der Benutzer bleibt online und in den
     Kanälen, keine Events. Der PC mit derselben PIN bleibt in dieser Zeit im Nur-Steuern-Modus.
   - Erst nach der Gnadenfrist (Standard 60 s, per Umgebungsvariable DEVICE_GRACE_SECONDS einstellbar)
     aufräumen wie bei einem Socket-Disconnect (so wie heute nach 15 s).
   - Meldet sich in der Gnadenfrist ein ANDERES Bodypack mit derselben PIN an: wie heute 409 in-use
     (die ruhende Sitzung zählt als angemeldet), mit force wird sie abgelöst.
   - Optional: in der UI ein kleines "Verbindung unterbrochen"-Symbol am Benutzer, solange die Sitzung ruht (ohne Ton).

3) Login mit derselben deviceId übernimmt die bestehende Sitzung an Ort und Stelle
   (z. B. nach einem Neustart oder Update des Geräts, dann ist das Token weg):
   neues Token, neue Adresse, Media wie bei 1) umziehen, Kanäle bleiben, KEINE leave/join/offline-Events.
   Falls ihr heute die alte Sitzung erst aufräumt und dann neu anlegt, löst genau das diese Events aus.

4) /logout bleibt das einzige echte Abmelden (das Gerät meldet sich nur ab, wenn der Benutzer am Display
   "Abmelden" wählt, Server/PIN ändert oder den Intercom ausschaltet).

Test: Bodypack im Kanal, Talk an, Browser-User im selben Kanal.
  a) WLAN am Router kurz trennen (10 s) -> im Browser darf nichts passieren, danach geht das Audio weiter.
  b) Bodypack neu starten (oder Update über WLAN) -> kein Verlassen/Beitreten im Browser.
  c) Bodypack 70 s ausschalten -> erst dann wird es abgemeldet.
Unser Mock (tools/mock_gateway.py im NR_Intercom-Repo) hat das Verhalten als Referenz eingebaut.

Bitte zurückmelden: Branch/Commit, Ergebnis der Tests a-c.
```
