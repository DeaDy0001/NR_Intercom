#include "keymap.h"
#include <stdio.h>
#include <string.h>
#include "com.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"

static const char *TAG = "keymap";
void link_send_note(const char *text);   // link.c

typedef struct {
    uint8_t n;
    bool    toggle;
    uint8_t color;                       // LED-Farbe, 0 = automatisch
    bool    active;                      // gedrueckt bzw. eingeschaltet
    int     id[KEYMAP_CH];
    // Kanaele, in denen DIESE Taste das Sprechen eingeschaltet hat. Nur die schaltet sie wieder aus: ein Kanal, der
    // am Display schon auf Dauersenden stand, bleibt an.
    uint8_t nown;
    int     own[KEYMAP_CH];
} key_t_;

static key_t_ s_k[KEYMAP_KEYS];          // Taste 1..9
static int s_uid;                        // 0 = Benutzer unbekannt
static uint32_t s_rev = 1;
static SemaphoreHandle_t s_mx;           // Reihenfolge: erst s_mx, dann die Sperre in com.c

static bool has(const int *a, int n, int id) { for (int i = 0; i < n; i++) if (a[i] == id) return true; return false; }

// ---------------------------------------------------------------- speichern: je Taste n, Bit 0 umschalten + Bit 4..7 Farbe, dann die IDs
static void nvs_name(char out[16]) { snprintf(out, 16, "km%d", s_uid); }

static void load_locked(void)
{
    memset(s_k, 0, sizeof(s_k));
    uint8_t b[KEYMAP_KEYS * (2 + 4 * KEYMAP_CH)];
    size_t len = sizeof(b), p = 0;
    char nm[16];
    nvs_name(nm);
    nvs_handle_t h;
    if (nvs_open("nrb", NVS_READONLY, &h) != ESP_OK) return;
    const esp_err_t err = nvs_get_blob(h, nm, b, &len);
    nvs_close(h);
    if (err != ESP_OK) return;
    for (int k = 0; k < KEYMAP_KEYS && p + 2 <= len; k++) {
        const int n = b[p];
        if (n > KEYMAP_CH || p + 2 + 4 * (size_t)n > len) break;
        s_k[k].toggle = b[p + 1] & 1;
        s_k[k].color = (b[p + 1] >> 4) < KEYMAP_COLORS ? b[p + 1] >> 4 : 0;
        for (int i = 0; i < n; i++) { int32_t v; memcpy(&v, b + p + 2 + 4 * i, 4); s_k[k].id[i] = (int)v; }
        s_k[k].n = (uint8_t)n;
        p += 2 + 4 * (size_t)n;
    }
}

static bool save_locked(void)
{
    uint8_t b[KEYMAP_KEYS * (2 + 4 * KEYMAP_CH)];
    size_t p = 0;
    for (int k = 0; k < KEYMAP_KEYS; k++) {
        b[p++] = s_k[k].n;
        b[p++] = (uint8_t)((s_k[k].toggle ? 1 : 0) | s_k[k].color << 4);
        for (int i = 0; i < s_k[k].n; i++) { const int32_t v = s_k[k].id[i]; memcpy(b + p, &v, 4); p += 4; }
    }
    char nm[16];
    nvs_name(nm);
    nvs_handle_t h;
    if (nvs_open("nrb", NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(h, nm, b, p);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    if (err != ESP_OK) ESP_LOGW(TAG, "Belegung nicht gespeichert: %s", esp_err_to_name(err));
    return err == ESP_OK;
}

// ---------------------------------------------------------------- sprechen
// Sprechen in den eigenen Kanaelen der Taste beenden. Ohne Verbindung bleiben sie gemerkt, keymap_tick holt es nach:
// sonst bliebe das Mikrofon nach einem Funkloch offen.
static void off_locked(int k)
{
    key_t_ *q = &s_k[k];
    while (q->nown && com_online()) {
        const int id = q->own[--q->nown];
        int other = -1;                                   // haelt eine andere Taste denselben Kanal offen? Dann uebernimmt sie ihn
        for (int m = 0; m < KEYMAP_KEYS; m++) if (m != k && s_k[m].active && has(s_k[m].id, s_k[m].n, id)) other = m;
        if (other < 0) com_talk_id(id, false);
        else if (!has(s_k[other].own, s_k[other].nown, id) && s_k[other].nown < KEYMAP_CH) s_k[other].own[s_k[other].nown++] = id;
    }
}

static bool talking_locked(int k)
{
    for (int i = 0; i < s_k[k].n; i++) { bool talk; if (com_channel_state(s_k[k].id[i], NULL, &talk) && talk) return true; }
    return false;
}

static bool on_locked(int k)                              // false: kein Kanal der Taste ist betreten
{
    key_t_ *q = &s_k[k];
    int used = 0;
    for (int i = 0; i < q->n; i++) {
        bool joined, talk;
        if (!com_channel_state(q->id[i], &joined, &talk) || !joined) continue;   // nur Kanaele, in denen ich bin
        used++;
        if (talk) continue;
        com_talk_id(q->id[i], true);
        if (!has(q->own, q->nown, q->id[i]) && q->nown < KEYMAP_CH) q->own[q->nown++] = q->id[i];
    }
    q->active = used > 0;
    return used > 0;
}

void keymap_press(int key, bool down)
{
    if (key < 1 || key > KEYMAP_KEYS) return;
    const int k = key - 1;
    bool none = false;
    xSemaphoreTake(s_mx, portMAX_DELAY);
    key_t_ *q = &s_k[k];
    if (down && q->n && com_online()) {
        if (q->toggle && q->active && talking_locked(k)) { q->active = false; off_locked(k); }
        else none = !on_locked(k);
    } else if (!down && !q->toggle && q->active) {
        q->active = false;
        off_locked(k);
    }
    xSemaphoreGive(s_mx);
    if (none) {
        char m[64];
        snprintf(m, sizeof(m), "Taste %d: Du bist in keinem dieser Kanäle", key);
        link_send_note(m);
    }
}

// ---------------------------------------------------------------- Belegung
void keymap_init(void)
{
    s_mx = xSemaphoreCreateMutex();
    load_locked();
}

void keymap_user(int uid)
{
    if (uid < 0 || uid == s_uid) return;
    xSemaphoreTake(s_mx, portMAX_DELAY);
    s_uid = uid;
    load_locked();
    s_rev++;
    xSemaphoreGive(s_mx);
}

void keymap_set(int key, bool toggle, const int *id, int n)
{
    if (key < 1 || key > KEYMAP_KEYS) return;
    xSemaphoreTake(s_mx, portMAX_DELAY);
    key_t_ *q = &s_k[key - 1];
    q->active = false;                                    // laeuft gerade: erst beenden
    off_locked(key - 1);
    q->n = 0;
    q->toggle = toggle;
    for (int i = 0; i < n && q->n < KEYMAP_CH; i++) if (!has(q->id, q->n, id[i])) q->id[q->n++] = id[i];
    const bool ok = save_locked();
    s_rev++;
    xSemaphoreGive(s_mx);
    if (!ok) link_send_note("Die Taste konnte nicht gespeichert werden");
}

void keymap_color(int key, int color)
{
    if (key < 1 || key > KEYMAP_KEYS || color < 0 || color >= KEYMAP_COLORS) return;
    xSemaphoreTake(s_mx, portMAX_DELAY);
    bool ok = true;
    if (s_k[key - 1].color != color) {
        s_k[key - 1].color = (uint8_t)color;
        ok = save_locked();
        s_rev++;
    }
    xSemaphoreGive(s_mx);
    if (!ok) link_send_note("Die Farbe konnte nicht gespeichert werden");
}

bool keymap_get(int key, keymap_key_t *out)
{
    memset(out, 0, sizeof(*out));
    if (key < 1 || key > KEYMAP_KEYS) return false;
    xSemaphoreTake(s_mx, portMAX_DELAY);
    const key_t_ *q = &s_k[key - 1];
    out->n = q->n;
    out->toggle = q->toggle;
    out->color = q->color;
    out->active = q->active && (!q->toggle || talking_locked(key - 1));   // umschalten: am Display ausgeschaltet = aus
    memcpy(out->id, q->id, sizeof(out->id));
    xSemaphoreGive(s_mx);
    return out->n > 0;
}

bool keymap_active(int key)
{
    keymap_key_t q;
    return keymap_get(key, &q) && q.active;
}

uint32_t keymap_tick(void)
{
    static uint32_t last;
    uint32_t mask = 0;
    for (int k = 0; k < KEYMAP_KEYS; k++) {
        xSemaphoreTake(s_mx, portMAX_DELAY);
        if (s_k[k].active && com_key_direct(k + 1)) s_k[k].active = false;   // am PC mit einem Direkt-Knopf belegt
        if (!s_k[k].active) off_locked(k);                                   // nachholen, was ohne Verbindung liegen blieb
        xSemaphoreGive(s_mx);
        if (keymap_active(k + 1)) mask |= 1u << k;
    }
    if (mask != last) { last = mask; s_rev++; }
    return s_rev;
}
