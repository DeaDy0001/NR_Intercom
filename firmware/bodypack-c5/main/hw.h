#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "driver/i2c_master.h"

// Traegerplatine des Bodypacks. Beim Start wird U10 (TCA9555, 0x20) gesucht:
//   gefunden       -> Traegerplatine (Codec TLV320AIC3204, Tasten an U10, Lader BQ25895 an 0x6A)
//   nicht gefunden -> Testaufbau (WM8960-Board, Tasten direkt am C5)
// Damit passt dieselbe Firmware auf beides.

typedef struct {
    bool ok;            // Lader antwortet
    uint8_t vbus_stat;  // 0 kein Eingang, 1 USB-Host 500 mA, 2 CDP, 3 DCP, 4 MaxCharge, 5 unbekannt, 6 kein Standard, 7 OTG
    uint8_t chg_stat;   // 0 laedt nicht, 1 Vorladen, 2 Schnellladen, 3 voll
    bool power_good;
    uint8_t fault;      // REG0C
    int vbat_mv, vsys_mv, vbus_mv, ichg_ma, iin_ma;     // iin_ma = eingestellte Eingangsgrenze
} hw_charger_t;

esp_err_t hw_init(i2c_master_bus_handle_t bus);   // zuerst aufrufen: erkennt die Platine und schaltet alles sicher aus
bool      hw_is_board(void);
esp_err_t hw_analog(bool on);                     // +-6,5 V -> +-5 V und 3,3 V fuer den Codec
esp_err_t hw_codec_reset(bool active);            // true = Codec im Reset
esp_err_t hw_headphone(bool on);                  // OPA1622
esp_err_t hw_p48(bool on);                        // Phantomspeisung (blockiert ca. 0,7 s, Codec stumm schaltet der Aufrufer)
bool      hw_p48_on(void);
esp_err_t hw_motor(bool on);                      // Vibrationsmotor
int       hw_keys(void);                          // Bit 0..3 = Taste 1..4 gedrueckt, -1 = Lesefehler
void      hw_charger(hw_charger_t *out);
int       hw_charge_state(void);                  // fuer das Display: -1 unbekannt, 0 kein Netz, 1 laedt, 2 voll, 3 Netz, laedt nicht,
                                                  // 4 gesperrt: Temperaturfuehler RT1 fehlt / zu kalt / zu heiss, 5 Fehler
esp_err_t hw_power_off(void);                     // Akku trennen (nur wirksam ohne USB), Ein/Aus-Taste schaltet wieder ein
void      hw_battery_connect(void);               // Trennung aufheben
void      hw_hold_reset(bool on);                 // Lader: Ein/Aus-Taste 12-18 s halten = Strom kurz weg (Notausgang)
void      hw_print(void);                         // Konsolenbefehl "platine"
const char *hw_reset_text(void);                  // Grund des letzten Starts
extern uint32_t g_restarts;                       // Neustarts seit dem Einschalten (main.c)
