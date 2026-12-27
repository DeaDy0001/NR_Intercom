# NR_Com Device-Gateway – API v1 (Bodypack ↔ Server)

Damit sich ein Hardware-Bodypack wie ein normaler NR_Com-Benutzer verhält (Kanäle sehen, betreten, verlassen,
sprechen, Lautstärke), ohne selbst WebRTC, TLS oder Socket.IO sprechen zu müssen.

**Warum ein Gateway?** Das Bodypack (ESP32-C5, ohne PSRAM, ca. 70 KB freier RAM) kann weder TLS (WSS) noch die
mediasoup-Signalisierung mit großen JSON-Objekten stemmen. Der Server erledigt deshalb die mediasoup-Arbeit intern
(PlainTransport, Producer, Consumer des Mix-Minus) und bietet dem Gerät nur:

- **HTTP/1.1 + JSON** (unverschlüsselt, nur LAN) für Login, Kanalliste und Befehle,
- **RTP/UDP mit Opus** für das Audio in beide Richtungen.

Referenz-Implementierung zum Testen ohne NR_Com: [`tools/mock_gateway.py`](../tools/mock_gateway.py).

---

## 1. Verbindung

| | |
|---|---|
| Basis-URL | `http://<server>:3002/device/v1` (der vorhandene unverschlüsselte HTTP-Server von NR_Com, `HTTP_PORT`) |
| Servername | Standard `nr-com.local` (mDNS, wie heute), alternativ IP-Adresse |
| Format | JSON, UTF-8, `Content-Type: application/json` |
| Token | nach dem Login bei jedem Aufruf: GET als `?token=…`, POST im JSON-Body als `"token"` |
| Lebenszeichen | Das Gerät ruft spätestens alle **5 s** einen Endpunkt auf (normalerweise `state`). Ohne Aufruf für **15 s** gilt das Gerät als getrennt (wie ein Socket-Disconnect). |

---

## 1a. Server finden (UDP-Broadcast, Port 3010)

Damit niemand am Bodypack eine IP eintippen muss:

- Das Gerät schickt `NRCOM_DISCOVER 1\n` (ASCII) per UDP an `255.255.255.255:3010` und an die
  Broadcast-Adresse seines WLANs, alle 500 ms, insgesamt ca. 1,6 s lang.
- Jeder NR_Com-Server antwortet **per Unicast an Absender-IP und -Port** mit einem JSON-Objekt:
  ```json
  { "nrcom": 1, "api": 1, "name": "NR_Com", "project": { "id": 1, "name": "Show 2026" }, "port": 3002 }
  ```
  `port` ist der HTTP-Port, an dem `/device/v1` tatsächlich hängt (bei SSL an `HTTP_PORT` = 3002,
  bei SSL aus der Hauptport). Die Server-IP nimmt das Gerät aus dem Absender der Antwort.
- Gerät mit Server-Einstellung „automatisch“: nimmt den ersten Server, der antwortet. Antwortet keiner,
  versucht es `nr-com.local` (mDNS) mit dem eingestellten Port.

---

## 2. Endpunkte

### `GET /device/v1/hello`
Ohne Login. Dient zum Finden und Prüfen des Servers.
```json
{ "api": 1, "name": "NR_Com", "project": { "id": 1, "name": "Show 2026" } }
```

### `POST /device/v1/login`
```json
{ "pin": "1234", "password": "geheim", "deviceId": "3cdc758b081c", "deviceName": "Bodypack", "rtpPort": 5004, "ssrc": 305419896 }
```
- `pin`: PIN eines in NR_Com angelegten Benutzers (z. B. „Bodypack 1“), geprüft wie `POST /api/projects/:id/auth/pin`
  für das aktive Projekt.
- `password` (optional): nur nötig, wenn der Benutzer zur PIN ein Passwort hinterlegt hat
  (`databaseService.authenticateWithPin(projectId, pin, password)`). Das Gerät schickt es erst, nachdem der Server
  `password-required` gemeldet und der Benutzer es am Display eingegeben hat; danach bei jedem Login.
- `force` (optional, `true`): ein **anderes** Bodypack mit derselben PIN abmelden und selbst übernehmen (siehe `409 in-use`).
- `deviceId`: MAC-Adresse ohne Doppelpunkte. Ein neuer Login mit derselben `deviceId` ersetzt die alte Sitzung.
- `rtpPort`: UDP-Port des Geräts (Senden **und** Empfangen). Die Geräte-IP nimmt der Server aus der TCP-Verbindung
  (`req.socket.remoteAddress`, ohne `::ffff:`).
- `ssrc`: SSRC der RTP-Pakete, die das Gerät sendet.

Antwort `200`:
```json
{ "token": "9f2c…", "user": { "id": 7, "name": "Bodypack 1", "role": "Regie", "hasPassword": false },
  "rtp": { "port": 40123 }, "pollMs": 5000 }
```
- `rtp.port`: UDP-Port des PlainTransports auf dem Server. Das Gerät sendet an `<server-ip>:<rtp.port>`.
- `user.role` (optional): Anzeigename der Rolle, das Display zeigt ihn im Profil. `user.hasPassword` (optional):
  ob ein Passwort hinterlegt ist (Profil: „Passwort ändern“ bzw. „festlegen“, „Passwort entfernen“).

Fehler: `401 {"error":"pin"}` (PIN unbekannt), `401 {"error":"password-required"}` (PIN stimmt, Passwort fehlt),
`401 {"error":"password"}` (Passwort falsch), `503 {"error":"no-project"}` (kein aktives Projekt),
`409 {"error":"in-use","device":{"name":"Bodypack 1"}}` (mit der PIN ist schon ein **anderes** Bodypack angemeldet:
das Display fragt „Bodypack 1 nutzt schon deine PIN. Dort abmelden und hier weitermachen?“, bei Ja derselbe Login mit
`"force": true`). Ein Login mit derselben `deviceId` ist nie ein Konflikt.

**Ein Bodypack je Benutzer.** Wer mit `force` abgelöst wurde, bekommt bei `/state`, `/cmd`, `/profile`, `/logout`
(und `/resume`) `401 {"error":"replaced","by":"Bodypack 2"}`. Das Gerät meldet sich dann **nicht** von selbst neu an
(sonst werfen sich zwei Geräte gegenseitig hinaus), sondern zeigt „Angemeldet auf Bodypack 2“ mit „Hier wieder
anmelden“ (Login mit `force`) und „Abmelden“. `401 {"error":"token"}` wird wie bisher mit einem neuen Login beantwortet.
Ist ein Bodypack angemeldet, steuert ein Browser mit derselben PIN nur noch (Kanäle, Lautstärken); ein wartender
`/state` antwortet dann sofort.
Das Gerät versucht es nach `pin`/`password`/`password-required` **nicht** von selbst erneut, sondern wartet auf
eine neue Eingabe am Display (sonst würde eine falsche PIN den Server im Takt anfragen).

### `GET /device/v1/state?token=…&since=<rev>&wait=<ms>`
Long-Poll. Ist `rev` auf dem Server ungleich `since`, kommt die Antwort sofort. Sonst wartet der Server bis zu
`wait` ms (höchstens 5000) auf eine Änderung und antwortet dann (ggf. mit unveränderter `rev`).
```json
{
  "rev": 17,
  "user": "Bodypack 1",
  "channels": [
    { "id": 3, "name": "Regie", "color": "#ef4444", "joined": true,  "talk": false, "volume": 80, "talkers": 1 },
    { "id": 4, "name": "Ton",   "color": "#3b82f6", "joined": false, "talk": false, "volume": 100, "talkers": 0 }
  ]
}
```
- Alle Kanäle des aktiven Projekts, in der Reihenfolge wie im Browser.
- `joined`: Benutzer ist im Kanal (hört mit). `talk`: Mikrofon des Benutzers in diesem Kanal offen.
- `volume`: Kanal-Lautstärke 0…100 (= `channel_volume` × 100).
- `talkers`: Anzahl der **anderen** Benutzer, die gerade in diesem Kanal sprechen (für eine Aktivitätsanzeige; 0, wenn unbekannt).
- `rev` erhöht sich bei jeder Änderung, die das Gerät betrifft (Kanalliste, eigene Zustände, `talkers`).

#### Wer spricht: `speaker`
Jeder Kanal hat zusätzlich das Feld `"speaker"`: der Anzeigename **eines anderen** Benutzers, der gerade in diesem Kanal
spricht (dieselbe Bedingung wie der grüne Sprechpunkt im Browser), sonst `""`. Sprechen mehrere, einer davon
(am besten der, der zuerst begonnen hat); `talkers` nennt weiterhin die Anzahl.
```json
{ "id": 3, "name": "Regie", "color": "#ef4444", "joined": true, "talk": false, "volume": 80, "talkers": 2, "speaker": "Anna" }
```

#### Teilnehmerzahl: `count`
Jeder Kanal (außer Direktverbindungen) hat zusätzlich `"count"`: wie viele Benutzer gerade **in diesem Kanal** sind,
**einschließlich des Geräts selbst**, wenn es im Kanal ist. Dieselbe Menge wie `members`, aber für **alle** Kanäle und ohne
Obergrenze. Das Bodypack zeigt die Zahl in der Kanalübersicht; fehlt das Feld (älterer Server), zeigt es keine.
Auftrag an NR_Com: [prompt-com-dev-13.md](prompt-com-dev-13.md).

#### Teilnehmer eines Kanals: `members`
Das Gerät kann **einen** Kanal „beobachten“ (`POST /cmd` mit `"cmd":"watch"`, siehe unten). Nur dieser Kanal bekommt
in `/state` zusätzlich die Liste seiner Teilnehmer. Das hält die Antwort klein: das Bodypack hat wenig Arbeitsspeicher.
```json
{ "id": 3, "name": "Regie", "color": "#ef4444", "joined": true, "talk": false, "volume": 80, "talkers": 1, "speaker": "Anna",
  "members": [
    { "name": "Anna",       "flags": 1  },
    { "name": "Bernhard",   "flags": 2  },
    { "name": "Bodypack 1", "flags": 26 },
    { "name": "Christoph",  "flags": 6  }
  ] }
```
- `members`: alle Benutzer, die gerade **in diesem Kanal** sind (dieselben, die der Browser in der Benutzerliste des
  Kanals zeigt), **einschließlich des Geräts selbst**, auch wenn das Gerät selbst nicht im Kanal ist.
  Nach Namen sortiert (ohne Groß/Klein), damit die Liste am Display nicht springt. Höchstens 20 Einträge.
- `name`: Anzeigename wie im Browser.
- `flags`: Summe aus

  | Wert | Bedeutung | Quelle im Server |
  |---|---|---|
  | 1 | **spricht** gerade in diesem Kanal (grüner Punkt) | dieselbe Bedingung wie der Sprechpunkt im Browser (`user-speaking-in-channel`) |
  | 2 | **Mikrofon zu** in diesem Kanal | `setChannelMicMute` / `userMicMuteChanged` |
  | 4 | **Headset stumm** in diesem Kanal | `setChannelHeadsetMute` / `userHeadsetMuteChanged` |
  | 8 | das ist das abfragende Gerät selbst | |
  | 16 | Gerät (Bodypack), kein Browser | |

#### Wann sich `rev` erhöht
`rev` erhöht sich, **und ein wartender Long-Poll wird sofort beantwortet**, auch wenn
- sich `speaker` oder `talkers` in irgendeinem Kanal ändert (jemand beginnt oder hört auf zu sprechen),
- sich `count` in irgendeinem Kanal ändert (jemand kommt oder geht),
- sich im **beobachteten** Kanal etwas an `members` ändert (jemand kommt oder geht, spricht, schaltet Mikrofon oder
  Headset stumm).

Davon hängt ab, wie schnell der Sprechpunkt am Bodypack erscheint. Der Server darf Änderungen bündeln
(höchstens etwa 10 Antworten pro Sekunde je Gerät).

Umsetzung in NR_Com (Branch `claude/inspiring-mccarthy-0eujmm`, Commit `e0c4ab5`): Der erste Weckruf geht sofort
raus, weitere frühestens nach 100 ms. `rev` steigt nur, wenn sich der Inhalt der Antwort wirklich geändert hat;
ein Weckruf ohne Änderung beantwortet den Long-Poll nicht. Umbenennungen haben im Server kein Ereignis, der neue
Name kommt mit dem nächsten Abruf (≤ 5 s).

#### Externe Ein-/Ausgänge: `&io=1`
Hängt das Gerät `&io=1` an (`GET /state?token=…&since=…&wait=…&io=1`), enthält die Antwort zusätzlich die externen
Ein- und Ausgänge des Projekts (Audio-I/O-Widget: Dante, USB-Interface, Line-In, Lautsprecher am Server-PC).
Einmal gesendet gilt es für die ganze Sitzung. Firmware, die es nie sendet, bekommt das Feld nie.
```json
"io": {
  "in":  [ { "id": 4, "name": "Regie Rückweg", "on": true,  "vol": 80, "st": 0 } ],
  "out": [ { "id": 7, "name": "PA Saal", "talk": false, "vol": 100, "busy": "Anna", "st": 0 } ]
}
```
| Feld | Bedeutung |
|---|---|
| `id` | Kennung für die Befehle unten (Ein- und Ausgänge zählen getrennt) |
| `name` | Anzeigename, höchstens 24 Zeichen |
| `in[].on` | dieser Benutzer hört den Eingang |
| `in[].vol` | Lautstärke des Eingangs für diesen Benutzer, 0…100 |
| `out[].talk` | dieser Benutzer spricht gerade auf den Ausgang |
| `out[].vol` | eigene Lautstärke auf dem Ausgang, 0…200 (100 = unverändert) |
| `out[].busy` | Name eines **anderen** Benutzers, der gerade auf den Ausgang spricht, sonst `""` |
| `st` | `0` bereit · `1` Gerät am Server fehlt oder Fehler · `2` vom Admin deaktiviert |

- Höchstens 16 Eingänge und 16 Ausgänge. Reihenfolge wie im Widget.
- `rev` erhöht sich auch bei Änderungen an `io`; ein wartender Long-Poll wird sofort beantwortet (eigener Zustand,
  Konfiguration geändert, jemand beginnt/beendet das Sprechen auf einem Ausgang).
- Zustand ist je **Benutzer** gespeichert (wie im Browser): `on`/`vol` der Eingänge und `vol` der Ausgänge
  überstehen Logout und Neustart. `talk` wird **nie** gespeichert - nach jedem Login ist es `false`.

Umsetzung in NR_Com: Commit `250a4b2`. Das Bodypack hängt `&io=1` immer an; bei 16 Kanälen, 20 Teilnehmern und
je 16 Ein-/Ausgängen ist die Antwort etwa 7 KB groß (Empfangspuffer im C5: 8 KB).

Fehler: `401` → Sitzung unbekannt oder abgelaufen, das Gerät meldet sich neu an.

### `POST /device/v1/cmd`
```json
{ "token": "9f2c…", "cmd": "join",   "channel": 3 }
{ "token": "9f2c…", "cmd": "leave",  "channel": 3 }
{ "token": "9f2c…", "cmd": "talk",   "channel": 3, "value": 1 }
{ "token": "9f2c…", "cmd": "volume", "channel": 3, "value": 80 }
{ "token": "9f2c…", "cmd": "speaking", "value": 1 }
{ "token": "9f2c…", "cmd": "watch",  "channel": 3, "value": 1 }
{ "token": "9f2c…", "cmd": "watch",  "value": 0 }
{ "token": "9f2c…", "cmd": "in",     "channel": 4, "value": 1 }
{ "token": "9f2c…", "cmd": "invol",  "channel": 4, "value": 80 }
{ "token": "9f2c…", "cmd": "out",    "channel": 7, "value": 1 }
{ "token": "9f2c…", "cmd": "outvol", "channel": 7, "value": 100 }
```
Antwort `200 {"ok":true,"rev":18}`, Fehler `400/401/404 {"error":"…"}`.

| `cmd` | entspricht im Browser | Hinweis |
|---|---|---|
| `join` | `joinChannel {channelId, producerId}` | danach Mikro im Kanal **zu** (`setChannelMicMute muted:true`), `talk` = false |
| `leave` | `leaveChannel {channelId}` | |
| `talk` | `setChannelMicMute {channelId, muted: !value}` | inkl. `userMicMuteChanged` und Sprech-Anzeige wie beim Browser |
| `volume` | `setChannelSettings {channelId, settings:{channel_volume: value/100}}` | |
| `speaking` | `speakingStatusChanged {isSpeaking: !!value}` | **ohne** `channel`. Das Gerät meldet 1, solange Talk an ist und sein Mikrofon-Gate offen ist (es wird gerade gesprochen), sonst 0. Nur bei Änderung, höchstens ca. 20× pro Sekunde. Für die Sprechanzeige (grünes Licht) im Browser. Ab NR_Com `a86a83f`: Punkt = Talk im Kanal an **und** speaking 1; nie geschickt seit Login = Talk an = spricht. Das Gerät meldet nach jedem Login einmal den aktuellen Stand (auch 0). `400 {"error":"cmd"}` (bzw. `"channel"` bei älteren Servern) = Server kennt den Befehl nicht → bis zum nächsten Login nicht mehr senden. |
| `watch` | (nur Gateway) | Beobachteten Kanal setzen: mit `channel` und `value: 1` schickt `/state` ab sofort `members` für diesen Kanal, `value: 0` (ohne `channel`) beendet das. Immer nur **ein** Kanal je Gerät, ein neues `watch` ersetzt das alte. Gilt bis zum Logout, auch über `/resume` hinweg. Das Gerät wiederholt den Befehl etwa alle 10 s; unverändert = keine Wirkung und **keine** neue `rev`. Bei einer Änderung erhöht sich `rev`, damit die Liste sofort kommt. Unbekannter Kanal `404 {"error":"channel"}`, `channel` keine Zahl `400 {"error":"channel"}`. |

**Sendestrom des Geräts:** Solange es angemeldet ist, sendet das Bodypack durchgehend Opus (10 ms), ohne Talk als Stille-Pakete
(3 Byte). Stumm schaltet der Server pro Kanal. Grund: Fehlt ein Strom, wartet der Mixer bei jedem Block auf ihn (gemessen ca. 215 ms),
und beim Zuhörer wächst mit jedem Tastendruck die Verzögerung.

#### Befehle für externe Ein-/Ausgänge
Bei diesen vier Befehlen trägt `channel` die `id` aus `io.in` bzw. `io.out` (nicht die eines Kanals).

| `cmd` | `value` | Wirkung |
|---|---|---|
| `in` | `1` / `0` | Eingang hören / nicht mehr hören. Der Ton kommt im **selben RTP-Strom** wie die Kanäle (Mix-Minus). |
| `invol` | `0…100` | Lautstärke dieses Eingangs für diesen Benutzer |
| `out` | `1` / `0` | Auf den Ausgang sprechen an/aus. PTT (gedrückt = 1, losgelassen = 0) und Dauersenden sind für den Server dasselbe; das Gerät entscheidet. |
| `outvol` | `0…200` | Eigene Lautstärke auf diesem Ausgang |

Antwort `200 {"ok":true,"rev":…}`. Fehler:
`404 {"error":"channel"}` unbekannte `id` · `400 {"error":"value"}` Wert außerhalb ·
`403 {"error":"forbidden"}` dem Benutzer fehlt das Recht (Audio IN steuern / Audio OUT steuern) ·
`409 {"error":"disabled"}` Ein-/Ausgang ist deaktiviert · `503 {"error":"audio"}` Tonweg am Server nicht bereit.

- **Senden:** Das Gerät muss RTP senden, solange in mindestens einem Kanal `talk` **oder** auf mindestens einem
  Ausgang `talk` an ist. Kanäle und Ausgänge sind unabhängig: Der Server reicht das Mikrofon nur dorthin weiter,
  wo `talk` an ist.
- **Sicherheit:** Ohne `out 1` verwirft der Server jedes Paket für diesen Ausgang. Endet die Sitzung (Logout,
  Zeitüberschreitung, neuer Login), ist das Sprechen auf allen Ausgängen sofort aus.
- **Erster Eingang ohne Kanal:** Ist das Gerät in keinem Kanal, entsteht der RTP-Strom vom Server erst mit dem ersten
  `in 1` (wie beim ersten `join`).
- Wer einen Eingang neu einschaltet, hat kurz (unter einer Sekunde) Stille im ganzen Mix, weil der Mix neu aufgebaut
  wird; danach sind Aus-/Einschalten und Lautstärke ohne Unterbrechung.

### `POST /device/v1/resume`  (Sitzung fortsetzen, ohne Ab- und Anmelden)
```json
{ "token": "9f2c…", "rtpPort": 5004, "ssrc": 305419896 }
```
Nach einem Funkloch, einem AP-Wechsel mit neuer IP oder dem Wechsel **WLAN ↔ LAN (Basisstation)**.
Der Server übernimmt die neue Geräte-Adresse (IP aus der TCP-Verbindung, `rtpPort` aus dem Body) und leitet das Audio
um. **Kanäle, Talk-Zustand und Online-Status bleiben, es gibt keine Verlassen-/Beitreten-Ereignisse und keine Töne
bei den anderen Benutzern.**
Antwort `200` wie beim Login (`token` ggf. dasselbe, `rtp.port` ggf. neu), zusätzlich `"resumed": true`.
`401 {"error":"token"}` → Sitzung nicht mehr bekannt (Gnadenfrist abgelaufen) → normaler Login.
`401 {"error":"replaced","by":"…"}` → abgelöst (siehe login). `400 {"error":"rtpPort"}` → normaler Login.
`503 {"error":"audio"}` → kurz warten, noch einmal versuchen. Umgesetzt in NR_Com `de2819b`.

### Gnadenfrist und Übernahme
- **15 s ohne Aufruf:** Die Sitzung **ruht**. Kein RTP mehr, aber der Benutzer bleibt online und in seinen Kanälen.
  Kein Ereignis an die Browser.
- **Erst nach der Gnadenfrist (Standard 60 s, einstellbar)** wird aufgeräumt wie bei einem Socket-Disconnect.
- **Login mit derselben `deviceId`** (z. B. nach einem Neustart des Geräts, das Token ist dann weg) übernimmt die
  bestehende Sitzung **an Ort und Stelle**: neues Token, neue Adresse, Kanäle bleiben, keine Verlassen-/Beitreten-Ereignisse.

### Direktverbindungen (Direkt-Knöpfe)
Ein Direkt-Knopf verbindet den Besitzer mit einer Person oder Gruppe (1–8), solange er gedrückt ist (`mode:"ptt"`)
bzw. bis er wieder ausgeschaltet wird (`mode:"toggle"`). Eine **aktive** Direktverbindung ist für das Gerät ein ganz
normaler Kanal: Sie steht in `/state` unter `channels`, der Ton kommt im **selben RTP-Strom** (Mix-Minus), Senden
läuft über `talk`. Es gibt kein zweites System neben Kanälen und Ein-/Ausgängen.

**In `/state.channels`** (bei allen Beteiligten, solange die Verbindung läuft):
```json
{ "id": 800000012, "name": "Direkt: Michael", "color": "#a855f7", "joined": true, "talk": false,
  "volume": 100, "talkers": 1, "speaker": "Michael",
  "direct": { "role": "target", "from": "Michael", "reply": true, "isolate": true, "with": ["Michael", "Tom"] } }
```
- `id` ≥ 800000000 (= 800000000 + Knopf-ID). Solche Kanäle nie per `join`/`leave` ansprechen (`400 {"error":"cmd"}`).
- `direct.role`: `"owner"` (eigener Knopf, `name` = Knopfname) oder `"target"` (man wird gerufen, `name` = „Direkt: <Rufender>“).
- `direct.reply`: Gerufene dürfen antworten (`talk` auf diesem Kanal). `direct.isolate`: der Rufende hört nur die Verbindung.
- `direct.with`: die anderen Teilnehmer (höchstens 8, Namen ≤ 24 Zeichen).
- Beim Rufenden ist `talk` sofort `true`; sein Talk in anderen Kanälen ist während der Verbindung ausgesetzt und kommt danach zurück.
- Bei Gerufenen sind alle anderen Kanäle während der Verbindung leiser (am Knopf eingestellt, z. B. 30 %); das macht der Server im Mix, das Gerät muss nichts tun.
- `volume` ist fest 100, `cmd volume` auf einem Direkt-Kanal wird nicht unterstützt.
- Beginn und Ende erhöhen `rev` und wecken einen wartenden Long-Poll.

**Eigene Knöpfe: `&direct=1`** an `/state` (nur dann, spart Speicher im Gerät):
```json
"direct": [ { "id": 12, "name": "Anna direkt", "key": 2, "mode": "ptt", "active": false } ]
```
`key` = Bodypack-Taste 1–9 oder `null`. Jede Taste gehört höchstens einem Knopf. Höchstens 24 Knöpfe je Benutzer.

**Befehle** (`POST /device/v1/cmd`):
```json
{ "token": "…", "cmd": "direct", "button": 12, "value": 1 }
{ "token": "…", "cmd": "direct", "button": 12, "value": 0 }
{ "token": "…", "cmd": "talk", "channel": 800000012, "value": 1 }
```
| Befehl | Wirkung | Fehler |
|---|---|---|
| `direct` `value:1` | Eigenen Knopf drücken: Verbindung aufbauen. Antwort kann `"offline":["Tom"]` enthalten (nicht angemeldete Personen werden übersprungen). | `404 {"error":"button"}` unbekannt/nicht eigener Knopf · `409 {"error":"offline"}` niemand erreichbar |
| `direct` `value:0` | Loslassen: Verbindung beenden (auch bei `toggle` zum Ausschalten) | `404 {"error":"button"}` |
| `talk` auf Direkt-Kanal | Gerufene: antworten (halten = 1, loslassen = 0). Rufender: eigenes Mikro in der Verbindung an/aus. | `404 {"error":"channel"}` Verbindung beendet · `403 {"error":"reply-off"}` Antworten an diesem Knopf aus |

PTT: beim Drücken `value:1`, beim Loslassen `value:0`. Toggle: das Gerät schaltet anhand von `active`.
Bei einer Zeitüberschreitung/Abmeldung des Rufenden endet die Verbindung automatisch.

**Knöpfe am Gerät anlegen/ändern/löschen:** `POST /device/v1/direct`
```json
{ "token": "…", "op": "save", "button": { "name": "Anna direkt", "targets": [8], "isolate": true,
  "duck": 30, "reply": true, "mode": "ptt", "key": 2 } }
{ "token": "…", "op": "save", "button": { "id": 12, "name": "Bühne", "targets": [8, 9], "isolate": false,
  "duck": 50, "reply": true, "mode": "toggle", "key": 3 } }
{ "token": "…", "op": "delete", "button": { "id": 12 } }
```
- Ohne `id` = neu, mit `id` = ändern (alle Felder mitschicken). Fehlt ein Feld: `isolate` true, `duck` 30, `reply` true, `mode` "ptt", `key` null.
- Wird eine `key` vergeben, die schon ein anderer eigener Knopf hat, verliert der andere sie.
- Ändern beendet eine laufende Verbindung dieses Knopfs.
- Antwort `200 {"ok":true,"rev":…,"direct":[…]}` (die neue Liste wie unter `&direct=1`).
- Fehler: `400 {"error":"invalid","message":"…"}` (Name fehlt/> 24 Zeichen, 0 oder > 8 Personen, unbekannte Person,
  Taste nicht 1–9, mehr als 24 Knöpfe) · `400 {"error":"op"}` · `404 {"error":"button"}` (löschen: nicht gefunden).

**Personenliste:** `GET /device/v1/users?token=…` → `200 {"users":[{"id":8,"name":"Anna"},{"id":9,"name":"Tom"}]}`
(alle Benutzer des Projekts außer einem selbst, alphabetisch, höchstens 50, Namen ≤ 24 Zeichen).

Im Browser sind dieselben Knöpfe im Widget „Direktverbindungen“ zu sehen und zu bedienen; Änderungen an einer
Seite sind sofort auf der anderen.

> **Ab NR_Com `f4857522`:** `&direct=1` liefert je Knopf auch `targets` (≤ 8), `isolate`, `duck`, `reply`.
> `save` **mit** `id` ändert nur die mitgeschickten Felder – `{ "id": 12, "key": 3 }` hängt nur die Taste um
> (so macht es das Bodypack beim „Taste belegen“). Ändern von `targets`, `isolate`, `duck`, `reply` oder `mode` beendet
> eine laufende Verbindung dieses Knopfs.

### `POST /device/v1/profile`  (eigenes Profil ändern)
Wie `PUT /api/projects/users/:userId/self` im Browser, nur für den angemeldeten Benutzer des Tokens.
Immer genau **ein** Feld je Anfrage:
```json
{ "token": "…", "name": "Michael" }
{ "token": "…", "pin": "4711" }
{ "token": "…", "password": "neues-passwort" }
{ "token": "…", "removePassword": true }
```
Antwort `200 {"ok":true,"user":{"id":7,"name":"Michael","role":"Regie","hasPassword":true}}`.
Fehler: `400 {"error":"pin-taken"}` (PIN schon vergeben), `400 {"error":"pin"}` (PIN ungültig, nicht 4 Ziffern),
`400 {"error":"name"}` bzw. `{"error":"password"}` (ungültig), `403 {"error":"forbidden"}` (Benutzer darf sich
nicht selbst ändern), `401` (Token unbekannt). Nach einer neuen PIN oder einem neuen Passwort bleibt die Sitzung
bestehen; das Gerät merkt sich die neuen Werte für den nächsten Login. Ein Name ändert auch `user` in `/state`.

### `POST /device/v1/pair`  (Anlernen: WLAN-Daten holen, ohne Anmeldung)
Bodypacks bekommen SSID und Passwort von der Box, ohne WLAN-Suche und Eingabe. Solange an der Box „Bodypacks anlernen“ läuft
(5 min), senden die Access Points zusätzlich `NR-Setup` (2,4 GHz, nur WPA3-SAE, Passwort `nr-setup-bodypack`). Das Gerät
sucht dieses Netz von selbst, wenn kein WLAN gespeichert ist, oder nach **Netzwerk → An der Box anlernen**. Dort findet es den Server
über UDP 3010 und fragt jede Sekunde:
```json
{ "deviceId": "3cdc758b081c", "deviceName": "Bodypack 081c", "version": "82982de", "code": "0471" }
```
- `code`: genau 4 Ziffern, bei jedem Start neu gewürfelt, steht auch am Display. Die Freigabe gilt für `deviceId` + `code`.
- `202 {"pending":true}` wartet auf „Zulassen“ · `200 {"ssid":"NR-Intercom","password":"…"}` zugelassen (bei Wiederholung noch einmal)
- `403 {"error":"rejected"}` abgelehnt · `403 {"error":"closed"}` Anlernen ist nicht aktiv · `429 {"error":"busy"}` später weiterfragen
- SSID (1–32) und Passwort (8–63) sind ASCII. Das Gerät speichert beides und stellt den Server auf „automatisch“.
- `400`: Angabe fehlerhaft, oder `deviceId` ist nicht die MAC, die laut Adressvergabe zur Adresse gehört. `429` kommt auch, wenn
  dieselbe `deviceId` von zwei Adressen fragt.
- Aus `NR-Setup` sind nur DHCP, UDP 3010 und der HTTP-Port des Gateways erreichbar, kein DNS, kein Ping. Server ab NetRock-Com `ddc21ed`.

### Funkwerte in `GET /device/v1/state`
Das Gerät hängt an: `&rssi=-61&ch=36&ap=a1b2c3d4e5f6&roams=3&loss=0.4` (dBm, Kanal, BSSID klein ohne Doppelpunkte, Zahl der
Wechsel, Paketverlust in %). Was unbekannt ist, fehlt. `loss` kommt nur, wenn seit dem letzten Mal mindestens 100 Pakete ankamen. Ohne `rssi`
übernimmt der Server die übrigen Werte nicht.

### `POST /device/v1/survey`  (Funk einmessen)
Steht in `/state` oben neben `rev` das Feld `"survey": 7`, hört das Gerät alle 5-GHz-Kanäle (36–140) einzeln ab (ca. 3,5 s,
der Ton hat dabei Lücken) und antwortet einmal je Nummer:
```json
{ "token": "…", "id": 7, "nets": [[36,-55,80,0],[44,-71,20,1]] }
```
Je Netz: Hauptkanal, dBm, Breite in MHz (0 = unbekannt), 1 = eigene SSID (das gespeicherte WLAN oder `NR-Setup`). Höchstens die
40 stärksten, `nets` darf leer sein. Antwort `200 {"ok":true}`, `401` wie bei `/state`.

### `POST /device/v1/logout`
`{ "token": "…" }` → `200 {"ok":true}`. Räumt auf wie ein Socket-Disconnect.
Am Display „Abmelden“: das Gerät meldet sich ab, vergisst PIN und Passwort und wartet auf eine neue PIN.

---

## 3. Audio (RTP/UDP)

**Gerät → Server**
- Ziel `<server-ip>:<rtp.port>`, Quelle `<geräte-ip>:<rtpPort>`.
- Opus, 48 kHz, mono, Payload-Typ **111**, SSRC aus dem Login, Paketlänge 10 ms (5 und 20 ms ebenfalls möglich).
- Das Gerät sendet durchgehend, solange es angemeldet ist (ab C5 `be17d66`), ohne `talk` nur Stille-Pakete. Der Server
  schaltet pro Kanal über `setUserMicMuted` frei, wie beim Browser.

**Server → Gerät**
- Der Mix-Minus des Benutzers (`mixedProducerId`) als RTP an `<geräte-ip>:<rtpPort>`.
- Payload-Typ beliebig (vom Router vergeben, z. B. 100). Das Gerät dekodiert jeden PT außer 96 als Opus.
- Nach `mixerRebuilt` darf sich SSRC/Sequenz ändern, das Gerät synchronisiert neu. Es spielt immer nur
  **einen** Strom: Ein neuer SSRC wird übernommen, sobald 3 Pakete in Folge von ihm kommen (ohne Paket des
  alten dazwischen) oder der alte 300 ms still ist. Der Server schickt höchstens einen Strom gleichzeitig.

**Server-intern (mediasoup)**
- `PlainTransport`: `listenIp {ip:'0.0.0.0', announcedIp:<LAN-IP wie bei createWebRtcTransport>}`, `rtcpMux:true`,
  `comedia:false`, danach `transport.connect({ ip: <geräte-ip>, port: rtpPort })`.
- Producer: `kind:'audio'`, `rtpParameters = { codecs:[{ mimeType:'audio/opus', payloadType:111, clockRate:48000,
  channels:2, parameters:{ useinbandfec:1 }, rtcpFeedback:[] }], encodings:[{ ssrc }], rtcp:{ cname:deviceId, reducedSize:true } }`.
- Consumer auf demselben Transport für `mixedProducerId`, `rtpCapabilities = router.rtpCapabilities`, `paused:false`.
  Bei `mixerRebuilt` für diesen Benutzer: alten Consumer schließen, neuen anlegen.

---

## 4. Ablauf im Gerät

```
WLAN verbunden
 → GET  /hello                       (Server gefunden?)
 → POST /login {pin, deviceId, rtpPort, ssrc}  → token, rtp.port
 → RTP-Ziel = server-ip : rtp.port, Audio-Modus "rtp"
 → Schleife: GET /state?since=rev&wait=5000  → Kanalliste anzeigen
 → Bedienung: POST /cmd join | leave | talk | volume
 → 401 → neu einloggen; Netzfehler → nach 2 s erneut versuchen
```
