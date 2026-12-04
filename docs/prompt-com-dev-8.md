# Nachtrag 8 für den NR_Com-Chat: Audio-I/O-Eingang kommt stoßweise beim Bodypack an

Den Block unten in den Chat des Com-Devs kopieren.

```text
Rückmeldung zu Audio-I/O (Commit 250a4b2): Ein- und Ausgänge erscheinen am Bodypack und lassen sich bedienen.
Firmware C5 495c302, Display 28b-495c302. Antwort mit "io" passt in den Speicher (C5: frei 28,7 KB, minimal 17,9 KB).

Problem: Ein Eingang (USB-Interface am Server-PC) klingt im Browser gut, am Bodypack mit schnellen,
regelmäßigen Aussetzern. Die RTP-Statistik am Bodypack:
  Empfang 10-ms-Pakete, Jitter (RFC 3550) 18 ms, 60 % der Pakete wurden verworfen.
Die Pakete kommen also stoßweise an (mehrere auf einmal, dann eine Lücke von etwa 40-60 ms). Der Browser
gleicht das mit seinem adaptiven Jitterbuffer (NetEQ) aus, deshalb hört man es dort nicht.

Das Bodypack hat jetzt ebenfalls einen anpassungsfähigen Jitterbuffer (ab Firmware nach 495c302). Damit
sind die Aussetzer weg, aber die Verzögerung steigt bei diesem Jitter auf etwa 70 ms.
Bitte prüfen, ob der Mix für Geräte gleichmäßig gesendet werden kann:

1) Kommt der Mix-Minus fürs Gerät stoßweise aus dem Mixer? Typische Ursache: die Quelle (Soundkarte,
   Dante) liefert Blöcke von 20-60 ms (Puffergröße/latency-time der Quelle), der Mixer gibt sie sofort
   weiter. Abhilfe z. B. in GStreamer: kleinere Blöcke an der Quelle (latency-time/buffer-time) und
   die Ausgabe getaktet (Sink mit sync=true bzw. ein Live-Mixer, der im festen Takt ausgibt).
2) Hat die Quelle einen eigenen Takt (USB-Interface, Dante)? Dann bitte zwischen Quelle und Mixer
   anpassen (z. B. audioresample bzw. der Drift-Ausgleich des Live-Mixers), damit der Mix nicht im Takt
   der Soundkarte läuft.
3) Zum Vergleich: Wie hoch ist der Jitter am Bodypack nur mit Kanälen (ohne Eingang)? Das kann ich auf
   Wunsch messen.

Messung am Server: GET /device/v1/status, Abstand der gesendeten RTP-Pakete an das Gerät (sollte bei
10-ms-Paketen gleichmäßig 10 ms sein, nicht 0/0/0/40 ms).
```
