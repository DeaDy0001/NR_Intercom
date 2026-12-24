#include "hw.h"
#include <stdio.h>
#include <string.h>
#include "codec.h"
#include "link.h"
#include "power.h"
#include "esp_log.h"
#include "esp_system.h"
#include "driver/usb_serial_jtag.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static const char *TAG = "platine";

#define EXP_ADDR 0x20
#define BQ_ADDR  0x6A
#define I2C_HZ   100000

// U10 Port 0
#define P_P48_SW  (1u << 0)
#define P_BQ_INT  (1u << 1)      // Eingang
#define P_HP_EN   (1u << 2)
#define P_CODEC   (1u << 3)      // 0 = Reset
#define P_ANA_EN  (1u << 4)
#define P_P48_EN  (1u << 5)
// U10 Port 1: Bit 8..11 = Taste 1..4 (gedrueckt = 0), Bit 15 = Vibrationsmotor
#define P_MOTOR   (1u << 15)
#define P_OUTPUTS (P_P48_SW | P_HP_EN | P_CODEC | P_ANA_EN | P_P48_EN | P_MOTOR)

static i2c_master_dev_handle_t s_exp, s_bq;
static SemaphoreHandle_t s_lock;
static uint16_t s_out;           // Zustand der Ausgaenge
static bool s_board;
static uint32_t s_err;
static hw_charger_t s_chg;

bool hw_is_board(void) { return s_board; }
bool hw_p48_on(void)   { return s_out & P_P48_SW; }

static esp_err_t tx(i2c_master_dev_handle_t d, const uint8_t *b, size_t n)
{
    esp_err_t e = ESP_FAIL;
    if (!d) return ESP_ERR_INVALID_STATE;
    for (int i = 0; i < 4 && e != ESP_OK; i++) e = i2c_master_transmit(d, b, n, 30);
    if (e != ESP_OK) s_err++;
    return e;
}

static esp_err_t rx(i2c_master_dev_handle_t d, uint8_t reg, uint8_t *b, size_t n)
{
    esp_err_t e = ESP_FAIL;
    if (!d) return ESP_ERR_INVALID_STATE;
    for (int i = 0; i < 3 && e != ESP_OK; i++) e = i2c_master_transmit_receive(d, &reg, 1, b, n, 30);
    if (e != ESP_OK) s_err++;
    return e;
}

static esp_err_t exp_write16(uint8_t reg, uint16_t v)
{
    const uint8_t b[3] = { reg, (uint8_t)v, (uint8_t)(v >> 8) };
    return tx(s_exp, b, 3);
}

static esp_err_t out(uint16_t mask, bool on)
{
    if (!s_board) return ESP_ERR_NOT_SUPPORTED;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const uint16_t v = on ? s_out | mask : s_out & ~mask;
    const esp_err_t e = exp_write16(0x02, v);
    if (e == ESP_OK) s_out = v;
    xSemaphoreGive(s_lock);
    if (e != ESP_OK) ESP_LOGE(TAG, "U10 antwortet nicht: %s", esp_err_to_name(e));
    return e;
}

esp_err_t hw_analog(bool on)         { return out(P_ANA_EN, on); }
esp_err_t hw_codec_reset(bool active) { return out(P_CODEC, !active); }
esp_err_t hw_headphone(bool on)      { return out(P_HP_EN, on); }
esp_err_t hw_motor(bool on)          { return out(P_MOTOR, on); }

esp_err_t hw_p48(bool on)
{
    esp_err_t e;
    if (on) {
        if (s_chg.vbat_mv > 2500 && s_chg.vbat_mv < 3400 && !s_chg.power_good) return ESP_ERR_INVALID_STATE;
        e = out(P_P48_EN, true);                  // erst den Wandler hochlaufen lassen (Sanftanlauf 5 ms)
        vTaskDelay(pdMS_TO_TICKS(100));
        if (e == ESP_OK) e = out(P_P48_SW, true);
    } else {
        e = out(P_P48_SW, false);
        vTaskDelay(pdMS_TO_TICKS(50));
        const esp_err_t e2 = out(P_P48_EN, false);
        if (e == ESP_OK) e = e2;
    }
    vTaskDelay(pdMS_TO_TICKS(500));               // Koppel-Elkos umladen
    return e;
}

int hw_keys(void)
{
    uint8_t v;
    if (!s_board || rx(s_exp, 0x01, &v, 1) != ESP_OK) return -1;
    return ~v & 0x0F;
}

// ---------------------------------------------------------------- Lader BQ25895
static esp_err_t bq_update(uint8_t reg, uint8_t clr, uint8_t set)
{
    uint8_t v;
    esp_err_t e = rx(s_bq, reg, &v, 1);
    if (e != ESP_OK) return e;
    const uint8_t b[2] = { reg, (uint8_t)((v & ~clr) | set) };
    return tx(s_bq, b, 2);
}

// Eingangsstrom: Am D+/D- haengt auch der USB-Hub, die Erkennung des Laders bleibt deshalb meist bei 500 mA stehen.
// Das ist ohne Akku zu wenig fuer C5 und Display. Mit PC (USB-Takt vorhanden) 900 mA, sonst (Netzteil, Station) 1500 mA.
// Bricht die 5-V-Quelle ein, regelt der Lader selbst zurueck (VINDPM, ca. 4,5 V). Obergrenze in Hardware: R5 = 2,2 A.
static int s_iin_ma = 900;

static esp_err_t bq_set_input(void)
{
    return bq_update(0x00, 0xBF, (uint8_t)((s_iin_ma - 100) / 50));    // HIZ aus, EN_ILIM (Bit 6) bleibt
}

void hw_battery_connect(void) { bq_update(0x09, 0x20, 0); }                       // BATFET_DIS = 0
void hw_hold_reset(bool on)   { bq_update(0x09, 0x04, on ? 0x04 : 0); }           // BATFET_RST_EN

static esp_err_t bq_setup(void)
{
    // Der Eingang (TPS2116, USB-Hub) vertraegt nur 5 V: Anforderung von 9/12 V abschalten (HVDCP_EN, MAXC_EN).
    // CONV_RATE = Messwerte jede Sekunde. Watchdog aus, sonst fielen die Werte nach 40 s auf Standard zurueck.
    esp_err_t e = bq_update(0x02, 0x10 | 0x08 | 0x04, 0x40);    // ICO aus: es gilt der Wert in REG00
    if (e == ESP_OK) e = bq_set_input();
    if (e == ESP_OK) e = bq_update(0x07, 0x30, 0);
    if (e == ESP_OK && !power_is_off()) hw_hold_reset(true);
    return e;
}

static void bq_poll(void)
{
    uint8_t r[8], in, old, now;
    hw_charger_t c = { 0 };
    // REG0C (Fehler) darf laut Datenblatt nicht im Block gelesen werden: einzeln, zweimal (das erste Lesen liefert den alten Stand)
    if (rx(s_bq, 0x0B, r, 1) == ESP_OK && rx(s_bq, 0x0C, &old, 1) == ESP_OK && rx(s_bq, 0x0C, &now, 1) == ESP_OK &&
        rx(s_bq, 0x0D, r + 2, 6) == ESP_OK && rx(s_bq, 0x00, &in, 1) == ESP_OK) {
        c.ok = true;
        c.vbus_stat = r[0] >> 5;
        c.chg_stat = (r[0] >> 3) & 3;
        c.power_good = r[0] & 0x04;
        c.fault = now;
        c.vbat_mv = 2304 + 20 * (r[3] & 0x7F);
        c.vsys_mv = 2304 + 20 * (r[4] & 0x7F);
        c.vbus_mv = (r[6] & 0x80) ? 2600 + 100 * (r[6] & 0x7F) : 0;
        c.ichg_ma = 50 * (r[7] & 0x7F);
        c.iin_ma = 100 + 50 * (in & 0x3F);
    }
    s_chg = c;
}

void hw_charger(hw_charger_t *o) { *o = s_chg; }

int hw_charge_state(void)
{
    const hw_charger_t c = s_chg;
    if (!c.ok) return -1;
    if (!c.power_good) return 0;
    if (c.fault & 0x07) return 4;
    if (c.fault & 0x38) return 5;                 // Eingang, Uebertemperatur, Ladezeit abgelaufen, Ueberspannung am Akku
    return c.chg_stat == 3 ? 2 : c.chg_stat ? 1 : 3;
}

esp_err_t hw_power_off(void)
{
    if (!s_board) return ESP_ERR_NOT_SUPPORTED;
    if (s_chg.power_good) return ESP_ERR_INVALID_STATE;      // USB steckt: die Platine bliebe trotzdem an
    ESP_LOGW(TAG, "Ausschalten");
    hw_headphone(false);
    hw_p48(false);
    hw_codec_reset(true);
    hw_analog(false);
    return bq_update(0x09, 0x08, 0x20);           // BATFET_DIS, ohne Verzoegerung
}

static void hw_task(void *arg)
{
    int low = 0, sec = 0;
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        if (++sec >= 5) s_iin_ma = usb_serial_jtag_is_connected() ? 900 : 1500;
        const bool was = s_chg.ok;
        bq_poll();
        if (s_chg.ok && !was) bq_setup();
        else if (s_chg.ok && s_chg.iin_ma != s_iin_ma) bq_set_input();    // die Erkennung des Laders schreibt eigene Werte
        // unter 2,5 V: noch keine Messung bzw. kein Akku
        const bool on_bat = s_chg.ok && !s_chg.power_good && s_chg.vbat_mv > 2500;
        if (on_bat && s_chg.vbat_mv < 3400 && hw_p48_on()) {
            ESP_LOGW(TAG, "Akku %d mV: Phantomspeisung aus", s_chg.vbat_mv);
            codec_mute(true);
            hw_p48(false);
            codec_mute(false);
        }
        low = on_bat && s_chg.vbat_mv < 3200 ? low + 1 : 0;
        if (low >= 5) {
            ESP_LOGE(TAG, "Akku leer (%d mV)", s_chg.vbat_mv);
            hw_power_off();
            low = 0;
        }
    }
}

// ---------------------------------------------------------------- Start
static i2c_master_dev_handle_t add(i2c_master_bus_handle_t bus, uint8_t addr)
{
    const i2c_device_config_t c = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = addr, .scl_speed_hz = I2C_HZ };
    i2c_master_dev_handle_t d = NULL;
    return i2c_master_bus_add_device(bus, &c, &d) == ESP_OK ? d : NULL;
}

esp_err_t hw_init(i2c_master_bus_handle_t bus)
{
    bool found = false;
    for (int i = 0; i < 5 && !found; i++) {
        found = i2c_master_probe(bus, EXP_ADDR, 30) == ESP_OK;
        if (!found) vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (!found) {
        ESP_LOGI(TAG, "U10 (0x20) nicht gefunden: Testaufbau");
        return ESP_ERR_NOT_FOUND;
    }
    s_lock = xSemaphoreCreateMutex();
    s_exp = add(bus, EXP_ADDR);
    if (!s_exp || !s_lock) return ESP_ERR_NO_MEM;
    // Reihenfolge wichtig: erst alle Ausgaenge auf 0 vorbelegen, dann als Ausgang schalten.
    // Motor, 48 V, Kopfhoerer und Analogversorgung aus, Codec im Reset.
    s_out = 0;
    esp_err_t e = exp_write16(0x02, 0);
    if (e == ESP_OK) e = exp_write16(0x04, 0);                        // keine Invertierung
    if (e == ESP_OK) e = exp_write16(0x06, (uint16_t)~P_OUTPUTS);     // 1 = Eingang
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "U10 laesst sich nicht einstellen: %s", esp_err_to_name(e));
        return e;
    }
    s_board = true;
    s_bq = add(bus, BQ_ADDR);
    if (bq_setup() != ESP_OK) ESP_LOGE(TAG, "Lader BQ25895 (0x6A) antwortet nicht");
    bq_poll();
    xTaskCreate(hw_task, "platine", 2560, NULL, 3, NULL);
    ESP_LOGI(TAG, "Traegerplatine erkannt, Lader %s", s_chg.ok ? "ok" : "FEHLT");
    return ESP_OK;
}

static const char *reset_text(void)
{
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "eingeschaltet";
    case ESP_RST_BROWNOUT: return "UNTERSPANNUNG (3,3 V eingebrochen)";
    case ESP_RST_PANIC:    return "ABSTURZ der Firmware";
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "WATCHDOG (Firmware haengt)";
    case ESP_RST_SW:       return "Neustart durch die Firmware";
    case ESP_RST_USB:      return "Neustart ueber USB";
    default:               return "Reset";
    }
}

void hw_print(void)
{
    static const char *const VB[8] = { "kein Eingang", "USB-Anschluss (500 mA)", "USB-Ladeanschluss (CDP)", "Netzteil (DCP)",
                                       "MaxCharge", "unbekannt (500 mA)", "Netzteil (kein Standard)", "OTG" };
    static const char *const CH[4] = { "laedt nicht", "Vorladen", "laedt", "voll" };
    if (!s_board) {
        printf("Testaufbau: keine Traegerplatine (U10 an 0x20 antwortet beim Start nicht)\n");
        return;
    }
    uint8_t in[2] = { 0 };
    const bool eok = rx(s_exp, 0x00, in, 2) == ESP_OK;
    printf("\n=== Traegerplatine ===\n");
    printf("Letzter Start: %s\n", reset_text());
    printf("U10 Expander : %s, Eingaenge 0x%02X%02X, I2C-Fehler %lu\n", eok ? "ok" : "KEINE ANTWORT", in[1], in[0], (unsigned long)s_err);
    printf("Tasten       : 1 %s  2 %s  3 %s  4 %s\n", in[1] & 1 ? "-" : "GEDRUECKT", in[1] & 2 ? "-" : "GEDRUECKT",
           in[1] & 4 ? "-" : "GEDRUECKT", in[1] & 8 ? "-" : "GEDRUECKT");
    printf("Schalter     : Analog +-5 V %s, Codec %s, Kopfhoerer %s, 48 V %s\n", s_out & P_ANA_EN ? "an" : "AUS",
           s_out & P_CODEC ? "laeuft" : "IM RESET", s_out & P_HP_EN ? "an" : "AUS", hw_p48_on() ? "AN" : "aus");
    codec_print_diag();
    const hw_charger_t c = s_chg;
    if (!c.ok) {
        printf("U3 Lader     : KEINE ANTWORT (0x6A)\n");
        return;
    }
    printf("U3 Lader     : %s, %s, Eingang %d mV, Grenze %d mA, Fehlerregister 0x%02X\n", VB[c.vbus_stat], CH[c.chg_stat],
           c.vbus_mv, c.iin_ma, c.fault);
    const int ntc = c.fault & 7;
    printf("               Temperaturfuehler RT1: %s%s\n", ntc == 0 ? "ok" : ntc == 1 || ntc == 5 ? "ZU KALT oder nicht angeschlossen (Laden gesperrt)" :
           "ZU HEISS oder Kurzschluss (Laden gesperrt)", (c.fault & 0x30) == 0x30 ? ", Ladezeit abgelaufen" : "");
    printf("Spannungen   : VSYS %d mV, Akku-Anschluss %d mV, Ladestrom %d mA\n", c.vsys_mv, c.vbat_mv, c.ichg_ma);
    printf("               (ohne Akku ist der Wert am Akku-Anschluss bedeutungslos)\n");
    link_print_stats();
}
