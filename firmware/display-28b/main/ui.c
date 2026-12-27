// NR_Intercom Bodypack - Touch-Oberflaeche fuer das Waveshare ESP32-S3-Touch-LCD-2.8B (480 x 640 hochkant)
//
// Vier Bereiche in der Leiste unten:
//   Kanäle   Kacheln je Intercom-Kanal (immer 2 Spalten, ab dem 5. Kanal rollen): Hören an/aus, Lautstärke,
//            TALK (sprechen, solange gehalten) und DAUER (∞, bleibt an bis zum naechsten Tippen).
//            Auf den Namen tippen hebt den Kanal hervor: Teilnehmerliste mit Sprechpunkt und Mute-Symbolen
//   I/O      (nur wenn der Server sie liefert) externe Ein-/Ausgänge am Server-PC: Eingänge hören mit Lautstärke,
//            auf Ausgänge sprechen (TALK halten oder DAUER), Anzeige, wer gerade spricht
//   Audio    Kopfhörer, Mikrofon (mit Pegelanzeige), Mithörton, Talk-Verhalten
//   Netz     WLAN wählen (mit Tastatur fürs Passwort), Intercom-Server
//   System   Helligkeit, Abdunkeln, Funk/Codec, Info, Testbild, Touch-Test
//
// Drehgeber (Traegerplatine bzw. TCA9555-Modul im Testaufbau), ueberall gleich:
//   links  drehen = Kopfhoerer-Lautstaerke, druecken = zurueck, lang = naechster Bereich der Leiste unten
//   rechts drehen = auswaehlen (Kanal bzw. blauer Rahmen), druecken = antippen / Hoeren an-aus,
//          lang = Talk (Kanaele), OK (Tastatur), sonst zurueck. Bei Reglern: druecken = aendern (gelber Rahmen),
//          druecken = fertig. Kanaele: nach dem letzten Kanal geht es auf die Leiste unten (Audio, Netz, System).
//   Mit nur einem Drehgeber (Testaufbau) arbeitet er wie der rechte.
//
// Die Datei kennt kein ESP-IDF (siehe plat.h) und laeuft unveraendert in der PC-Vorschau (sim/).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include "gfx.h"
#include "ui.h"
#include "plat.h"
#include "link.h"
#include "ota.h"
#include "battery.h"
#include "intro.h"

// ---------------------------------------------------------------- Farben und Masse
#define C_BG        RGB(8, 10, 14)
#define C_SURF      RGB(24, 28, 36)
#define C_SURF2     RGB(40, 46, 60)
#define C_SURF3     RGB(62, 70, 90)
#define C_LINE      RGB(50, 56, 72)
#define C_TEXT      RGB(244, 246, 250)
#define C_DIM       RGB(154, 162, 180)
#define C_FAINT     RGB(96, 104, 124)
#define C_ACCENT    RGB(56, 189, 248)
#define C_LISTEN    RGB(34, 197, 94)
#define C_TALK      RGB(239, 68, 68)
#define C_TALK_BG   RGB(66, 16, 18)
#define C_WARN      RGB(250, 204, 21)
#define C_BLACK     RGB(0, 0, 0)

#define SB_H   52                          // Statusleiste oben
#define NAV_H  84                          // Leiste unten
#define CY     SB_H                        // Inhaltsbereich
#define CH     (DISP_H - SB_H - NAV_H)
#define RX     12                          // Zeilen in Listen
#define RW     (DISP_W - 2 * RX)
#define BAR_H  64                          // Titelzeile der Unterseiten

typedef enum { SCR_HOME, SCR_IO, SCR_AUDIO, SCR_KEYS, SCR_SYS,  // die Bereiche der Leiste unten (I/O nur bei Bedarf)
               SCR_NET, SCR_WIFI, SCR_DISC, SCR_TEXT, SCR_INFO, SCR_TEST, SCR_TOUCH, SCR_PROFILE,
               SCR_KSEL, SCR_DEDIT, SCR_DUSERS, SCR_COUNT } screen_t;

enum {
    ID_NONE, ID_TAB, ID_LOCK = ID_TAB + 5, ID_BAT, ID_BACK, ID_HERO, ID_LOCAL_TALK,
    ID_FOCUS_BACK, ID_FOCUS_PREV, ID_FOCUS_NEXT,
    ID_BRIGHT, ID_DIM, ID_FLIP, ID_INFO, ID_TESTPAT, ID_TOUCHTEST,
    ID_WIFI_OPEN, ID_PAIR, ID_COM_TOGGLE, ID_COM_FIND, ID_COM_HOST, ID_COM_PORT, ID_COM_PIN,
    ID_RESCAN, ID_REDISC, ID_SRV_AUTO, ID_OTA_OK, ID_ANY,
    ID_ME, ID_PROF_NAME, ID_PROF_PIN, ID_PROF_PW, ID_PROF_NOPW, ID_PROF_LOGOUT, ID_PROF_LOGIN,
    ID_PW_ENTER, ID_PIN_OTHER, ID_FORCE,
    ID_NET_OPEN, ID_DIR_NEW, ID_DE_NAME, ID_DE_USERS, ID_DE_REPLY, ID_DE_ISO, ID_DE_DUCK_DEC, ID_DE_DUCK_INC,
    ID_DE_SAVE, ID_DE_DEL, ID_DU_RELOAD, ID_INTRO, ID_INTRO_PLAY,
    ID_CH_LISTEN = 100, ID_CH_TALK = 120, ID_CH_VOL = 140, ID_CH_SEL = 160, ID_CH_LATCH = 180,
    ID_BP_DEC = 200, ID_BP_INC = 220, ID_BP_SL = 240, ID_BP_CYC = 260, ID_BP_SEG = 280,   // SEG: + 4 * Eintrag + Wert
    ID_AP = 400, ID_SRV = 420,
    ID_IN_ON = 440, ID_IN_VOL = 460, ID_OUT_TALK = 480, ID_OUT_LATCH = 500, ID_OUT_VOL = 520,
    ID_PIN_KEY = 560,                      // Ziffernblock der Anmeldung: + 0..9, + 10 = loeschen, + 11 = OK
    ID_KEY_ROW = 600, ID_KEY_CALL = 620,   // Bereich Buttons: Taste 1..9 (Zeile, Knopf auf dem Display ausloesen)
    ID_DIR_ROW = 640,                      // + Index des Direkt-Knopfs
    ID_KSEL = 680,                         // Auswahl fuer eine Taste: + 0 = leeren, + 1 + Index des Direkt-Knopfs
    ID_KSEL_CH = 800, ID_KSEL_MODE = 840,  // Auswahl fuer eine Taste: Kanal (+ Index in s_kch), halten / umschalten
    ID_KSEL_COL = 850,                     // ... LED-Farbe 0..9
    ID_USER = 720,                         // + Index in der Personenliste (bis 50)
    ID_DE_MODE = 780, ID_DE_KEY = 790,     // Segmente: Modus (2), Taste (keine + 1..NR_KEYS)
};

// ---------------------------------------------------------------- Zustand
static screen_t s_scr = SCR_HOME;
static int64_t s_pair_arm;                 // Anlernen: zweites Tippen bis hier
static int64_t s_now;
static ui_settings_t s_set = { .brightness = 80, .flip = false, .dim = 2, .intro = true };
static bool s_set_dirty;
static c5_state_t s_c5;
static link_channel_t s_ch[LINK_MAX_CH];
static int s_nch;
static int s_home_scroll;                             // Rollstand der Kanaluebersicht (waehrend ein Kanal hervorgehoben ist)
static bool s_ch_latch[LINK_MAX_CH];                  // Dauersenden in diesem Kanal (nur hier gemerkt)
static int s_kf_id = 0;                   // Drehgeber: ausgewaehlte Flaeche (ID), 0 = keine
static bool s_kf_show;                    // Rahmen zeigen (nach dem ersten Drehen, bis zur naechsten Beruehrung)
static bool s_kf_edit;                    // Regler wird gerade mit dem Drehgeber veraendert
static int s_kf_key = -1;                 // Tastatur: ausgewaehlte Taste
static int s_focus = -1;                              // hervorgehobener Kanal: Ansicht mit Teilnehmerliste
static link_member_t s_mem[LINK_MAX_MEM];
static int s_nmem = -1;                               // -1 = Liste noch nicht da
static bool s_mem_ok;                                 // der Server liefert Teilnehmer
static uint32_t s_sig_content;                        // Pruefsumme des angezeigten Zustands (poll)
// externe Ein-/Ausgaenge am Server-PC (Audio-I/O)
static link_in_t s_in[LINK_MAX_IO];
static link_out_t s_out[LINK_MAX_IO];
static int s_nin, s_nout;
static bool s_io_ok;                                  // der Server liefert Ein-/Ausgaenge
static bool s_out_latch[LINK_MAX_IO];                 // Dauersenden auf diesem Ausgang (nur hier gemerkt, nie gespeichert)
static int64_t s_focus_t;                             // seit wann der Kanal hervorgehoben ist
#define MEM_WAIT_US 6000000                           // so lange auf die Teilnehmerliste warten (der C5 meldet nach 3 s)
static int s_bat_mv = -1, s_bat_pct = -1;
static int s_ichg = 0;             // geglaetteter Ladestrom in mA
static int s_chg_last = 0;
static bool s_boot;                  // Start laeuft
static enum { OFF_NO, OFF_COUNT, OFF_ANIM, OFF_DARK, OFF_CHARGE } s_off;   // Ausschalten, siehe off_step()
static int64_t s_boot_t, s_boot_down, s_boot_ok;   // Logo steht seit, Finger liegt seit, verbunden seit
static int s_scroll[SCR_COUNT], s_scroll_max;
static float s_vel;                                   // Nachlauf beim Rollen (Pixel/s)
static bool s_locked, s_dimmed;
static int64_t s_last_input;
static char s_toast[64];
static int64_t s_toast_until;
static int64_t s_clip_until;
static uint32_t s_last_clips;
static int s_ota_last = -1;
static int64_t s_upd_seen = -100000000;   // C5 hat zuletzt ein eigenes Update gemeldet

// Update laeuft: eigenes (Display) oder das des C5. Der C5 startet dafuer neu, die Anzeige bleibt so lange stehen.
static int upd_progress(void)
{
    const int own = ota_progress();
    if (own != -1) return own;
    if (s_c5.upd < 0) return -1;
    if (s_c5.online) s_upd_seen = s_now;
    return s_now - s_upd_seen < 15000000 ? s_c5.upd : -1;
}
static plat_info_t s_info;
// Anmeldung am Display: 4-stellige PIN, danach evtl. Passwort
#define PIN_MIN 4                                     // NR_Com: PIN mindestens 4 Ziffern, beim Anmelden bis 15
#define PIN_MAX 15
#define PIN_PROF_MAX 8                                // im Profil (POST /profile) 4-8 Ziffern
static char s_pin_in[PIN_MAX + 1];                    // bisher getippte Ziffern
static bool s_pin_wait;                               // PIN abgeschickt, Antwort des Servers steht aus
static int64_t s_pin_t;                               // wann abgeschickt
static bool s_pin_bad;                                // die zuletzt getippte PIN wurde abgelehnt
static int64_t s_logout_arm;                          // "Abmelden" einmal getippt: bis dahin nochmal tippen
// Direkt-Knoepfe (Bereich "Buttons")
#define NR_KEYS 4                                     // Tasten am Bodypack (Traegerplatine v1: 4, v2: 8)
#define C_DIRECT    RGB(168, 85, 247)                 // Direktverbindung (lila, wie im Browser)
#define C_DIRECT_BG RGB(44, 22, 66)
static link_direct_t s_dir[LINK_MAX_DIRECT];
static int s_ndir;
static bool s_dir_ok;
static link_direct_t s_de;                            // Knopf, der gerade bearbeitet wird
static int s_ksel_key;                                // Taste, fuer die gerade ausgewaehlt wird
static int64_t s_de_del_arm;
static link_user_t s_users[LINK_MAX_USERS];
static int s_nusers = -1;
static int64_t s_users_t;                             // wann fuer die Seite "Buttons" zuletzt angefordert
static bool s_users_ok;
static uint32_t s_dir_calls[4];                       // gerufen: schon gemeldete Direkt-Kanaele (Pruefsumme des Namens)
static int s_ndir_calls;
static link_key_t s_key[LINK_MAX_KEYS];               // Kanaele auf den Tasten, [0] = Taste 1
static bool s_key_ok;                                 // der C5 kann das
#define NR_COL 10                                     // LED-Farben der Tasten wie im C5 (keymap.h), 0 = automatisch
static const struct { const char *n; color_t c; } KEY_COL[NR_COL] = {
    { "Automatisch", 0 },            { "Weiß", RGB(244, 246, 250) },   { "Rot", RGB(239, 68, 68) },
    { "Orange", RGB(249, 115, 22) }, { "Gelb", RGB(250, 204, 21) },    { "Grün", RGB(34, 197, 94) },
    { "Türkis", RGB(45, 212, 191) }, { "Blau", RGB(59, 130, 246) },    { "Violett", RGB(168, 85, 247) },
    { "Pink", RGB(244, 114, 182) },
};
static int64_t s_key_hold;                            // eben selbst geaendert: so lange keine (aeltere) Liste vom C5 uebernehmen
static int s_free_id, s_free_key;                     // Direkt-Knopf gibt diese Taste ab, der Server hat es noch nicht bestaetigt
static int64_t s_free_until;

static const int DIM_S[] = { 0, 15, 30, 60, 300 };
static const char *const DIM_N[] = { "nie", "15 s", "30 s", "1 min", "5 min" };

static int64_t s_bl_ramp;                             // nach der Startanimation: Licht hochfahren (Startzeit)
static int s_bl_now = -1;

static void set_light(int percent)                    // Hintergrundbeleuchtung nur bei Aenderung setzen
{
    if (percent != s_bl_now) { s_bl_now = percent; plat_backlight(percent); }
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static bool is_tab(screen_t s) { return s <= SCR_SYS; }
// Leiste unten: der Bereich I/O erscheint nur, wenn es Ein-/Ausgaenge gibt
static bool io_avail(void) { return s_io_ok && s_nin + s_nout > 0; }
static int tab_count(void) { return io_avail() ? 5 : 4; }
static screen_t tab_scr(int i)
{
    static const screen_t all[5] = { SCR_HOME, SCR_IO, SCR_AUDIO, SCR_KEYS, SCR_SYS };
    return io_avail() ? all[clampi(i, 0, 4)] : all[i <= 0 ? 0 : clampi(i + 1, 2, 4)];
}
static int tab_of(screen_t s)
{
    for (int i = 0; i < tab_count(); i++) if (tab_scr(i) == s) return i;
    return 0;
}
static bool com_online(void) { return s_c5.online && s_c5.com_state == COM_ST_ONLINE; }
static bool com_login(void)                             // der Bodypack wartet auf PIN oder Passwort
{
    if (!s_c5.online) return false;
    const int st = s_c5.com_state;
    return st == COM_ST_NOPIN || st == COM_ST_PIN || st == COM_ST_PASSWORD || st == COM_ST_INUSE ||
           st == COM_ST_REPLACED || (s_pin_wait && st == COM_ST_SEARCH);
}

static void inval_content(void) { gfx_invalidate(0, CY, DISP_W, DISP_H - CY); }
static void inval_status(void) { gfx_invalidate(0, 0, DISP_W, SB_H); }
static void inval_rect(const rect_t *r) { gfx_invalidate(r->x - 2, r->y - 2, r->w + 4, r->h + 4); }

static void toast(const char *msg)
{
    snprintf(s_toast, sizeof(s_toast), "%.63s", msg);
    s_toast_until = s_now + 2200000;
    gfx_invalidate(0, DISP_H - NAV_H - 80, DISP_W, 80);
    gfx_invalidate(0, DISP_H - 90, DISP_W, 90);
}

// ---- Laden
#define BAT_CAP_MAH 7000            // 2 x 18650 parallel, je 3500 mAh (nur fuer die Restzeit)

static bool charging(void) { return s_c5.online && s_c5.chg == 1; }

// Restzeit rein rechnerisch: fehlende Ladung / Ladestrom, 10 % Zuschlag fuer das langsame Ende. In 5-Minuten-Schritten.
static int charge_min(void)
{
    if (!charging() || s_ichg < 100 || s_bat_pct < 0) return -1;
    const int m = (100 - clampi(s_bat_pct, 0, 99)) * (BAT_CAP_MAH / 100) * 66 / s_ichg;
    return m < 5 ? 5 : (m + 2) / 5 * 5;
}

static void charge_text(char *b, size_t n)
{
    const int m = charge_min();
    if (!s_c5.online || !s_c5.chg) snprintf(b, n, "%s", s_c5.online ? "Akkubetrieb" : "–");
    else if (s_c5.chg == 2) snprintf(b, n, "Akku voll");
    else if (s_c5.chg == 4) snprintf(b, n, "Gesperrt: Temperaturfühler RT1");
    else if (s_c5.chg == 5) snprintf(b, n, "Fehler am Lader");
    else if (s_c5.chg == 3) snprintf(b, n, "Lädt nicht");
    else if (m < 0) snprintf(b, n, "Lädt");
    else if (m < 60) snprintf(b, n, "Lädt · voll in ca. %d min", m);
    else snprintf(b, n, "Lädt · voll in ca. %d h %02d min", m / 60, m % 60);
}

// USB angesteckt: Lichtstrahlen ueber den ganzen Bildschirm, die Bedienung darunter laeuft normal weiter
static bool s_cw_on;
static float s_cw_t;
static int64_t s_cw_last;
static uint32_t s_cw_frames, s_cw_max_us;                // fuer "lcd status"
static int64_t s_cw_t0, s_cw_dur;

static void wake(void);

static void cbeam_watch(void)                            // alle 100 ms: wurde gerade angesteckt?
{
    static int64_t t_bat, t_plug;                        // ohne USB seit / angesteckt seit (0 = nein)
    if (!s_c5.online) { t_bat = 0; return; }
    if (s_c5.chg <= 0) {
        if (!t_bat) t_bat = s_now;
        t_plug = 0;
        return;
    }
    // kurz nach einem Neustart kennt der C5 den Lader noch nicht: vorher muss er 2 s lang "ohne USB" gemeldet haben
    if (t_bat && s_now - t_bat >= 2000000) t_plug = s_now;
    t_bat = 0;
    if (!t_plug || s_bat_mv <= 2500 || s_off || intro_running() || upd_progress() != -1) return;
    const bool ok = s_c5.chg == 1 || s_c5.chg == 2;
    if (!ok && s_now - t_plug < 3000000) return;         // der Lader braucht nach dem Anstecken einen Moment
    t_plug = 0;
    wake();
    cbeam_start(!ok);
    s_cw_on = true;
    s_cw_t = 0;
    s_cw_last = s_cw_t0 = s_now;
    s_cw_frames = s_cw_max_us = 0;
    if (!ok) { char b[64]; charge_text(b, sizeof(b)); toast(b); }
}

static void go(screen_t s)
{
    s_scr = s;
    s_vel = 0;
    s_kf_id = 0;                              // Drehgeber: auf der neuen Seite oben anfangen
    s_kf_edit = false;
    s_kf_key = -1;
    gfx_invalidate_all();
}

#define ROW_GAP  6                                    // Kanaluebersicht: eine Spalte, flache Zeilen, 6 je Bildschirm
#define ROW_FIT  6
#define ROW_H    ((CH - (ROW_FIT + 1) * ROW_GAP) / ROW_FIT)

static void set_focus(int i)                          // Kanal hervorheben (-1 = zurueck zur Uebersicht)
{
    if (i == s_focus) return;
    const int prev = s_focus;
    s_focus = i;
    s_nmem = -1;
    s_focus_t = s_now;
    s_sig_content = 0;                                // die Liste des neuen Kanals in jedem Fall neu zeichnen
    if (prev < 0 && i >= 0) s_home_scroll = s_scroll[SCR_HOME];   // Uebersicht verlassen: Rollstand merken
    s_scroll[SCR_HOME] = 0;
    if (i < 0) {                                      // zurueck zur Uebersicht: alter Rollstand, Kachel sichtbar
        s_scroll[SCR_HOME] = s_home_scroll;
        if (prev >= 0) {
            const int top = prev * (ROW_H + ROW_GAP), vis = CH - ROW_GAP;
            if (top < s_scroll[SCR_HOME]) s_scroll[SCR_HOME] = top;
            else if (top + ROW_H > s_scroll[SCR_HOME] + vis) s_scroll[SCR_HOME] = top + ROW_H - vis;
        }
    }
    s_vel = 0;
    link_select(i);
    gfx_invalidate(0, CY, DISP_W, CH);
}

// ---------------------------------------------------------------- Bedienflaechen (werden beim Zeichnen gesammelt)
enum { H_BTN, H_PRESS, H_REPEAT, H_SLIDER };
typedef struct {
    int id;
    rect_t r;          // empfindlicher Bereich
    rect_t area;       // was bei einer Aenderung neu gezeichnet wird
    uint8_t kind;
    uint8_t pad;       // Schieberegler: Abstand der Bahn vom Rand
    bool scroll;       // liegt in einer Rollliste
} hit_t;

#define MAX_HITS 96
static hit_t s_hits[MAX_HITS];
static int s_nhits;
static hit_t s_nav[MAX_HITS];             // dieselben Flaechen in Zeichenreihenfolge, auch ausserhalb des Rollbereichs
static int s_nnav;
static bool s_collect;
static rect_t s_area;                     // aktuelle Zeile / Kachel
static rect_t s_view;                     // Rollbereich
static bool s_in_list;
static rect_t s_anim[4];                  // Bereiche, die sich von selbst bewegen (Wartekreis)
static int s_nanim;
static rect_t s_meter[4];                 // Pegelanzeigen
static int s_nmeter;

static struct {
    bool down, cancelled, scrolling, engaged, swallowed;
    hit_t h;
    int x0, y0, x, y, scroll0, last_y;
    int64_t t0, t_rep, t_last;
} s_tp;

static void hit_ex(int id, int x, int y, int w, int h, int kind, int pad)
{
    if (!s_collect || s_nhits >= MAX_HITS) return;
    if (s_nnav < MAX_HITS && id != ID_LOCK && id != ID_ANY && kind != H_PRESS)
        s_nav[s_nnav++] = (hit_t){ .id = id, .r = { x, y, w, h }, .area = s_area, .kind = (uint8_t)kind,
                                   .pad = (uint8_t)pad, .scroll = s_in_list };
    if (s_in_list) {                                   // nur der sichtbare Teil ist bedienbar
        if (y < s_view.y) { h -= s_view.y - y; y = s_view.y; }
        if (y + h > s_view.y + s_view.h) h = s_view.y + s_view.h - y;
        if (h <= 0) return;
    }
    s_hits[s_nhits++] = (hit_t){ .id = id, .r = { x, y, w, h }, .area = s_area, .kind = (uint8_t)kind,
                                 .pad = (uint8_t)pad, .scroll = s_in_list };
}

static void hit(int id, int x, int y, int w, int h, int kind) { hit_ex(id, x, y, w, h, kind, 0); }

static const hit_t *hit_find(int x, int y)
{
    for (int i = s_nhits - 1; i >= 0; i--) {
        const rect_t *r = &s_hits[i].r;
        if (x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h) return &s_hits[i];
    }
    return NULL;
}

static bool pressed(int id)
{
    return s_tp.down && !s_tp.cancelled && !s_tp.scrolling && s_tp.h.id == id;
}

static void anim(int x, int y, int w, int h)
{
    if (s_collect && s_nanim < 4) s_anim[s_nanim++] = (rect_t){ x, y, w, h };
}

// ---------------------------------------------------------------- Bodypack-Einstellungen (Werte liegen im C5)
static const char *const N_MODE[]  = { "Aus", "Mithören", "Testton", "Funk" };
static const char *const N_MIC[]   = { "Board links", "Board rechts", "Beide (Test)" };
static const char *const N_BOOST[] = { "0 dB", "+13", "+20", "+29" };
static const char *const N_BAND[]  = { "Auto", "5 GHz", "2,4 GHz" };
static const char *const N_ANT[]   = { "intern", "extern" };
static const char *const N_CODEC[] = { "Opus", "L16 (roh)" };
static const char *const N_LATCH[] = { "halten", "umschalten" };

typedef enum { BI_MODE, BI_MIC, BI_PGA, BI_BOOST, BI_GATE, BI_VOL, BI_RXGAIN, BI_SIDE, BI_LATCH, BI_BAND, BI_ANT,
               BI_CODEC, BI_KBPS, BI_FRAME, BI_JB, BI_COUNT } bp_idx_t;

typedef struct {
    const char *key;            // Name im UART-Protokoll
    const char *label;
    int min, max, step;
    const char *const *names;   // Werte als Text (Index = Wert - min), sonst fmt
    const char *fmt;
} bp_item_t;

static const bp_item_t s_bp[BI_COUNT] = {
    [BI_MODE]   = { "mode",   "Betriebsart",    0, 3, 1, N_MODE, NULL },
    [BI_MIC]    = { "mic",    "Mikrofon",       0, 2, 1, N_MIC, NULL },
    [BI_PGA]    = { "pga",    "Verstärkung",    -17, 30, 1, NULL, "%+d dB" },
    [BI_BOOST]  = { "boost",  "Boost",          0, 3, 1, N_BOOST, NULL },
    [BI_GATE]   = { "gate",   "Rausch-Gate",    -80, 0, 2, NULL, "%d dBFS" },
    [BI_VOL]    = { "vol",    "Lautstärke",     0, 100, 5, NULL, "%d %%" },
    [BI_RXGAIN] = { "rxgain", "Hörverstärkung", 0, 24, 3, NULL, "+%d dB" },
    [BI_SIDE]   = { "side",   "Mithörton",      0, 100, 5, NULL, "%d %%" },
    [BI_LATCH]  = { "latch",  "Talk-Taste",     0, 1, 1, N_LATCH, NULL },
    [BI_BAND]   = { "band",   "WLAN-Band",      0, 2, 1, N_BAND, NULL },
    [BI_ANT]    = { "ant",    "Antenne",        0, 1, 1, N_ANT, NULL },
    [BI_CODEC]  = { "codec",  "Codec",          0, 1, 1, N_CODEC, NULL },
    [BI_KBPS]   = { "kbps",   "Opus-Bitrate",   16, 128, 8, NULL, "%d kbit/s" },
    [BI_FRAME]  = { "frame",  "Paketlänge",     5, 20, 5, NULL, "%d ms" },
    [BI_JB]     = { "jb",     "Jitterbuffer min.", 5, 200, 5, NULL, "%d ms" },
};

static int s_bp_val[BI_COUNT];
static int64_t s_bp_touched[BI_COUNT];   // lokale Aenderung, noch nicht vom C5 bestaetigt

static int bp_state_val(int i, const c5_state_t *c)
{
    switch (i) {
    case BI_MODE: return c->mode;     case BI_MIC: return c->mic;     case BI_PGA: return c->pga;
    case BI_BOOST: return c->boost;   case BI_GATE: return c->gate;   case BI_VOL: return c->vol;
    case BI_RXGAIN: return c->rxgain; case BI_SIDE: return c->side;   case BI_LATCH: return c->latch;
    case BI_BAND: return c->band;     case BI_ANT: return c->ant;     case BI_CODEC: return c->codec;
    case BI_KBPS: return c->kbps;     case BI_FRAME: return c->frame; case BI_JB: return c->jb;
    }
    return 0;
}

static void bp_sync(void)
{
    for (int i = 0; i < BI_COUNT; i++) {
        if (s_now - s_bp_touched[i] > 1500000) s_bp_val[i] = bp_state_val(i, &s_c5);
    }
}

static void bp_format(int i, char *buf, size_t n)
{
    const bp_item_t *it = &s_bp[i];
    const int v = clampi(s_bp_val[i], it->min, it->max);
    if (i == BI_GATE && v >= 0) snprintf(buf, n, "aus");
    else if (it->names) snprintf(buf, n, "%s", it->names[v - it->min]);
    else snprintf(buf, n, it->fmt, v);
}

static void bp_set(int i, int v)
{
    const bp_item_t *it = &s_bp[i];
    v = clampi(v, it->min, it->max);
    if (v == s_bp_val[i]) return;
    s_bp_val[i] = v;
    s_bp_touched[i] = s_now;
    link_set(it->key, v);
}

static void bp_change(int i, int steps)
{
    const bp_item_t *it = &s_bp[i];
    int v = s_bp_val[i];
    if (i == BI_GATE) {
        if (v >= 0) v = steps < 0 ? -20 : 0;           // aus -> -20 dBFS
        else {
            v += steps * it->step;
            if (v > -20) v = 0;                         // ueber -20 -> aus
        }
    } else if (i == BI_FRAME) {
        static const int fr[3] = { 5, 10, 20 };
        int k = v <= 5 ? 0 : v <= 10 ? 1 : 2;
        k += steps > 0 ? 1 : -1;
        v = fr[clampi(k, 0, 2)];
    } else if (it->names && (steps > 0 ? v >= it->max : v <= it->min)) {
        v = steps > 0 ? it->min : it->max;              // Auswahllisten laufen im Kreis
    } else {
        v += steps * it->step;
    }
    bp_set(i, v);
}

// ---------------------------------------------------------------- Intercom-Server (lokale Kopie der Einstellungen)
static struct {
    int  on, port;
    char host[48], pin[16];
    int64_t touched;
} s_cs;

static bool host_is_auto(const char *h) { return !h[0] || !strcmp(h, "auto"); }

static void cs_sync(void)
{
    if (s_now - s_cs.touched < 2500000) return;
    s_cs.on = s_c5.com_on;
    s_cs.port = s_c5.com_port > 0 ? s_c5.com_port : 3002;
    snprintf(s_cs.host, sizeof(s_cs.host), "%s", s_c5.com_host[0] ? s_c5.com_host : "auto");
    snprintf(s_cs.pin, sizeof(s_cs.pin), "%s", s_c5.com_pin);
}

static void cs_apply(void)
{
    s_cs.touched = s_now;
    link_com(s_cs.on, s_cs.port, s_cs.host, s_cs.pin);
}

static const char *com_state_text(int st)
{
    switch (st) {
    case COM_ST_OFF:    return "ausgeschaltet";
    case COM_ST_NOWIFI: return "wartet auf WLAN";
    case COM_ST_SEARCH: return "sucht Server";
    case COM_ST_PIN:    return "PIN abgelehnt";
    case COM_ST_ONLINE: return "verbunden";
    case COM_ST_NOPIN:  return "nicht angemeldet";
    case COM_ST_PASSWORD: return "Passwort nötig";
    case COM_ST_INUSE:  return "PIN auf anderem Bodypack";
    case COM_ST_REPLACED: return "abgelöst";
    case COM_ST_PAIR:   return "wird angelernt";
    default:            return "Fehler";
    }
}

// ---------------------------------------------------------------- Symbole
static void icon_wifi(float cx, float cy, float s, int bars, color_t on, color_t off)
{
    gfx_arc(cx, cy, 22 * s, 3.4f * s, 225, 315, bars >= 3 ? on : off);
    gfx_arc(cx, cy, 14.5f * s, 3.4f * s, 225, 315, bars >= 2 ? on : off);
    gfx_arc(cx, cy, 7 * s, 3.4f * s, 225, 315, bars >= 1 ? on : off);
    gfx_line(cx, cy - 0.5f * s, cx, cy - 0.5f * s, 4.6f * s, bars >= 1 ? on : off);
}

static void icon_mic(int cx, int cy, color_t c)
{
    gfx_line(cx, cy - 9, cx, cy - 1, 10, c);
    gfx_arc(cx, cy - 1, 10.5f, 2.6f, 0, 180, c);
    gfx_line(cx, cy + 10, cx, cy + 15, 2.6f, c);
    gfx_line(cx - 6, cy + 15, cx + 6, cy + 15, 2.6f, c);
}

static void icon_headphone(int cx, int cy, color_t c)
{
    gfx_arc(cx, cy + 2, 10.5f, 2.8f, 180, 360, c);
    gfx_rrect(cx - 14, cy + 1, 7, 12, 3, c);
    gfx_rrect(cx + 7, cy + 1, 7, 12, 3, c);
}

// kleine Fassungen fuer die Teilnehmerliste; off = durchgestrichen (stumm)
static void icon_mic_small(int cx, int cy, color_t c, bool off)
{
    gfx_line(cx, cy - 7, cx, cy - 1, 7, c);
    gfx_arc(cx, cy - 1, 7.5f, 2.0f, 0, 180, c);
    gfx_line(cx, cy + 7, cx, cy + 10, 2.0f, c);
    gfx_line(cx - 4, cy + 10, cx + 4, cy + 10, 2.0f, c);
    if (off) gfx_line(cx - 9, cy - 9, cx + 9, cy + 10, 2.6f, C_TALK);
}

static void icon_headphone_small(int cx, int cy, color_t c, bool off)
{
    gfx_arc(cx, cy + 1, 8, 2.2f, 180, 360, c);
    gfx_rrect(cx - 11, cy, 6, 9, 2, c);
    gfx_rrect(cx + 5, cy, 6, 9, 2, c);
    if (off) gfx_line(cx - 10, cy - 9, cx + 10, cy + 10, 2.6f, C_TALK);
}

static void icon_latch(float cx, float cy, float a, float t, color_t c)   // ∞: Dauersenden (Lemniskate)
{
    float px = 0, py = 0;
    for (int k = 0; k <= 32; k++) {
        const float u = (float)k * 6.2831853f / 32.0f, sn = sinf(u), cs = cosf(u), q = 1.0f + sn * sn;
        const float x = cx + a * cs / q, y = cy + a * sn * cs / q;
        if (k) gfx_line(px, py, x, y, t, c);
        px = x; py = y;
    }
}

// Sprechtasten eines Kanals bzw. Ausgangs: links TALK (halten), rechts DAUER (∞)
static void talk_pair(int x, int y, int w, int h, bool talk, bool latch, bool enabled, bool p_talk, bool p_latch,
                      bool big, color_t bg)
{
    const int dw = big ? 132 : 76, gap = 8, tw_btn = w - dw - gap;
    const color_t tf = talk || enabled ? C_TEXT : C_FAINT;
    gfx_rrect(x, y, tw_btn, h, 16, talk ? C_TALK : p_talk ? C_SURF3 : C_SURF2);
    const font_t *f = big ? &font_l : &font_m;
    const int tw = gfx_text_width(f, "TALK"), mic = big ? 36 : 30, tx = x + (tw_btn - tw - mic) / 2;
    icon_mic(tx + 10, y + h / 2 - 3, tf);
    gfx_text(f, tx + mic, y + (h - f->line_h) / 2, "TALK", tf);
    const int dx = x + w - dw;
    if (latch) gfx_rrect(dx, y, dw, h, 16, C_TEXT);
    else gfx_rrect_frame(dx, y, dw, h, 16, 2, enabled ? C_FAINT : C_LINE, p_latch ? C_SURF3 : bg);
    const color_t lc = latch ? C_BLACK : enabled ? C_TEXT : C_FAINT;
    if (big) {                                         // breit: Zeichen und Wort nebeneinander
        const int ww = gfx_text_width(&font_s, "DAUER"), lx = dx + (dw - ww - 30) / 2;
        icon_latch((float)lx + 11, (float)(y + h / 2), 11, 2.6f, lc);
        gfx_text(&font_s, lx + 30, y + (h - font_s.line_h) / 2, "DAUER", lc);
    } else {                                           // schmal: Zeichen ueber dem Wort
        icon_latch((float)(dx + dw / 2), (float)(y + h / 2 - 10), 13, 3.0f, lc);
        gfx_text_box(&font_xs, dx, y + h / 2 + 4, dw, ALIGN_CENTER, "DAUER", lc);
    }
}

static void speak_dot(int cx, int cy)                 // gruener Sprechpunkt
{
    gfx_arc(cx, cy, 10, 2, 0, 360, C_LISTEN);
    gfx_circle(cx, cy, 6, C_LISTEN);
}

static void icon_lock(int cx, int cy, color_t c, bool locked)
{
    if (locked) gfx_arc(cx, cy - 4, 6.5f, 2.8f, 180, 360, c);
    else gfx_arc(cx, cy - 7, 6.5f, 2.8f, 180, 345, c);
    if (!locked) gfx_line(cx - 6.5f, cy - 7, cx - 6.5f, cy - 3, 2.8f, c);
    gfx_rrect(cx - 10, cy - 3, 20, 16, 4, c);
}

static void icon_buttons(int cx, int cy, color_t c)       // vier runde Tasten
{
    for (int i = 0; i < 4; i++) {
        gfx_arc(cx - 8 + (i & 1) * 16, cy - 8 + (i >> 1) * 16, 6, 2.4f, 0, 360, c);
        if (i == 0) gfx_circle(cx - 8, cy - 8, 3, c);
    }
}

static void icon_grid(int cx, int cy, color_t c)
{
    for (int i = 0; i < 4; i++) gfx_rrect(cx - 13 + (i & 1) * 15, cy - 13 + (i >> 1) * 15, 11, 11, 3, c);
}

static void icon_io(int cx, int cy, color_t c)             // zwei Pfeile: hinein und hinaus
{
    gfx_line(cx - 12, cy - 6, cx + 10, cy - 6, 2.8f, c);
    gfx_line(cx + 5, cy - 11, cx + 11, cy - 6, 2.8f, c);
    gfx_line(cx + 5, cy - 1, cx + 11, cy - 6, 2.8f, c);
    gfx_line(cx - 10, cy + 6, cx + 12, cy + 6, 2.8f, c);
    gfx_line(cx - 5, cy + 1, cx - 11, cy + 6, 2.8f, c);
    gfx_line(cx - 5, cy + 11, cx - 11, cy + 6, 2.8f, c);
}

static void icon_sliders(int cx, int cy, color_t c, color_t bg)
{
    static const int8_t k[3] = { -5, 6, -1 };
    for (int i = 0; i < 3; i++) {
        const int x = cx - 10 + i * 10;
        gfx_line(x, cy - 12, x, cy + 12, 2.6f, c);
        gfx_circle(x, cy + k[i], 5, c);
        gfx_circle(x, cy + k[i], 2, bg);
    }
}

static void icon_gear(int cx, int cy, color_t c)
{
    for (int i = 0; i < 8; i++) {
        const float a = (float)i * 0.785398f, dx = cosf(a), dy = sinf(a);
        gfx_line(cx + dx * 9, cy + dy * 9, cx + dx * 12.5f, cy + dy * 12.5f, 5, c);
    }
    gfx_arc(cx, cy, 7.5f, 4.5f, 0, 360, c);
}

static void icon_chevron(int cx, int cy, color_t c, int dir)      // dir +1 = nach rechts, -1 = nach links
{
    gfx_line(cx - 4 * dir, cy - 8, cx + 4 * dir, cy, 2.8f, c);
    gfx_line(cx + 4 * dir, cy, cx - 4 * dir, cy + 8, 2.8f, c);
}

static void icon_check(int cx, int cy, color_t c)
{
    gfx_line(cx - 8, cy, cx - 2, cy + 6, 3, c);
    gfx_line(cx - 2, cy + 6, cx + 9, cy - 6, 3, c);
}

static void icon_cross(int cx, int cy, int r, float t, color_t c)
{
    gfx_line(cx - r, cy - r, cx + r, cy + r, t, c);
    gfx_line(cx - r, cy + r, cx + r, cy - r, t, c);
}

static void spinner(int cx, int cy, float r, color_t c)
{
    const float a = (float)((s_now / 4000) % 360);
    gfx_arc(cx, cy, r, 4, 0, 360, C_SURF3);
    gfx_arc(cx, cy, r, 4, a, a + 100, c);
    anim(cx - (int)r - 4, cy - (int)r - 4, 2 * (int)r + 8, 2 * (int)r + 8);
}

static int rssi_bars(bool wifi, int rssi)
{
    return !wifi ? 0 : rssi > -62 ? 3 : rssi > -74 ? 2 : 1;
}

// ---------------------------------------------------------------- Bausteine
static void slider_draw(int x, int y, int w, float frac, color_t col, bool active)
{
    frac = frac < 0 ? 0 : frac > 1 ? 1 : frac;
    const int kx = x + (int)(frac * (float)w + 0.5f);
    gfx_rrect(x - 5, y - 5, w + 10, 10, 5, C_SURF3);
    gfx_rrect(x - 5, y - 5, kx - x + 10, 10, 5, col);
    gfx_circle(kx, y, active ? 17 : 14, C_BG);
    gfx_circle(kx, y, active ? 15 : 12, C_TEXT);
}

static void button(int id, int x, int y, int w, int h, const char *label, const font_t *f, color_t bg, color_t fg)
{
    const bool p = pressed(id);
    gfx_rrect(x, y, w, h, h / 2 < 18 ? h / 2 : 18, p ? C_SURF3 : bg);
    gfx_text_box(f, x, y + (h - f->line_h) / 2, w, ALIGN_CENTER, label, fg);
    hit(id, x, y, w, h, H_BTN);
}

static void meter(int x, int y, int w, int h, float db, float peak_db, int gate_db, bool live)
{
    const float lo = -72.0f;
    gfx_rrect(x, y, w, h, h / 2, C_BG);
    int lw = (int)((db - lo) / -lo * (float)w);
    lw = clampi(lw, 0, w);
    if (live && lw > 0) {
        const int a = (int)((-18.0f - lo) / -lo * (float)w), b = (int)((-6.0f - lo) / -lo * (float)w);
        gfx_clip(x, y, lw, h);                              // drei Farbzonen, nur bis zum Pegel sichtbar
        gfx_rrect(x, y, w, h, h / 2, C_TALK);
        gfx_fill_rect(x + h / 2, y, b - h / 2, h, C_WARN);
        gfx_fill_rect(x + h / 2, y, a - h / 2, h, C_LISTEN);
        gfx_rrect(x, y, h, h, h / 2, C_LISTEN);
        if (s_in_list) gfx_clip(s_view.x, s_view.y, s_view.w, s_view.h); else gfx_clip_none();
    }
    if (live && peak_db > lo) {
        const int px = clampi(x + (int)((peak_db - lo) / -lo * (float)w), x + 2, x + w - 4);
        gfx_fill_rect(px, y, 3, h, peak_db > -3 ? C_TALK : C_TEXT);
    }
    if (live && gate_db < 0 && gate_db > lo) {
        const int gx = x + (int)(((float)gate_db - lo) / -lo * (float)w);
        gfx_fill_rect(gx - 1, y - 5, 3, h + 10, C_ACCENT);
    }
    if (s_collect && s_nmeter < 4) {
        rect_t r = { x - 2, y - 6, w + 4, h + 12 };
        if (!s_in_list || (r.y + r.h > s_view.y && r.y < s_view.y + s_view.h)) s_meter[s_nmeter++] = r;
    }
}

// ---------------------------------------------------------------- Rollliste mit Zeilen
static int s_ly;
static bool s_grp, s_grp_first;

static void list_begin(int y, int h)
{
    s_view = (rect_t){ 0, y, DISP_W, h };
    s_in_list = true;
    gfx_clip(0, y, DISP_W, h);
    s_ly = y + 6 - s_scroll[s_scr];
    s_grp = false;
}

static void list_end(void)
{
    const int content = s_ly + s_scroll[s_scr] - s_view.y + 10;
    s_scroll_max = content > s_view.h ? content - s_view.h : 0;
    if (s_scroll_max > 0) {                              // schmaler Rollbalken rechts
        const int bh = s_view.h * s_view.h / content;
        const int by = s_view.y + (s_view.h - bh) * clampi(s_scroll[s_scr], 0, s_scroll_max) / s_scroll_max;
        gfx_rrect(DISP_W - 6, by, 4, bh, 2, C_SURF3);
    }
    s_in_list = false;
    gfx_clip_none();
    s_area = (rect_t){ 0, 0, 0, 0 };
}

static void sec(const char *title)
{
    s_ly += 8;
    gfx_text(&font_xs, RX + 10, s_ly, title, C_DIM);
    s_ly += 30;
}

static void grp_begin(void)
{
    gfx_rrect_tb(RX, s_ly, RW, 12, 16, C_SURF, true, false);
    s_ly += 12;
    s_grp = s_grp_first = true;
}

static void grp_end(void)
{
    gfx_rrect_tb(RX, s_ly, RW, 12, 16, C_SURF, false, true);
    s_ly += 12 + 10;
    s_grp = false;
}

static void row_base(int h, bool hi)                     // Hintergrund der Zeile, setzt s_area
{
    s_area = (rect_t){ RX, s_ly, RW, h };
    if (s_grp) {
        gfx_fill_rect(RX, s_ly, RW, h, hi ? C_SURF2 : C_SURF);
        if (!s_grp_first) gfx_fill_rect(RX + 18, s_ly, RW - 36, 1, C_LINE);
        s_grp_first = false;
    } else {
        gfx_rrect(RX, s_ly, RW, h, 16, hi ? C_SURF2 : C_SURF);
    }
}

static void row_next(int h) { s_ly += h + (s_grp ? 0 : 10); }

static void row_slider(int id, const char *label, const char *val, float frac, color_t col)
{
    const int h = 112;
    row_base(h, false);
    if (gfx_visible(RX, s_ly, RW, h)) {
        gfx_text(&font_s, RX + 18, s_ly + 14, label, C_DIM);
        gfx_text_box(&font_m, RX + RW - 18 - 180, s_ly + 10, 180, ALIGN_RIGHT, val, C_TEXT);
        slider_draw(RX + 30, s_ly + 76, RW - 60, frac, col, pressed(id));
    }
    hit_ex(id, RX, s_ly + 46, RW, 62, H_SLIDER, 30);
    row_next(h);
}

static void row_step(int id_dec, int id_inc, const char *label, const char *val)
{
    const int h = 80, bx2 = RX + RW - 12 - 62, bx1 = bx2 - 122 - 62;
    row_base(h, false);
    if (gfx_visible(RX, s_ly, RW, h)) {
        gfx_text_fit(&font_s, RX + 18, s_ly + (h - font_s.line_h) / 2, bx1 - RX - 26, ALIGN_LEFT, label, C_TEXT);
        gfx_rrect(bx1, s_ly + 10, 62, 60, 16, pressed(id_dec) ? C_SURF3 : C_SURF2);
        gfx_line(bx1 + 21, s_ly + 40, bx1 + 41, s_ly + 40, 3, C_TEXT);
        gfx_rrect(bx2, s_ly + 10, 62, 60, 16, pressed(id_inc) ? C_SURF3 : C_SURF2);
        gfx_line(bx2 + 21, s_ly + 40, bx2 + 41, s_ly + 40, 3, C_TEXT);
        gfx_line(bx2 + 31, s_ly + 30, bx2 + 31, s_ly + 50, 3, C_TEXT);
        gfx_text_box(&font_s, bx1 + 62, s_ly + (h - font_s.line_h) / 2, 122, ALIGN_CENTER, val, C_ACCENT);
    }
    hit(id_dec, bx1 - 8, s_ly, 78, h, H_REPEAT);
    hit(id_inc, bx2 - 8, s_ly, 82, h, H_REPEAT);
    row_next(h);
}

static void row_seg(int id0, const char *label, const char *const *names, int n, int cur)
{
    const int h = 124, gap = 6, w = (RW - 28 - (n - 1) * gap) / n;
    row_base(h, false);
    const bool vis = gfx_visible(RX, s_ly, RW, h);
    if (vis) gfx_text(&font_s, RX + 18, s_ly + 14, label, C_DIM);
    for (int k = 0; k < n; k++) {
        const int x = RX + 14 + k * (w + gap), y = s_ly + 52;
        const bool sel = k == cur;
        if (vis) {
            gfx_rrect(x, y, w, 58, 16, sel ? C_ACCENT : pressed(id0 + k) ? C_SURF3 : C_SURF2);
            gfx_text_box(&font_s, x, y + (58 - font_s.line_h) / 2, w, ALIGN_CENTER, names[k], sel ? C_BLACK : C_TEXT);
        }
        hit(id0 + k, x - gap / 2, y - 6, w + gap, 70, H_BTN);
    }
    row_next(h);
}

static void row_value(int id, const char *label, const char *val, color_t vc, bool chevron)   // ganze Zeile tippbar
{
    const int h = 76;
    row_base(h, id != ID_NONE && pressed(id));
    if (gfx_visible(RX, s_ly, RW, h)) {
        const int lw = gfx_text_width(&font_s, label), right = RX + RW - (chevron ? 44 : 18);
        gfx_text(&font_s, RX + 18, s_ly + (h - font_s.line_h) / 2, label, C_TEXT);
        gfx_text_fit(&font_s, RX + 30 + lw, s_ly + (h - font_s.line_h) / 2, right - (RX + 30 + lw), ALIGN_RIGHT, val, vc);
        if (chevron) icon_chevron(RX + RW - 26, s_ly + h / 2, C_FAINT, 1);
    }
    if (id != ID_NONE) hit(id, RX, s_ly, RW, h, H_BTN);
    row_next(h);
}

static void row_info(const char *label, const char *val, color_t vc)
{
    const int h = 60;
    row_base(h, false);
    if (gfx_visible(RX, s_ly, RW, h)) {
        const int lw = gfx_text_width(&font_s, label);
        gfx_text(&font_s, RX + 18, s_ly + (h - font_s.line_h) / 2, label, C_DIM);
        gfx_text_fit(&font_s, RX + 30 + lw, s_ly + (h - font_s.line_h) / 2, RW - 48 - lw, ALIGN_RIGHT, val, vc);
    }
    row_next(h);
}

static void row_toggle(int id, const char *label, bool on)
{
    const int h = 76, x = RX + RW - 18 - 74, y = s_ly + 17;
    row_base(h, pressed(id));
    if (gfx_visible(RX, s_ly, RW, h)) {
        gfx_text(&font_s, RX + 18, s_ly + (h - font_s.line_h) / 2, label, C_TEXT);
        gfx_rrect(x, y, 74, 42, 21, on ? C_LISTEN : C_SURF3);
        gfx_circle(on ? x + 74 - 21 : x + 21, y + 21, 16, C_TEXT);
    }
    hit(id, RX, s_ly, RW, h, H_BTN);
    row_next(h);
}

static void row_meter(const char *label, float db, float peak_db, int gate_db, bool clip, bool live)
{
    const int h = 84;
    row_base(h, false);
    if (gfx_visible(RX, s_ly, RW, h)) {
        char b[24];
        gfx_text(&font_s, RX + 18, s_ly + 12, label, C_DIM);
        if (clip) {
            gfx_rrect(RX + RW - 18 - 76, s_ly + 9, 76, 32, 10, C_TALK);
            gfx_text_box(&font_xs, RX + RW - 18 - 76, s_ly + 14, 76, ALIGN_CENTER, "CLIP", C_TEXT);
        } else {
            if (live && db > -100) snprintf(b, sizeof(b), "%.0f dBFS", (double)db); else snprintf(b, sizeof(b), "–");
            gfx_text_box(&font_s, RX + RW - 18 - 160, s_ly + 12, 160, ALIGN_RIGHT, b, C_TEXT);
        }
    }
    meter(RX + 20, s_ly + 54, RW - 40, 14, db, peak_db, gate_db, live);
    row_next(h);
}

static void row_button(int id, const char *label, color_t bg, color_t fg)
{
    const int h = 68;
    s_area = (rect_t){ RX, s_ly, RW, h };
    button(id, RX, s_ly, RW, h, label, &font_m, bg, fg);
    s_ly += h + 10;
}

static void row_bp_slider(int i, color_t col)
{
    char v[24];
    bp_format(i, v, sizeof(v));
    row_slider(ID_BP_SL + i, s_bp[i].label, v, (float)(s_bp_val[i] - s_bp[i].min) / (float)(s_bp[i].max - s_bp[i].min), col);
}

static void row_bp_step(int i)
{
    char v[24];
    bp_format(i, v, sizeof(v));
    row_step(ID_BP_DEC + i, ID_BP_INC + i, s_bp[i].label, v);
}

static void row_bp_cycle(int i)
{
    char v[24];
    bp_format(i, v, sizeof(v));
    row_value(ID_BP_CYC + i, s_bp[i].label, v, C_ACCENT, false);
}

static void row_bp_seg(int i)
{
    row_seg(ID_BP_SEG + 4 * i, s_bp[i].label, s_bp[i].names, s_bp[i].max - s_bp[i].min + 1, s_bp_val[i] - s_bp[i].min);
}

// ---------------------------------------------------------------- Statusleiste und Leiste unten
static void draw_status(void)
{
    if (!gfx_visible(0, 0, DISP_W, SB_H)) { s_area = (rect_t){ 0, 0, DISP_W, SB_H }; goto hits; }
    s_area = (rect_t){ 0, 0, DISP_W, SB_H };
    gfx_fill_rect(0, 0, DISP_W, SB_H, C_BG);
    char b[40];
    // WLAN
    const bool wifi = s_c5.online && s_c5.wifi;
    icon_wifi(30, 37, 1.0f, rssi_bars(wifi, s_c5.rssi), C_TEXT, C_FAINT);
    if (!wifi) gfx_line(16, 14, 44, 40, 2.6f, s_c5.online ? C_DIM : C_WARN);
    // daneben: wer hier angemeldet ist (tippen: Profil)
    if (pressed(ID_ME)) gfx_rrect(4, 5, 196, 42, 14, C_SURF2);
    if (!s_c5.online) gfx_text(&font_xs, 58, 15, "Bodypack?", C_WARN);
    else if (s_c5.com_user[0] && !com_login()) {
        gfx_text_fit(&font_xs, 58, 15, 140, ALIGN_LEFT, s_c5.com_user, com_online() ? C_TEXT : C_DIM);
    } else if (com_login()) gfx_text(&font_xs, 58, 15, "Anmelden", C_ACCENT);
    else gfx_text_fit(&font_xs, 58, 15, 140, ALIGN_LEFT, wifi ? "nicht angemeldet" : "kein WLAN", C_DIM);
    // Intercom
    color_t cc = C_FAINT;
    const char *ct = "aus";
    if (s_c5.online) {
        switch (s_c5.com_state) {
        case COM_ST_ONLINE: cc = C_LISTEN; ct = "online"; break;
        case COM_ST_SEARCH: cc = C_WARN; ct = "suche"; break;
        case COM_ST_NOWIFI: cc = C_WARN; ct = "wartet"; break;
        case COM_ST_PIN:    cc = C_TALK; ct = "PIN"; break;
        case COM_ST_NOPIN:  cc = C_WARN; ct = "PIN"; break;
        case COM_ST_PASSWORD: cc = C_WARN; ct = "Passw."; break;
        case COM_ST_INUSE:  cc = C_WARN; ct = "belegt"; break;
        case COM_ST_REPLACED: cc = C_WARN; ct = "abgelöst"; break;
        case COM_ST_PAIR:   cc = C_WARN; ct = "anlernen"; break;
        case COM_ST_OFF:    break;
        default:            cc = C_TALK; ct = "Fehler"; break;
        }
    }
    gfx_circle(214, 26, 6, cc);
    gfx_text(&font_xs, 228, 15, ct, cc == C_FAINT ? C_DIM : C_TEXT);
    // Sperre
    if (s_locked) gfx_rrect(310, 7, 52, 38, 12, C_WARN);
    else if (pressed(ID_LOCK)) gfx_rrect(310, 7, 52, 38, 12, C_SURF2);
    icon_lock(336, 25, s_locked ? C_BLACK : C_DIM, s_locked);
    // Akku
    if (s_bat_mv > 2500) {
        const int p = clampi(s_bat_pct, 0, 100);
        const color_t bc = p > 30 ? C_TEXT : p > 15 ? C_WARN : C_TALK;
        gfx_rrect_frame(378, 16, 36, 20, 6, 2, C_DIM, C_BG);
        gfx_rrect(414, 22, 4, 8, 2, C_DIM);
        const bool full = s_c5.online && s_c5.chg == 2, stop = s_c5.online && s_c5.chg >= 4;
        gfx_rrect(381, 19, 4 + 26 * p / 100, 14, 3, charging() || full ? C_LISTEN : bc);
        if (charging() || stop) {                         // Blitz, bei gesperrtem Laden ein Ausrufezeichen
            for (int k = 0; k < 2; k++) {                 // erst dunkler Rand, dann das Zeichen
                const color_t cc = k ? stop ? C_WARN : C_TEXT : C_BLACK;
                const float t = k ? 2.6f : 6.5f;
                if (stop) {
                    gfx_line(396, 18, 396, 27, t, cc);
                    gfx_line(396, 33, 396, 33.5f, t, cc);
                } else {
                    gfx_line(399, 17, 392, 26, t, cc);
                    gfx_line(392, 26, 400, 26, t, cc);
                    gfx_line(400, 26, 393, 35, t, cc);
                }
            }
        }
        snprintf(b, sizeof(b), "%d", p);
        gfx_text_box(&font_xs, 422, 15, 46, ALIGN_LEFT, b, C_TEXT);
    } else if (!s_info.expander) {                       // Testaufbau ohne Akku am Display-Board
        gfx_text_box(&font_xs, 378, 15, 90, ALIGN_RIGHT, "USB", C_DIM);
    }
    if (s_locked) gfx_fill_rect(0, SB_H - 2, DISP_W, 2, C_WARN);
hits:
    hit(ID_ME, 0, 0, 204, SB_H + 6, H_BTN);
    hit(ID_LOCK, 290, 0, 84, SB_H + 6, H_BTN);
    if (s_bat_mv > 2500) hit(ID_BAT, 374, 0, DISP_W - 374, SB_H + 6, H_BTN);
}

static void draw_nav(void)
{
    const int y = DISP_H - NAV_H, n = tab_count(), w = DISP_W / n;
    s_area = (rect_t){ 0, y, DISP_W, NAV_H };
    const bool vis = gfx_visible(0, y, DISP_W, NAV_H);
    if (vis) {
        gfx_fill_rect(0, y, DISP_W, NAV_H, C_SURF);
        gfx_fill_rect(0, y, DISP_W, 1, C_LINE);
    }
    for (int i = 0; i < n; i++) {
        const screen_t sc = tab_scr(i);
        const int x = i * w, cx = x + w / 2, cy = y + 30;
        const bool act = s_scr == sc;
        const color_t c = act ? C_ACCENT : C_DIM, bg = act ? C_SURF2 : C_SURF;
        if (vis) {
            const char *name = "System";
            if (act || pressed(ID_TAB + i)) gfx_rrect(cx - 36, cy - 21, 72, 42, 21, C_SURF2);
            switch (sc) {
            case SCR_HOME:  icon_grid(cx, cy, c); name = "Kanäle"; break;
            case SCR_IO:    icon_io(cx, cy, c); name = "I/O"; break;
            case SCR_AUDIO: icon_sliders(cx, cy, c, bg); name = "Audio"; break;
            case SCR_KEYS:  icon_buttons(cx, cy, c); name = "Buttons"; break;
            default:        icon_gear(cx, cy, c); break;
            }
            gfx_text_box(&font_xs, x, y + 54, w, ALIGN_CENTER, name, act ? C_TEXT : C_DIM);
        }
        hit(ID_TAB + i, x, y, w, NAV_H, H_BTN);
    }
}

static void draw_bar(const char *title)                    // Titelzeile einer Unterseite mit "zurueck"
{
    s_area = (rect_t){ 0, CY, DISP_W, BAR_H };
    if (gfx_visible(0, CY, DISP_W, BAR_H)) {
        if (pressed(ID_BACK)) gfx_rrect(8, CY + 8, 56, 48, 16, C_SURF2);
        icon_chevron(34, CY + BAR_H / 2, C_TEXT, -1);
        gfx_text_fit(&font_m, 72, CY + (BAR_H - font_m.line_h) / 2, DISP_W - 90, ALIGN_LEFT, title, C_TEXT);
    }
    hit(ID_BACK, 0, CY, 140, BAR_H, H_BTN);
}

static void draw_toast(void)
{
    if (!s_toast[0]) return;
    const int w = clampi(gfx_text_width(&font_s, s_toast) + 48, 160, DISP_W - 24);
    const int y = is_tab(s_scr) ? DISP_H - NAV_H - 68 : DISP_H - 76;
    gfx_rrect(DISP_W / 2 - w / 2 - 2, y - 2, w + 4, 60, 30, C_BG);
    gfx_rrect(DISP_W / 2 - w / 2, y, w, 56, 28, C_TEXT);
    gfx_text_fit(&font_s, DISP_W / 2 - w / 2 + 20, y + (56 - font_s.line_h) / 2, w - 40, ALIGN_CENTER, s_toast, C_BLACK);
}

// ---------------------------------------------------------------- Kanäle
// Eine flache Zeile je Kanal:
// | Oeffnen (Teilnehmer) | Name, Sprecher, Lautstaerke und Teilnehmerzahl | Hoeren | TALK | DAUER |
#define ROW_OW   84                                   // Breite der Taste OEFFNEN (laengstes Wort)
#define ROW_BW   72                                   // Breite der Tasten Hoeren, TALK, DAUER
#define ROW_BG    6                                   // Abstand zwischen den Tasten

static void icon_people(int cx, int cy, color_t c)    // zwei Koepfe: Kanal oeffnen (Teilnehmer)
{
    gfx_circle(cx + 7, cy - 6, 4, c);
    gfx_arc(cx + 7, cy + 8, 7, 2.4f, 200, 340, c);
    gfx_circle(cx - 4, cy - 5, 5, c);
    gfx_arc(cx - 4, cy + 9, 9, 2.8f, 180, 360, c);
}

static void row_btn_label(int x, int y, int w, int h, const char *t, color_t c)   // Wort unten in einer Zeilentaste
{
    gfx_text_box(&font_xs, x, y + h / 2 + 5, w, ALIGN_CENTER, t, c);
}

static void icon_vol_small(int x, int cy, color_t c)  // Lautsprecher, 17 breit ab x
{
    gfx_fill_rect(x, cy - 3, 4, 7, c);
    for (int k = 0; k < 6; k++) gfx_fill_rect(x + 4 + k, cy - 3 - k, 1, 7 + 2 * k, c);
    gfx_arc(x + 9, cy, 6.5f, 2.2f, 310, 410, c);
}

static void icon_people_small(int x, int cy, color_t c)   // zwei Koepfe, 20 breit ab x
{
    gfx_circle(x + 14, cy - 4, 3, c);
    gfx_arc(x + 14, cy + 6, 5, 2.0f, 200, 350, c);
    gfx_circle(x + 6, cy - 4, 4, c);
    gfx_arc(x + 6, cy + 7, 6, 2.4f, 180, 360, c);
}

static bool ch_can_talk(int i);

// Laufende Direktverbindung (lila): kein Hoeren/Regler/Oeffnen, nur sprechen bzw. antworten
static void direct_row(int i, int x, int y, int w, int h)
{
    const link_channel_t *c = &s_ch[i];
    const bool talk = c->talk, latch = talk && s_ch_latch[i], can = ch_can_talk(i);
    const int ox = x + 6, mx = ox + ROW_OW + 8;
    const int dx = x + w - 6 - ROW_BW, tx = dx - ROW_BG - ROW_BW;
    const int mw = tx - 8 - mx, by = y + 6, bh = h - 12, cy = y + h / 2;
    s_area = (rect_t){ x, y, w, h };
    if (gfx_visible(x, y, w, h)) {
        const color_t bg = talk ? C_TALK_BG : C_DIRECT_BG;
        gfx_rrect_frame(x, y, w, h, 18, 2, talk ? C_TALK : C_DIRECT, bg);
        gfx_rrect(ox, by, ROW_OW, bh, 14, C_DIRECT);
        icon_people(ox + ROW_OW / 2, cy - 9, C_TEXT);
        row_btn_label(ox, y, ROW_OW, h, "DIREKT", C_TEXT);
        int rw = 0;
        if (c->speaker[0] || c->talkers > 0) { gfx_circle(mx + mw - 8, y + 23, 6, C_LISTEN); rw = 22; }
        const font_t *nf = gfx_text_width(&font_m, c->name) <= mw - rw ? &font_m : &font_s;
        gfx_text_fit(nf, mx, y + 6 + (font_m.line_h - nf->line_h) / 2, mw - rw, ALIGN_LEFT, c->name, C_TEXT);
        char sub[64];
        if (c->direct == 2) snprintf(sub, sizeof(sub), "%s", c->reply ? "TALK = antworten" : "nur zuhören");
        else if (c->with[0]) snprintf(sub, sizeof(sub), "mit %.40s", c->with);
        else snprintf(sub, sizeof(sub), "Verbindung läuft");
        gfx_text_fit(&font_xs, mx, y + h - 30, mw, ALIGN_LEFT, sub, C_DIM);
        const color_t tf = can ? C_TEXT : C_FAINT;
        gfx_rrect(tx, by, ROW_BW, bh, 14, talk ? C_TALK : pressed(ID_CH_TALK + i) ? C_SURF3 : C_SURF2);
        icon_mic(tx + ROW_BW / 2, cy - 12, tf);
        row_btn_label(tx, y, ROW_BW, h, "TALK", tf);
        if (latch) gfx_rrect(dx, by, ROW_BW, bh, 14, C_TEXT);
        else gfx_rrect_frame(dx, by, ROW_BW, bh, 14, 2, can ? C_FAINT : C_LINE, pressed(ID_CH_LATCH + i) ? C_SURF3 : bg);
        const color_t lc = latch ? C_BLACK : can ? C_TEXT : C_FAINT;
        icon_latch((float)(dx + ROW_BW / 2), (float)(cy - 9), 12, 2.8f, lc);
        row_btn_label(dx, y, ROW_BW, h, "DAUER", lc);
    }
    if (can) {
        hit(ID_CH_TALK + i, tx - 2, y, ROW_BW + ROW_BG, h, H_PRESS);
        hit(ID_CH_LATCH + i, dx - 2, y, ROW_BW + 8, h, H_BTN);
    }
}

static void ch_row(int i, int x, int y, int w, int h)
{
    const link_channel_t *c = &s_ch[i];
    const bool talk = c->talk, on = c->joined, latch = talk && s_ch_latch[i];
    const int ox = x + 6;                                         // Oeffnen
    const int mx = ox + ROW_OW + 8;                              // Mitte: Name, Sprecher, Zahlen
    const int dx = x + w - 6 - ROW_BW, tx = dx - ROW_BG - ROW_BW, lx = tx - ROW_BG - ROW_BW;   // DAUER, TALK, Hoeren
    const int mw = lx - 8 - mx, by = y + 6, bh = h - 12, cy = y + h / 2;
    if (c->direct) { direct_row(i, x, y, w, h); return; }
    s_area = (rect_t){ x, y, w, h };
    if (gfx_visible(x, y, w, h)) {
        const color_t bg = talk ? C_TALK_BG : C_SURF;
        const color_t br = talk ? C_TALK : s_focus == i ? C_ACCENT : on ? C_LISTEN : C_LINE;
        gfx_rrect_frame(x, y, w, h, 18, 2, br, bg);
        // Oeffnen: Kanal mit Teilnehmerliste
        gfx_rrect(ox, by, ROW_OW, bh, 14, pressed(ID_CH_SEL + i) ? C_SURF3 : C_SURF2);
        icon_people(ox + ROW_OW / 2, cy - 9, C_ACCENT);
        row_btn_label(ox, y, ROW_OW, h, "ÖFFNEN", C_TEXT);
        // Name, darunter wer gerade spricht, unten Lautstaerke und Teilnehmerzahl (nur Anzeige, der Regler ist im Kanal)
        const font_t *nf = gfx_text_width(&font_m, c->name) <= mw ? &font_m : &font_s;
        gfx_text_fit(nf, mx, y + 2 + (font_m.line_h - nf->line_h) / 2, mw, ALIGN_LEFT, c->name, on ? C_TEXT : C_DIM);
        char r[40];
        if (c->speaker[0] || c->talkers > 0) {
            if (c->speaker[0] && c->talkers > 1) snprintf(r, sizeof(r), "%.20s +%d", c->speaker, c->talkers - 1);
            else snprintf(r, sizeof(r), "%.20s", c->speaker[0] ? c->speaker : "spricht");
            gfx_circle(mx + 6, y + 39, 5, C_LISTEN);
            gfx_text_fit(&font_xs, mx + 17, y + 39 - font_xs.line_h / 2, mw - 17, ALIGN_LEFT, r, C_LISTEN);
        }
        const color_t nc = on ? C_TEXT : C_FAINT, ic = on ? C_DIM : C_FAINT;
        const int ny = y + h - 16;
        icon_vol_small(mx, ny, ic);
        snprintf(r, sizeof(r), "%d", c->volume);
        gfx_text(&font_s, mx + 21, ny - font_s.line_h / 2, r, nc);
        if (c->count >= 0) {                                    // -1: Server liefert die Zahl (noch) nicht
            icon_people_small(mx + 63, ny, ic);
            snprintf(r, sizeof(r), "%d", c->count);
            gfx_text(&font_s, mx + 86, ny - font_s.line_h / 2, r, nc);
        }
        // Hoeren an/aus
        if (on) gfx_rrect(lx, by, ROW_BW, bh, 14, pressed(ID_CH_LISTEN + i) ? C_TEXT : C_LISTEN);
        else gfx_rrect_frame(lx, by, ROW_BW, bh, 14, 2, C_FAINT, pressed(ID_CH_LISTEN + i) ? C_SURF3 : bg);
        icon_headphone(lx + ROW_BW / 2, cy - 12, on ? C_BLACK : C_DIM);
        row_btn_label(lx, y, ROW_BW, h, on ? "AN" : "AUS", on ? C_BLACK : C_DIM);
        // TALK (halten)
        const color_t tf = talk || on ? C_TEXT : C_FAINT;
        gfx_rrect(tx, by, ROW_BW, bh, 14, talk ? C_TALK : pressed(ID_CH_TALK + i) ? C_SURF3 : C_SURF2);
        icon_mic(tx + ROW_BW / 2, cy - 12, tf);
        row_btn_label(tx, y, ROW_BW, h, "TALK", tf);
        // DAUER (∞)
        if (latch) gfx_rrect(dx, by, ROW_BW, bh, 14, C_TEXT);
        else gfx_rrect_frame(dx, by, ROW_BW, bh, 14, 2, on ? C_FAINT : C_LINE, pressed(ID_CH_LATCH + i) ? C_SURF3 : bg);
        const color_t lc = latch ? C_BLACK : on ? C_TEXT : C_FAINT;
        icon_latch((float)(dx + ROW_BW / 2), (float)(cy - 9), 12, 2.8f, lc);
        row_btn_label(dx, y, ROW_BW, h, "DAUER", lc);
    }
    hit(ID_CH_SEL + i, x, y, lx - 4 - x, h, H_BTN);                // auch Name und Zahlen oeffnen den Kanal
    hit(ID_CH_LISTEN + i, lx - 4, y, ROW_BW + ROW_BG, h, H_BTN);
    hit(ID_CH_TALK + i, tx - 2, y, ROW_BW + ROW_BG, h, H_PRESS);
    hit(ID_CH_LATCH + i, dx - 2, y, ROW_BW + 8, h, H_BTN);
}

// Hervorgehobener Kanal: oben die Bedienung, darunter alle Teilnehmer untereinander
static void draw_focus(void)
{
    const int i = s_focus;
    const link_channel_t *c = &s_ch[i];
    const bool talk = c->talk, on = c->joined;
    char b[96];

    // Leiste: zurueck zur Uebersicht, Kanal x von n, vor / zurueck
    int y = CY + 6;
    s_area = (rect_t){ 0, y, DISP_W, 44 };
    if (gfx_visible(0, y, DISP_W, 44)) {
        gfx_rrect(RX, y, 116, 44, 22, pressed(ID_FOCUS_BACK) ? C_SURF3 : C_SURF2);
        icon_chevron(RX + 22, y + 22, C_TEXT, -1);
        gfx_text(&font_xs, RX + 40, y + 11, "Alle", C_TEXT);
        if (s_nch > 1) {
            snprintf(b, sizeof(b), "Kanal %d von %d", i + 1, s_nch);
            gfx_text_box(&font_xs, 140, y + 11, 200, ALIGN_CENTER, b, C_DIM);
            gfx_rrect(352, y, 54, 44, 22, pressed(ID_FOCUS_PREV) ? C_SURF3 : C_SURF2);
            icon_chevron(378, y + 22, i > 0 ? C_TEXT : C_FAINT, -1);
            gfx_rrect(414, y, 54, 44, 22, pressed(ID_FOCUS_NEXT) ? C_SURF3 : C_SURF2);
            icon_chevron(442, y + 22, i < s_nch - 1 ? C_TEXT : C_FAINT, 1);
        }
    }
    hit(ID_FOCUS_BACK, 0, y - 6, 140, 56, H_BTN);
    if (s_nch > 1) {
        hit(ID_FOCUS_PREV, 344, y - 6, 66, 56, H_BTN);
        hit(ID_FOCUS_NEXT, 410, y - 6, 70, 56, H_BTN);
    }

    // Karte des Kanals
    y = CY + 56;
    const int x = RX, w = RW, h = 170;
    s_area = (rect_t){ x, y, w, h };
    if (gfx_visible(x, y, w, h)) {
        const color_t bg = talk ? C_TALK_BG : C_SURF;
        gfx_rrect_frame(x, y, w, h, 22, 3, talk ? C_TALK : C_ACCENT, bg);
        // wer spricht gerade: alle Namen aus der Teilnehmerliste, sonst der eine aus der Kanalliste
        b[0] = 0;
        for (int k = 0; k < s_nmem; k++) {
            if (!(s_mem[k].flags & MEM_SPEAKING) || (s_mem[k].flags & MEM_ME)) continue;
            const size_t l = strlen(b);
            snprintf(b + l, sizeof(b) - l, "%s%.23s", l ? ", " : "", s_mem[k].name);
        }
        if (!b[0] && c->speaker[0]) snprintf(b, sizeof(b), "%.23s", c->speaker);
        int sw = 0;
        if (b[0]) {
            sw = gfx_text_width(&font_s, b);
            if (sw > 220) sw = 220;
            gfx_text_fit(&font_s, x + w - 16 - sw, y + 15, sw, ALIGN_RIGHT, b, C_LISTEN);
            speak_dot(x + w - 16 - sw - 18, y + 28);
            sw += 40;
        } else if (c->talkers > 0) {
            speak_dot(x + w - 28, y + 28);
            sw = 30;
        }
        gfx_text_fit(&font_m, x + 16, y + 12, w - 32 - sw, ALIGN_LEFT, c->name, on ? C_TEXT : C_DIM);
        // Hoeren, Lautstaerke
        const int px = x + 12, py = y + 50, pw = 108, ph = 46;
        if (on) gfx_rrect(px, py, pw, ph, 23, pressed(ID_CH_LISTEN + i) ? C_TEXT : C_LISTEN);
        else gfx_rrect_frame(px, py, pw, ph, 23, 2, C_FAINT, pressed(ID_CH_LISTEN + i) ? C_SURF3 : bg);
        icon_headphone(px + 30, py + 21, on ? C_BLACK : C_DIM);
        gfx_text(&font_xs, px + 54, py + 12, on ? "AN" : "AUS", on ? C_BLACK : C_DIM);
        slider_draw(x + 152, py + 23, w - 152 - 86, (float)c->volume / 100.0f, on ? C_TEXT : C_FAINT, pressed(ID_CH_VOL + i));
        snprintf(b, sizeof(b), "%d", c->volume);
        gfx_text_box(&font_m, x + w - 16 - 60, py + 6, 60, ALIGN_RIGHT, b, on ? C_TEXT : C_FAINT);
        // TALK (halten) und DAUER
        const int by = y + 104, bh = h - 104 - 10;
        talk_pair(x + 10, by, w - 20, bh, talk, talk && s_ch_latch[i], on, pressed(ID_CH_TALK + i), pressed(ID_CH_LATCH + i),
                  true, bg);
    }
    hit(ID_CH_LISTEN + i, x, y + 44, 132, 58, H_BTN);
    hit_ex(ID_CH_VOL + i, x + 126, y + 46, w - 126 - 60, 54, H_SLIDER, 26);
    hit(ID_CH_TALK + i, x + 4, y + 100, w - 20 - 132 - 4, h - 102, H_PRESS);
    hit(ID_CH_LATCH + i, x + w - 10 - 132 - 4, y + 100, 132 + 10, h - 102, H_BTN);

    // Teilnehmer
    y += h + 8;
    const int mh = CY + CH - 8 - y;
    s_area = (rect_t){ x, y, w, mh };
    if (gfx_visible(x, y, w, mh)) {
        gfx_rrect(x, y, w, mh, 22, C_SURF);
        gfx_text(&font_xs, x + 18, y + 9, "Teilnehmer", C_DIM);
        if (s_nmem >= 0 && s_mem_ok) {
            snprintf(b, sizeof(b), "%d", s_nmem);
            gfx_text_box(&font_xs, x + w - 18 - 80, y + 9, 80, ALIGN_RIGHT, b, C_DIM);
        }
    }
    const int ly = y + 36, lh = mh - 36 - 10, rh = 37;
    if (s_nmem < 0 && s_now - s_focus_t < MEM_WAIT_US) {
        spinner(DISP_W / 2, ly + lh / 2 - 14, 18, C_ACCENT);
        gfx_text_box(&font_xs, 0, ly + lh / 2 + 18, DISP_W, ALIGN_CENTER, "Teilnehmer werden geladen", C_DIM);
        s_scroll_max = 0;
        return;
    }
    if (s_nmem < 0 || !s_mem_ok) {                        // C5 antwortet nicht darauf bzw. Server liefert nichts
        gfx_text_box(&font_s, 0, ly + lh / 2 - 34, DISP_W, ALIGN_CENTER, "Keine Teilnehmerliste", C_TEXT);
        gfx_text_box(&font_xs, 0, ly + lh / 2 + 2, DISP_W, ALIGN_CENTER,
                     s_nmem < 0 ? "Das Funk-Modul (C5) schickt sie nicht" : "Der NR_Com-Server liefert sie noch nicht", C_DIM);
        gfx_text_box(&font_xs, 0, ly + lh / 2 + 26, DISP_W, ALIGN_CENTER,
                     s_nmem < 0 ? "(C5-Firmware aktualisieren)" : "(Update des Servers nötig)", C_DIM);
        s_scroll_max = 0;
        return;
    }
    if (s_nmem == 0) {
        gfx_text_box(&font_s, 0, ly + lh / 2 - 14, DISP_W, ALIGN_CENTER, "Niemand im Kanal", C_DIM);
        s_scroll_max = 0;
        return;
    }
    list_begin(ly, lh);
    s_ly = ly - s_scroll[SCR_HOME];
    for (int k = 0; k < s_nmem; k++) {
        const link_member_t *m = &s_mem[k];
        if (gfx_visible(x, s_ly, w, rh)) {
            const bool sp = m->flags & MEM_SPEAKING, me = m->flags & MEM_ME;
            if (k) gfx_fill_rect(x + 18, s_ly, w - 36, 1, C_LINE);
            if (sp) speak_dot(x + 28, s_ly + rh / 2);
            else gfx_circle(x + 28, s_ly + rh / 2, 4, C_SURF3);
            snprintf(b, sizeof(b), "%.23s%s", m->name, me ? " (du)" : "");
            gfx_text_fit(&font_s, x + 50, s_ly + (rh - font_s.line_h) / 2, w - 50 - 92, ALIGN_LEFT, b,
                         sp ? C_TEXT : me ? C_ACCENT : C_DIM);
            const bool mm = m->flags & MEM_MIC_MUTED, hm = m->flags & MEM_HS_MUTED;
            icon_mic_small(x + w - 66, s_ly + rh / 2 - 1, mm ? C_FAINT : sp ? C_LISTEN : C_TEXT, mm);
            if (hm) icon_headphone_small(x + w - 30, s_ly + rh / 2 - 1, C_FAINT, true);
        }
        s_ly += rh;
    }
    s_ly -= 10;                                           // list_end rechnet 10 Pixel Rand dazu
    list_end();
}

static void draw_login(void);

// Karte "Anlernen": die Box gibt die WLAN-Daten, hier steht nur der Code zum Vergleichen
static void pair_card(int y, int h)
{
    const c5_state_t *c = &s_c5;
    const int p = c->com_pair;
    const char *t1 = "An der Box antippen:", *t2 = "Bodypacks anlernen";
    color_t col = C_DIM;
    if (p == PAIR_SERVER) { t1 = "Box gefunden"; t2 = "Suche den Connect Server"; }
    else if (p == PAIR_WAIT) { t1 = "Diesen Code an der Box zulassen"; t2 = ""; col = C_TEXT; }
    else if (p == PAIR_REJECTED) { t1 = "An der Box abgelehnt"; t2 = "Dort neu anlernen, wenn es ein Versehen war"; col = C_TALK; }
    else if (p == PAIR_OLD) { t1 = "Der Server kennt das Anlernen nicht"; t2 = "Bitte zuerst NR Connect aktualisieren"; col = C_WARN; }
    else if (p == PAIR_ERROR) { t1 = c->com_msg; t2 = "Bodypack aus- und wieder einschalten"; col = C_WARN; }
    s_area = (rect_t){ RX, y, RW, h };
    if (gfx_visible(RX, y, RW, h)) {
        gfx_rrect(RX, y, RW, h, 22, C_SURF);
        gfx_text_box(&font_m, RX, y + 16, RW, ALIGN_CENTER, "Anlernen", C_TEXT);
        if (p == PAIR_WAIT && strlen(c->com_code) == 4) {
            const int w = 62, g = 12, x0 = (DISP_W - 4 * w - 3 * g) / 2;
            for (int i = 0; i < 4; i++) {
                const char d[2] = { c->com_code[i], 0 };
                gfx_rrect(x0 + i * (w + g), y + 60, w, 78, 14, C_SURF3);
                gfx_text_box(&font_xl, x0 + i * (w + g), y + 60 + (78 - font_xl.line_h) / 2, w, ALIGN_CENTER, d, C_ACCENT);
            }
        } else if (p >= PAIR_REJECTED) {
            gfx_arc(DISP_W / 2, y + 98, 34, 4, 0, 360, col);
            icon_cross(DISP_W / 2, y + 98, 11, 4, col);
        } else {
            spinner(DISP_W / 2, y + 98, 34, C_ACCENT);
            icon_wifi(DISP_W / 2, y + 112, 1.05f, p == PAIR_SERVER ? 3 : 0, C_ACCENT, C_SURF3);
        }
        gfx_text_fit(&font_s, RX + 12, y + 150, RW - 24, ALIGN_CENTER, t1, col);
        gfx_text_fit(p <= PAIR_SEARCH ? &font_s : &font_xs, RX + 12, y + 180, RW - 24, ALIGN_CENTER, t2, p <= PAIR_SEARCH ? C_TEXT : C_DIM);
    }
    if (c->wifi_ssid[0]) button(ID_PAIR, DISP_W / 2 - 130, y + 216, 260, 60, "Abbrechen", &font_m, C_SURF3, C_TEXT);
    else button(ID_WIFI_OPEN, DISP_W / 2 - 130, y + 216, 260, 60, "WLAN von Hand", &font_m, C_SURF3, C_TEXT);
}

static void home_offline(void)
{
    if (com_login()) { draw_login(); return; }
    const c5_state_t *c = &s_c5;
    const char *title, *sub = "", *sub2 = "", *btn = NULL;
    color_t col = C_WARN;
    bool busy = false, two = false;
    char sb[64], sa[64];
    const bool pair = c->online && c->com_state == COM_ST_PAIR;
    if (pair) {
        title = "";
    } else if (!c->online) {
        title = "Bodypack fehlt"; snprintf(sa, sizeof(sa), "%lu Byte vom Funk-Modul (C5)", (unsigned long)c->bytes); sub = sa;
        snprintf(sb, sizeof(sb), "Start: %.23s · Neustarts: %d", s_info.reset, s_info.restarts);
        sub2 = sb;
    } else if (!s_cs.on || c->com_state == COM_ST_OFF) {
        title = "Intercom aus"; sub = "Die Server-Verbindung ist ausgeschaltet"; btn = "Einschalten"; col = C_DIM;
    } else if (c->com_state == COM_ST_NOWIFI) {
        title = "Kein WLAN"; btn = "WLAN wählen";
        if (c->wifi_ssid[0]) { snprintf(sb, sizeof(sb), "Verbinde mit %.40s", c->wifi_ssid); sub = sb; busy = two = true; }
        else sub = "Noch kein WLAN eingerichtet";
    } else if (c->com_state == COM_ST_SEARCH) {
        title = "Suche Server"; sub = c->com_msg[0] ? c->com_msg : "NR_Com im Netzwerk wird gesucht"; btn = "Netzwerk";
        busy = true; col = C_ACCENT;
    } else if (c->com_state == COM_ST_PIN) {
        title = "PIN abgelehnt"; sub = "Der Server kennt diese PIN nicht"; btn = "PIN eingeben"; col = C_TALK;
    } else {
        title = "Verbindungsfehler"; sub = c->com_msg; btn = "Netzwerk"; col = C_TALK;
    }
    // Karte oben: Zustand und naechster Schritt
    const int y = CY + 10, h = 290;
    s_area = (rect_t){ RX, y, RW, h };
    if (pair) {
        pair_card(y, h);
    } else if (gfx_visible(RX, y, RW, h)) {
        gfx_rrect(RX, y, RW, h, 22, C_SURF);
        if (busy) spinner(DISP_W / 2, y + 60, 34, col);
        else gfx_arc(DISP_W / 2, y + 60, 34, 4, 0, 360, col);
        if (!c->online) icon_cross(DISP_W / 2, y + 60, 11, 4, col);
        else icon_wifi(DISP_W / 2, y + 74, 1.05f, c->wifi ? rssi_bars(true, c->rssi) : 0, col, C_SURF3);
        gfx_text_box(&font_l, RX, y + 108, RW, ALIGN_CENTER, title, C_TEXT);
        gfx_text_fit(&font_s, RX + 16, y + 156, RW - 32, ALIGN_CENTER, sub, C_DIM);
        gfx_text_fit(&font_s, RX + 16, y + 186, RW - 32, ALIGN_CENTER, sub2, C_FAINT);
    }
    if (btn && two) {                                     // WLAN gespeichert, aber nicht da: anderes waehlen oder neu anlernen
        const int bw = (RW - 24 - 12) / 2;
        button(ID_HERO, RX + 12, y + 216, bw, 60, btn, &font_m, C_ACCENT, C_BLACK);
        button(ID_PAIR, RX + 24 + bw, y + 216, bw, 60, "Anlernen", &font_m, C_SURF3, C_TEXT);
    } else if (btn) button(ID_HERO, DISP_W / 2 - 130, y + 216, 260, 60, btn, &font_m, C_ACCENT, C_BLACK);
    // Karte unten: Audio direkt am Bodypack (Test ohne Server)
    const int y2 = y + h + 10, h2 = CY + CH - 10 - y2;
    const bool live = c->online && c->have_settings;
    const float mic = live ? (c->mic == 1 ? c->jack_db : c->board_db) : -120;
    s_area = (rect_t){ RX, y2, RW, h2 };
    if (gfx_visible(RX, y2, RW, h2)) {
        gfx_rrect(RX, y2, RW, h2, 22, C_SURF);
        gfx_text(&font_xs, RX + 18, y2 + 14, "Mikrofon", C_DIM);
        gfx_text(&font_xs, RX + 18, y2 + 62, "Kopfhörer", C_DIM);
        gfx_text_box(&font_xs, RX + RW - 18 - 200, y2 + 14, 200, ALIGN_RIGHT,
                     live ? N_MODE[clampi(c->mode, 0, 3)] : "–", C_DIM);
    }
    meter(RX + 20, y2 + 42, RW - 40, 12, mic, live ? c->peak_db : -120, live ? c->gate : 0, live);
    meter(RX + 20, y2 + 90, RW - 40, 12, live ? c->out_db : -120, -120, 0, live);
    const int by = y2 + 116, bh = h2 - 116 - 12;
    const bool talk = live && c->talk;
    if (gfx_visible(RX, by, RW, bh)) {
        gfx_rrect(RX + 12, by, RW - 24, bh, 18, talk ? C_TALK : pressed(ID_LOCAL_TALK) ? C_SURF3 : C_SURF2);
        const int tw = gfx_text_width(&font_l, "TALK"), tx = (DISP_W - tw - 36) / 2;
        icon_mic(tx + 10, by + bh / 2 - 3, live ? C_TEXT : C_FAINT);
        gfx_text(&font_l, tx + 36, by + (bh - font_l.line_h) / 2, "TALK", live ? C_TEXT : C_FAINT);
    }
    if (live) hit(ID_LOCAL_TALK, RX + 6, by - 4, RW - 12, bh + 10, H_PRESS);
}

// ---------------------------------------------------------------- Anmelden (PIN, optional Passwort)
static void login_tick(void)                          // aus poll(): auf die Antwort zur abgeschickten PIN warten
{
    if (!s_pin_wait) return;
    const int st = s_c5.com_state;
    const int64_t age = s_now - s_pin_t;
    if (age < 1500000 && st != COM_ST_ONLINE) return;    // der C5 braucht einen Moment, bis er neu anmeldet
    if (st == COM_ST_SEARCH && age < 12000000) return;
    s_pin_wait = false;
    s_pin_bad = st == COM_ST_PIN;
    s_pin_in[0] = 0;
    if (st == COM_ST_ONLINE) { s_pin_bad = false; toast("Angemeldet"); }
    inval_content();
    inval_status();
}

static void pin_key(int k)                            // 0..9 Ziffer, 10 loeschen, 11 OK
{
    if (s_pin_wait) return;
    size_t n = strlen(s_pin_in);
    if (k == 10) { if (n) s_pin_in[n - 1] = 0; }
    else if (k == 11) {
        if (n < PIN_MIN) { toast("Die PIN hat mindestens 4 Ziffern"); return; }
        link_login(s_pin_in, "");
        s_pin_wait = true;
        s_pin_t = s_now;
    } else if (n < PIN_MAX) {
        s_pin_in[n] = (char)('0' + k);
        s_pin_in[n + 1] = 0;
        s_pin_bad = false;
    }
    inval_content();
}

static void draw_takeover(void)                       // PIN auf einem anderen Bodypack: nachfragen statt selbst anmelden
{
    const c5_state_t *c = &s_c5;
    const bool rep = c->com_state == COM_ST_REPLACED;
    const char *other = c->com_msg[0] ? c->com_msg : "einem anderen Bodypack";
    char l1[64], l2[72];
    if (rep) {
        snprintf(l1, sizeof(l1), "Angemeldet auf %.40s", other);
        snprintf(l2, sizeof(l2), "Dort wurde mit deiner PIN angemeldet.");
    } else {
        snprintf(l1, sizeof(l1), "%.40s nutzt schon deine PIN.", other);
        snprintf(l2, sizeof(l2), "Dort abmelden und hier weitermachen?");
    }
    const int y = CY + 18, h = 200;
    s_area = (rect_t){ RX, y, RW, h };
    if (gfx_visible(RX, y, RW, h)) {
        gfx_rrect(RX, y, RW, h, 22, C_SURF);
        gfx_arc(DISP_W / 2, y + 52, 30, 4, 0, 360, C_WARN);
        gfx_text_box(&font_l, DISP_W / 2 - 30, y + 52 - font_l.line_h / 2, 60, ALIGN_CENTER, "!", C_WARN);
        gfx_text_box(&font_l, RX, y + 94, RW, ALIGN_CENTER, rep ? "Abgemeldet" : "Schon angemeldet", C_TEXT);
        gfx_text_fit(&font_s, RX + 16, y + 140, RW - 32, ALIGN_CENTER, l1, C_DIM);
        gfx_text_fit(&font_s, RX + 16, y + 168, RW - 32, ALIGN_CENTER, l2, C_DIM);
    }
    const int by = y + h + 24;
    button(ID_FORCE, RX + 20, by, RW - 40, 76, rep ? "Hier wieder anmelden" : "Ja, hier weitermachen", &font_m,
           C_ACCENT, C_BLACK);
    button(ID_PIN_OTHER, RX + 20, by + 96, RW - 40, 64, rep ? "Abmelden" : "Nein, andere PIN", &font_s, C_SURF2, C_TEXT);
}

static void draw_login(void)
{
    const c5_state_t *c = &s_c5;
    if (!s_pin_wait && (c->com_state == COM_ST_INUSE || c->com_state == COM_ST_REPLACED)) { draw_takeover(); return; }
    const bool pw = c->com_state == COM_ST_PASSWORD && !s_pin_wait;
    const char *title = pw ? "Passwort" : "Anmelden";
    const char *sub;
    color_t sc = C_DIM;
    if (s_pin_wait) sub = "PIN wird geprüft ...";
    else if (pw) { sub = c->com_msg[0] ? c->com_msg : "Für diese PIN ist ein Passwort hinterlegt"; sc = C_WARN; }
    else if (s_pin_bad || c->com_state == COM_ST_PIN) { sub = "PIN falsch – bitte nochmal"; sc = C_TALK; }
    else sub = "PIN eingeben, dann OK";
    const int y = CY + 18;
    s_area = (rect_t){ 0, y, DISP_W, 150 };
    if (gfx_visible(0, y, DISP_W, 150)) {
        gfx_text_box(&font_l, 0, y, DISP_W, ALIGN_CENTER, title, C_TEXT);
        gfx_text_fit(&font_s, 20, y + 52, DISP_W - 40, ALIGN_CENTER, sub, sc);
        // Punkte: getippte Ziffern, mindestens vier (bei "Passwort" ist die PIN schon angenommen)
        const int n = pw ? clampi((int)strlen(c->com_pin), PIN_MIN, PIN_MAX) : (int)strlen(s_pin_in);
        const int shown = n > PIN_MIN ? n : PIN_MIN, dx = shown <= 4 ? 58 : shown <= 8 ? 44 : 28;
        const int r = shown <= 8 ? 13 : 10, x0 = DISP_W / 2 - dx * (shown - 1) / 2;
        const color_t on = pw ? C_LISTEN : s_pin_bad ? C_TALK : C_ACCENT;
        for (int i = 0; i < shown; i++) {
            if (i < n) gfx_circle(x0 + i * dx, y + 118, r, on);
            else { gfx_circle(x0 + i * dx, y + 118, r, C_SURF3); gfx_circle(x0 + i * dx, y + 118, r - 3, C_BG); }
        }
    }
    // rechts oben: Netzwerk-Einstellungen (falscher Server, anderes WLAN)
    if (!pw) button(ID_HERO, DISP_W - RX - 92, y - 6, 92, 44, "Netz", &font_xs, C_SURF, C_DIM);
    if (s_pin_wait) anim(DISP_W / 2 - 40, y + 50, 80, 40);
    if (pw) {
        const int by = CY + 200;
        button(ID_PW_ENTER, RX + 20, by, RW - 40, 76, "Passwort eingeben", &font_m, C_ACCENT, C_BLACK);
        button(ID_PIN_OTHER, RX + 20, by + 96, RW - 40, 64, "Andere PIN", &font_s, C_SURF2, C_TEXT);
        s_area = (rect_t){ 0, by + 180, DISP_W, 60 };
        if (gfx_visible(0, by + 180, DISP_W, 60))
            gfx_text_box(&font_xs, 0, by + 184, DISP_W, ALIGN_CENTER, "Das Passwort steht im Profil auf NR_Com", C_FAINT);
        return;
    }
    // Ziffernblock 3 x 4
    const int kw = 132, kh = 74, gap = 10, x0 = (DISP_W - 3 * kw - 2 * gap) / 2, y0 = CY + CH - 4 * kh - 3 * gap - 12;
    for (int r = 0; r < 4; r++) {
        for (int col = 0; col < 3; col++) {
            int k;
            if (r < 3) k = 1 + r * 3 + col;
            else k = col == 0 ? 10 : col == 1 ? 0 : 11;  // unten: loeschen, 0, OK
            const int x = x0 + col * (kw + gap), yy = y0 + r * (kh + gap);
            const int id = ID_PIN_KEY + k;
            if (gfx_visible(x, yy, kw, kh)) {
                const bool p = pressed(id), ok_on = (int)strlen(s_pin_in) >= PIN_MIN && !s_pin_wait;
                gfx_rrect(x, yy, kw, kh, 18, p ? C_SURF3 : k == 11 ? (ok_on ? C_ACCENT : C_SURF) : k <= 9 ? C_SURF2 : C_SURF);
                if (k >= 0 && k <= 9) {
                    const char t[2] = { (char)('0' + k), 0 };
                    gfx_text_box(&font_l, x, yy + (kh - font_l.line_h) / 2, kw, ALIGN_CENTER, t,
                                 s_pin_wait ? C_FAINT : C_TEXT);
                } else if (k == 10) {
                    const int cx = x + kw / 2, cy = yy + kh / 2;
                    gfx_line(cx - 16, cy, cx + 14, cy, 3, C_TEXT);
                    gfx_line(cx - 16, cy, cx - 7, cy - 9, 3, C_TEXT);
                    gfx_line(cx - 16, cy, cx - 7, cy + 9, 3, C_TEXT);
                } else {
                    gfx_text_box(&font_m, x, yy + (kh - font_m.line_h) / 2, kw, ALIGN_CENTER, "OK",
                                 ok_on ? C_BLACK : C_FAINT);
                }
            }
            hit(id, x - gap / 2, yy - gap / 2, kw + gap, kh + gap, H_BTN);
        }
    }
}

static void prof_initials(const char *name, char *out)  // "Max Muster" -> "MM"
{
    int n = 0;
    bool start = true;
    for (const char *p = name; *p && n < 2; p++) {
        if (*p == ' ') { start = true; continue; }
        if (start && ((uint8_t)*p & 0xC0) != 0x80) {
            if ((uint8_t)*p < 0x80) out[n++] = (char)toupper((uint8_t)*p);
            start = false;
        }
    }
    if (!n) out[n++] = '?';
    out[n] = 0;
}

static void draw_profile(void)
{
    const c5_state_t *c = &s_c5;
    char b[64];
    draw_bar("Mein Profil");
    list_begin(CY + BAR_H, DISP_H - CY - BAR_H);
    const bool on = com_online(), known = c->com_user[0] && !com_login();
    // Kopf: Kreis mit Anfangsbuchstaben, Name, Rolle
    const int hh = 150;
    s_area = (rect_t){ RX, s_ly, RW, hh };
    if (gfx_visible(RX, s_ly, RW, hh)) {
        gfx_rrect(RX, s_ly, RW, hh, 22, C_SURF);
        char ini[4];
        prof_initials(known ? c->com_user : "?", ini);
        gfx_circle(RX + 74, s_ly + hh / 2, 46, on ? C_ACCENT : C_SURF3);
        gfx_text_box(&font_l, RX + 28, s_ly + (hh - font_l.line_h) / 2, 92, ALIGN_CENTER, ini, on ? C_BLACK : C_DIM);
        gfx_text_fit(&font_l, RX + 140, s_ly + 30, RW - 160, ALIGN_LEFT, known ? c->com_user : "Nicht angemeldet", C_TEXT);
        if (c->com_role[0]) snprintf(b, sizeof(b), "%s", c->com_role);
        else if (on) b[0] = 0;
        else snprintf(b, sizeof(b), "%s", c->online ? com_state_text(c->com_state) : "Bodypack fehlt");
        gfx_text_fit(&font_s, RX + 140, s_ly + 80, RW - 160, ALIGN_LEFT, b, C_DIM);
        if (on) {
            gfx_circle(RX + 148, s_ly + 120, 5, C_LISTEN);
            gfx_text_fit(&font_xs, RX + 162, s_ly + 108, RW - 180, ALIGN_LEFT, "online", C_LISTEN);
        }
    }
    s_ly += hh + 10;
    if (!on) {
        if (com_login()) row_value(ID_PROF_LOGIN, "Mit PIN anmelden", "", C_DIM, true);
        else if (c->online && c->com_msg[0]) { grp_begin(); row_info("Meldung", c->com_msg, C_DIM); grp_end(); }
    } else {
        sec("Profil ändern");
        grp_begin();
        row_value(ID_PROF_NAME, "Name", c->com_user, C_ACCENT, true);
        row_value(ID_PROF_PIN, "PIN", "ändern", C_ACCENT, true);
        row_value(ID_PROF_PW, "Passwort", c->com_has_pw == 1 ? "ändern" : c->com_has_pw == 0 ? "keins · festlegen" : "festlegen",
                  C_ACCENT, true);
        if (c->com_has_pw == 1) row_value(ID_PROF_NOPW, "Passwort entfernen", "", C_TALK, true);
        grp_end();
    }
    sec("Verbindung");
    grp_begin();
    row_info("Server", on && c->com_ip[0] ? c->com_ip : "–", on ? C_TEXT : C_DIM);
    if (c->wifi) snprintf(b, sizeof(b), "%.32s · %d dBm", c->ssid, c->rssi);
    else snprintf(b, sizeof(b), "%s", c->online ? "nicht verbunden" : "–");
    row_value(ID_WIFI_OPEN, "WLAN", b, c->wifi ? C_TEXT : C_WARN, true);
    if (on && c->com_uid >= 0) { snprintf(b, sizeof(b), "%d", c->com_uid); row_info("Benutzer-Nr.", b, C_DIM); }
    grp_end();
    if (on || (c->online && c->com_pin_set && c->com_state != COM_ST_NOPIN)) {
        const bool arm = s_now < s_logout_arm;
        s_ly += 6;
        button(ID_PROF_LOGOUT, RX, s_ly, RW, 72, arm ? "Wirklich abmelden? Nochmal tippen" : "Abmelden", &font_m,
               arm ? C_TALK : C_SURF2, arm ? C_TEXT : C_TALK);
        s_ly += 72 + 10;
    }
    list_end();
}

static void draw_home(void)
{
    if (!com_online()) { home_offline(); return; }
    if (s_focus >= 0 && s_focus < s_nch) { draw_focus(); return; }
    const int n = s_nch;
    if (n == 0) {
        gfx_text_box(&font_l, 0, CY + 190, DISP_W, ALIGN_CENTER, "Keine Kanäle", C_TEXT);
        gfx_text_box(&font_s, 0, CY + 240, DISP_W, ALIGN_CENTER, "Im Projekt ist kein Kanal freigegeben", C_DIM);
        return;
    }
    // eine Spalte, flache Zeilen: 6 Kanaele je Bildschirm, ab dem 7. nach unten rollen
    list_begin(CY, CH);
    const int y0 = CY + ROW_GAP - s_scroll[SCR_HOME];
    for (int i = 0; i < n; i++) {
        const int y = y0 + i * (ROW_H + ROW_GAP);
        if (y + ROW_H > CY && y < CY + CH) ch_row(i, RX, y, RW, ROW_H);
        else hit(ID_CH_SEL + i, RX, y, RW, ROW_H, H_BTN);                   // fuer den Drehgeber
    }
    s_ly = y0 + n * (ROW_H + ROW_GAP) - 10;                                 // list_end rechnet 10 dazu
    list_end();
}

// ---------------------------------------------------------------- externe Ein-/Ausgaenge (Audio-I/O am Server-PC)
static const char *io_st_text(int st) { return st == 1 ? "Gerät fehlt" : st == 2 ? "deaktiviert" : ""; }

static void io_in_card(int i)
{
    const link_in_t *e = &s_in[i];
    const int x = RX, y = s_ly, w = RW, h = 118;
    const bool ok = e->st == 0, on = e->on && ok;
    s_area = (rect_t){ x, y, w, h };
    if (gfx_visible(x, y, w, h)) {
        char b[16];
        gfx_rrect_frame(x, y, w, h, 20, 2, on ? C_LISTEN : C_LINE, C_SURF);
        const char *st = io_st_text(e->st);
        const int sw = st[0] ? gfx_text_width(&font_xs, st) + 12 : 0;
        if (st[0]) gfx_text_box(&font_xs, x + w - 16 - sw, y + 17, sw, ALIGN_RIGHT, st, e->st == 1 ? C_WARN : C_FAINT);
        gfx_text_fit(&font_m, x + 16, y + 12, w - 32 - sw, ALIGN_LEFT, e->name, ok ? C_TEXT : C_DIM);
        const int px = x + 12, py = y + 56, pw = 108, ph = 46;
        if (on) gfx_rrect(px, py, pw, ph, 23, pressed(ID_IN_ON + i) ? C_TEXT : C_LISTEN);
        else gfx_rrect_frame(px, py, pw, ph, 23, 2, C_FAINT, pressed(ID_IN_ON + i) ? C_SURF3 : C_SURF);
        icon_headphone(px + 30, py + 21, on ? C_BLACK : C_DIM);
        gfx_text(&font_xs, px + 54, py + 12, on ? "AN" : "AUS", on ? C_BLACK : C_DIM);
        slider_draw(x + 152, py + 23, w - 152 - 86, (float)e->vol / 100.0f, on ? C_TEXT : C_FAINT, pressed(ID_IN_VOL + i));
        snprintf(b, sizeof(b), "%d", e->vol);
        gfx_text_box(&font_m, x + w - 16 - 60, py + 6, 60, ALIGN_RIGHT, b, on ? C_TEXT : C_FAINT);
    }
    if (ok || e->on) hit(ID_IN_ON + i, x, y + 50, 132, 60, H_BTN);
    if (ok) hit_ex(ID_IN_VOL + i, x + 126, y + 52, w - 126 - 60, 56, H_SLIDER, 26);
    s_ly += h + 10;
}

static void io_out_card(int i)
{
    const link_out_t *e = &s_out[i];
    const int x = RX, y = s_ly, w = RW, h = 204;
    const bool ok = e->st == 0, talk = e->talk, latch = talk && s_out_latch[i];
    s_area = (rect_t){ x, y, w, h };
    if (gfx_visible(x, y, w, h)) {
        char b[16];
        const color_t bg = talk ? C_TALK_BG : C_SURF;
        gfx_rrect_frame(x, y, w, h, 20, 2, talk ? C_TALK : C_LINE, bg);
        // rechts oben: wer gerade darauf spricht, sonst der Zustand
        int sw = 0;
        const char *st = io_st_text(e->st);
        if (st[0]) {
            sw = gfx_text_width(&font_xs, st) + 12;
            gfx_text_box(&font_xs, x + w - 16 - sw, y + 17, sw, ALIGN_RIGHT, st, e->st == 1 ? C_WARN : C_FAINT);
        } else if (e->busy[0]) {
            sw = gfx_text_width(&font_s, e->busy);
            if (sw > 190) sw = 190;
            gfx_text_fit(&font_s, x + w - 16 - sw, y + 15, sw, ALIGN_RIGHT, e->busy, C_LISTEN);
            speak_dot(x + w - 16 - sw - 18, y + 28);
            sw += 40;
        }
        gfx_text_fit(&font_m, x + 16, y + 12, w - 32 - sw, ALIGN_LEFT, e->name, ok ? C_TEXT : C_DIM);
        // eigene Lautstaerke 0..200 %
        slider_draw(x + 26, y + 78, w - 52 - 96, (float)e->vol / 200.0f, ok ? C_TEXT : C_FAINT, pressed(ID_OUT_VOL + i));
        snprintf(b, sizeof(b), "%d %%", e->vol);
        gfx_text_box(&font_s, x + w - 16 - 96, y + 65, 96, ALIGN_RIGHT, b, ok ? C_TEXT : C_FAINT);
        // TALK (halten) und DAUER (bleibt an)
        const int by = y + 112, bh = h - 112 - 10;
        talk_pair(x + 10, by, w - 20, bh, talk, latch, ok, pressed(ID_OUT_TALK + i), pressed(ID_OUT_LATCH + i), true, bg);
    }
    if (ok) hit_ex(ID_OUT_VOL + i, x, y + 50, w - 100, 56, H_SLIDER, 26);
    if (ok || talk) {
        hit(ID_OUT_TALK + i, x + 4, y + 108, w - 20 - 132 - 4, h - 110, H_PRESS);
        hit(ID_OUT_LATCH + i, x + w - 10 - 132 - 4, y + 108, 132 + 10, h - 110, H_BTN);
    }
    s_ly += h + 10;
}

static void draw_io(void)
{
    list_begin(CY, CH);
    if (s_nin) sec("Eingänge · hören");
    for (int i = 0; i < s_nin; i++) io_in_card(i);
    if (s_nout) sec("Ausgänge · sprechen");
    for (int i = 0; i < s_nout; i++) io_out_card(i);
    list_end();
}

static void io_out_talk(int i, bool down)                  // TALK: sprechen, solange gehalten (ausser DAUER ist an)
{
    if (i < 0 || i >= s_nout) return;
    if (down) {
        if (!s_out[i].talk) { s_out[i].talk = true; link_io("out", i, 1); }
    } else if (!s_out_latch[i] && s_out[i].talk) {
        s_out[i].talk = false;
        link_io("out", i, 0);
    }
}

// ---------------------------------------------------------------- Audio
static void draw_audio(void)
{
    const c5_state_t *c = &s_c5;
    const bool live = c->online && c->have_settings;
    const float mic = live ? (c->mic == 1 ? c->jack_db : c->board_db) : -120;
    list_begin(CY, CH);
    sec("Kopfhörer");
    row_bp_slider(BI_VOL, C_ACCENT);
    grp_begin();
    row_bp_step(BI_RXGAIN);
    grp_end();
    sec("Mikrofon");
    row_meter("Pegel", mic, live ? c->peak_db : -120, live ? c->gate : 0, live && s_now < s_clip_until, live);
    row_bp_slider(BI_PGA, C_ACCENT);
    row_bp_seg(BI_BOOST);
    grp_begin();
    row_bp_cycle(BI_MIC);
    row_bp_step(BI_GATE);
    grp_end();
    sec("Sprechen");
    row_bp_slider(BI_SIDE, C_ACCENT);
    list_end();
}

// ---------------------------------------------------------------- Netz
static void draw_net(void)
{
    const c5_state_t *c = &s_c5;
    char b[64];
    draw_bar("Netzwerk");
    list_begin(CY + BAR_H, DISP_H - CY - BAR_H);
    sec("WLAN");
    grp_begin();
    row_info("Netz", c->wifi ? c->ssid : c->wifi_ssid[0] ? c->wifi_ssid : "–", c->wifi ? C_TEXT : C_DIM);
    if (c->wifi) snprintf(b, sizeof(b), "%d dBm · Kanal %d · %s", c->rssi, c->channel, c->band_5g ? "5 GHz" : "2,4 GHz");
    else snprintf(b, sizeof(b), "%s", c->online ? "nicht verbunden" : "–");
    row_info("Signal", b, c->wifi ? C_TEXT : C_WARN);
    row_info("IP-Adresse", c->wifi && c->ip[0] ? c->ip : "–", C_TEXT);
    row_value(ID_WIFI_OPEN, "WLAN wählen", "", C_DIM, true);
    row_bp_cycle(BI_BAND);
    row_value(ID_PAIR, "An der Box anlernen", c->com_state == COM_ST_PAIR ? "läuft" : "", C_WARN, true);
    grp_end();
    sec("Intercom-Server");
    grp_begin();
    row_toggle(ID_COM_TOGGLE, "Verbindung", s_cs.on);
    const int st = c->com_state;
    row_info("Status", c->online ? com_state_text(st) : "–",
             st == COM_ST_ONLINE ? C_LISTEN : st == COM_ST_OFF ? C_DIM : st == COM_ST_SEARCH || st == COM_ST_NOWIFI ? C_WARN : C_TALK);
    if (st == COM_ST_ONLINE) {
        row_info("Server", c->com_ip[0] ? c->com_ip : "–", C_TEXT);
        row_info("Benutzer", c->com_user[0] ? c->com_user : "–", C_TEXT);
    } else if (c->com_msg[0]) {
        row_info("Meldung", c->com_msg, C_DIM);
    }
    row_value(ID_COM_FIND, "Server suchen", "", C_DIM, true);
    row_value(ID_COM_HOST, "Adresse", host_is_auto(s_cs.host) ? "automatisch" : s_cs.host, C_ACCENT, true);
    snprintf(b, sizeof(b), "%d", s_cs.port);
    row_value(ID_COM_PORT, "Port", b, C_ACCENT, true);
    row_value(ID_COM_PIN, "PIN", s_cs.pin[0] ? s_cs.pin : "keine", C_ACCENT, true);
    grp_end();
    list_end();
}

// ---------------------------------------------------------------- System
static void draw_sys(void)
{
    char b[48];
    list_begin(CY, CH);
    sec("Verbindung");
    grp_begin();
    const c5_state_t *c = &s_c5;
    if (!c->online) snprintf(b, sizeof(b), "Bodypack fehlt");
    else if (c->wifi) snprintf(b, sizeof(b), "%.32s · %s", c->ssid, com_online() ? "Server ok" : "kein Server");
    else snprintf(b, sizeof(b), "kein WLAN");
    row_value(ID_NET_OPEN, "Netzwerk", b, c->online && c->wifi && com_online() ? C_DIM : C_WARN, true);
    grp_end();
    sec("Anzeige");
    snprintf(b, sizeof(b), "%d %%", s_set.brightness);
    row_slider(ID_BRIGHT, "Helligkeit", b, (float)(s_set.brightness - 5) / 95.0f, C_ACCENT);
    grp_begin();
    row_value(ID_DIM, "Abdunkeln nach", DIM_N[clampi(s_set.dim, 0, 4)], C_ACCENT, false);
    row_toggle(ID_FLIP, "Um 180° drehen", s_set.flip);
    row_toggle(ID_INTRO, "Startanimation", s_set.intro);
    row_value(ID_INTRO_PLAY, "Startanimation zeigen", "", C_DIM, true);
    grp_end();
    sec("Funk und Codec");
    grp_begin();
    row_bp_cycle(BI_MODE);
    row_bp_cycle(BI_ANT);
    row_bp_cycle(BI_CODEC);
    row_bp_step(BI_KBPS);
    row_bp_step(BI_FRAME);
    row_bp_step(BI_JB);
    grp_end();
    sec("Gerät");
    grp_begin();
    row_value(ID_INFO, "Info und Status", "", C_DIM, true);
    row_value(ID_TESTPAT, "Testbild", "", C_DIM, true);
    row_value(ID_TOUCHTEST, "Touch-Test", "", C_DIM, true);
    grp_end();
    list_end();
}

static void draw_info(void)
{
    const c5_state_t *c = &s_c5;
    char b[64];
    draw_bar("Info und Status");
    list_begin(CY + BAR_H, DISP_H - CY - BAR_H);
    sec("Display (ESP32-S3)");
    grp_begin();
    row_info("Firmware", plat_version(), C_TEXT);
    row_info("Gebaut", plat_build(), C_TEXT);
    row_info("Touch", s_info.touch, C_TEXT);
    row_info("Drehgeber", s_info.keys[0] ? s_info.keys : "nicht angeschlossen", s_info.keys[0] == 'n' ? C_DIM : C_LISTEN);
    snprintf(b, sizeof(b), "%u KB · PSRAM %u KB", s_info.ram_int_kb, s_info.ram_ps_kb);
    row_info("RAM frei", b, C_TEXT);
    if (s_bat_mv > 2500) snprintf(b, sizeof(b), "%d mV · %d %%", s_bat_mv, s_bat_pct); else snprintf(b, sizeof(b), "kein Akku am Display");
    row_info("Akku", b, C_TEXT);
    charge_text(b, sizeof(b));
    row_info("Laden", b, s_c5.online && s_c5.chg >= 4 ? C_WARN : charging() ? C_LISTEN : C_TEXT);
    snprintf(b, sizeof(b), "%lld s", (long long)(s_now / 1000000));
    row_info("Laufzeit", b, C_TEXT);
    snprintf(b, sizeof(b), "%d ms", s_info.draw_ms);
    row_info("Bildaufbau", b, C_TEXT);
    snprintf(b, sizeof(b), "%.23s · %d Neustarts", s_info.reset, s_info.restarts);
    row_info("Letzter Start", b, s_info.restarts ? C_WARN : C_TEXT);
    grp_end();
    sec("Funk-Modul (ESP32-C5)");
    grp_begin();
    snprintf(b, sizeof(b), "%s · %lu Zeilen · %lu Byte", c->online ? "ok" : "KEINE", (unsigned long)c->lines,
             (unsigned long)c->bytes);
    row_info("Verbindung", b, c->online ? C_LISTEN : C_WARN);
    snprintf(b, sizeof(b), "%lu-mal · längste Pause %lu ms", (unsigned long)c->link_lost, (unsigned long)c->gap_max_ms);
    row_info("Abbrüche", b, c->link_lost ? C_WARN : C_TEXT);
    row_info("Audio-Codec", !c->online ? "–" : c->codec_ok ? "ok" : "nicht gefunden", c->codec_ok || !c->online ? C_TEXT : C_TALK);
    snprintf(b, sizeof(b), "%.0f / %.0f dBFS", (double)c->board_db, (double)c->jack_db);
    row_info("Mikrofon L / R", c->online ? b : "–", C_TEXT);
    snprintf(b, sizeof(b), "%lu ms · %lu", (unsigned long)c->clips, (unsigned long)c->xruns);
    row_info("Clip / Aussetzer", c->online ? b : "–", C_TEXT);
    grp_end();
    list_end();
}

// ---------------------------------------------------------------- WLAN-Liste und Server-Suche
static link_ap_t s_aps[LINK_MAX_AP];
static int s_naps;
static char s_wifi_sel[33];
static link_server_t s_srv[LINK_MAX_SRV];
static int s_nsrv;

static void busy_row(const char *text)
{
    s_area = (rect_t){ RX, s_ly, RW, 120 };
    spinner(DISP_W / 2, s_ly + 40, 22, C_ACCENT);
    gfx_text_box(&font_s, 0, s_ly + 78, DISP_W, ALIGN_CENTER, text, C_DIM);
    s_ly += 120;
}

static void draw_wifi(void)
{
    draw_bar("WLAN wählen");
    list_begin(CY + BAR_H, DISP_H - CY - BAR_H);
    if (link_scan_busy()) {
        busy_row("Suche WLAN-Netze ...");
    } else {
        s_naps = link_get_scan(s_aps, LINK_MAX_AP);
        if (s_naps == 0) {
            s_ly += 30;
            gfx_text_box(&font_s, 0, s_ly, DISP_W, ALIGN_CENTER, "Kein Netz gefunden", C_DIM);
            s_ly += 60;
        } else {
            grp_begin();
        }
        for (int i = 0; i < s_naps; i++) {
            const link_ap_t *a = &s_aps[i];
            const int h = 76;
            const bool cur = s_c5.wifi && !strcmp(a->ssid, s_c5.ssid) && a->channel == s_c5.channel;
            row_base(h, pressed(ID_AP + i));
            if (gfx_visible(RX, s_ly, RW, h)) {
                icon_wifi(RX + 40, s_ly + 52, 1.0f, rssi_bars(true, a->rssi), C_TEXT, C_SURF3);
                gfx_text_fit(&font_s, RX + 76, s_ly + 10, RW - 76 - 70, ALIGN_LEFT, a->ssid, cur ? C_LISTEN : C_TEXT);
                char b[40];
                snprintf(b, sizeof(b), "%s · Kanal %d · %d dBm", a->channel > 14 ? "5 GHz" : "2,4 GHz", a->channel, a->rssi);
                gfx_text(&font_xs, RX + 76, s_ly + 42, b, C_DIM);
                if (cur) icon_check(RX + RW - 34, s_ly + h / 2, C_LISTEN);
                else if (a->secure) icon_lock(RX + RW - 34, s_ly + h / 2 - 2, C_FAINT, true);
            }
            hit(ID_AP + i, RX, s_ly, RW, h, H_BTN);
            row_next(h);
        }
        if (s_naps) grp_end();
        row_button(ID_RESCAN, "Erneut suchen", C_SURF2, C_TEXT);
    }
    list_end();
}

static void draw_disc(void)
{
    draw_bar("Server suchen");
    list_begin(CY + BAR_H, DISP_H - CY - BAR_H);
    grp_begin();
    row_value(ID_SRV_AUTO, "Automatisch", host_is_auto(s_cs.host) ? "aktiv" : "", C_LISTEN, true);
    grp_end();
    if (link_discover_busy()) {
        busy_row("Suche NR_Com-Server ...");
    } else {
        s_nsrv = link_get_servers(s_srv, LINK_MAX_SRV);
        if (s_nsrv == 0) {
            s_ly += 20;
            gfx_text_box(&font_s, 0, s_ly, DISP_W, ALIGN_CENTER, "Kein Server gefunden", C_DIM);
            s_ly += 60;
        } else {
            sec("Gefunden");
            grp_begin();
        }
        for (int i = 0; i < s_nsrv; i++) {
            const link_server_t *v = &s_srv[i];
            const int h = 76;
            const bool cur = !strcmp(s_cs.host, v->ip) && s_cs.port == v->port;
            row_base(h, pressed(ID_SRV + i));
            if (gfx_visible(RX, s_ly, RW, h)) {
                char b[80];
                gfx_text_fit(&font_s, RX + 18, s_ly + 10, RW - 80, ALIGN_LEFT, v->name[0] ? v->name : v->ip, cur ? C_LISTEN : C_TEXT);
                snprintf(b, sizeof(b), "%.15s:%d%s%.31s", v->ip, v->port, v->project[0] ? " · " : "", v->project);
                gfx_text_fit(&font_xs, RX + 18, s_ly + 42, RW - 80, ALIGN_LEFT, b, C_DIM);
                if (cur) icon_check(RX + RW - 34, s_ly + h / 2, C_LISTEN);
                else icon_chevron(RX + RW - 26, s_ly + h / 2, C_FAINT, 1);
            }
            hit(ID_SRV + i, RX, s_ly, RW, h, H_BTN);
            row_next(h);
        }
        if (s_nsrv) grp_end();
        row_button(ID_REDISC, "Erneut suchen", C_SURF2, C_TEXT);
    }
    list_end();
}

// ---------------------------------------------------------------- Buttons: Tasten am Bodypack und Direkt-Knoepfe
static int dir_by_key(int k) { for (int i = 0; i < s_ndir; i++) if (s_dir[i].key == k) return i; return -1; }
static bool dir_complete(const link_direct_t *d)          // alle Felder bekannt (zum Aendern noetig)
{
    return d->nt >= 0 && d->reply >= 0 && d->isolate >= 0 && d->duck >= 0;
}

static const char *user_name(int id)
{
    for (int i = 0; i < s_nusers; i++) if (s_users[i].id == id) return s_users[i].name;
    return NULL;
}

static void de_targets_text(const link_direct_t *d, char *out, size_t max)
{
    out[0] = 0;
    if (d->nt < 0) { snprintf(out, max, "am PC festgelegt"); return; }
    if (d->nt == 0) { snprintf(out, max, "noch niemand"); return; }
    for (int i = 0; i < d->nt; i++) {
        const char *n = user_name(d->targets[i]);
        char t[40];
        if (n) snprintf(t, sizeof(t), "%s%s", i ? ", " : "", n);
        else snprintf(t, sizeof(t), "%s#%d", i ? ", " : "", d->targets[i]);
        strlcat(out, t, max);
    }
}

// Wer ist in einem Direkt-Knopf: Namen in hoechstens zwei Zeilen zu w Pixel, was nicht passt als "+2". Liefert die Zeilen.
typedef struct { char l[2][128]; } people_t;
static int wrap_names(const char *const *nm, int cnt, const font_t *f, int w, people_t *p)
{
    p->l[0][0] = p->l[1][0] = 0;
    int n = 0;
    for (int i = 0; i < cnt; i++) {
        char t[160], more[16] = "";
        const int rest = cnt - 1 - i;
        if (rest && n) snprintf(more, sizeof(more), " +%d", rest);
        else if (rest) snprintf(more, sizeof(more), ",");
        snprintf(t, sizeof(t), "%.110s%s%.31s", p->l[n], p->l[n][0] ? ", " : "", nm[i]);
        const size_t tl = strlen(t);
        strlcat(t, more, sizeof(t));
        if (p->l[n][0] && gfx_text_width(f, t) > w) {     // passt nicht mehr
            if (n) { snprintf(more, sizeof(more), " +%d", rest + 1); strlcat(p->l[1], more, sizeof(p->l[1])); break; }
            strlcat(p->l[0], ",", sizeof(p->l[0]));
            n = 1;
            i--;
            continue;
        }
        t[tl] = 0;
        snprintf(p->l[n], sizeof(p->l[n]), "%.127s", t);
    }
    return n + 1;
}

static int dir_people(const link_direct_t *d, const font_t *f, int w, people_t *p)
{
    const char *nm[LINK_DIRECT_TGT];
    p->l[0][0] = p->l[1][0] = 0;
    if (d->nt <= 0) { de_targets_text(d, p->l[0], sizeof(p->l[0])); return 1; }
    for (int i = 0; i < d->nt; i++) {
        nm[i] = user_name(d->targets[i]);
        if (nm[i]) continue;                              // Personenliste noch nicht da: nur die Anzahl
        snprintf(p->l[0], sizeof(p->l[0]), d->nt == 1 ? "1 Person" : "%d Personen", d->nt);
        return 1;
    }
    return wrap_names(nm, d->nt, f, w, p);
}

// Kanaele auf Taste k (1..9). NULL: keine, oder es liegt ein Direkt-Knopf darauf (der hat Vorrang)
static link_key_t *key_chans(int k)
{
    link_key_t *q = &s_key[k - 1];
    return s_key_ok && q->n > 0 && dir_by_key(k) < 0 ? q : NULL;
}

static int key_color(int k)                          // 0 = automatisch
{
    return s_key_ok ? clampi(s_key[k - 1].color, 0, NR_COL - 1) : 0;
}

static const link_channel_t *ch_by_id(int id)
{
    for (int i = 0; i < s_nch; i++) if (s_ch[i].id == id && !s_ch[i].direct) return &s_ch[i];
    return NULL;
}

static bool key_has(const link_key_t *q, int id)
{
    for (int i = 0; q && i < q->n; i++) if (q->id[i] == id) return true;
    return false;
}

// Die Namen dazu kommen aus der Personenliste des Servers: holen, solange die Seite "Buttons" offen ist und welche fehlen
static void keys_need_users(void)
{
    if (s_scr != SCR_KEYS || !com_online() || !s_dir_ok) return;
    bool miss = false;
    for (int i = 0; i < s_ndir; i++) for (int j = 0; j < s_dir[i].nt; j++) if (!user_name(s_dir[i].targets[j])) miss = true;
    if (!miss || (s_users_t && s_now - s_users_t < 30000000)) return;
    s_users_t = s_now;
    link_users_request();
}

static void row_check(int id, const char *label, const char *val, bool on)   // Auswahl mit Haken
{
    const int h = 76;
    row_base(h, pressed(id));
    if (gfx_visible(RX, s_ly, RW, h)) {
        if (on) gfx_circle(RX + 34, s_ly + h / 2, 14, C_ACCENT);
        else gfx_arc(RX + 34, s_ly + h / 2, 13, 2.4f, 0, 360, C_FAINT);
        if (on) icon_check(RX + 34, s_ly + h / 2, C_BLACK);
        const int lw = gfx_text_width(&font_s, label);
        gfx_text_fit(&font_s, RX + 60, s_ly + (h - font_s.line_h) / 2, RW - 80, ALIGN_LEFT, label, C_TEXT);
        if (val && val[0])
            gfx_text_fit(&font_xs, RX + 72 + lw, s_ly + (h - font_xs.line_h) / 2, RW - 90 - lw, ALIGN_RIGHT, val, C_DIM);
    }
    hit(id, RX, s_ly, RW, h, H_BTN);
    row_next(h);
}

static void row_key(int k)                            // eine Taste am Bodypack: was liegt darauf
{
    const int i = dir_by_key(k), id = ID_KEY_ROW + k, tw = RW - 90 - 120;
    const link_key_t *q = key_chans(k);
    const bool used = i >= 0 || q, toggle = i >= 0 ? s_dir[i].toggle : q && q->toggle;
    const bool act = i >= 0 ? s_dir[i].active : q && q->active;
    const char *title = "", *nm[LINK_KEY_CH];
    char tb[32];
    people_t p;
    int lines = 1;
    if (i >= 0) {
        title = s_dir[i].name;
        lines = dir_people(&s_dir[i], &font_xs, tw, &p);
    } else if (q) {                                       // Kanaele: Name bzw. "3 Kanäle", darunter welche
        char away[LINK_KEY_CH][40];
        for (int j = 0; j < q->n; j++) {
            const link_channel_t *c = ch_by_id(q->id[j]);
            snprintf(away[j], sizeof(away[j]), c && c->joined ? "%.23s" : "%.23s (aus)", c ? c->name : "?");
            nm[j] = away[j];
        }
        if (q->n == 1) snprintf(tb, sizeof(tb), "Kanal");
        else snprintf(tb, sizeof(tb), "%d Kanäle", q->n);
        title = tb;
        lines = wrap_names(nm, q->n, &font_xs, tw, &p);
    }
    const int h = lines > 1 ? 106 : 84;
    row_base(h, pressed(id));
    if (gfx_visible(RX, s_ly, RW, h)) {
        const int cx = RX + 40, cy = s_ly + h / 2;
        const color_t on = i >= 0 ? C_DIRECT : C_TALK;
        const int col = used ? key_color(k) : 0;          // eigene LED-Farbe: der Kreis zeigt sie
        const bool light = !act && (col ? col != 2 && col != 7 && col != 8 : q != NULL);
        gfx_circle(cx, cy, 23, act ? on : col ? KEY_COL[col].c : i >= 0 ? C_DIRECT_BG : q ? C_ACCENT : C_SURF3);
        char n[4];
        snprintf(n, sizeof(n), "%d", k);
        gfx_text_box(&font_m, cx - 23, cy - font_m.line_h / 2, 46, ALIGN_CENTER, n, light ? C_BLACK : C_TEXT);
        if (used) {                                       // Name und Inhalt; eine unbelegte Taste bleibt leer
            gfx_text_fit(&font_s, RX + 76, s_ly + 12, tw, ALIGN_LEFT, title, C_TEXT);
            for (int z = 0; z < 2; z++)
                gfx_text_fit(&font_xs, RX + 76, s_ly + 46 + z * 22, tw, ALIGN_LEFT, p.l[z], i >= 0 ? C_DIRECT : C_ACCENT);
            // rechts: auf dem Display ausloesen (wie die Taste)
            const int bx = RX + RW - 16 - 100, by = cy - 28;
            gfx_rrect(bx, by, 100, 56, 14, act ? on : pressed(ID_KEY_CALL + k) ? C_SURF3 : C_SURF2);
            gfx_text_box(&font_xs, bx, by + (56 - font_xs.line_h) / 2, 100, ALIGN_CENTER,
                         toggle ? (act ? "AUS" : "EIN") : i >= 0 ? "RUFEN" : "TALK", C_TEXT);
        } else {
            icon_chevron(RX + RW - 26, cy, C_FAINT, 1);
        }
    }
    hit(id, RX, s_ly, used ? RW - 132 : RW, h, H_BTN);
    if (used) hit(ID_KEY_CALL + k, RX + RW - 132, s_ly, 132, h, toggle ? H_BTN : H_PRESS);
    row_next(h);
}

static void row_dir(int i)                            // ein Direkt-Knopf: Name, wer drin ist, Taste
{
    const link_direct_t *d = &s_dir[i];
    const int id = ID_DIR_ROW + i, tw = RW - 18 - 44 - 160;
    people_t p;
    const int h = dir_people(d, &font_xs, tw, &p) > 1 ? 106 : 84;
    row_base(h, pressed(id));
    if (gfx_visible(RX, s_ly, RW, h)) {
        char b[32];
        if (d->key > 0) snprintf(b, sizeof(b), "%sTaste %d", d->active ? "aktiv · " : "", d->key);
        else snprintf(b, sizeof(b), "%skeine Taste", d->active ? "aktiv · " : "");
        const int bw = gfx_text_width(&font_xs, b);
        gfx_text_fit(&font_s, RX + 18, s_ly + 12, tw, ALIGN_LEFT, d->name, C_TEXT);
        for (int z = 0; z < 2; z++) gfx_text_fit(&font_xs, RX + 18, s_ly + 46 + z * 22, tw, ALIGN_LEFT, p.l[z], C_DIRECT);
        gfx_text(&font_xs, RX + RW - 44 - bw, s_ly + (h - font_xs.line_h) / 2, b, d->active ? C_DIRECT : C_DIM);
        icon_chevron(RX + RW - 26, s_ly + h / 2, C_FAINT, 1);
    }
    hit(id, RX, s_ly, RW, h, H_BTN);
    row_next(h);
}

static void draw_keys(void)
{
    list_begin(CY, CH);
    if (!com_online()) {
        sec("Buttons");
        grp_begin();
        row_info("Server", "nicht verbunden", C_WARN);
        grp_end();
        list_end();
        return;
    }
    sec("Tasten am Bodypack");
    grp_begin();
    for (int k = 1; k <= NR_KEYS; k++) row_key(k);
    grp_end();
    sec("Direkt-Knöpfe");
    grp_begin();
    if (!s_dir_ok) {
        row_info("Server", "kann das noch nicht", C_WARN);
    } else {
        for (int i = 0; i < s_ndir; i++) row_dir(i);
        if (s_ndir < LINK_MAX_DIRECT) row_value(ID_DIR_NEW, "Neuer Direkt-Knopf", "+", C_ACCENT, true);
    }
    grp_end();
    list_end();
}

static void row_color(bool direct)                    // LED-Farbe der Taste: zwei Reihen Farbpunkte
{
    const int h = 194, cw = (RW - 28) / 5, cur = key_color(s_ksel_key);
    row_base(h, false);
    const bool vis = gfx_visible(RX, s_ly, RW, h);
    if (vis) {
        gfx_text(&font_s, RX + 18, s_ly + 14, "LED-Farbe", C_DIM);
        gfx_text_fit(&font_s, RX + 160, s_ly + 14, RW - 178, ALIGN_RIGHT, KEY_COL[cur].n, C_TEXT);
    }
    for (int i = 0; i < NR_COL; i++) {
        const int x = RX + 14 + (i % 5) * cw, y = s_ly + 48 + (i / 5) * 70, cx = x + cw / 2, cy = y + 35;
        const color_t c = i ? KEY_COL[i].c : KEY_COL[direct ? 8 : 7].c;
        if (vis) {
            if (i == cur) gfx_circle(cx, cy, 31, C_TEXT);
            if (i == cur || pressed(ID_KSEL_COL + i)) gfx_circle(cx, cy, 28, C_SURF);
            gfx_circle(cx, cy, 25, c);
            if (!i) gfx_text_box(&font_xs, x, cy - font_xs.line_h / 2, cw, ALIGN_CENTER, "Auto", C_TEXT);
        }
        hit(ID_KSEL_COL + i, x, y, cw, 70, H_BTN);
    }
    row_next(h);
}

// Kanaele zur Auswahl fuer die Taste: alle, in denen ich bin, dazu schon gewaehlte, die ich inzwischen verlassen habe
static int s_kch[LINK_MAX_CH + LINK_KEY_CH], s_nkch;
static void ksel_channels(void)
{
    const link_key_t *q = key_chans(s_ksel_key);
    s_nkch = 0;
    for (int i = 0; i < s_nch; i++)
        if (!s_ch[i].direct && s_ch[i].id >= 0 && (s_ch[i].joined || key_has(q, s_ch[i].id))) s_kch[s_nkch++] = s_ch[i].id;
    for (int i = 0; q && i < q->n; i++) if (!ch_by_id(q->id[i])) s_kch[s_nkch++] = q->id[i];
}

static void draw_ksel(void)
{
    char b[40];
    snprintf(b, sizeof(b), "Taste %d belegen", s_ksel_key);
    draw_bar(b);
    list_begin(CY + BAR_H, DISP_H - CY - BAR_H);
    const int cur = dir_by_key(s_ksel_key);
    const link_key_t *q = key_chans(s_ksel_key);
    sec("In Kanäle sprechen (mehrere möglich)");
    ksel_channels();
    grp_begin();
    if (!s_key_ok) row_info("Funk-Modul (C5)", "Update nötig", C_WARN);
    else if (!s_nkch) row_info("Kanäle", "du bist in keinem", C_DIM);
    else for (int i = 0; i < s_nkch; i++) {
        const link_channel_t *c = ch_by_id(s_kch[i]);
        row_check(ID_KSEL_CH + i, c ? c->name : "?", !c ? "gibt es nicht mehr" : c->joined ? "" : "nicht betreten", key_has(q, s_kch[i]));
    }
    grp_end();
    if (q) {
        static const char *const MODES[2] = { "Halten", "Umschalten" };
        row_seg(ID_KSEL_MODE, "Beim Drücken", MODES, 2, q->toggle);
    }
    if (s_key_ok && (cur >= 0 || q)) row_color(cur >= 0);
    sec("Oder direkt rufen");
    grp_begin();
    for (int i = 0; i < s_ndir; i++) {
        if (s_dir[i].key > 0 && s_dir[i].key != s_ksel_key) snprintf(b, sizeof(b), "jetzt auf Taste %d", s_dir[i].key);
        else snprintf(b, sizeof(b), "%s", s_dir[i].toggle ? "umschalten" : "halten");
        row_check(ID_KSEL + 1 + i, s_dir[i].name, b, cur == i);
    }
    if (!s_dir_ok) row_info("Server", "kann das noch nicht", C_WARN);
    else if (s_ndir < LINK_MAX_DIRECT) row_value(ID_DIR_NEW, "Neuer Direkt-Knopf", "+", C_ACCENT, true);
    grp_end();
    if (cur >= 0 || q) row_button(ID_KSEL, "Taste leeren", C_SURF2, C_TEXT);
    list_end();
}

static void draw_dedit(void)
{
    char b[96];
    const bool neu = s_de.id == 0, full = neu || dir_complete(&s_de);
    draw_bar(neu ? "Neuer Direkt-Knopf" : s_de.name);
    list_begin(CY + BAR_H, DISP_H - CY - BAR_H);
    if (!full) {
        grp_begin();
        row_info("Hinweis", "Ändern nur am PC (Server-Update nötig)", C_WARN);
        grp_end();
    }
    grp_begin();
    row_value(ID_DE_NAME, "Name", s_de.name[0] ? s_de.name : "eingeben", s_de.name[0] ? C_ACCENT : C_WARN, true);
    de_targets_text(&s_de, b, sizeof(b));
    row_value(ID_DE_USERS, "Personen", b, s_de.nt > 0 ? C_ACCENT : C_WARN, true);
    grp_end();
    static const char *const MODES[2] = { "Halten", "Umschalten" };
    row_seg(ID_DE_MODE, "Modus", MODES, 2, s_de.toggle);
    static const char *const KEYS[9] = { "keine", "1", "2", "3", "4", "5", "6", "7", "8" };
    row_seg(ID_DE_KEY, "Taste am Bodypack", KEYS, NR_KEYS + 1, s_de.key <= NR_KEYS ? s_de.key : -1);
    grp_begin();
    row_toggle(ID_DE_REPLY, "Gerufene dürfen antworten", s_de.reply != 0);
    row_toggle(ID_DE_ISO, "Ich höre nur die Verbindung", s_de.isolate != 0);
    grp_end();
    snprintf(b, sizeof(b), "%d %%", s_de.duck < 0 ? 30 : s_de.duck);
    row_step(ID_DE_DUCK_DEC, ID_DE_DUCK_INC, "Andere Kanäle beim Gerufenen", b);
    s_ly += 6;
    s_area = (rect_t){ RX, s_ly, RW, 72 };
    button(ID_DE_SAVE, RX, s_ly, RW, 72, "Speichern", &font_m, full ? C_ACCENT : C_SURF2, full ? C_BLACK : C_FAINT);
    s_ly += 82;
    if (!neu) {
        const bool arm = s_now < s_de_del_arm;
        s_area = (rect_t){ RX, s_ly, RW, 72 };
        button(ID_DE_DEL, RX, s_ly, RW, 72, arm ? "Wirklich löschen? Nochmal tippen" : "Löschen", &font_m,
               arm ? C_TALK : C_SURF2, arm ? C_TEXT : C_TALK);
        s_ly += 82;
    }
    list_end();
}

static bool de_has_target(int id)
{
    for (int i = 0; i < s_de.nt; i++) if (s_de.targets[i] == id) return true;
    return false;
}

static void draw_dusers(void)
{
    char b[40];
    draw_bar("Personen");
    list_begin(CY + BAR_H, DISP_H - CY - BAR_H);
    if (s_nusers < 0) {
        busy_row("Lade Personenliste ...");
    } else if (!s_users_ok) {
        grp_begin();
        row_info("Personenliste", "nicht verfügbar", C_WARN);
        row_value(ID_DU_RELOAD, "Nochmal laden", "", C_DIM, true);
        grp_end();
    } else if (s_nusers == 0) {
        grp_begin();
        row_info("Personen", "keine anderen im Projekt", C_DIM);
        grp_end();
    } else {
        snprintf(b, sizeof(b), "%d von höchstens %d gewählt", s_de.nt < 0 ? 0 : s_de.nt, LINK_DIRECT_TGT);
        sec(b);
        grp_begin();
        for (int i = 0; i < s_nusers; i++) row_check(ID_USER + i, s_users[i].name, "", de_has_target(s_users[i].id));
        grp_end();
    }
    list_end();
}

static void de_open(const link_direct_t *d, int key)  // Knopf bearbeiten (d = NULL: neu, key = vorbelegte Taste)
{
    if (d) s_de = *d;
    else {
        memset(&s_de, 0, sizeof(s_de));
        s_de.reply = 1;
        s_de.isolate = 1;
        s_de.duck = 30;
        s_de.key = key;
    }
    s_de_del_arm = 0;
    if (s_nusers <= 0 || !s_users_ok) link_users_request();
    s_scroll[SCR_DEDIT] = 0;
    go(SCR_DEDIT);
}

static void key_clear_chans(int k)                   // Kanaele von der Taste nehmen (sie bekommt einen Direkt-Knopf bzw. nichts)
{
    if (k < 1 || k > LINK_MAX_KEYS || !s_key[k - 1].n) return;
    s_key[k - 1].n = 0;                               // die LED-Farbe gehoert zur Taste und bleibt
    s_key[k - 1].toggle = s_key[k - 1].active = false;
    link_key_set(k, &s_key[k - 1]);
}

static void ksel_pick(int j)                         // Taste s_ksel_key: 0 = leeren, sonst Direkt-Knopf j - 1 darauf legen
{
    const int k = s_ksel_key, cur = dir_by_key(k);
    if (j - 1 >= s_ndir) return;
    s_free_until = 0;
    key_clear_chans(k);
    if (j == 0) {
        if (cur >= 0) link_direct_key(s_dir[cur].id, 0);
        if (key_color(k)) { s_key[k - 1].color = 0; link_key_color(k, 0); }   // leer = auch die Farbe wieder automatisch
    } else if (s_dir[j - 1].key != k) {
        link_direct_key(s_dir[j - 1].id, k);          // der alte Knopf verliert sie am Server
    }
    s_key_hold = s_now + 1000000;
    go(SCR_KEYS);
    if (j ? s_dir[j - 1].key != k : cur >= 0) toast("Wird gespeichert ...");
}

static void ksel_channel(int id)                     // Kanal auf der Taste an- bzw. abwaehlen, gilt sofort
{
    const int k = s_ksel_key, cur = dir_by_key(k);
    link_key_t *q = &s_key[k - 1];
    if (cur >= 0) {                                   // bisher ein Direkt-Knopf: der gibt die Taste ab
        link_direct_key(s_dir[cur].id, 0);
        s_free_id = s_dir[cur].id;
        s_free_key = k;
        s_free_until = s_now + 4000000;
        s_dir[cur].key = 0;
        q->n = 0;
        q->toggle = false;
    }
    if (key_has(q, id)) {
        int n = 0;
        for (int i = 0; i < q->n; i++) if (q->id[i] != id) q->id[n++] = q->id[i];
        q->n = n;
    } else if (q->n < LINK_KEY_CH) {
        q->id[q->n++] = id;
    } else {
        toast("Höchstens 8 Kanäle je Taste");
        return;
    }
    q->active = false;
    link_key_set(k, q);
    s_key_hold = s_now + 1000000;
    inval_content();
}

static void de_save(void)
{
    if (s_de.id && !dir_complete(&s_de)) { toast("Ändern nur am PC (Server-Update nötig)"); return; }
    if (!s_de.name[0]) { toast("Bitte einen Namen eingeben"); return; }
    if (s_de.nt <= 0) { toast("Bitte mindestens eine Person wählen"); return; }
    if (s_de.key > 0) key_clear_chans(s_de.key);
    link_direct_save(&s_de);
    go(SCR_KEYS);
    toast("Wird gespeichert ...");
}

// ---------------------------------------------------------------- Texteingabe mit Bildschirmtastatur
enum { K_SHIFT = 1, K_BKSP, K_MODE, K_MODE2, K_SPACE, K_OK };
enum { KB_FULL, KB_DIGITS };
enum { TX_WIFI_PASS, TX_COM_HOST, TX_COM_PORT, TX_COM_PIN, TX_LOGIN_PW, TX_PROF_NAME, TX_PROF_PIN, TX_PROF_PW, TX_DE_NAME };
typedef struct { short x, y, w, h; int code; } kbkey_t;

#define KB_ROWS 4
#define KB_PITCH 68
#define KB_Y (DISP_H - KB_ROWS * KB_PITCH - 4)

static struct {
    char title[48];
    char buf[65];
    int  max, mode, target, layer;
    bool shift;
    bool mask;                   // Passwort: Punkte statt Zeichen (das zuletzt getippte kurz sichtbar)
    int64_t t_type;              // wann zuletzt getippt
    screen_t back;
    int  hot;                    // Index der beruehrten Taste, -1 = keine
    int64_t t_hot, t_rep;
} s_tx;
static kbkey_t s_keys[44];
static int s_nkeys;

static void kb_add(int x, int row, int w, int code)
{
    s_keys[s_nkeys++] = (kbkey_t){ (short)x, (short)(KB_Y + row * KB_PITCH), (short)w, (short)KB_PITCH, code };
}

static void kb_build(void)
{
    s_nkeys = 0;
    if (s_tx.mode == KB_DIGITS) {
        for (int i = 0; i < 9; i++) kb_add((i % 3) * 160, i / 3, 160, '1' + i);
        kb_add(0, 3, 160, K_BKSP);
        kb_add(160, 3, 160, '0');
        kb_add(320, 3, 160, K_OK);
        return;
    }
    static const char *const L[3][3] = {
        { "qwertzuiop", "asdfghjkl", "yxcvbnm" },
        { "1234567890", "@#$_&-+()/", "*\"':;!?" },
        { "~`|^=%{}[]", "<>\\,.:;!?'", "*\"&@#$%" },
    };
    const int ly = s_tx.layer;
    for (int r = 0; r < 3; r++) {
        const char *k = L[ly][r];
        const int n = (int)strlen(k), x0 = r == 2 ? 72 : (DISP_W - n * 48) / 2;
        if (r == 2) kb_add(0, 2, 72, ly == 0 ? K_SHIFT : K_MODE2);
        for (int i = 0; i < n; i++) {
            int ch = k[i];
            if (ly == 0 && s_tx.shift) ch -= 32;
            kb_add(x0 + i * 48, r, 48, ch);
        }
        if (r == 2) kb_add(408, 2, 72, K_BKSP);
    }
    kb_add(0, 3, 96, K_MODE);
    kb_add(96, 3, 48, ly == 0 ? '-' : ',');
    kb_add(144, 3, 192, K_SPACE);
    kb_add(336, 3, 48, '.');
    kb_add(384, 3, 96, K_OK);
}

static int kb_key_at(int x, int y)
{
    for (int i = 0; i < s_nkeys; i++) {
        const kbkey_t *k = &s_keys[i];
        if (x >= k->x && x < k->x + k->w && y >= k->y && y < k->y + k->h) return i;
    }
    return -1;
}

static void text_open(const char *title, const char *init, int max, int mode, int target, screen_t back)
{
    snprintf(s_tx.title, sizeof(s_tx.title), "%s", title);
    snprintf(s_tx.buf, sizeof(s_tx.buf), "%s", init);
    s_tx.max = max > 64 ? 64 : max;
    s_tx.mode = mode;
    s_tx.target = target;
    s_tx.back = back;
    s_tx.layer = 0;
    s_tx.shift = false;
    s_tx.mask = target == TX_LOGIN_PW || target == TX_PROF_PW;
    s_tx.t_type = 0;
    s_tx.hot = -1;
    kb_build();
    go(SCR_TEXT);
}

static void text_finish(bool ok)
{
    if (ok) {
        char m[64];
        switch (s_tx.target) {
        case TX_WIFI_PASS:
            link_wifi(s_wifi_sel, s_tx.buf);
            snprintf(m, sizeof(m), "Verbinde mit %.30s", s_wifi_sel);
            go(SCR_NET);
            toast(m);
            return;
        case TX_COM_HOST: snprintf(s_cs.host, sizeof(s_cs.host), "%.47s", s_tx.buf[0] ? s_tx.buf : "auto"); break;
        case TX_COM_PORT: s_cs.port = clampi(atoi(s_tx.buf), 1, 65535); break;
        case TX_COM_PIN:  snprintf(s_cs.pin, sizeof(s_cs.pin), "%.15s", s_tx.buf); break;
        case TX_LOGIN_PW:
            if (!s_tx.buf[0]) { toast("Kein Passwort eingegeben"); return; }
            link_login(s_c5.com_pin, s_tx.buf);
            s_pin_wait = true;
            s_pin_t = s_now;
            go(SCR_HOME);
            return;
        case TX_PROF_NAME:
            if (!s_tx.buf[0]) { toast("Der Name darf nicht leer sein"); return; }
            link_profile("name", s_tx.buf);
            go(SCR_PROFILE);
            toast("Wird gespeichert ...");
            return;
        case TX_PROF_PIN:
            if (strlen(s_tx.buf) < PIN_MIN) { toast("Die PIN hat 4 bis 8 Ziffern"); return; }
            link_profile("pin", s_tx.buf);
            go(SCR_PROFILE);
            toast("Wird gespeichert ...");
            return;
        case TX_DE_NAME:
            snprintf(s_de.name, sizeof(s_de.name), "%.24s", s_tx.buf);
            go(SCR_DEDIT);
            return;
        case TX_PROF_PW:
            if (strlen(s_tx.buf) < 4) { toast("Mindestens 4 Zeichen"); return; }
            link_profile("password", s_tx.buf);
            go(SCR_PROFILE);
            toast("Wird gespeichert ...");
            return;
        }
        cs_apply();
        go(s_tx.back);
        toast("Gespeichert");
        return;
    }
    go(s_tx.back);
}

static void kb_inval_key(int i)
{
    if (i < 0 || i >= s_nkeys) return;
    const kbkey_t *k = &s_keys[i];
    gfx_invalidate(k->x - 20, k->y - 100, k->w + 40, k->h + 102);
}

static void kb_apply(int i)
{
    if (i < 0 || i >= s_nkeys) return;
    const int code = s_keys[i].code;
    size_t n = strlen(s_tx.buf);
    switch (code) {
    case K_OK: text_finish(true); return;
    case K_SHIFT: s_tx.shift = !s_tx.shift; kb_build(); break;
    case K_MODE: s_tx.layer = s_tx.layer == 0 ? 1 : 0; s_tx.shift = false; kb_build(); break;
    case K_MODE2: s_tx.layer = s_tx.layer == 1 ? 2 : 1; kb_build(); break;
    case K_BKSP:
        while (n > 0 && ((uint8_t)s_tx.buf[n - 1] & 0xC0) == 0x80) n--;      // UTF-8-Folgebytes
        if (n > 0) n--;
        s_tx.buf[n] = 0;
        break;
    default:
        if ((int)n < s_tx.max) {
            s_tx.buf[n] = code == K_SPACE ? ' ' : (char)code;
            s_tx.buf[n + 1] = 0;
            s_tx.t_type = s_now;
        }
        if (s_tx.shift) { s_tx.shift = false; kb_build(); }
        break;
    }
    inval_content();
}

static void draw_text(void)
{
    draw_bar(s_tx.title);
    // Eingabefeld
    const int fy = CY + BAR_H + 16, fh = 76;
    if (gfx_visible(RX, fy, RW, fh + 40)) {
        gfx_rrect_frame(RX, fy, RW, fh, 18, 2, C_ACCENT, C_SURF);
        char shown[66];
        if (s_tx.mask) {                                  // Passwort: '*' je Zeichen, das letzte 1 s lang lesbar
            size_t n = 0, len = strlen(s_tx.buf);
            const bool last = s_now - s_tx.t_type < 1000000;
            for (size_t i = 0; i < len && n < sizeof(shown) - 1; i++) {
                if (((uint8_t)s_tx.buf[i] & 0xC0) == 0x80) continue;
                shown[n++] = last && i == len - 1 ? s_tx.buf[i] : '*';
            }
            shown[n] = 0;
        } else snprintf(shown, sizeof(shown), "%s", s_tx.buf);
        const int tw = gfx_text_width(&font_m, shown), room = RW - 44;
        const int tx = tw > room ? RX + 22 + room - tw : RX + 22;                // langer Text: das Ende zeigen
        gfx_clip(RX + 14, fy, RW - 28, fh);
        gfx_text(&font_m, tx, fy + (fh - font_m.line_h) / 2, shown, C_TEXT);
        if ((s_now / 500000) % 2 == 0) gfx_fill_rect(tx + tw + 3, fy + 20, 3, fh - 40, C_ACCENT);
        gfx_clip_none();
        char b[40];
        snprintf(b, sizeof(b), "%d von %d Zeichen", (int)strlen(s_tx.buf), s_tx.max);
        gfx_text_box(&font_xs, RX, fy + fh + 10, RW - 8, ALIGN_RIGHT, b, C_FAINT);
        if (s_tx.target == TX_COM_HOST) gfx_text(&font_xs, RX + 8, fy + fh + 10, "leer = automatisch", C_FAINT);
    }
    anim(RX, fy, RW, fh);
    // Tasten
    for (int i = 0; i < s_nkeys; i++) {
        const kbkey_t *k = &s_keys[i];
        if (!gfx_visible(k->x, k->y, k->w, k->h)) continue;
        const bool hot = i == s_tx.hot, ch = k->code > K_OK;
        const int x = k->x + 3, y = k->y + 4, w = k->w - 6, h = k->h - 8, cx = x + w / 2, cy = y + h / 2;
        color_t bg = ch ? C_SURF2 : C_SURF, fg = C_TEXT;
        if (k->code == K_OK) { bg = C_ACCENT; fg = C_BLACK; }
        if (k->code == K_SHIFT && s_tx.shift) { bg = C_TEXT; fg = C_BLACK; }
        if (hot) bg = k->code == K_OK ? C_TEXT : C_SURF3;
        gfx_rrect(x, y, w, h, 12, bg);
        char t[8] = { 0 };
        switch (k->code) {
        case K_SHIFT:
            gfx_line(cx, cy - 10, cx - 10, cy + 1, 3, fg);
            gfx_line(cx, cy - 10, cx + 10, cy + 1, 3, fg);
            gfx_line(cx, cy - 8, cx, cy + 11, 3, fg);
            break;
        case K_BKSP:
            gfx_line(cx - 14, cy, cx + 12, cy, 3, fg);
            gfx_line(cx - 14, cy, cx - 6, cy - 8, 3, fg);
            gfx_line(cx - 14, cy, cx - 6, cy + 8, 3, fg);
            break;
        case K_MODE:  gfx_text_box(&font_xs, x, cy - font_xs.line_h / 2, w, ALIGN_CENTER, s_tx.layer == 0 ? "?123" : "ABC", fg); break;
        case K_MODE2: gfx_text_box(&font_xs, x, cy - font_xs.line_h / 2, w, ALIGN_CENTER, s_tx.layer == 1 ? "=\\<" : "?123", fg); break;
        case K_SPACE: gfx_rrect(cx - 40, cy + 8, 80, 4, 2, C_DIM); break;
        case K_OK:    gfx_text_box(&font_m, x, cy - font_m.line_h / 2, w, ALIGN_CENTER, "OK", fg); break;
        default:
            t[0] = (char)k->code;
            gfx_text_box(s_tx.mode == KB_DIGITS ? &font_l : &font_m, x,
                         cy - (s_tx.mode == KB_DIGITS ? font_l.line_h : font_m.line_h) / 2, w, ALIGN_CENTER, t, fg);
            break;
        }
    }
    // beruehrte Taste gross ueber dem Finger
    if (s_tx.hot >= 0 && s_tx.hot < s_nkeys && s_keys[s_tx.hot].code > K_OK && s_tx.mode != KB_DIGITS) {
        const kbkey_t *k = &s_keys[s_tx.hot];
        const int px = clampi(k->x + k->w / 2 - 40, 2, DISP_W - 82), py = k->y - 92;
        char t[2] = { (char)k->code, 0 };
        gfx_rrect(px - 2, py - 2, 84, 92, 18, C_BG);
        gfx_rrect(px, py, 80, 88, 16, C_TEXT);
        gfx_text_box(&font_xl, px, py + (88 - font_xl.line_h) / 2, 80, ALIGN_CENTER, t, C_BLACK);
    }
}

// ---------------------------------------------------------------- Testbild, Touch-Test, Update
static int s_tt_x = -1, s_tt_y = -1, s_tt_n;

static void draw_test(void)
{
    static const color_t bars[8] = { RGB(255, 255, 255), RGB(255, 255, 0), RGB(0, 255, 255), RGB(0, 255, 0),
                                     RGB(255, 0, 255), RGB(255, 0, 0), RGB(0, 0, 255), RGB(0, 0, 0) };
    for (int i = 0; i < 8; i++) gfx_fill_rect(i * 60, 0, 60, 300, bars[i]);
    for (int x = 0; x < DISP_W; x += 2) {                 // Verlaeufe: Rot, Gruen, Blau, Grau
        const int v = x * 255 / (DISP_W - 1);
        gfx_fill_rect(x, 300, 2, 50, RGB(v, 0, 0));
        gfx_fill_rect(x, 350, 2, 50, RGB(0, v, 0));
        gfx_fill_rect(x, 400, 2, 50, RGB(0, 0, v));
        gfx_fill_rect(x, 450, 2, 50, RGB(v, v, v));
    }
    gfx_fill_rect(0, 500, DISP_W, 140, C_BLACK);
    for (int x = 0; x < DISP_W; x += 4) gfx_fill_rect(x, 500, 2, 30, C_TEXT);     // feine Streifen
    gfx_fill_rect(0, 0, DISP_W, 1, RGB(255, 0, 0));       // Rand: alle vier Kanten muessen sichtbar sein
    gfx_fill_rect(0, DISP_H - 1, DISP_W, 1, RGB(255, 0, 0));
    gfx_fill_rect(0, 0, 1, DISP_H, RGB(255, 0, 0));
    gfx_fill_rect(DISP_W - 1, 0, 1, DISP_H, RGB(255, 0, 0));
    gfx_text_box(&font_m, 0, 548, DISP_W, ALIGN_CENTER, "480 x 640 · oben ist hier", C_TEXT);
    gfx_text_box(&font_s, 0, 590, DISP_W, ALIGN_CENTER, "Tippen: zurück", C_DIM);
    s_area = (rect_t){ 0, 0, DISP_W, DISP_H };
    hit(ID_ANY, 0, 0, DISP_W, DISP_H, H_BTN);
}

static void draw_touchtest(void)
{
    char b[48];
    draw_bar("Touch-Test");
    gfx_text_box(&font_s, 0, CY + BAR_H + 8, DISP_W, ALIGN_CENTER, "Display berühren: das Kreuz muss unter dem Finger sein", C_DIM);
    for (int i = 0; i < 4; i++) {                         // Zielmarken in den Ecken
        const int x = i & 1 ? DISP_W - 30 : 30, y = i & 2 ? DISP_H - 30 : CY + BAR_H + 70;
        gfx_arc(x, y, 14, 2, 0, 360, C_FAINT);
        gfx_circle(x, y, 3, C_FAINT);
    }
    if (s_tt_x >= 0) {
        gfx_fill_rect(0, s_tt_y, DISP_W, 1, C_ACCENT);
        gfx_fill_rect(s_tt_x, CY + BAR_H, 1, DISP_H, C_ACCENT);
        gfx_arc(s_tt_x, s_tt_y, 22, 3, 0, 360, C_ACCENT);
        snprintf(b, sizeof(b), "x %d   y %d", s_tt_x, s_tt_y);
        gfx_text_box(&font_l, 0, 320, DISP_W, ALIGN_CENTER, b, C_TEXT);
    }
    snprintf(b, sizeof(b), "%d Berührungen", s_tt_n);
    gfx_text_box(&font_s, 0, 370, DISP_W, ALIGN_CENTER, b, C_DIM);
}

static void draw_ota(void)
{
    const int p = upd_progress();
    gfx_fill_rect(0, 0, DISP_W, DISP_H, C_BG);
    gfx_text_box(&font_l, 0, 200, DISP_W, ALIGN_CENTER, p == -2 ? "Update fehlgeschlagen" : "Update läuft", p == -2 ? C_TALK : C_TEXT);
    if (p >= 0) {
        char b[16];
        gfx_rrect(40, 280, DISP_W - 80, 20, 10, C_SURF2);
        gfx_rrect(40, 280, clampi((DISP_W - 80) * p / 100, 20, DISP_W - 80), 20, 10, C_ACCENT);
        snprintf(b, sizeof(b), "%d %%", p);
        gfx_text_box(&font_xl, 0, 330, DISP_W, ALIGN_CENTER, b, C_TEXT);
        gfx_text_box(&font_s, 0, 420, DISP_W, ALIGN_CENTER, "Nicht ausschalten.", C_DIM);
        gfx_text_box(&font_s, 0, 450, DISP_W, ALIGN_CENTER, ota_progress() >= 0 ? "Das Display startet danach neu." : "Das Bodypack startet danach neu.", C_DIM);
    } else {
        gfx_text_fit(&font_s, 20, 270, DISP_W - 40, ALIGN_CENTER, ota_message(), C_WARN);
        s_area = (rect_t){ 0, 0, DISP_W, DISP_H };
        button(ID_OTA_OK, DISP_W / 2 - 110, 340, 220, 68, "OK", &font_m, C_ACCENT, C_BLACK);
    }
}

// ---------------------------------------------------------------- Drehgeber-Auswahl (Rahmen)
static void frame(int x, int y, int w, int h, int r, float t, color_t c)   // nur der Rand, Inhalt bleibt
{
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    const int ti = (int)(t + 0.5f), o = ti / 2;
    gfx_fill_rect(x + r, y - o, w - 2 * r, ti, c);
    gfx_fill_rect(x + r, y + h - o, w - 2 * r, ti, c);
    gfx_fill_rect(x - o, y + r, ti, h - 2 * r, c);
    gfx_fill_rect(x + w - o, y + r, ti, h - 2 * r, c);
    gfx_arc(x + r, y + r, r, t, 180, 270, c);
    gfx_arc(x + w - r, y + r, r, t, 270, 360, c);
    gfx_arc(x + w - r, y + h - r, r, t, 0, 90, c);
    gfx_arc(x + r, y + h - r, r, t, 90, 180, c);
}

static bool kf_uses_channels(void) { return s_scr == SCR_HOME && com_online(); }   // dort waehlt er Kanaele
static bool kf_on_tab(void) { return s_kf_show && s_kf_id > ID_TAB && s_kf_id < ID_TAB + tab_count(); }  // Rahmen auf der Leiste

static const hit_t *nav_find(int id, int *idx)
{
    for (int i = 0; i < s_nnav; i++) if (s_nav[i].id == id) { if (idx) *idx = i; return &s_nav[i]; }
    return NULL;
}

static rect_t kf_rect(const hit_t *h)              // was eingerahmt wird: Regler mit Beschriftung, sonst die Flaeche
{
    if (h->kind == H_SLIDER && h->area.w > 0) return h->area;
    return h->r;
}

static void draw_kfocus(void)
{
    if (!s_kf_show) return;
    if (s_scr == SCR_TEXT) {
        if (s_kf_key >= 0 && s_kf_key < s_nkeys) {
            const kbkey_t *k = &s_keys[s_kf_key];
            frame(k->x + 2, k->y + 3, k->w - 4, k->h - 6, 12, 3, C_ACCENT);
        }
        return;
    }
    if (kf_uses_channels() && !kf_on_tab()) return;   // Kanaele: blauer Rand der Kachel bzw. Teilnehmeransicht
    if (s_collect && !nav_find(s_kf_id, NULL)) {   // nichts (mehr) ausgewaehlt: erste Flaeche ausser "zurueck"
        s_kf_id = 0;
        for (int i = 0; i < s_nnav; i++) if (s_nav[i].id != ID_BACK) { s_kf_id = s_nav[i].id; break; }
        if (!s_kf_id && s_nnav) s_kf_id = s_nav[0].id;
    }
    const hit_t *h = nav_find(s_kf_id, NULL);
    if (!h) return;
    const rect_t r = kf_rect(h);
    if (h->scroll) gfx_clip(s_view.x, s_view.y, s_view.w, s_view.h);
    frame(r.x + 2, r.y + 2, r.w - 4, r.h - 4, 14, s_kf_edit ? 4 : 3, s_kf_edit ? C_WARN : C_ACCENT);
    gfx_clip_none();
}

// ---------------------------------------------------------------- alles zeichnen
static void draw(void)
{
    if (s_collect) { s_nhits = 0; s_nnav = 0; s_nanim = 0; s_nmeter = 0; }
    s_in_list = false;
    s_area = (rect_t){ 0, 0, 0, 0 };
    if (upd_progress() != -1) {
        draw_ota();
        s_collect = false;
        return;
    }
    if (s_scr == SCR_TEST) {
        draw_test();
        s_collect = false;
        return;
    }
    gfx_fill_rect(0, 0, DISP_W, DISP_H, C_BG);
    switch (s_scr) {
    case SCR_HOME:  draw_home(); break;
    case SCR_IO:    draw_io(); break;
    case SCR_AUDIO: draw_audio(); break;
    case SCR_NET:   draw_net(); break;
    case SCR_SYS:   draw_sys(); break;
    case SCR_WIFI:  draw_wifi(); break;
    case SCR_DISC:  draw_disc(); break;
    case SCR_TEXT:  draw_text(); break;
    case SCR_INFO:  draw_info(); break;
    case SCR_TOUCH: draw_touchtest(); break;
    case SCR_PROFILE: draw_profile(); break;
    case SCR_KEYS:  draw_keys(); break;
    case SCR_KSEL:  draw_ksel(); break;
    case SCR_DEDIT: draw_dedit(); break;
    case SCR_DUSERS: draw_dusers(); break;
    default: break;
    }
    draw_status();
    if (is_tab(s_scr)) draw_nav();
    draw_kfocus();
    draw_toast();
    s_collect = false;
}

// ---------------------------------------------------------------- Aktionen
// TALK: sprechen, solange gehalten. Laeuft schon Dauersenden, aendert TALK nichts.
static bool ch_can_talk(int i) { return s_ch[i].direct != 2 || s_ch[i].reply; }   // gerufen: nur mit "antworten"

static void ch_talk_press(int i)
{
    if (i < 0 || i >= s_nch || s_ch_latch[i] || !ch_can_talk(i)) return;
    if (!s_ch[i].joined) { link_channel(i, "join", 0); s_ch[i].joined = true; }
    link_channel(i, "talk", 1);
    s_ch[i].talk = true;
}

static void ch_talk_release(int i)
{
    if (i < 0 || i >= s_nch || s_ch_latch[i]) return;
    link_channel(i, "talk", 0);
    s_ch[i].talk = false;
}

// DAUER: Dauersenden an/aus (tippen)
static void ch_latch_toggle(int i)
{
    if (i < 0 || i >= s_nch || !ch_can_talk(i)) return;
    const bool on = !(s_ch[i].talk && s_ch_latch[i]);
    s_ch_latch[i] = on;
    if (on && !s_ch[i].joined) { link_channel(i, "join", 0); s_ch[i].joined = true; }
    if (s_ch[i].talk != on) { link_channel(i, "talk", on); s_ch[i].talk = on; }
}

static void local_talk(bool press)
{
    if (s_c5.latch) { if (press) link_talk(!s_c5.talk); }
    else link_talk(press);
}

static void slider_set(const hit_t *h, int x)
{
    const int x0 = h->r.x + h->pad, w = h->r.w - 2 * h->pad;
    float f = (float)(x - x0) / (float)w;
    f = f < 0 ? 0 : f > 1 ? 1 : f;
    const int id = h->id;
    if (id >= ID_CH_VOL && id < ID_CH_VOL + LINK_MAX_CH) {
        const int i = id - ID_CH_VOL, v = ((int)(f * 100.0f + 2.5f)) / 5 * 5;
        if (i < s_nch && !s_ch[i].direct && v != s_ch[i].volume) {
            s_ch[i].volume = v;
            link_channel(i, "vol", v);
            inval_rect(&h->area);
        }
    } else if (id >= ID_IN_VOL && id < ID_IN_VOL + LINK_MAX_IO) {
        const int i = id - ID_IN_VOL, v = ((int)(f * 100.0f + 2.5f)) / 5 * 5;
        if (i < s_nin && v != s_in[i].vol) { s_in[i].vol = v; link_io("invol", i, v); inval_rect(&h->area); }
    } else if (id >= ID_OUT_VOL && id < ID_OUT_VOL + LINK_MAX_IO) {
        const int i = id - ID_OUT_VOL, v = ((int)(f * 200.0f + 2.5f)) / 5 * 5;
        if (i < s_nout && v != s_out[i].vol) { s_out[i].vol = v; link_io("outvol", i, v); inval_rect(&h->area); }
    } else if (id >= ID_BP_SL && id < ID_BP_SL + BI_COUNT) {
        const int i = id - ID_BP_SL;
        const bp_item_t *it = &s_bp[i];
        const int steps = (int)(f * (float)(it->max - it->min) / (float)it->step + 0.5f);
        const int old = s_bp_val[i];
        bp_set(i, it->min + steps * it->step);
        if (old != s_bp_val[i]) inval_rect(&h->area);
    } else if (id == ID_BRIGHT) {
        const int v = clampi(5 + ((int)(f * 95.0f + 2.5f)) / 5 * 5, 5, 100);
        if (v != s_set.brightness) {
            s_set.brightness = v;
            s_set_dirty = true;
            set_light(v);
            inval_rect(&h->area);
        }
    }
}

static void open_com_text(int target)
{
    char b[24];
    switch (target) {
    case TX_COM_HOST:
        text_open("Adresse des Servers", host_is_auto(s_cs.host) ? "" : s_cs.host, 47, KB_FULL, target, SCR_NET);
        break;
    case TX_COM_PORT:
        snprintf(b, sizeof(b), "%d", s_cs.port);
        text_open("Port", b, 5, KB_DIGITS, target, SCR_NET);
        break;
    default:
        text_open("PIN", s_cs.pin, 15, KB_DIGITS, target, SCR_NET);
        break;
    }
}

static void click(const hit_t *h)
{
    const int id = h->id;
    if (id >= ID_TAB && id < ID_TAB + 5) {
        if (s_scr != tab_scr(id - ID_TAB)) go(tab_scr(id - ID_TAB));
        else if (s_scr == SCR_HOME) set_focus(-1);              // noch einmal "Kanäle": zurueck zur Uebersicht
        return;
    }
    if (id >= ID_CH_SEL && id < ID_CH_SEL + LINK_MAX_CH) { set_focus(id - ID_CH_SEL); return; }
    if (id >= ID_CH_LATCH && id < ID_CH_LATCH + LINK_MAX_CH) { ch_latch_toggle(id - ID_CH_LATCH); inval_rect(&h->area); return; }
    if (id >= ID_IN_ON && id < ID_IN_ON + LINK_MAX_IO) {           // Eingang hoeren an/aus
        const int i = id - ID_IN_ON;
        if (i < s_nin) { s_in[i].on = !s_in[i].on; link_io("in", i, s_in[i].on); }
        inval_rect(&h->area);
        return;
    }
    if (id >= ID_OUT_LATCH && id < ID_OUT_LATCH + LINK_MAX_IO) {   // Dauersenden an/aus
        const int i = id - ID_OUT_LATCH;
        if (i < s_nout) {
            const bool on = !(s_out[i].talk && s_out_latch[i]);
            s_out_latch[i] = on;
            if (s_out[i].talk != on) { s_out[i].talk = on; link_io("out", i, on); }
        }
        inval_rect(&h->area);
        return;
    }
    if (id >= ID_CH_LISTEN && id < ID_CH_LISTEN + LINK_MAX_CH) {
        const int i = id - ID_CH_LISTEN;
        if (i < s_nch && !s_ch[i].direct) {
            link_channel(i, s_ch[i].joined ? "leave" : "join", 0);
            s_ch[i].joined = !s_ch[i].joined;
            if (!s_ch[i].joined) s_ch[i].talk = false;
        }
        inval_rect(&h->area);
        return;
    }
    if (id >= ID_BP_DEC && id < ID_BP_DEC + BI_COUNT) { bp_change(id - ID_BP_DEC, -1); inval_rect(&h->area); return; }
    if (id >= ID_BP_INC && id < ID_BP_INC + BI_COUNT) { bp_change(id - ID_BP_INC, +1); inval_rect(&h->area); return; }
    if (id >= ID_BP_CYC && id < ID_BP_CYC + BI_COUNT) { bp_change(id - ID_BP_CYC, +1); inval_rect(&h->area); return; }
    if (id >= ID_BP_SEG && id < ID_BP_SEG + 4 * BI_COUNT) {
        const int i = (id - ID_BP_SEG) / 4;
        bp_set(i, s_bp[i].min + (id - ID_BP_SEG) % 4);
        inval_rect(&h->area);
        return;
    }
    if (id >= ID_PIN_KEY && id <= ID_PIN_KEY + 11) { pin_key(id - ID_PIN_KEY); return; }
    if (id > ID_KEY_ROW && id <= ID_KEY_ROW + NR_KEYS) {
        s_ksel_key = id - ID_KEY_ROW;
        s_scroll[SCR_KSEL] = 0;
        go(SCR_KSEL);
        return;
    }
    if (id > ID_KEY_CALL && id <= ID_KEY_CALL + NR_KEYS) {      // Umschalt-Knopf am Display ausloesen
        const int i = dir_by_key(id - ID_KEY_CALL);
        link_key_t *q = key_chans(id - ID_KEY_CALL);
        if (i >= 0) { link_direct_press(s_dir[i].id, true); s_dir[i].active = !s_dir[i].active; }
        else if (q) { link_key_press(id - ID_KEY_CALL, true); link_key_press(id - ID_KEY_CALL, false); }
        inval_rect(&h->area);
        return;
    }
    if (id >= ID_DIR_ROW && id < ID_DIR_ROW + LINK_MAX_DIRECT) {
        if (id - ID_DIR_ROW < s_ndir) de_open(&s_dir[id - ID_DIR_ROW], 0);
        return;
    }
    if (id >= ID_KSEL && id <= ID_KSEL + LINK_MAX_DIRECT) { ksel_pick(id - ID_KSEL); return; }
    if (id >= ID_KSEL_CH && id < ID_KSEL_CH + s_nkch) { ksel_channel(s_kch[id - ID_KSEL_CH]); return; }
    if (id >= ID_KSEL_COL && id < ID_KSEL_COL + NR_COL) {
        s_key[s_ksel_key - 1].color = id - ID_KSEL_COL;
        link_key_color(s_ksel_key, id - ID_KSEL_COL);
        s_key_hold = s_now + 1000000;
        inval_content();
        return;
    }
    if (id == ID_KSEL_MODE || id == ID_KSEL_MODE + 1) {
        link_key_t *q = key_chans(s_ksel_key);
        if (q) { q->toggle = id - ID_KSEL_MODE; q->active = false; link_key_set(s_ksel_key, q); s_key_hold = s_now + 1000000; inval_content(); }
        return;
    }
    if (id >= ID_USER && id < ID_USER + LINK_MAX_USERS) {
        const int i = id - ID_USER;
        if (i >= s_nusers) return;
        const int uid = s_users[i].id;
        if (s_de.nt < 0) s_de.nt = 0;
        if (de_has_target(uid)) {
            int n = 0;
            for (int k = 0; k < s_de.nt; k++) if (s_de.targets[k] != uid) s_de.targets[n++] = s_de.targets[k];
            s_de.nt = n;
        } else if (s_de.nt >= LINK_DIRECT_TGT) {
            toast("Höchstens 8 Personen");
        } else {
            s_de.targets[s_de.nt++] = uid;
        }
        inval_content();
        return;
    }
    if (id >= ID_DE_MODE && id < ID_DE_MODE + 2) { s_de.toggle = id - ID_DE_MODE; inval_rect(&h->area); return; }
    if (id >= ID_DE_KEY && id <= ID_DE_KEY + NR_KEYS) { s_de.key = id - ID_DE_KEY; inval_rect(&h->area); return; }
    if (id >= ID_AP && id < ID_AP + LINK_MAX_AP) {
        const link_ap_t *a = &s_aps[id - ID_AP];
        snprintf(s_wifi_sel, sizeof(s_wifi_sel), "%s", a->ssid);
        if (a->secure) {
            char t[48];
            snprintf(t, sizeof(t), "Passwort für %.30s", a->ssid);
            text_open(t, "", 63, KB_FULL, TX_WIFI_PASS, SCR_WIFI);
        } else {
            char m[64];
            link_wifi(s_wifi_sel, "");
            snprintf(m, sizeof(m), "Verbinde mit %.30s", s_wifi_sel);
            go(SCR_NET);
            toast(m);
        }
        return;
    }
    if (id >= ID_SRV && id < ID_SRV + LINK_MAX_SRV) {
        const link_server_t *v = &s_srv[id - ID_SRV];
        snprintf(s_cs.host, sizeof(s_cs.host), "%s", v->ip);
        s_cs.port = v->port;
        s_cs.on = 1;
        cs_apply();
        go(SCR_NET);
        toast("Server gewählt");
        return;
    }
    switch (id) {
    case ID_BAT: { char t[64]; charge_text(t, sizeof(t)); toast(t); break; }
    case ID_LOCK:
        if (!s_locked) { s_locked = true; inval_status(); toast("Gesperrt · Schloss halten"); }
        break;
    case ID_BACK:
        if (s_scr == SCR_TEXT) text_finish(false);
        else if (s_scr == SCR_WIFI || s_scr == SCR_DISC) go(SCR_NET);
        else if (s_scr == SCR_PROFILE) go(SCR_HOME);
        else if (s_scr == SCR_KSEL || s_scr == SCR_DEDIT) go(SCR_KEYS);
        else if (s_scr == SCR_DUSERS) go(SCR_DEDIT);
        else go(SCR_SYS);
        break;
    case ID_ANY: go(SCR_SYS); break;
    case ID_FOCUS_BACK: set_focus(-1); break;
    case ID_FOCUS_PREV: if (s_focus > 0) set_focus(s_focus - 1); break;
    case ID_FOCUS_NEXT: if (s_focus >= 0 && s_focus < s_nch - 1) set_focus(s_focus + 1); break;
    case ID_HERO:
        if (com_login()) go(SCR_NET);                     // Ziffernblock: Taste "Netzwerk"
        else if (!s_cs.on || s_c5.com_state == COM_ST_OFF) { s_cs.on = 1; cs_apply(); inval_content(); }
        else if (s_c5.com_state == COM_ST_NOWIFI) { link_scan(); go(SCR_WIFI); }
        else go(SCR_NET);
        break;
    case ID_ME: s_scroll[SCR_PROFILE] = 0; s_logout_arm = 0; go(SCR_PROFILE); break;
    case ID_PROF_LOGIN: s_pin_in[0] = 0; go(SCR_HOME); break;
    case ID_PROF_NAME: text_open("Name", s_c5.com_user, 31, KB_FULL, TX_PROF_NAME, SCR_PROFILE); break;
    case ID_PROF_PIN:  text_open("Neue PIN (4 bis 8 Ziffern)", "", PIN_PROF_MAX, KB_DIGITS, TX_PROF_PIN, SCR_PROFILE); break;
    case ID_PROF_PW:   text_open("Neues Passwort", "", 63, KB_FULL, TX_PROF_PW, SCR_PROFILE); break;
    case ID_PROF_NOPW: link_profile("nopassword", ""); toast("Wird gespeichert ..."); break;
    case ID_PROF_LOGOUT:
        if (s_now < s_logout_arm) {
            s_logout_arm = 0;
            link_logout();
            s_pin_in[0] = 0;
            s_pin_bad = s_pin_wait = false;
            go(SCR_HOME);
        } else {
            s_logout_arm = s_now + 4000000;
            inval_rect(&h->area);
        }
        break;
    case ID_PW_ENTER: text_open("Passwort", "", 63, KB_FULL, TX_LOGIN_PW, SCR_HOME); break;
    case ID_FORCE: link_login_force(); s_pin_wait = true; s_pin_t = s_now; inval_content(); break;
    case ID_PIN_OTHER: link_logout(); s_pin_in[0] = 0; s_pin_bad = false; inval_content(); break;
    case ID_DIM: s_set.dim = (s_set.dim + 1) % 5; s_set_dirty = true; inval_rect(&h->area); break;
    case ID_FLIP:
        s_set.flip = !s_set.flip;
        s_set_dirty = true;
        plat_flip(s_set.flip);
        gfx_invalidate_all();
        break;
    case ID_INFO: s_scroll[SCR_INFO] = 0; go(SCR_INFO); break;
    case ID_NET_OPEN: s_scroll[SCR_NET] = 0; go(SCR_NET); break;
    case ID_INTRO: s_set.intro = !s_set.intro; s_set_dirty = true; inval_rect(&h->area); break;
    case ID_INTRO_PLAY: intro_start(s_now); set_light(0); break;
    case ID_DIR_NEW: de_open(NULL, s_scr == SCR_KSEL ? s_ksel_key : 0); break;
    case ID_DE_NAME: text_open("Name des Knopfs", s_de.name, 24, KB_FULL, TX_DE_NAME, SCR_DEDIT); break;
    case ID_DE_USERS:
        if (s_de.nt < 0) { toast("Ändern nur am PC (Server-Update nötig)"); break; }
        s_scroll[SCR_DUSERS] = 0;
        if (s_nusers <= 0 || !s_users_ok) link_users_request();
        go(SCR_DUSERS);
        break;
    case ID_DU_RELOAD: link_users_request(); inval_content(); break;
    case ID_DE_REPLY: s_de.reply = !s_de.reply; inval_rect(&h->area); break;
    case ID_DE_ISO: s_de.isolate = !s_de.isolate; inval_rect(&h->area); break;
    case ID_DE_SAVE: de_save(); break;
    case ID_DE_DUCK_DEC: case ID_DE_DUCK_INC:
        s_de.duck = clampi((s_de.duck < 0 ? 30 : s_de.duck) + (id == ID_DE_DUCK_INC ? 10 : -10), 0, 100);
        inval_rect(&h->area);
        break;
    case ID_DE_DEL:
        if (s_now < s_de_del_arm) {
            link_direct_delete(s_de.id);
            go(SCR_KEYS);
            toast("Wird gelöscht ...");
        } else {
            s_de_del_arm = s_now + 4000000;
            inval_rect(&h->area);
        }
        break;
    case ID_TESTPAT: go(SCR_TEST); break;
    case ID_TOUCHTEST: s_tt_x = -1; s_tt_n = 0; go(SCR_TOUCH); break;
    case ID_PAIR:
        if (s_scr == SCR_HOME && s_c5.com_state == COM_ST_PAIR) link_pair(false);
        else if (com_online() && s_now > s_pair_arm) {     // trennt die laufende Verbindung: nur mit Absicht
            s_pair_arm = s_now + 3000000;
            toast("Trennt die Verbindung · nochmal tippen");
        } else {
            if (s_c5.com_state != COM_ST_PAIR) { s_cs.on = 1; link_pair(true); }
            s_pair_arm = 0;
            go(SCR_HOME);
        }
        break;
    case ID_WIFI_OPEN: case ID_RESCAN: s_scroll[SCR_WIFI] = 0; link_scan(); go(SCR_WIFI); break;
    case ID_COM_FIND: case ID_REDISC: s_scroll[SCR_DISC] = 0; link_discover(); go(SCR_DISC); break;
    case ID_COM_TOGGLE: s_cs.on = !s_cs.on; cs_apply(); inval_rect(&h->area); break;
    case ID_COM_HOST: open_com_text(TX_COM_HOST); break;
    case ID_COM_PORT: open_com_text(TX_COM_PORT); break;
    case ID_COM_PIN:  open_com_text(TX_COM_PIN); break;
    case ID_SRV_AUTO:
        snprintf(s_cs.host, sizeof(s_cs.host), "auto");
        s_cs.on = 1;
        cs_apply();
        go(SCR_NET);
        toast("Server wird automatisch gesucht");
        break;
    case ID_OTA_OK: ota_clear_error(); gfx_invalidate_all(); break;
    default: break;
    }
}

static void press(const hit_t *h, bool down)
{
    const int id = h->id;
    if (id >= ID_CH_TALK && id < ID_CH_TALK + LINK_MAX_CH) {
        if (down) ch_talk_press(id - ID_CH_TALK); else ch_talk_release(id - ID_CH_TALK);
    } else if (id == ID_LOCAL_TALK) {
        local_talk(down);
    } else if (id >= ID_OUT_TALK && id < ID_OUT_TALK + LINK_MAX_IO) {
        io_out_talk(id - ID_OUT_TALK, down);
    } else if (id > ID_KEY_CALL && id <= ID_KEY_CALL + NR_KEYS) {    // Halte-Knopf am Display: wie die Taste
        const int i = dir_by_key(id - ID_KEY_CALL);
        if (i >= 0) { link_direct_press(s_dir[i].id, down); s_dir[i].active = down; }
        else if (key_chans(id - ID_KEY_CALL) || !down) link_key_press(id - ID_KEY_CALL, down);   // rot wird sie, wenn der C5 spricht
    }
    inval_rect(&h->area);
}

// ---------------------------------------------------------------- Beruehrung
static bool in_view(int y) { return y >= s_view.y && y < s_view.y + s_view.h; }
static bool has_list(void)
{
    if (s_scr == SCR_HOME) return com_online() && (s_focus < 0 ? s_nch > ROW_FIT : s_nmem > 0);   // Kanaele bzw. Teilnehmer
    return s_scr != SCR_TEXT && s_scr != SCR_TEST && s_scr != SCR_TOUCH;
}

static void wake(void)
{
    s_last_input = s_now;
    if (s_dimmed) {
        s_dimmed = false;
        set_light(s_set.brightness);
    }
}

void ui_touch(const touch_ev_t *ev)
{
    s_now = plat_now_us();
    if (s_off) { s_last_input = s_now; return; }         // aus: Beruehren macht nur den Ladebildschirm heller
    if (intro_running()) {                               // Beruehrung ueberspringt die Startanimation
        if (s_boot) s_boot_down = ev->type == TP_UP ? 0 : ev->type == TP_DOWN ? s_now : s_boot_down;
        else if (ev->type == TP_DOWN) intro_skip(s_now);  // aus dem Menue abgespielt
        s_last_input = s_now;
        return;
    }
    const int x = ev->x, y = ev->y;
    if (ev->type == TP_DOWN) {
        const bool was_dim = s_dimmed;
        wake();
        memset(&s_tp, 0, sizeof(s_tp));
        s_tp.down = true;
        s_tp.x0 = s_tp.x = x; s_tp.y0 = s_tp.y = s_tp.last_y = y;
        s_tp.t0 = s_tp.t_last = s_now;
        s_tp.h.id = ID_NONE;
        s_vel = 0;
        if (s_kf_show) {                                   // Touch: Drehgeber-Rahmen ausblenden
            s_kf_show = false;
            if (s_kf_edit && s_set_dirty) { s_set_dirty = false; plat_settings_save(&s_set); }
            s_kf_edit = false;
            gfx_invalidate_all();
        }
        if (was_dim) { s_tp.swallowed = true; return; }    // die erste Beruehrung weckt nur auf
        if (upd_progress() >= 0) { s_tp.swallowed = true; return; }
        const hit_t *h = hit_find(x, y);
        if (s_locked) {                                    // gesperrt: nur das Schloss reagiert (halten)
            if (h && h->id == ID_LOCK) { s_tp.h = *h; inval_status(); }
            else { s_tp.swallowed = true; toast("Gesperrt · Schloss halten"); }
            return;
        }
        if (s_scr == SCR_TOUCH && y > CY + BAR_H) {
            s_tt_x = x; s_tt_y = y; s_tt_n++;
            inval_content();
            return;
        }
        if (s_scr == SCR_TEXT && y >= KB_Y - 4) {
            s_tx.hot = kb_key_at(x, y);
            s_tx.t_hot = s_tx.t_rep = s_now;
            kb_inval_key(s_tx.hot);
            return;
        }
        if (h) {
            s_tp.h = *h;
            if (h->kind == H_PRESS) press(h, true);
            else if (h->kind == H_REPEAT) { click(h); s_tp.t_rep = s_now + 400000; }
            inval_rect(h->kind == H_BTN || h->kind == H_REPEAT ? &h->r : &h->area);
        }
        s_tp.scroll0 = s_scroll[s_scr];
        return;
    }
    if (!s_tp.down) return;
    s_last_input = s_now;
    if (s_tp.swallowed) { if (ev->type == TP_UP) s_tp.down = false; return; }

    if (s_scr == SCR_TOUCH && s_tp.h.id == ID_NONE) {
        if (y > CY + BAR_H) { s_tt_x = x; s_tt_y = y; inval_content(); }
        if (ev->type == TP_UP) s_tp.down = false;
        return;
    }
    if (s_scr == SCR_TEXT && s_tp.h.id == ID_NONE && s_tp.y0 >= KB_Y - 4) {       // Tastatur: Finger darf wandern
        const int k = ev->type == TP_UP ? s_tx.hot : kb_key_at(x, y);
        if (ev->type == TP_UP) {
            const int hot = s_tx.hot;
            s_tx.hot = -1;
            s_tp.down = false;
            kb_inval_key(hot);
            if (hot >= 0 && !(s_keys[hot].code == K_BKSP && s_now - s_tx.t_hot > 450000)) kb_apply(hot);
        } else if (k != s_tx.hot) {
            kb_inval_key(s_tx.hot);
            s_tx.hot = k;
            s_tx.t_hot = s_tx.t_rep = s_now;
            kb_inval_key(k);
        }
        return;
    }

    const int dx = x - s_tp.x0, dy = y - s_tp.y0;
    const hit_t *h = &s_tp.h;
    if (ev->type == TP_MOVE) {
        s_tp.x = x; s_tp.y = y;
        if (s_locked) return;
        if (s_tp.scrolling) {
            const int64_t dt = s_now - s_tp.t_last;
            if (dt > 0) s_vel = 0.6f * s_vel + 0.4f * (float)(s_tp.last_y - y) * 1e6f / (float)dt;
            s_tp.last_y = y;
            s_tp.t_last = s_now;
            const int ns = clampi(s_tp.scroll0 - dy, 0, s_scroll_max);
            if (ns != s_scroll[s_scr]) { s_scroll[s_scr] = ns; gfx_invalidate(0, s_view.y, DISP_W, s_view.h); }
            return;
        }
        if (h->id != ID_NONE && h->kind == H_SLIDER) {
            if (!s_tp.engaged) {
                if (abs(dx) > 10 && abs(dx) >= abs(dy)) s_tp.engaged = true;
                else if (h->scroll && abs(dy) > 14 && s_scroll_max > 0) { s_tp.scrolling = true; inval_rect(&h->area); return; }
            }
            if (s_tp.engaged) slider_set(h, x);
            return;
        }
        if (h->id != ID_NONE && h->kind == H_PRESS) return;                        // TALK bleibt gehalten
        // Liste rollen: Finger ist deutlich senkrecht gewandert
        if (has_list() && in_view(s_tp.y0) && s_scroll_max > 0 && abs(dy) > 14 && abs(dy) > abs(dx)) {
            s_tp.scrolling = true;
            s_tp.scroll0 = s_scroll[s_scr] + dy;
            s_tp.last_y = y;
            s_tp.t_last = s_now;
            if (h->id != ID_NONE) inval_rect(&h->r);
            return;
        }
        if (h->id != ID_NONE && !s_tp.cancelled && (abs(dx) > 24 || abs(dy) > 24) &&
            !(x >= h->r.x - 12 && x < h->r.x + h->r.w + 12 && y >= h->r.y - 12 && y < h->r.y + h->r.h + 12)) {
            s_tp.cancelled = true;                                                 // vom Knopf heruntergerutscht
            inval_rect(&h->r);
        }
        return;
    }

    // losgelassen
    s_tp.down = false;
    if (s_locked) { inval_status(); return; }
    if (s_tp.scrolling) return;                                                    // Nachlauf in ui_step
    if (s_scr == SCR_HOME && abs(dx) > 70 && abs(dx) > 2 * abs(dy) && (h->id == ID_NONE || h->kind == H_BTN) && com_online()) {
        if (s_focus >= 0) {                                                        // wischen: naechster Kanal
            set_focus(clampi(s_focus + (dx < 0 ? 1 : -1), 0, s_nch - 1));
            return;
        }
    }
    if (h->id == ID_NONE) return;
    if (h->kind == H_PRESS) press(h, false);
    else if (h->kind == H_SLIDER) {
        if (!s_tp.engaged && abs(dx) < 10 && abs(dy) < 10) slider_set(h, x);       // antippen: dorthin springen
        inval_rect(&h->area);
    } else if (h->kind == H_BTN) {
        inval_rect(&h->r);
        if (!s_tp.cancelled) click(h);
    } else {
        inval_rect(&h->r);
    }
    if (s_set_dirty) { s_set_dirty = false; plat_settings_save(&s_set); }
}

// ---------------------------------------------------------------- Drehgeber und Tasten der Traegerplatine
// Regler mit dem Drehgeber verstellen (eine Rastung = ein Schritt)
static void slider_step(const hit_t *h, int steps)
{
    const int id = h->id;
    if (id >= ID_CH_VOL && id < ID_CH_VOL + LINK_MAX_CH) {
        const int i = id - ID_CH_VOL;
        if (i >= s_nch || s_ch[i].direct) return;
        s_ch[i].volume = clampi(s_ch[i].volume + steps * 5, 0, 100);
        link_channel(i, "vol", s_ch[i].volume);
    } else if (id >= ID_IN_VOL && id < ID_IN_VOL + LINK_MAX_IO) {
        const int i = id - ID_IN_VOL;
        if (i >= s_nin) return;
        s_in[i].vol = clampi(s_in[i].vol + steps * 5, 0, 100);
        link_io("invol", i, s_in[i].vol);
    } else if (id >= ID_OUT_VOL && id < ID_OUT_VOL + LINK_MAX_IO) {
        const int i = id - ID_OUT_VOL;
        if (i >= s_nout) return;
        s_out[i].vol = clampi(s_out[i].vol + steps * 5, 0, 200);
        link_io("outvol", i, s_out[i].vol);
    } else if (id >= ID_BP_SL && id < ID_BP_SL + BI_COUNT) {
        bp_change(id - ID_BP_SL, steps);
    } else if (id == ID_BRIGHT) {
        s_set.brightness = clampi(s_set.brightness + steps * 5, 5, 100);
        s_set_dirty = true;
        set_light(s_set.brightness);
    }
    inval_rect(&h->area);
}

static void kf_inval(const hit_t *h)
{
    const rect_t r = kf_rect(h);
    gfx_invalidate(r.x - 4, r.y - 4, r.w + 8, r.h + 8);
}

// Auswahl um n Flaechen weiter; rollt die Liste so, dass die Auswahl sichtbar ist
static void kf_move(int n)
{
    if (s_nnav == 0) return;
    int idx = -1;
    const hit_t *old = nav_find(s_kf_id, &idx);
    if (!s_kf_show) { s_kf_show = true; n = old ? 0 : n; }      // erstes Drehen: nur einblenden
    if (old) kf_inval(old);
    if (idx < 0) {                                  // noch nichts gewaehlt: erste Flaeche ausser "zurueck"
        idx = 0;
        while (idx < s_nnav - 1 && s_nav[idx].id == ID_BACK) idx++;
    } else {
        idx = clampi(idx + n, 0, s_nnav - 1);
    }
    const hit_t *h = &s_nav[idx];
    s_kf_id = h->id;
    if (h->scroll) {
        const rect_t r = kf_rect(h);
        int sc = s_scroll[s_scr];
        if (r.y < s_view.y + 8) sc -= s_view.y + 8 - r.y;
        else if (r.y + r.h > s_view.y + s_view.h - 8) sc += r.y + r.h - (s_view.y + s_view.h - 8);
        sc = clampi(sc, 0, s_scroll_max);
        if (sc != s_scroll[s_scr]) { s_scroll[s_scr] = sc; s_vel = 0; gfx_invalidate(0, s_view.y, DISP_W, s_view.h); }
    }
    kf_inval(h);
}

static void kf_end_edit(void)
{
    s_kf_edit = false;
    if (s_set_dirty) { s_set_dirty = false; plat_settings_save(&s_set); }
    const hit_t *h = nav_find(s_kf_id, NULL);
    if (h) kf_inval(h);
}

static void key_back(void)                          // Drehgeber links druecken: eine Ebene zurueck
{
    if (s_kf_edit) { kf_end_edit(); return; }
    switch (s_scr) {
    case SCR_TEXT: text_finish(false); break;
    case SCR_WIFI: case SCR_DISC: go(SCR_NET); break;
    case SCR_INFO: case SCR_TEST: case SCR_TOUCH: case SCR_NET: go(SCR_SYS); break;
    case SCR_KSEL: case SCR_DEDIT: go(SCR_KEYS); break;
    case SCR_DUSERS: go(SCR_DEDIT); break;
    case SCR_HOME: set_focus(-1); break;
    case SCR_PROFILE: go(SCR_HOME); break;
    default: go(SCR_HOME); break;
    }
}

static bool off_key(key_type_t type, int value);

void ui_key(key_type_t type, int value)
{
    s_now = plat_now_us();
    if (off_key(type, value)) return;                    // Ein/Aus-Taste gehalten, bzw. Geraet ist aus
    if (intro_running()) {                               // beim Start wirkt nur die Ein/Aus-Taste (halten = aus)
        if (!s_boot) intro_skip(s_now);
        s_last_input = s_now;
        return;
    }
    const bool was_dim = s_dimmed;
    wake();
    if (was_dim && (type == KEY_PWR || type == KEY_ENC1_PRESS || type == KEY_ENC2_PRESS)) return;
    if (upd_progress() >= 0) return;
    if (upd_progress() == -2) {                     // Update-Fehler: jeder Druck bestaetigt
        if (type == KEY_ENC1_PRESS || type == KEY_ENC2_PRESS) { ota_clear_error(); gfx_invalidate_all(); }
        return;
    }
    char m[48];
    switch (type) {
    case KEY_ENC1_TURN:                                    // Kopfhoerer-Lautstaerke, ueberall
        bp_change(BI_VOL, value);
        snprintf(m, sizeof(m), "Kopfhörer %d %%", s_bp_val[BI_VOL]);
        toast(m);
        if (s_scr == SCR_AUDIO) inval_content();
        break;
    case KEY_ENC1_PRESS:
        key_back();
        break;
    case KEY_ENC1_LONG:                                    // naechster Bereich: Kanaele, Audio, Netz, System
        go(is_tab(s_scr) ? tab_scr((tab_of(s_scr) + 1) % tab_count()) : SCR_HOME);
        if (s_scr != SCR_HOME) s_kf_show = true;
        break;
    case KEY_ENC2_TURN:
        if (s_scr == SCR_TEXT) {                           // Tastatur: Taste waehlen
            const int old = s_kf_key;
            s_kf_key = s_kf_show && old >= 0 ? clampi(old + value, 0, s_nkeys - 1) : clampi(old, 0, s_nkeys - 1);
            s_kf_show = true;
            kb_inval_key(old);
            kb_inval_key(s_kf_key);
        } else if (kf_uses_channels()) {                   // Kanaele: Kanal hervorheben, danach die Leiste unten
            const int nav_y = DISP_H - NAV_H;
            if (kf_on_tab()) {
                const int t = s_kf_id - ID_TAB + value;
                gfx_invalidate(0, nav_y, DISP_W, NAV_H);
                if (t >= 1) { s_kf_id = ID_TAB + clampi(t, 1, tab_count() - 1); break; }
                s_kf_show = false;                         // zurueck auf den letzten Kanal
                s_kf_id = 0;
                if (s_nch) set_focus(s_nch - 1);
                break;
            }
            const int f = s_focus < 0 ? (value > 0 ? 0 : -1) : s_focus + value;
            if (f >= s_nch || (s_nch == 0 && value > 0)) {  // nach dem letzten Kanal: Audio
                set_focus(-1);
                s_kf_show = true;
                s_kf_id = ID_TAB + 1;
                gfx_invalidate(0, nav_y, DISP_W, NAV_H);
                break;
            }
            if (s_nch) set_focus(clampi(f, 0, s_nch - 1));
        } else if (s_kf_edit) {                            // Regler veraendern
            const hit_t *h = nav_find(s_kf_id, NULL);
            if (h) slider_step(h, value); else s_kf_edit = false;
        } else {
            kf_move(value);
        }
        break;
    case KEY_ENC2_PRESS:
        if (s_scr == SCR_TEXT) {
            if (s_kf_show && s_kf_key >= 0) {
                const int k = s_kf_key;
                kb_apply(k);
                if (s_scr == SCR_TEXT) s_kf_key = clampi(k, 0, s_nkeys - 1);   // Ebene gewechselt: gleiche Stelle
            } else {
                s_kf_show = true; s_kf_key = 0; kb_inval_key(0);
            }
        } else if (kf_uses_channels() && kf_on_tab()) {    // Bereich wechseln
            go(tab_scr(s_kf_id - ID_TAB));
            s_kf_show = true;
        } else if (kf_uses_channels()) {                   // Hoeren an/aus
            if (s_focus >= 0 && s_focus < s_nch && !s_ch[s_focus].direct) {
                link_channel(s_focus, s_ch[s_focus].joined ? "leave" : "join", 0);
                inval_content();
            }
        } else if (s_scr == SCR_TEST) {
            go(SCR_SYS);
        } else if (!s_kf_show) {
            kf_move(0);
        } else {
            const hit_t *hp = nav_find(s_kf_id, NULL);
            if (!hp) { kf_move(0); break; }
            const hit_t h = *hp;                           // Kopie: click() kann die Seite wechseln
            if (h.kind == H_SLIDER) {
                if (s_kf_edit) kf_end_edit(); else { s_kf_edit = true; kf_inval(&h); }
            } else {
                click(&h);
                if (s_set_dirty) { s_set_dirty = false; plat_settings_save(&s_set); }
            }
        }
        break;
    case KEY_ENC2_LONG:
        if (s_scr == SCR_TEXT) { text_finish(true); break; }       // Tastatur: OK
        if (kf_uses_channels()) {
            if (s_focus >= 0 && s_focus < s_nch) {         // Dauersenden umschalten
                ch_latch_toggle(s_focus);
                inval_content();
            }
            break;
        }
        key_back();                                        // sonst: zurueck (wichtig mit nur einem Drehgeber)
        break;
    case KEY_PWR:                                          // Touch sperren / entsperren
        s_locked = !s_locked;
        inval_status();
        toast(s_locked ? "Touch gesperrt" : "Touch entsperrt");
        break;
    default: break;
    }
}

// ---------------------------------------------------------------- regelmaessig
static uint32_t fnv(uint32_t h, const void *p, size_t n)
{
    const uint8_t *b = p;
    while (n--) { h ^= *b++; h *= 16777619u; }
    return h;
}
#define FH(h, v) h = fnv(h, &(v), sizeof(v))

static void poll(void)
{
    static uint32_t sig_status;
    static float mic_last, out_last, peak_last;
    link_get(&s_c5);
    ota_check_new_version(s_c5.online);
    cbeam_watch();
    login_tick();
    link_channel_t ch[LINK_MAX_CH];
    memset(ch, 0, sizeof(ch));
    const int n = link_get_channels(ch, LINK_MAX_CH, NULL);
    const bool hold = s_tp.down && s_tp.h.id >= ID_CH_LISTEN && s_tp.h.id < ID_CH_LATCH + LINK_MAX_CH;
    if (!hold) { memcpy(s_ch, ch, sizeof(s_ch)); s_nch = n; }   // waehrend ein Kanal bedient wird, gilt die eigene Anzeige
    for (int i = 0; i < LINK_MAX_CH; i++) if (i >= s_nch || !s_ch[i].talk) s_ch_latch[i] = false;
    bp_sync();
    cs_sync();
    // externe Ein-/Ausgaenge; waehrend einer bedient wird, gilt die eigene Anzeige
    const bool io_hold = s_tp.down && s_tp.h.id >= ID_IN_ON && s_tp.h.id < ID_OUT_VOL + LINK_MAX_IO;
    if (!io_hold) {
        const int tabs = tab_count();
        s_io_ok = link_get_io(s_in, &s_nin, s_out, &s_nout, NULL) && com_online();
        for (int i = 0; i < LINK_MAX_IO; i++) if (i >= s_nout || !s_out[i].talk) s_out_latch[i] = false;
        if (tab_count() != tabs) {                        // Bereich I/O kommt dazu oder faellt weg
            if (s_scr == SCR_IO && !io_avail()) go(SCR_HOME);
            s_kf_id = 0;
            gfx_invalidate(0, DISP_H - NAV_H, DISP_W, NAV_H);
        }
    }
    // Direkt-Knoepfe und Personenliste (Bereich Buttons)
    {
        static uint32_t dir_gen;
        uint32_t g;
        s_dir_ok = link_get_direct(s_dir, &s_ndir, &g) && com_online();
        if (g != dir_gen) dir_gen = g;
        for (int i = 0; s_now < s_free_until && i < s_ndir; i++)
            if (s_dir[i].id == s_free_id && s_dir[i].key == s_free_key) s_dir[i].key = 0;
        s_nusers = link_get_users(s_users, LINK_MAX_USERS, &s_users_ok);
        keys_need_users();
        static uint32_t key_gen;                      // nur neue Listen uebernehmen: eine eigene Aenderung gilt sofort
        link_key_t kn[LINK_MAX_KEYS];
        const bool kok = link_get_keys(kn, &g);
        if (s_now >= s_key_hold && (g != key_gen || kok != s_key_ok)) { key_gen = g; s_key_ok = kok; memcpy(s_key, kn, sizeof(s_key)); }
        // werde ich direkt gerufen? einmal kurz einblenden
        uint32_t calls[4];
        int nc = 0;
        for (int i = 0; i < s_nch && nc < 4; i++) {
            if (s_ch[i].direct != 2) continue;
            const uint32_t hh = fnv(2166136261u, s_ch[i].name, strlen(s_ch[i].name));
            bool known = false;
            for (int k = 0; k < s_ndir_calls; k++) known |= s_dir_calls[k] == hh;
            if (!known) {
                char m[64];
                const char *n = strncmp(s_ch[i].name, "Direkt: ", 8) ? s_ch[i].name : s_ch[i].name + 8;
                snprintf(m, sizeof(m), "%.40s ruft dich", n);
                toast(m);
            }
            calls[nc++] = hh;
        }
        memcpy(s_dir_calls, calls, sizeof(calls));
        s_ndir_calls = nc;
    }
    char note[64];
    if (link_take_note(note, sizeof(note))) toast(note);   // z. B. "Kein Recht für diesen Ein-/Ausgang"
    if (s_focus >= 0 && (!com_online() || s_focus >= s_nch)) set_focus(-1);
    if (s_focus >= 0) s_nmem = link_get_members(s_mem, LINK_MAX_MEM, &s_mem_ok);
    const c5_state_t *c = &s_c5;
    if (c->clips != s_last_clips) {
        if (s_last_clips) s_clip_until = s_now + 1500000;
        s_last_clips = c->clips;
    }
    // Statusleiste
    uint32_t h = 2166136261u;
    const int bars = rssi_bars(c->online && c->wifi, c->rssi);
    FH(h, c->online); FH(h, c->wifi); FH(h, bars); FH(h, c->com_state); FH(h, s_bat_pct); FH(h, s_locked); FH(h, c->chg);
    if (c->online && c->chg != s_chg_last) {              // Kabel an- oder abgesteckt, voll, Fehler: kurz melden
        s_ichg = 0;
        if (s_bat_mv > 2500 && c->chg && !(c->chg == 3 && !s_chg_last)) {   // gleich nach dem Anstecken prueft der Lader noch
            char t[64];
            if (c->chg == 1 && s_bat_pct >= 0) snprintf(t, sizeof(t), "Akku lädt · %d %%", s_bat_pct);
            else charge_text(t, sizeof(t));
            toast(t);
        }
        s_chg_last = c->chg;
    }
    h = fnv(h, c->com_user, strlen(c->com_user));
    { const bool lg = com_login(); FH(h, lg); }
    if (h != sig_status) { sig_status = h; inval_status(); }
    // Inhalt: alles, was sich selten aendert
    h = 2166136261u;
    const int rssi_q = c->rssi / 3, clip = s_now < s_clip_until;
    FH(h, c->online); FH(h, c->have_settings); FH(h, c->talk); FH(h, c->codec_ok); FH(h, c->wifi); FH(h, rssi_q);
    FH(h, c->channel); FH(h, c->band_5g); FH(h, c->com_state); FH(h, c->com_nch); FH(h, clip); FH(h, s_cs.on); FH(h, s_cs.port);
    h = fnv(h, c->ip, strlen(c->ip)); h = fnv(h, c->ssid, strlen(c->ssid)); h = fnv(h, c->wifi_ssid, strlen(c->wifi_ssid));
    h = fnv(h, c->com_ip, strlen(c->com_ip)); h = fnv(h, c->com_user, strlen(c->com_user));
    h = fnv(h, c->com_msg, strlen(c->com_msg)); h = fnv(h, s_cs.host, strlen(s_cs.host)); h = fnv(h, s_cs.pin, strlen(s_cs.pin));
    h = fnv(h, s_bp_val, sizeof(s_bp_val));
    h = fnv(h, c->com_role, strlen(c->com_role)); FH(h, c->com_has_pw); FH(h, c->com_uid); FH(h, c->com_pin_set);
    FH(h, c->com_pair); h = fnv(h, c->com_code, strlen(c->com_code));
    h = fnv(h, s_pin_in, strlen(s_pin_in)); FH(h, s_pin_wait); FH(h, s_pin_bad);
    { const bool arm = s_now < s_logout_arm; FH(h, arm); }
    for (int i = 0; i < s_nch; i++) {
        h = fnv(h, s_ch[i].name, strlen(s_ch[i].name));
        FH(h, s_ch[i].joined); FH(h, s_ch[i].talk); FH(h, s_ch[i].volume); FH(h, s_ch[i].talkers); FH(h, s_ch[i].count); FH(h, s_ch_latch[i]);
        FH(h, s_ch[i].direct); FH(h, s_ch[i].reply); h = fnv(h, s_ch[i].with, strlen(s_ch[i].with));
        h = fnv(h, s_ch[i].speaker, strlen(s_ch[i].speaker));
    }
    if (s_focus >= 0) {
        const bool waiting = s_nmem < 0 && s_now - s_focus_t < MEM_WAIT_US;
        FH(h, s_focus); FH(h, s_nmem); FH(h, s_mem_ok); FH(h, waiting);
        for (int i = 0; i < s_nmem; i++) { h = fnv(h, s_mem[i].name, strlen(s_mem[i].name)); FH(h, s_mem[i].flags); }
    }
    if (s_scr == SCR_KEYS || s_scr == SCR_KSEL || s_scr == SCR_DEDIT || s_scr == SCR_DUSERS) {
        FH(h, s_ndir); FH(h, s_dir_ok); FH(h, s_nusers); FH(h, s_users_ok); FH(h, s_key_ok);
        h = fnv(h, s_key, sizeof(s_key));
        for (int i = 0; i < s_nch; i++) FH(h, s_ch[i].id);
        h = fnv(h, s_dir, sizeof(link_direct_t) * (size_t)s_ndir);
        const bool arm = s_now < s_de_del_arm;
        FH(h, arm);
    }
    if (s_scr == SCR_WIFI) { const bool b = link_scan_busy(); FH(h, b); }
    if (s_scr == SCR_DISC) { const bool b = link_discover_busy(); FH(h, b); }
    if (s_scr == SCR_INFO) { const int64_t t = s_now / 1000000; FH(h, t); FH(h, c->lines); }
    if (s_scr == SCR_IO) {
        FH(h, s_nin); FH(h, s_nout);
        for (int i = 0; i < s_nin; i++) {
            h = fnv(h, s_in[i].name, strlen(s_in[i].name)); FH(h, s_in[i].on); FH(h, s_in[i].vol); FH(h, s_in[i].st);
        }
        for (int i = 0; i < s_nout; i++) {
            h = fnv(h, s_out[i].name, strlen(s_out[i].name)); h = fnv(h, s_out[i].busy, strlen(s_out[i].busy));
            FH(h, s_out[i].talk); FH(h, s_out[i].vol); FH(h, s_out[i].st); FH(h, s_out_latch[i]);
        }
    }
    if (h != s_sig_content) { s_sig_content = h; if (s_scr != SCR_TEXT && s_scr != SCR_TEST && s_scr != SCR_TOUCH) inval_content(); }
    // Pegelanzeigen
    const float mic = c->mic == 1 ? c->jack_db : c->board_db;
    if (s_nmeter && (fabsf(mic - mic_last) > 0.7f || fabsf(c->out_db - out_last) > 0.7f || fabsf(c->peak_db - peak_last) > 0.7f)) {
        mic_last = mic; out_last = c->out_db; peak_last = c->peak_db;
        for (int i = 0; i < s_nmeter; i++) inval_rect(&s_meter[i]);
        if (s_scr == SCR_AUDIO) gfx_invalidate(RX + RW - 200, s_meter[0].y - 44, 190, 36);   // Zahl ueber dem Balken
    }
}

// ---- Start: Animation, dann bleibt das Logo stehen, bis die Verbindung steht
#define BOOT_HOLD_US 10000000        // so lange beruehren = Einstellungen (steht absichtlich nicht am Bildschirm)
#define BOOT_Y       500             // Bereich unter dem Logo

// Fertig: verbunden, oder es braucht eine Eingabe (PIN, WLAN einrichten, Intercom aus)
static bool boot_ready(void)
{
    const c5_state_t *c = &s_c5;
    if (upd_progress() != -1) return true;
    if (!c->online) return false;
    if (com_online()) return s_nch > 0 || !c->com_nch || (s_boot_ok && s_now - s_boot_ok > 1500000);
    if (com_login() || c->com_state == COM_ST_PAIR) return true;
    return c->have_settings && (!c->com_on || !c->wifi_ssid[0]);
}

static void boot_draw(void)
{
    if (!s_boot_t || !gfx_visible(0, BOOT_Y, DISP_W, DISP_H - BOOT_Y)) return;
    const c5_state_t *c = &s_c5;
    const float cx = DISP_W / 2.0f, cy = BOOT_Y + 24.0f;
    const int64_t wait = s_now - s_boot_t;
    char t[48], d[64] = "";
    if (s_boot_ok) {
        icon_check((int)cx, (int)cy, C_LISTEN);
        gfx_text_box(&font_s, 0, BOOT_Y + 48, DISP_W, ALIGN_CENTER, com_online() ? "Verbunden" : "Bereit", C_TEXT);
        return;
    }
    if (s_boot_down && s_now - s_boot_down > 700000) {    // Finger liegt: Ring fuellt sich
        const int64_t held = s_now - s_boot_down;
        const float p = held >= BOOT_HOLD_US ? 1.0f : (float)held / (float)BOOT_HOLD_US;
        gfx_arc(cx, cy, 16, 4, 0, 360, C_SURF3);
        gfx_arc(cx, cy, 16, 4, -90, -90 + 360 * p, C_ACCENT);
        snprintf(t, sizeof(t), "Einstellungen in %d s", clampi((int)((BOOT_HOLD_US - held + 999999) / 1000000), 0, 10));
        gfx_text_box(&font_s, 0, BOOT_Y + 48, DISP_W, ALIGN_CENTER, t, C_TEXT);
        gfx_text_box(&font_xs, 0, BOOT_Y + 78, DISP_W, ALIGN_CENTER, "Finger liegen lassen", C_DIM);
        return;
    }
    const float a = (float)((s_now / 4000) % 360);
    gfx_arc(cx, cy, 16, 4, 0, 360, C_SURF3);
    gfx_arc(cx, cy, 16, 4, a, a + 100, C_ACCENT);
    gfx_text_box(&font_s, 0, BOOT_Y + 48, DISP_W, ALIGN_CENTER, "Verbinde \u2026", C_TEXT);
    if (!c->online) { if (wait > 6000000) snprintf(d, sizeof(d), "Funk-Modul antwortet nicht"); }
    else if (!c->wifi) snprintf(d, sizeof(d), "WLAN %.40s", c->wifi_ssid);
    else if (c->com_state == COM_ST_ERROR && c->com_msg[0]) snprintf(d, sizeof(d), "%.60s", c->com_msg);
    else snprintf(d, sizeof(d), wait > 6000000 ? "Server nicht gefunden" : "Server wird gesucht");
    gfx_text_fit(&font_xs, 20, BOOT_Y + 78, DISP_W - 40, ALIGN_CENTER, d, C_DIM);
}

static void boot_step(void)
{
    if (!s_boot) return;
    s_last_input = s_boot_down ? s_now : s_last_input;
    if (!intro_held()) return;                           // Animation laeuft noch
    if (!s_boot_t) s_boot_t = s_now;
    if (!s_boot_ok && (com_online() || boot_ready())) s_boot_ok = s_now;
    if (s_boot_ok && !com_online() && !boot_ready()) s_boot_ok = 0;                  // gleich wieder weg
    const bool menu = s_boot_down && s_now - s_boot_down >= BOOT_HOLD_US;
    if (menu || (s_boot_ok && s_now - s_boot_ok > 450000 && boot_ready())) {
        if (menu) go(SCR_SYS);
        s_boot = false;
        intro_hold(false);                               // Logo zoomt weg, danach kommt die Oberflaeche
    }
    gfx_invalidate(0, BOOT_Y, DISP_W, DISP_H - BOOT_Y);
}

static void intro_frame(void) { intro_draw(); boot_draw(); }

// ---- Ausschalten: Taste halten -> 5 s Zaehler -> Animation -> dunkel. Der C5 schaltet Ton und Funk sofort ab und trennt
// den Akku, sobald die Taste losgelassen ist. Mit USB laeuft das Geraet weiter und zeigt nur Logo, Ladestand und Restzeit.
#define OFF_COUNT_US 5000000
#define ON_HOLD_US   1000000            // Ladebildschirm: so lange halten = einschalten
static int64_t s_off_t, s_off_frame, s_off_send;  // Beginn des Abschnitts, letztes Bild, letzte Nachricht an den C5
static int64_t s_off_rel;                         // Taste losgelassen seit (0 = noch gedrueckt)
static int64_t s_on_t;                            // Ladebildschirm: Taste gedrueckt seit
static int64_t s_nosup_t;                         // Ladebildschirm: USB ist weg seit
static float s_off_an;                            // Zeit in der Animation (springt nicht, wenn ein Bild laenger dauert)

static void draw_charge(void)
{
    const int cx = DISP_W / 2, cy = 330;
    const int pct = s_bat_pct;
    const bool chg = s_c5.online && s_c5.chg == 1, full = s_c5.online && s_c5.chg == 2;
    const bool stop = s_c5.online && s_c5.chg >= 3;
    const color_t c = stop ? C_WARN : C_LISTEN;
    char b[64];
    gfx_fill_rect(0, 0, DISP_W, DISP_H, C_BLACK);
    logo_draw_small(cx, 48);
    gfx_arc(cx, cy, 104, 14, 0, 360, C_SURF);
    if (full || pct >= 100) gfx_arc(cx, cy, 104, 14, 0, 360, c);
    else if (pct > 0) gfx_arc(cx, cy, 104, 14, -90, -90 + 3.6f * (float)pct, c);
    if (pct >= 0) snprintf(b, sizeof(b), "%d %%", full ? 100 : pct); else snprintf(b, sizeof(b), "–");
    gfx_text_box(&font_xl, 0, cy - 44, DISP_W, ALIGN_CENTER, b, C_TEXT);
    if (chg) {                                    // Blitz, atmet
        const float a = 0.65f + 0.35f * sinf((float)(s_now % 2000000) / 2000000.0f * 6.2831853f);
        const color_t bc = gfx_blend(C_BLACK, C_LISTEN, (unsigned)(255.0f * a));
        const float bx = (float)cx, by = (float)cy + 44;
        gfx_line(bx + 4, by - 15, bx - 7, by + 2, 4, bc);
        gfx_line(bx - 7, by + 2, bx + 7, by - 2, 4, bc);
        gfx_line(bx + 7, by - 2, bx - 4, by + 15, 4, bc);
    } else if (full) icon_check(cx, cy + 44, C_LISTEN);
    const int m = charge_min();
    if (chg && m >= 0) {
        if (m < 60) snprintf(b, sizeof(b), "%d min", m); else snprintf(b, sizeof(b), "%d h %02d min", m / 60, m % 60);
        gfx_text_box(&font_s, 0, 484, DISP_W, ALIGN_CENTER, "Voll in ca.", C_DIM);
        gfx_text_box(&font_l, 0, 512, DISP_W, ALIGN_CENTER, b, C_TEXT);
    } else {
        charge_text(b, sizeof(b));
        gfx_text_fit(&font_m, 16, 500, DISP_W - 32, ALIGN_CENTER, b, stop ? C_WARN : C_TEXT);
    }
}

static void off_frame(void)
{
    if (s_off == OFF_COUNT) outro_draw_count((float)(OFF_COUNT_US - (s_now - s_off_t)) / 1e6f, OFF_COUNT_US / 1e6f);
    else if (s_off == OFF_ANIM) outro_draw(s_off_an);
    else if (s_off == OFF_CHARGE) draw_charge();
    else gfx_fill_rect(0, 0, DISP_W, DISP_H, C_BLACK);
}

static bool off_key(key_type_t type, int value)      // true = Taste ist hier erledigt
{
    if (type == KEY_PWR_LONG && value && s_off == OFF_NO) {
        if (upd_progress() >= 0) return true;            // Update laeuft: nicht ausschalten
        if (s_tp.down) {                                 // ein Finger liegt noch: Knopf loslassen, ohne ihn auszuloesen
            if (s_tp.h.id != ID_NONE && s_tp.h.kind == H_PRESS) press(&s_tp.h, false);
            s_tp.down = false;
            s_tx.hot = -1;
        }
        s_boot_down = 0;
        s_dimmed = false;
        s_bl_ramp = 0;
        s_off = OFF_COUNT;
        s_off_t = s_now - PWR_HOLD_US;
        s_off_rel = s_off_frame = 0;
        outro_prepare();
        gfx_invalidate_all();
        return true;
    }
    if (s_off == OFF_NO) return type == KEY_PWR_LONG;
    s_last_input = s_now;
    if (type != KEY_PWR_LONG) return true;
    if (s_off == OFF_COUNT) {                            // vor Ablauf losgelassen: weiter wie vorher
        if (!value) { s_off = OFF_NO; set_light(s_set.brightness); gfx_invalidate_all(); }
        return true;
    }
    if (!value && !s_off_rel) s_off_rel = s_now;
    s_on_t = value && s_off == OFF_CHARGE ? s_now - PWR_HOLD_US : 0;
    return true;
}

static void off_step(void)
{
    const bool supply = s_c5.online && s_c5.chg > 0;     // USB oder Station liefert Strom
    // dem C5 sagen, dass Schluss ist; wiederholen, bis er es bestaetigt
    if (s_off >= OFF_ANIM && s_c5.online && s_now - s_off_send >= 500000) {
        const int want = s_off_rel ? 3 : 2;
        if (s_c5.power == 0) { if (s_off_rel) { s_off_send = s_now; link_set("off", 1); } }     // aeltere C5-Firmware
        else if (s_c5.power < want) { s_off_send = s_now; link_set("off", want); }
    }
    if (s_off == OFF_CHARGE && s_on_t && s_now - s_on_t >= ON_HOLD_US) {      // einschalten: beide Prozessoren neu starten
        set_light(0);
        link_set("off", 0);
        plat_restart();
        return;
    }
    if (s_now - s_off_frame < 33000) return;
    const float dt = s_off_frame ? (float)(s_now - s_off_frame) / 1e6f : 0.0f;
    s_off_frame = s_now;
    switch (s_off) {
    case OFF_COUNT:
        if (s_now - s_off_t >= OFF_COUNT_US) {
            s_off = OFF_ANIM;
            s_off_an = 0;
            s_off_send = 0;
            gfx_invalidate_all();
            break;
        }
        gfx_invalidate(DISP_W / 2 - OUTRO_R, OUTRO_CY - OUTRO_R, 2 * OUTRO_R, 2 * OUTRO_R);
        set_light(s_set.brightness);
        break;
    case OFF_ANIM:
        s_off_an += dt > 0.066f ? 0.066f : dt;
        set_light((int)((float)s_set.brightness * outro_light(s_off_an) + 0.5f));
        if (s_off_an >= OUTRO_T) { s_off = OFF_DARK; s_off_t = s_now; gfx_invalidate_all(); break; }
        // bewegt sich nur um das Logo; der Hintergrund wird zwischendurch ganz dunkel
        if (s_off_an > 0.80f && s_off_an < 1.32f) gfx_invalidate_all();
        else gfx_invalidate(0, 60, DISP_W, 420);
        break;
    case OFF_DARK:                                       // im Akkubetrieb ist hier gleich der Strom weg
        set_light(0);
        if ((supply && s_now - s_off_t > 300000) || (s_off_rel && s_now - s_off_rel > 5000000 && s_now - s_off_t > 5000000)) {
            s_off = OFF_CHARGE;
            s_off_t = s_last_input = s_now;
            s_on_t = s_nosup_t = 0;
            gfx_invalidate_all();
        }
        break;
    case OFF_CHARGE: {
        const float in = (float)(s_now - s_off_t) / 600000.0f, p = in > 1.0f ? 1.0f : in;      // weich einblenden
        const int full = s_now - s_last_input > 20000000 && s_set.brightness > 15 ? 15 : s_set.brightness;
        set_light((int)((float)full * p + 0.5f));
        if (supply || !s_c5.online) s_nosup_t = 0;
        else if (!s_nosup_t) s_nosup_t = s_now;
        else if (s_c5.power == 3 && s_now - s_nosup_t > 300000 && s_now - s_nosup_t < 6000000) set_light(0);   // abgesteckt: gleich ganz aus
        static int64_t t_sig;
        static int last_pct, last_chg, last_min;
        const int m = charge_min();
        if (s_now - t_sig >= 1000000 && (last_pct != s_bat_pct || last_chg != s_c5.chg || last_min != m)) {
            t_sig = s_now;
            last_pct = s_bat_pct; last_chg = s_c5.chg; last_min = m;
            gfx_invalidate_all();
        } else if (charging()) {
            static int64_t t_bolt;
            if (s_now - t_bolt >= 100000) { t_bolt = s_now; gfx_invalidate(DISP_W / 2 - 14, 330 + 24, 28, 40); }
        }
        break;
    }
    default: break;
    }
    if (gfx_dirty()) gfx_render(off_frame);
}


static void draw_with_beams(void) { draw(); cbeam_draw(); }

void ui_step(void)
{
    static int64_t t_link, t_bat = -10000000, t_anim, t_info, t_frame;
    s_now = plat_now_us();
    if (s_now - t_link >= 100000) { t_link = s_now; if (s_off) link_get(&s_c5); else poll(); }
    const int op = upd_progress();
    if (s_cw_on && (s_off || op != -1 || intro_running())) { s_cw_on = false; gfx_invalidate_all(); }
    if (op != s_ota_last) { s_ota_last = op; if (op >= 0 && s_dimmed) wake(); gfx_invalidate_all(); }
    if (s_now - t_bat >= 2000000) {
        t_bat = s_now;
        s_bat_mv = battery_mv();
        s_bat_pct = battery_percent();
        if (!charging()) s_ichg = 0;
        else s_ichg = s_ichg ? s_ichg + (s_c5.ichg_ma - s_ichg) / 8 : s_c5.ichg_ma;
    }
    if (s_off) { off_step(); return; }
    if (s_c5.online && s_c5.power > 1) {                  // Display neu gestartet, der C5 ist noch aus: einschalten
        static int64_t t_on;
        if (s_now - t_on >= 1000000) { t_on = s_now; link_set("off", 0); }
    }
    if (s_now - t_info >= 1000000) {
        t_info = s_now;
        plat_info(&s_info);
        if (s_scr == SCR_HOME && !s_c5.online) inval_content();      // Byte-Zahl und Neustarts laufend zeigen
    }
    if (s_toast[0] && s_now > s_toast_until) {
        s_toast[0] = 0;
        gfx_invalidate(0, DISP_H - NAV_H - 80, DISP_W, 80);
        gfx_invalidate(0, DISP_H - 90, DISP_W, 90);
    }
    // Schloss halten = entsperren
    if (s_locked && s_tp.down && s_tp.h.id == ID_LOCK && s_now - s_tp.t0 > 700000) {
        s_locked = false;
        s_tp.swallowed = true;
        inval_status();
        toast("Entsperrt");
    }
    // Abdunkeln
    const int dim_s = DIM_S[clampi(s_set.dim, 0, 4)];
    if (dim_s && !s_dimmed && !intro_running() && !s_tp.down && op == -1 && s_now - s_last_input > (int64_t)dim_s * 1000000) {
        s_dimmed = true;
        set_light(s_set.brightness > 12 ? 4 : 2);
    }
    // gehaltene +/- Knoepfe und Loeschtaste wiederholen
    if (s_tp.down && !s_tp.cancelled && !s_tp.scrolling && s_tp.h.kind == H_REPEAT && s_tp.h.id != ID_NONE && s_now >= s_tp.t_rep) {
        s_tp.t_rep = s_now + 130000;
        click(&s_tp.h);
    }
    if (s_scr == SCR_TEXT && s_tp.down && s_tx.hot >= 0 && s_keys[s_tx.hot].code == K_BKSP &&
        s_now - s_tx.t_hot > 450000 && s_now - s_tx.t_rep > 110000) {
        s_tx.t_rep = s_now;
        kb_apply(s_tx.hot);
    }
    // Nachlauf beim Rollen
    if (!s_tp.down && fabsf(s_vel) > 30.0f && s_now - t_frame >= 16000) {
        const float dt = (float)(s_now - t_frame) / 1e6f;
        const int ns = clampi(s_scroll[s_scr] + (int)(s_vel * (dt > 0.05f ? 0.05f : dt)), 0, s_scroll_max);
        s_vel *= 0.90f;
        if (ns == s_scroll[s_scr] && (ns == 0 || ns == s_scroll_max)) s_vel = 0;
        if (ns != s_scroll[s_scr]) { s_scroll[s_scr] = ns; gfx_invalidate(0, s_view.y, DISP_W, s_view.h); }
        t_frame = s_now;
    } else if (s_tp.down || fabsf(s_vel) <= 30.0f) {
        if (!s_tp.down) s_vel = 0;
        t_frame = s_now;
    }
    if (s_scroll[s_scr] > s_scroll_max && !s_tp.down && has_list()) { s_scroll[s_scr] = s_scroll_max; inval_content(); }
    // Wartekreise und Schreibmarke
    if (s_nanim && s_now - t_anim >= 50000) {
        t_anim = s_now;
        for (int i = 0; i < s_nanim; i++) inval_rect(&s_anim[i]);
    }
    // Startanimation: solange sie laeuft, zeichnet nur sie; ein-/ausgeblendet wird mit der Hintergrundbeleuchtung
    if (intro_running()) {
        static int64_t t_boot;
        if (s_now - t_boot >= 50000) { t_boot = s_now; boot_step(); }
        if (intro_step(s_now)) {
            const int64_t t0 = plat_now_us();
            gfx_render(intro_frame);
            intro_note_frame((uint32_t)(plat_now_us() - t0));
        }
        // wartet der Start lange auf den Server, wird das Licht nach 1 min schwaecher (Akku)
        const float save = s_boot && s_now - s_last_input > 60000000 ? 0.35f : 1.0f;
        set_light((int)((float)s_set.brightness * intro_light() * save + 0.5f));
        if (intro_running()) return;
        s_boot_t = 0;
        s_last_input = s_now;
        s_collect = true;                                // vorbei: Oberflaeche ganz neu (inkl. Bedienflaechen) ...
        gfx_render(draw);
        s_bl_ramp = s_now;                               // ... und dann das Licht hochfahren
        set_light(0);
    }
    if (s_bl_ramp) {
        const float p = (float)(s_now - s_bl_ramp) / 350000.0f;
        if (p >= 1.0f) { s_bl_ramp = 0; set_light(s_set.brightness); }
        else set_light((int)((float)s_set.brightness * (1.0f - (1.0f - p) * (1.0f - p)) + 0.5f));
    }
    // hoechstens ca. 33 Bilder/s: jedes Bild schreibt in den PSRAM, aus dem das Display gleichzeitig liest
    static int64_t t_render;
    if (s_now - t_render < 30000) return;
    if (s_cw_on) {
        const float dt = (float)(s_now - s_cw_last) / 1e6f;
        s_cw_last = s_now;
        s_cw_t += dt > 0.1f ? 0.1f : dt;                 // dauert ein Bild laenger, springen die Strahlen nicht
        if (s_cw_t >= CBEAM_T) { s_cw_on = false; s_cw_dur = s_now - s_cw_t0; gfx_invalidate_all(); }
        else cbeam_step(s_cw_t);
    }
    if (gfx_dirty()) {
        t_render = s_now;
        s_collect = true;
        const int64_t t0 = plat_now_us();
        gfx_render(s_cw_on ? draw_with_beams : draw);
        const uint32_t us = (uint32_t)(plat_now_us() - t0);
        if (s_cw_on) { s_cw_frames++; if (us > s_cw_max_us) s_cw_max_us = us; }
    }
}

void ui_init(void)
{
    s_now = plat_now_us();
    s_last_input = s_now;
    plat_settings_load(&s_set);
    s_set.brightness = clampi(s_set.brightness, 5, 100);
    s_set.dim = clampi(s_set.dim, 0, 4);
    plat_flip(s_set.flip);
    plat_info(&s_info);
    s_view = (rect_t){ 0, CY, DISP_W, CH };
    s_tx.hot = -1;
    gfx_invalidate_all();
    s_collect = true;
    // Animation (oder nur das Logo), dann warten bis verbunden, dann blendet es in die Oberflaeche ueber
    s_boot = true;
    if (s_set.intro) intro_start(s_now); else intro_start_logo(s_now);
    intro_hold(true);
    s_now = plat_now_us();                               // das Vorbereiten hat Zeit gekostet
    intro_step(s_now);
    gfx_render(intro_frame);
    set_light(0);                                        // das Licht faehrt in der Animation hoch
}

// ---------------------------------------------------------------- Konsole: status
void ui_print_status(void)
{
    static const char *const scr_names[SCR_COUNT] = { "Kanäle", "Audio I/O", "Audio", "Buttons", "System", "Netzwerk",
                                                      "WLAN wählen", "Server suchen", "Texteingabe", "Info", "Testbild",
                                                      "Touch-Test", "Profil", "Taste belegen", "Direkt-Knopf", "Personen" };
    static c5_state_t c;
    static plat_info_t pi;
    link_get(&c);
    plat_info(&pi);
    printf("\n=== NR Display 2.8B (ESP32-S3-Touch-LCD-2.8B) === Firmware %s, gebaut %s, Laufzeit %lld s\n", plat_version(),
           plat_build(), (long long)(plat_now_us() / 1000000));
    printf("Anzeige: Seite '%s', Helligkeit %d %%, %s%s%s, Akku %d mV (%d %%)\n", scr_names[s_scr], s_set.brightness,
           s_set.flip ? "gedreht" : "normal", s_locked ? ", Touch gesperrt" : "", s_dimmed ? ", abgedunkelt" : "",
           battery_mv(), battery_percent());
    printf("Letzter Start: %s, Neustarts seit dem Einschalten: %d\n", pi.reset, pi.restarts);
    printf("Touch: %s, letzte Position %d/%d. Drehgeber: %s. Bildaufbau %d ms\n", pi.touch, s_tp.x, s_tp.y,
           pi.keys, pi.draw_ms);
    printf("C5-Verbindung (UART TX GPIO43, RX GPIO44): %s, %lu Zeilen / %lu Byte empfangen, %lu verworfen\n",
           c.online ? "OK" : "KEINE (TXD->GP3, RXD<-GP2, GND?)", (unsigned long)c.lines, (unsigned long)c.bytes,
           (unsigned long)c.bad_lines);
    printf("  Verbindung verloren: %lu-mal, laengste Pause %lu ms (ab 2500 ms gilt sie als verloren)\n",
           (unsigned long)c.link_lost, (unsigned long)c.gap_max_ms);
    if (!c.online)
        printf("  0 Byte: am Display kommt nichts an (C5-GP2 -> Display-RXD pruefen). Bytes, aber 0 Zeilen: Stoerung/Baudrate.\n"
               "  Ob der C5 das Display hoert: 'c5 status', erste Zeile 'S3 28b-...' (sonst Display-TXD -> C5-GP3 pruefen).\n");
    if (c.online) {
        printf("C5: WLAN %s%s (%d dBm), Codec %s, Talk %s, Mic %.1f dBFS, Ausgang %.1f dBFS\n",
               c.wifi ? "verbunden mit " : "nicht verbunden", c.wifi ? c.ssid : "", c.rssi, c.codec_ok ? "ok" : "FEHLT",
               c.talk ? "AN" : "aus", (double)(c.mic == 1 ? c.jack_db : c.board_db), (double)c.out_db);
        printf("Intercom: %s%s%s, Server %s, Benutzer '%s', %d Kanaele\n", com_state_text(c.com_state),
               c.com_msg[0] ? " - " : "", c.com_msg, c.com_ip[0] ? c.com_ip : "-", c.com_user, c.com_nch);
        static link_channel_t ch[LINK_MAX_CH];
        const int n = link_get_channels(ch, LINK_MAX_CH, NULL);
        for (int i = 0; i < n; i++) {
            printf("   %2d %-24s %s %s Lautst. %3d%s\n", i, ch[i].name, ch[i].joined ? "HOERT" : "aus  ",
                   ch[i].talk ? "TALK" : "    ", ch[i].volume, ch[i].talkers ? "  (jemand spricht)" : "");
        }
    }
    if (c.online) {
        static link_in_t in[LINK_MAX_IO];
        static link_out_t out[LINK_MAX_IO];
        int ni = 0, no = 0;
        const bool ok = link_get_io(in, &ni, out, &no, NULL);
        printf("Externe Ein-/Ausgaenge: %s, %d Eingaenge, %d Ausgaenge\n", ok ? "vom Server geliefert" : "Server liefert keine", ni, no);
        for (int i = 0; i < ni; i++)
            printf("   Ein %2d %-24s %s Lautst. %3d%s\n", i, in[i].name, in[i].on ? "HOEREN" : "      ", in[i].vol,
                   in[i].st == 1 ? "  GERAET FEHLT" : in[i].st == 2 ? "  deaktiviert" : "");
        for (int i = 0; i < no; i++)
            printf("   Aus %2d %-24s %s Lautst. %3d%s%s%s\n", i, out[i].name, out[i].talk ? "TALK" : "    ", out[i].vol,
                   out[i].st == 1 ? "  GERAET FEHLT" : out[i].st == 2 ? "  deaktiviert" : "", out[i].busy[0] ? "  es spricht: " : "",
                   out[i].busy);
    }
    if (c.online) {
        printf("Direkt-Knoepfe: %s, %d Knoepfe\n", s_dir_ok ? "vom Server geliefert" : "Server liefert keine", s_ndir);
        for (int i = 0; i < s_ndir; i++)
            printf("   %-24s Taste %d, %s%s, Personen %d\n", s_dir[i].name, s_dir[i].key, s_dir[i].toggle ? "umschalten" : "halten",
                   s_dir[i].active ? ", AKTIV" : "", s_dir[i].nt);
    }
    {
        char b[120];
        intro_stats(b, sizeof(b));
        printf("Startanimation (%s): %s\n", s_set.intro ? "an" : "aus", b);
        if (s_cw_dur) printf("Ladestrahlen: %lu Bilder in %.1f s, laengstes Bild %lu ms\n", (unsigned long)s_cw_frames,
                             (double)s_cw_dur / 1e6, (unsigned long)(s_cw_max_us / 1000));
    }
    printf("RAM: intern frei %u KB, PSRAM frei %u KB\n\n", pi.ram_int_kb, pi.ram_ps_kb);
}
