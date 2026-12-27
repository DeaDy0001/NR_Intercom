# Nachtrag 14 für den NR_Com-Chat: Access Points selbst verwalten, Bodypacks ohne WLAN-Eingabe verbinden

Den Block unten in den Chat des Com-Devs kopieren. Der Bodypack-Teil (C5 und Display) ist noch nicht gebaut.

```text
Neues Thema: NR Connect soll unsere Access Points selbst verwalten, und Bodypacks sollen sich ohne WLAN-Suche und ohne
Passworteingabe verbinden. Zweck ist die Vermietung: Der Kunde steckt Box und Access Points an und schaltet ein, mehr nicht.

AUSGANGSLAGE
- Hardware: Ubiquiti UniFi U6+ mit OpenWrt statt UniFi-Firmware (Gerät "Ubiquiti UniFi 6 Plus", Target mediatek/filogic,
  Profil ubnt_unifi-6-plus). Kein UniFi-Controller auf der Box.
- Die APs hängen am NR-Netz (tools/nr-connect-net: 10.77.0.1/24, dnsmasq verteilt .100-.250, kein Gateway).
- Heute gibt es nur die von Hand gepflegte Liste in kioskService.js (config.accessPoints, Ping).
- Bodypack: ESP32-C5, 1x1, Wi-Fi 6, standardmäßig nur 5 GHz. Kann 802.11r (FT-PSK), WPA2 und WPA3-SAE. 802.11k/v sind im
  Bodypack absichtlich aus (RAM), es sucht und wechselt selbst.
Bitte in drei Phasen bauen, jede für sich benutzbar. OpenWrt-Optionen vor dem Einbau gegen die verwendete Version prüfen.

=== PHASE 1: Access Points einrichten sich selbst ===

1) Fertiges Image (tools/ap/ im Repo: Bauskript mit dem OpenWrt Image Builder, stabile 24.10.x, plus Anleitung zum Umspielen)
   Ein frisches OpenWrt hat 192.168.1.1 und einen eigenen DHCP-Server, das darf nicht ins NR-Netz. Deshalb per
   uci-defaults fest einbauen:
   - LAN-Bridge als DHCP-Client, Hostname "NR-AP-" + letzte 6 Stellen der MAC
   - eigener DHCP-Server, Firewall und odhcpd/RA aus
   - WLAN aus, bis Connect es einrichtet
   - SSH nur mit Schlüssel, Passwort-Login aus
   Das Umspielen von UniFi auf OpenWrt ist einmalig Handarbeit. Danach ist nie wieder etwas am AP einzustellen.

2) Schlüssel: Der private SSH-Schlüssel und das WLAN-Passwort gehören NICHT ins Git und nicht ins Log. Ablage unter
   /etc/nr-connect mit engen Rechten. Alle Mietboxen brauchen denselben Schlüssel und dieselben WLAN-Daten, damit jede Box
   mit jedem AP und jedem Bodypack läuft: bitte "Flotte exportieren / importieren" (passwortgeschützte Datei) am Kiosk.
   Root-Rechte wie bei nr-connect-net nur über ein eng gefasstes Hilfsprogramm, falls überhaupt nötig.

3) Erkennen: neue DHCP-Vergabe mit Hostname NR-AP-* (dhcpLeases() gibt es schon) -> per SSH verbinden, Modell, Version und
   MAC lesen, in die Liste aufnehmen. APs über die MAC führen, nicht über die IP. Von Hand eingetragene fremde APs bleiben
   wie bisher (nur Ping).

4) Einrichten (idempotent: Soll und Ist vergleichen, nur bei Unterschied schreiben, dann neu laden):
   Radio 5 GHz (über band=5g suchen, nicht über radio0/1): country AT, htmode HE20, Kanal aus dem Plan, txpower 17
   Radio 2,4 GHz: aus
   SSID "NR-Intercom" (änderbar), encryption psk2+ccmp (kein WPA3: macht jeden Wechsel langsamer), ieee80211w 1 (optional),
     ieee80211r 1, gleiche mobility_domain auf allen APs, ft_over_ds 0, ft_psk_generate_local 1,
     isolate 0, dtim_period 1, wmm 1, disassoc_low_ack 0 (sonst wirft der AP schwache Bodypacks hinaus)
   SSID und Passwort sicher übergeben (stdin, sauber maskiert), nie in eine Shell-Zeile einsetzen.
   Der AP behält alles dauerhaft und läuft auch ohne Box weiter.

5) Kanalplan ohne Messung: drinnen 36, 44, 40, 48 in dieser Reihenfolge, nie zwei APs auf demselben, solange es geht.
   Schalter "Einsatz: drinnen / draußen". Draußen 100, 108, 116, 132 (36-48 sind in der EU nur drinnen erlaubt). Dort sind es
   DFS-Kanäle, nach dem Start ca. 1 min Wartezeit anzeigen.
   Der Kanal bleibt fest. Nie "auto", nie von selbst wechseln.

6) Kiosk, Seite Netzwerk, Karte Access Points: Name (änderbar), online, Kanal, Sendeleistung, Zahl der Bodypacks,
   "wird eingerichtet" / "fertig" / Fehler im Klartext. Knopf "LED blinken lassen", um den AP zu finden.

Fertig, wenn: ein AP mit unserem Image an das NR-Netz gesteckt wird und ohne Eingabe nach ca. 2 min mit "NR-Intercom" sendet.
Zwei APs bekommen verschiedene Kanäle. Box aus und wieder ein: nichts wird neu geschrieben, kein Aussetzer beim Ton.

=== PHASE 2: Bodypacks ohne WLAN-Suche und ohne Passwort ===

Einmal anlernen, danach verbindet sich das Bodypack bei jeder Box und jedem Kunden von selbst (SSID und Passwort sind überall
gleich). Das WLAN-Passwort darf nicht in der Bodypack-Firmware stehen, deren Repo ist öffentlich.

1) Kiosk: Knopf "Bodypacks anlernen" (nur entsperrt). Für 5 Minuten senden alle APs zusätzlich die SSID "NR-Setup":
   5 GHz, encryption sae (WPA3, damit niemand mitlesen kann, obwohl der Schlüssel bekannt ist), isolate 1,
   Passwort fest "nr-setup-bodypack". Danach automatisch wieder weg, auch nach einem Absturz oder Neustart der Box.
   Die SSID NR-Intercom darf beim Ein- und Ausschalten nicht aussetzen.

2) Das Bodypack ohne gespeichertes WLAN sucht selbst nach "NR-Setup", verbindet sich, findet den Server wie bisher
   (UDP 3010, NRCOM_DISCOVER) und fragt jede Sekunde ohne Token:
     POST /device/v1/pair   { "deviceId": "3cdc758b081c", "deviceName": "Bodypack", "version": "82982de", "code": "4711" }
     202 {"pending":true}                          noch nicht bestätigt
     200 {"ssid":"NR-Intercom","password":"..."}   bestätigt, Bodypack speichert und wechselt ins richtige WLAN
     403 {"error":"rejected"}                      am Kiosk abgelehnt
     403 {"error":"closed"}                        Anlernen ist nicht aktiv
   Anlernen nicht aktiv: immer 403 closed. Anfragen begrenzen, höchstens 32 wartende Geräte.

3) Kiosk zeigt jedes wartende Gerät mit dem 4-stelligen Code, derselbe Code steht am Bodypack-Display. Tippen auf "Zulassen"
   oder "Ablehnen", dazu "Alle zulassen". Erst nach dem Tippen wird das Passwort herausgegeben, je Gerät einmal bestätigen.

4) Signal je Bodypack: Das Gerät hängt an GET /device/v1/state künftig Werte an, alle optional:
     &rssi=-61&ch=36&ap=a1b2c3d4e5f6&roams=3&loss=0.4
   (Signal in dBm, Kanal, BSSID des AP, Zahl der Wechsel, Paketverlust beim Empfang in Prozent der letzten Sekunden.)
   Nur merken und am Kiosk zeigen: welches Bodypack an welchem AP, Signal grün ab -67, gelb ab -75, sonst rot.
   Diese Werte erhöhen rev nicht. Ältere Bodypacks schicken sie nicht.

Fertig, wenn: ein Bodypack ohne WLAN-Daten nach "Anlernen" und "Zulassen" ohne Eingabe online ist und sich nach Aus/Ein,
auch an einer zweiten Box mit importierter Flotte, von selbst verbindet.

=== PHASE 3: "Funk einmessen" ===

1) Knopf am Kiosk, mit Rückfrage "Ton setzt dabei einige Sekunden aus". Neue AP-Zusammenstellung: Einmessen vorschlagen,
   nicht selbst starten. Schalter "Show läuft" sperrt Einmessen, Anlernen und jede Änderung an den APs.

2) Messen:
   - Server setzt in /state das Feld "survey": <Nummer> und erhöht rev. Nacheinander, höchstens 3 Bodypacks gleichzeitig.
   - Bodypack hört alle 5-GHz-Kanäle ab (ca. 3-5 s) und antwortet:
       POST /device/v1/survey  { "token": "...", "id": 7, "nets": [[36,-55,80,0],[44,-71,20,1]] }  -> 200 {"ok":true}
       je Netz: Kanal, dBm, Breite in MHz (0 = unbekannt), 1 = eigene SSID. Höchstens 40 Netze, die stärksten.
     Feld "survey" danach für dieses Gerät weglassen. Nach 20 s ohne Antwort ohne dieses Gerät weitermachen.
   - APs messen ebenfalls (Scan und, wenn vorhanden, Kanalbelegung aus dem Survey des Treibers).

3) Auswerten: je Kanal alle fremden Netze zählen, die ihn belegen (Breite beachten: 80 MHz belegt 4 Kanäle), Gewicht 0 bei
   -90 dBm bis 1 bei -50 dBm. Über alle Messpunkte den schlechtesten und den Mittelwert zu gleichen Teilen nehmen. Eigene
   Netze nicht zählen. Die freiesten Kanäle auf die APs verteilen. Nur wechseln, wenn es deutlich besser wird.

4) Prüfen: 30 s nach dem Wechsel rssi und loss der Bodypacks ansehen, dann im Klartext melden:
   "Funk ist gut" / "Bodypack 3 hat an seinem Platz schwaches Signal" / "Alle Kanäle stark belegt, 2. Access Point näher stellen".
   Verliert ein AP nach dem Wechsel die Verbindung, vorherigen Kanal wiederherstellen.

ALLGEMEIN
- Änderungen an SSID, Passwort oder Kanal immer an alle APs, ist einer offline, beim nächsten Verbinden nachholen.
- Ton hat Vorrang: SSH und Messungen dürfen den Mixer nicht stören, nichts blockierend im Node-Hauptprozess.
- Alles außer /device/v1/pair und /device/v1/survey nur über /api/kiosk mit requireKiosk.
- Bestehende Bodypacks und Browser müssen ohne Änderung weiterlaufen.

Bitte zuerst kurz antworten: Passt das so, was würdest du anders machen, und ändert sich etwas an den drei Schnittstellen
/pair, /state (neue Werte, "survey") und /survey? Diese drei baue ich dann genau so ins Bodypack ein.
```
