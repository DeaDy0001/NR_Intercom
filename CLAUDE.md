# Firmware ausliefern

Nach jeder Änderung an der Firmware von C5 oder Display, ohne Nachfrage:

1. Quellen committen (die Version in der Datei ist der Commit), dann `sh tools/export_bins.sh bodypack-c5` bzw. `display-28b`.
2. `firmware/bin` **und** `Server-Update` committen und pushen. In `Server-Update` liegt je Gerät genau eine Datei, mit Datum und Version
   im Namen. Der Benutzer holt sie mit GitHub Desktop und lädt sie auf der Server-Seite „Bodypack-Updates“ hoch.
3. Dem Benutzer die neuen Dateinamen nennen.
