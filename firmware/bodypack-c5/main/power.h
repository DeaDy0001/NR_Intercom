#pragma once
#include <stdbool.h>

// Ausschalten mit der Ein/Aus-Taste. Die Taste haengt am Display, es schickt "SET off <wert>":
//   2 = aus, die Taste wird noch gehalten: Ton, Funk und LEDs sofort aus, der Akku bleibt noch verbunden
//   3 = aus, die Taste ist losgelassen: im Akkubetrieb jetzt den Akku trennen. Mit USB laeuft der Lader weiter,
//       das Display zeigt nur den Ladestand; wird USB abgesteckt, trennt der C5 den Akku.
//   0 = wieder einschalten (Neustart)
//   1 = aelteres Display (kennt den Ladebildschirm nicht): nur im Akkubetrieb ausschalten
// Warum erst nach dem Loslassen trennen: dieselbe Taste liegt am Lader (QON) und schaltet ihn dort wieder ein.
void power_request(int v);
int  power_state(void);      // fuer das Display: 1 an, 2 aus (Taste noch gedrueckt), 3 aus
static inline bool power_is_off(void) { return power_state() > 1; }
