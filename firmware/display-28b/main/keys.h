#pragma once
#include <stdbool.h>
#include "ui.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

// Drehgeber und Ein/Aus-Taste der Traegerplatine: TCA9555 (U16, I2C 0x27) am I2C-Bus des Display-Boards.
//   P00/P01/P02 = Drehgeber 1 A/B/Taster    P03/P04/P05 = Drehgeber 2 A/B/Taster
//   P06 = Ein/Aus-Taste    P10 = BAT_ALRT    P11 = DOCK_DET    /INT -> GPIO4
// Im Testaufbau: TCA9555-Modul an SDA/SCL/3V3/GND, INT an GP4 (Adresse 0x21..0x27, nicht 0x20).
// Antwortet kein Baustein, bleibt alles aus (Bedienung nur ueber Touch).

typedef struct { key_type_t type; int value; } key_ev_t;
extern QueueHandle_t g_key_q;

bool keys_init(void);            // true = TCA9555 gefunden
// Testaufbau ohne TCA9555: EIN Drehgeber direkt am Display, CLK an Pin 19 (GP4), DT an Pin 18 (GP0).
// Sein Taster haengt am C5 (GP7), der ihn ueber die UART meldet. Der Drehgeber arbeitet wie der rechte.
bool keys_probe_direct(int (*read_gp4_mv)(void));   // KY-040-Pull-up an GP4? (Akku-Teiler liefert hoechstens 4,3 V)
bool keys_init_direct(void);
bool keys_present(void);
const char *keys_mode(void);     // fuer Info und Konsole
void keys_raw(int *enc1, int *enc2, unsigned *port);
