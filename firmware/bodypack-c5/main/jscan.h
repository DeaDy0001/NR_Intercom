#pragma once
#include <stdbool.h>
#include <stddef.h>

// Kleiner JSON-Leser ohne Speicheranforderung: arbeitet direkt auf dem (nullterminierten) Text.
// Fuer die Kanalliste des Servers, die mit Teilnehmern und Ein-/Ausgaengen mehrere KB gross wird:
// cJSON braeuchte dafuer zusaetzlich 20 KB und mehr vom knappen RAM des C5.
// Alle Zeiger zeigen in den Text. NULL = nicht vorhanden oder Text fehlerhaft/abgeschnitten.

bool        js_valid(const char *text);                     // genau ein vollstaendiger Wert (erkennt abgeschnittene Antworten)
const char *js_find(const char *obj, const char *key);      // Wert zum Schluessel in einem Objekt '{...}'
const char *js_first(const char *arr);                      // erstes Element eines Feldes '[...]'
const char *js_next(const char *elem);                      // naechstes Element
bool        js_is_obj(const char *v);
bool        js_is_arr(const char *v);
bool        js_str(const char *v, char *out, size_t max);   // Text mit Escapes (\uXXXX -> UTF-8), kuerzt an Zeichengrenzen
long        js_int(const char *v, long def);
bool        js_true(const char *v);
