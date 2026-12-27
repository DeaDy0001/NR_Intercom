// Intercom-Client: NR_Com Device-Gateway (HTTP/JSON + RTP), siehe docs/device-gateway-api.md
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "com.h"
#include "settings.h"
#include "audio.h"
#include "net.h"
#include "rtp.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "esp_app_desc.h"
#include "esp_http_client.h"
#include "cJSON.h"
#include "jscan.h"
#include "lwip/netdb.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

static const char *TAG = "com";
static volatile bool s_pair_req;            // Anlernen am Display gestartet
static volatile int64_t s_pair_t;
static int s_survey = -1, s_survey_done = -1;   // "survey" aus /state: Auftrag und zuletzt erledigter

typedef struct {
    char cmd[10];
    int  ch_id;
    int  value;
} cmd_t;

static SemaphoreHandle_t s_lock;
static QueueHandle_t s_q;
static volatile bool s_stop, s_stopped;    // com_stop(): abmelden und nicht mehr anmelden
static TaskHandle_t s_task;
static com_channel_t s_ch[COM_MAX_CH];
static com_member_t s_mem[COM_MAX_MEM];        // Teilnehmer des beobachteten Kanals
static int s_mem_n, s_mem_ch = -1;             // Anzahl und Kanal-ID, zu der die Liste gehoert (-1 = keine)
static int s_watch = -1;                       // Kanal-ID, die der Server beobachten soll (-1 = keine)
static int64_t s_watch_sent;                   // wann zuletzt an den Server gemeldet
static bool s_watch_off;                       // Antwort mit Teilnehmern war nicht lesbar: in dieser Sitzung nicht mehr
static com_in_t s_in[COM_MAX_IO];              // externe Eingaenge
static com_out_t s_out[COM_MAX_IO];            // externe Ausgaenge
static int64_t s_io_pending[2][COM_MAX_IO];    // lokale Aenderung, Server-Stand noch nicht abwarten ([0] ein, [1] aus)
static uint32_t s_io_sig;                      // Pruefsumme der Ein-/Ausgaenge (fuer io_rev)
static com_direct_t s_dir[COM_MAX_DIRECT];      // eigene Direkt-Knoepfe
static int64_t s_dir_pending[COM_MAX_DIRECT];  // lokal geschaltet, Server-Stand noch nicht abwarten
static uint32_t s_dir_sig;
void link_send_note(const char *text);         // link.c: kurze Meldung am Display
static int64_t s_pending_until[COM_MAX_CH];   // lokale Aenderung, Server-Stand noch nicht abwarten
static com_status_t s_st;
static char s_token[48];
static char s_base[64];                        // http://<ip>:<port>/device/v1
static volatile bool s_restart;
static volatile bool s_relogin;
static volatile bool s_force_poll;   // naechste Abfrage von /state sofort (z. B. nach dem Speichern eines Knopfs)
static volatile bool s_hold;      // PIN auf anderem Bodypack bzw. abgeloest: erst nach einer Eingabe am Display anmelden
static volatile bool s_force;     // naechster Login mit "force": das andere Bodypack abmelden

const char *com_state_name(com_state_t s)
{
    switch (s) {
    case COM_OFF:       return "aus";
    case COM_NO_WIFI:   return "kein WLAN";
    case COM_SEARCH:    return "suche Server";
    case COM_PIN_WRONG: return "PIN abgelehnt";
    case COM_ONLINE:    return "verbunden";
    case COM_NO_PIN:    return "abgemeldet";
    case COM_PASSWORD:  return "Passwort noetig";
    case COM_IN_USE:    return "PIN schon auf anderem Bodypack";
    case COM_REPLACED:  return "von anderem Bodypack abgeloest";
    case COM_PAIR:      return "Anlernen";
    default:            return "Fehler";
    }
}

static void set_state(com_state_t st, const char *msg)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool changed = s_st.state != st || strcmp(s_st.msg, msg ? msg : "");
    s_st.state = st;
    strlcpy(s_st.msg, msg ? msg : "", sizeof(s_st.msg));
    xSemaphoreGive(s_lock);
    if (changed) ESP_LOGI(TAG, "%s%s%s", com_state_name(st), msg && msg[0] ? ": " : "", msg ? msg : "");
}

// wartet, bricht aber sofort ab, wenn com_restart() aufgerufen wird
static void nap(int ms)
{
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(ms));
}

// ---------------------------------------------------------------- HTTP
static int http_req(const char *url, const char *body, char *resp, int resp_max, int timeout_ms)
{
    esp_http_client_config_t cfg = {
        .url = url,
        .timeout_ms = timeout_ms,
        .buffer_size = 1024,
        .buffer_size_tx = 512,
        .disable_auto_redirect = true,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) return -1;
    int blen = body ? (int)strlen(body) : 0;
    esp_http_client_set_method(c, body ? HTTP_METHOD_POST : HTTP_METHOD_GET);
    if (body) esp_http_client_set_header(c, "Content-Type", "application/json");
    int status = -1;
    if (resp_max > 0) resp[0] = 0;
    if (esp_http_client_open(c, blen) == ESP_OK) {
        if (blen == 0 || esp_http_client_write(c, body, blen) == blen) {
            esp_http_client_fetch_headers(c);
            status = esp_http_client_get_status_code(c);
            int n = 0, r;
            while (n < resp_max - 1 && (r = esp_http_client_read(c, resp + n, resp_max - 1 - n)) > 0) n += r;
            if (resp_max > 0) resp[n] = 0;
        }
    }
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    return status;
}

// Text als JSON-String schreiben (mit Anfuehrungszeichen), fuer Name, PIN und Passwort
static void json_str(char *out, size_t max, const char *in)
{
    size_t o = 0;
    if (max < 3) { if (max) out[0] = 0; return; }
    out[o++] = '"';
    for (; *in && o + 8 < max; in++) {
        const unsigned char c = (unsigned char)*in;
        if (c == '"' || c == '\\') { out[o++] = '\\'; out[o++] = (char)c; }
        else if (c < 0x20) o += (size_t)snprintf(out + o, max - o, "\\u%04x", c);
        else out[o++] = (char)c;
    }
    out[o++] = '"';
    out[o] = 0;
}

static bool resolve(const char *host, char ip[16])
{
    struct in_addr a;
    if (inet_pton(AF_INET, host, &a) == 1) {          // schon eine IP
        strlcpy(ip, host, 16);
        return true;
    }
    struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM };
    struct addrinfo *res = NULL;
    if (getaddrinfo(host, NULL, &hints, &res) != 0 || !res) return false;   // .local per mDNS
    inet_ntop(AF_INET, &((struct sockaddr_in *)res->ai_addr)->sin_addr, ip, 16);
    freeaddrinfo(res);
    return true;
}

// UTF-8 nicht mitten im Zeichen abschneiden
static void utf8_copy(char *dst, const char *src, size_t n)
{
    strlcpy(dst, src, n);
    size_t len = strlen(dst);
    if (len < n - 1) return;
    size_t i = len;
    while (i > 0 && ((unsigned char)dst[i - 1] & 0xC0) == 0x80) i--;    // Folgebytes
    if (i > 0 && ((unsigned char)dst[i - 1] & 0xC0) == 0xC0) {          // Startbyte eines Mehrbyte-Zeichens
        unsigned char lead = (unsigned char)dst[i - 1];
        size_t need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2;
        if (len - (i - 1) < need) dst[i - 1] = 0;
    }
}

// ---------------------------------------------------------------- Server-Suche
// Broadcast "NRCOM_DISCOVER 1" an UDP 3010, jeder NR_Com-Server antwortet mit
// {"nrcom":1,"api":1,"name":"NR_Com","project":{"id":1,"name":"..."},"port":3002}
// GET /device/v1/hello an ip:port; true = Gateway antwortet
static bool probe_hello(const char *ip, uint16_t port, com_server_t *sv)
{
    char url[64], resp[256];
    snprintf(url, sizeof(url), "http://%s:%u/device/v1/hello", ip, port);
    if (http_req(url, NULL, resp, sizeof(resp), 1500) != 200) return false;
    cJSON *root = cJSON_Parse(resp);
    if (!root) return false;
    const cJSON *api = cJSON_GetObjectItem(root, "api");
    bool ok = cJSON_IsNumber(api);
    if (ok) {
        strlcpy(sv->ip, ip, sizeof(sv->ip));
        sv->port = port;
        const cJSON *nm = cJSON_GetObjectItem(root, "name");
        const cJSON *pr = cJSON_GetObjectItem(root, "project");
        const cJSON *pn = pr ? cJSON_GetObjectItem(pr, "name") : NULL;
        utf8_copy(sv->name, cJSON_IsString(nm) ? nm->valuestring : "NR_Com", sizeof(sv->name));
        utf8_copy(sv->project, cJSON_IsString(pn) ? pn->valuestring : "nr-com.local", sizeof(sv->project));
    }
    cJSON_Delete(root);
    return ok;
}

int com_discover(com_server_t *out, int max, int ms)
{
    int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s < 0) return 0;
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, &one, sizeof(one));
    struct timeval tv = { .tv_sec = 0, .tv_usec = 200000 };
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    struct sockaddr_in any = { .sin_family = AF_INET, .sin_port = 0, .sin_addr.s_addr = htonl(INADDR_ANY) };
    bind(s, (struct sockaddr *)&any, sizeof(any));

    static const char req[] = "NRCOM_DISCOVER 1\n";
    int n = 0;
    int64_t end = esp_timer_get_time() + (int64_t)ms * 1000, next_send = 0;
    char buf[300];
    while (esp_timer_get_time() < end && n < max) {      // alle gewuenschten Server gefunden: nicht weiter warten
        int64_t now = esp_timer_get_time();
        if (now >= next_send) {                          // alle 500 ms wiederholen (UDP kann verloren gehen)
            next_send = now + 500000;
            struct sockaddr_in dst = { .sin_family = AF_INET, .sin_port = htons(COM_DISC_PORT) };
            dst.sin_addr.s_addr = htonl(INADDR_BROADCAST);
            sendto(s, req, sizeof(req) - 1, 0, (struct sockaddr *)&dst, sizeof(dst));
            uint32_t bc = net_broadcast_addr();
            if (bc) {
                dst.sin_addr.s_addr = bc;
                sendto(s, req, sizeof(req) - 1, 0, (struct sockaddr *)&dst, sizeof(dst));
            }
        }
        struct sockaddr_in from;
        socklen_t fl = sizeof(from);
        int len = recvfrom(s, buf, sizeof(buf) - 1, 0, (struct sockaddr *)&from, &fl);
        if (len <= 0) continue;
        buf[len] = 0;
        cJSON *root = cJSON_Parse(buf);
        if (!root) continue;
        const cJSON *ok = cJSON_GetObjectItem(root, "nrcom");
        const cJSON *port = cJSON_GetObjectItem(root, "port");
        if (cJSON_IsNumber(ok) && cJSON_IsNumber(port)) {
            char ip[16];
            inet_ntop(AF_INET, &from.sin_addr, ip, sizeof(ip));
            int k;
            for (k = 0; k < n; k++) if (!strcmp(out[k].ip, ip)) break;
            if (k == n && n < max) {
                com_server_t *sv = &out[n++];
                strlcpy(sv->ip, ip, sizeof(sv->ip));
                sv->port = (uint16_t)port->valueint;
                const cJSON *nm = cJSON_GetObjectItem(root, "name");
                const cJSON *pr = cJSON_GetObjectItem(root, "project");
                const cJSON *pn = pr ? cJSON_GetObjectItem(pr, "name") : NULL;
                utf8_copy(sv->name, cJSON_IsString(nm) ? nm->valuestring : "NR_Com", sizeof(sv->name));
                utf8_copy(sv->project, cJSON_IsString(pn) ? pn->valuestring : "", sizeof(sv->project));
            }
        }
        cJSON_Delete(root);
    }
    close(s);

    // Rueckfall: Server antwortet (noch) nicht auf die Suche -> mDNS-Namen von NR_Com fragen und
    // direkt am Gateway nachsehen (Port: eingestellt, 3002 = SSL an, 3000 = SSL aus)
    if (n == 0 && max > 0 && !net_in_setup()) {            // im Anlern-Netz ist die Namensaufloesung gesperrt und kostet nur Zeit
        char ip[16];
        if (resolve("nr-com.local", ip)) {
            const uint16_t ports[3] = { g_set.com_port, 3002, 3000 };
            for (int i = 0; i < 3 && n == 0; i++) {
                if (i > 0 && ports[i] == ports[0]) continue;
                if (probe_hello(ip, ports[i], &out[0])) n = 1;
            }
        }
    }
    return n;
}

// Server-Adresse bestimmen: "auto" = Suche per Broadcast, sonst/danach Name oder IP aufloesen
static bool find_server(char ip[16], uint16_t *port)
{
    const bool autom = !strcmp(g_set.com_host, COM_HOST_AUTO);
    *port = g_set.com_port;
    if (autom) {
        com_server_t sv[1];
        if (com_discover(sv, 1, 1600) > 0) {
            strlcpy(ip, sv[0].ip, 16);
            *port = sv[0].port;
            ESP_LOGI(TAG, "Server gefunden: %s (%s) %s:%u", sv[0].name, sv[0].project, ip, *port);
            return true;
        }
        return false;                                   // com_discover hat nr-com.local schon versucht
    }
    return resolve(g_set.com_host, ip);
}

// ---------------------------------------------------------------- Zustand
// Senden, solange in mindestens einem Kanal ODER auf mindestens einem Ausgang Talk an ist
static void update_talk_locked(void)
{
    bool any = false;
    for (int i = 0; i < s_st.nch; i++) any |= s_ch[i].joined && s_ch[i].talk;
    for (int i = 0; i < s_st.nout; i++) any |= s_out[i].talk;
    g_talk = any;
}

static uint32_t fnv(uint32_t h, const void *p, size_t n)
{
    const uint8_t *b = p;
    while (n--) { h ^= *b++; h *= 16777619u; }
    return h;
}

static void io_changed_locked(void)             // io_rev nur erhoehen, wenn sich wirklich etwas geaendert hat
{
    uint32_t h = fnv(2166136261u, s_in, sizeof(com_in_t) * (size_t)s_st.nin);
    h = fnv(h, s_out, sizeof(com_out_t) * (size_t)s_st.nout);
    h = fnv(h, &s_st.nin, sizeof(s_st.nin));
    h = fnv(h, &s_st.nout, sizeof(s_st.nout));
    h = fnv(h, &s_st.io_ok, sizeof(s_st.io_ok));
    if (h != s_io_sig) { s_io_sig = h; s_st.io_rev++; }
}

static void js_name(const char *v, char *out, size_t max, const char *def)
{
    if (!js_str(v, out, max)) strlcpy(out, def, max);
}

static void dir_changed_locked(void)
{
    uint32_t h = fnv(2166136261u, s_dir, sizeof(com_direct_t) * (size_t)s_st.ndirect);
    h = fnv(h, &s_st.ndirect, sizeof(s_st.ndirect));
    h = fnv(h, &s_st.dir_ok, sizeof(s_st.dir_ok));
    if (h != s_dir_sig) { s_dir_sig = h; s_st.dir_rev++; }
}

static int8_t js_tri(const char *v) { return v ? (js_true(v) ? 1 : 0) : -1; }   // true/false, fehlt = -1

// "direct": [{ id, name, key, mode, active, (targets, isolate, duck, reply) }]
static void parse_direct_locked(const char *jd, int64_t now)
{
    s_st.dir_ok = js_is_arr(jd);
    int n = 0;
    for (const char *e = js_first(jd); e && n < COM_MAX_DIRECT; e = js_next(e), n++) {
        com_direct_t d;
        memset(&d, 0, sizeof(d));
        d.id = (int)js_int(js_find(e, "id"), 0);
        js_name(js_find(e, "name"), d.name, sizeof(d.name), "?");
        const long k = js_int(js_find(e, "key"), 0);
        d.key = (int8_t)(k >= 1 && k <= 9 ? k : 0);
        char mode[8] = "";
        js_str(js_find(e, "mode"), mode, sizeof(mode));
        d.toggle = !strcmp(mode, "toggle");
        d.active = js_true(js_find(e, "active"));
        d.reply = js_tri(js_find(e, "reply"));
        d.isolate = js_tri(js_find(e, "isolate"));
        d.duck = (int8_t)js_int(js_find(e, "duck"), -1);
        const char *jt = js_find(e, "targets");
        d.nt = js_is_arr(jt) ? 0 : 255;
        for (const char *t = js_first(jt); t && d.nt < COM_DIRECT_TGT; t = js_next(t)) d.targets[d.nt++] = (int)js_int(t, 0);
        if (n < s_st.ndirect && s_dir[n].id == d.id && now < s_dir_pending[n]) d.active = s_dir[n].active;
        s_dir[n] = d;
    }
    s_st.ndirect = n;
    dir_changed_locked();
}

// Antwort von GET /state lesen. Ohne cJSON: die Antwort ist mehrere KB gross, der Baum dazu braeuchte
// 20 KB und mehr vom freien RAM. jscan arbeitet direkt auf dem Text.
static bool parse_state(const char *json, uint32_t *rev)
{
    if (!js_valid(json)) return false;                     // auch: abgeschnitten, weil der Puffer zu klein war
    const char *jrev = js_find(json, "rev");
    const char *jch = js_find(json, "channels");
    if (!jrev || !js_is_arr(jch)) return false;
    s_survey = (int)js_int(js_find(json, "survey"), -1);
    *rev = (uint32_t)js_int(jrev, 0);
    int64_t now = esp_timer_get_time();
    xSemaphoreTake(s_lock, portMAX_DELAY);
    struct { int id; bool joined, talk; uint8_t volume; } old[COM_MAX_CH];   // nur was die Uebergangsregel braucht
    int old_n = s_st.nch;
    for (int i = 0; i < old_n; i++) {
        old[i].id = s_ch[i].id; old[i].joined = s_ch[i].joined; old[i].talk = s_ch[i].talk; old[i].volume = s_ch[i].volume;
    }
    int n = 0;
    int mem_ch = -1;
    for (const char *c = js_first(jch); c && n < COM_MAX_CH; c = js_next(c)) {
        com_channel_t *ch = &s_ch[n];
        ch->id = (int)js_int(js_find(c, "id"), -1);
        js_name(js_find(c, "name"), ch->name, sizeof(ch->name), "?");
        ch->joined = js_true(js_find(c, "joined"));
        ch->talk = js_true(js_find(c, "talk"));
        ch->volume = (uint8_t)js_int(js_find(c, "volume"), 100);
        ch->talkers = (uint8_t)js_int(js_find(c, "talkers"), 0);
        ch->count = (int16_t)js_int(js_find(c, "count"), -1);
        // wer gerade spricht (neuere Server), und fuer den beobachteten Kanal die Teilnehmer:
        // "members": [{ "name": "...", "flags": <Bits> }]
        js_name(js_find(c, "speaker"), ch->speaker, sizeof(ch->speaker), "");
        // Direktverbindung: "direct": { role, from, reply, isolate, with: [...] }
        const char *jd = js_find(c, "direct");
        ch->direct = js_is_obj(jd) || ch->id >= COM_DIRECT_BASE ? 1 : 0;
        ch->reply = false;
        ch->with[0] = 0;
        if (js_is_obj(jd)) {
            char role[8] = "";
            js_str(js_find(jd, "role"), role, sizeof(role));
            if (!strcmp(role, "target")) ch->direct = 2;
            const char *rp = js_find(jd, "reply");
            ch->reply = rp ? js_true(rp) : true;
            for (const char *w = js_first(js_find(jd, "with")); w; w = js_next(w)) {
                char nm[COM_NAME_LEN];
                if (!js_str(w, nm, sizeof(nm))) continue;
                if (ch->with[0]) strlcat(ch->with, ", ", sizeof(ch->with));
                strlcat(ch->with, nm, sizeof(ch->with));
            }
        }
        const char *jm = js_find(c, "members");
        if (js_is_arr(jm) && ch->id == s_watch) {
            mem_ch = ch->id;
            s_mem_n = 0;
            for (const char *m = js_first(jm); m && s_mem_n < COM_MAX_MEM; m = js_next(m)) {
                com_member_t *mm = &s_mem[s_mem_n++];
                js_name(js_find(m, "name"), mm->name, sizeof(mm->name), "?");
                mm->flags = (uint8_t)js_int(js_find(m, "flags"), 0);
            }
        }
        // gerade lokal geaendert und Server hat es noch nicht uebernommen: lokalen Stand behalten
        if (n < old_n && old[n].id == ch->id && now < s_pending_until[n]) {
            ch->joined = old[n].joined;
            ch->talk = old[n].talk;
            ch->volume = old[n].volume;
        }
        n++;
    }
    s_st.nch = n;
    s_st.rev++;
    s_mem_ch = mem_ch;
    char user[sizeof(s_st.user)];
    if (js_str(js_find(json, "user"), user, sizeof(user))) strlcpy(s_st.user, user, sizeof(s_st.user));

    // Externe Ein-/Ausgaenge: "io": { "in": [...], "out": [...] }
    const char *io = js_find(json, "io");
    s_st.io_ok = js_is_obj(io);
    int ni = 0, no = 0;
    for (const char *e = js_first(js_find(io, "in")); e && ni < COM_MAX_IO; e = js_next(e), ni++) {
        com_in_t v;
        memset(&v, 0, sizeof(v));
        v.id = (int)js_int(js_find(e, "id"), -1);
        js_name(js_find(e, "name"), v.name, sizeof(v.name), "?");
        v.on = js_true(js_find(e, "on"));
        v.vol = (uint8_t)js_int(js_find(e, "vol"), 100);
        v.st = (uint8_t)js_int(js_find(e, "st"), 0);
        if (ni < s_st.nin && s_in[ni].id == v.id && now < s_io_pending[0][ni]) { v.on = s_in[ni].on; v.vol = s_in[ni].vol; }
        s_in[ni] = v;
    }
    for (const char *e = js_first(js_find(io, "out")); e && no < COM_MAX_IO; e = js_next(e), no++) {
        com_out_t v;
        memset(&v, 0, sizeof(v));
        v.id = (int)js_int(js_find(e, "id"), -1);
        js_name(js_find(e, "name"), v.name, sizeof(v.name), "?");
        v.talk = js_true(js_find(e, "talk"));
        v.vol = (uint8_t)js_int(js_find(e, "vol"), 100);
        v.st = (uint8_t)js_int(js_find(e, "st"), 0);
        js_name(js_find(e, "busy"), v.busy, sizeof(v.busy), "");
        if (no < s_st.nout && s_out[no].id == v.id && now < s_io_pending[1][no]) { v.talk = s_out[no].talk; v.vol = s_out[no].vol; }
        s_out[no] = v;
    }
    s_st.nin = ni;
    s_st.nout = no;
    io_changed_locked();
    parse_direct_locked(js_find(json, "direct"), now);
    update_talk_locked();
    xSemaphoreGive(s_lock);
    return true;
}

// Sitzung endgueltig beenden (nur bei Aenderung von Server/PIN, Intercom aus oder abgelaufener Sitzung)
static void go_offline(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_st.nch = 0;
    s_st.rev++;
    s_st.nin = s_st.nout = 0;                  // Sitzung zu Ende: Sprechen auf allen Ausgaengen ist am Server aus
    s_st.user_id = -1;
    s_st.has_pw = -1;
    s_st.role[0] = 0;
    s_st.io_ok = false;
    io_changed_locked();
    s_st.ndirect = 0;
    s_st.dir_ok = false;
    dir_changed_locked();
    s_st.server_ip[0] = 0;
    g_talk = false;
    xSemaphoreGive(s_lock);
    s_token[0] = 0;
    rtp_update_target();          // zurueck auf das manuell eingestellte RTP-Ziel
}

static char s_sess_ip[16];        // eigene IP, unter der die Sitzung laeuft (Wechsel -> fortsetzen)
static char s_srv_ip[16];         // Server der laufenden Sitzung
static uint16_t s_srv_port;

static void my_ip(char out[16])
{
    net_info_t ni;
    net_get_info(&ni);
    strlcpy(out, ni.connected ? ni.ip : "", 16);
}

// Sitzung fortsetzen statt neu anmelden: nach Funkloch, AP-Wechsel, Wechsel WLAN <-> LAN (Basisstation).
// Der Server leitet nur das Audio auf die neue Adresse um, ohne Verlassen/Beitreten bei den anderen.
// 1 = fortgesetzt, 0 = Sitzung unbekannt (-> neu anmelden), -1 = Server nicht erreichbar
// 401 {"error":"replaced","by":"Bodypack 2"}: ein anderes Bodypack hat mit unserer PIN uebernommen.
// Nicht von selbst neu anmelden (sonst werfen sich beide Geraete gegenseitig hinaus), am Display nachfragen.
static bool check_replaced(int st, const char *resp)
{
    if (st != 401 || !resp) return false;
    char err[16] = "", by[40] = "";
    js_str(js_find(resp, "error"), err, sizeof(err));
    if (strcmp(err, "replaced")) return false;
    js_str(js_find(resp, "by"), by, sizeof(by));
    s_hold = true;
    s_relogin = true;
    set_state(COM_REPLACED, by[0] ? by : "anderes Bodypack");
    return true;
}

static int s_resume_http;         // letzter Fehler beim Fortsetzen (0 = keine Antwort)

static int resume(uint16_t *rtp_port)
{
    s_resume_http = 0;
    static char resp[384];
    char url[96], body[160];
    snprintf(url, sizeof(url), "%s/resume", s_base);
    snprintf(body, sizeof(body), "{\"token\":\"%s\",\"rtpPort\":%u,\"ssrc\":%lu}", s_token, g_set.local_port,
             (unsigned long)rtp_get_ssrc());
    int st = http_req(url, body, resp, sizeof(resp), 4000);
    if (check_replaced(st, resp)) return -2;
    // 401 token: unbekannt / Gnadenfrist vorbei, 404: Server kennt 'resume' (noch) nicht, 400: rtpPort abgelehnt
    // -> normaler Login (mit derselben deviceId uebernimmt der Server die Sitzung ebenfalls ohne Ab-/Anmelden)
    if (st == 401 || st == 404 || st == 400) return 0;
    if (st != 200) { s_resume_http = st; return -1; }    // z. B. 503 audio: gleich noch einmal versuchen
    cJSON *root = cJSON_Parse(resp);
    const cJSON *tok = root ? cJSON_GetObjectItem(root, "token") : NULL;
    const cJSON *rtp = root ? cJSON_GetObjectItem(root, "rtp") : NULL;
    const cJSON *port = rtp ? cJSON_GetObjectItem(rtp, "port") : NULL;
    int ok = cJSON_IsNumber(port) ? 1 : 0;
    if (ok) {
        *rtp_port = (uint16_t)port->valueint;
        if (cJSON_IsString(tok)) strlcpy(s_token, tok->valuestring, sizeof(s_token));
    }
    cJSON_Delete(root);
    return ok;
}

// ---------------------------------------------------------------- Befehle
static void enqueue(int idx, const char *cmd, int value, void (*apply)(com_channel_t *, int))
{
    cmd_t c = { .value = value };
    strlcpy(c.cmd, cmd, sizeof(c.cmd));
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (idx < 0 || idx >= s_st.nch || s_st.state != COM_ONLINE) {
        xSemaphoreGive(s_lock);
        return;
    }
    c.ch_id = s_ch[idx].id;
    apply(&s_ch[idx], value);                     // sofort anzeigen und hoeren/senden
    s_pending_until[idx] = esp_timer_get_time() + 1500000;
    s_st.rev++;
    update_talk_locked();
    xSemaphoreGive(s_lock);
    if (xQueueSend(s_q, &c, 0) != pdTRUE) ESP_LOGW(TAG, "Befehlswarteschlange voll");
}

static void ap_join(com_channel_t *c, int v)   { c->joined = v; if (!v) c->talk = false; }
static void ap_talk(com_channel_t *c, int v)   { if (c->joined) c->talk = v; }
static void ap_volume(com_channel_t *c, int v) { c->volume = v; }

void com_join(int idx, bool join)   { enqueue(idx, join ? "join" : "leave", join, ap_join); }
void com_talk(int idx, bool on)     { enqueue(idx, "talk", on, ap_talk); }
void com_volume(int idx, int value) { enqueue(idx, "volume", value < 0 ? 0 : value > 100 ? 100 : value, ap_volume); }

// Index der Direktverbindung, in der ich gerufen werde und antworten darf, sonst -1
static int reply_channel_locked(void)
{
    for (int i = 0; i < s_st.nch; i++) if (s_ch[i].direct == 2 && s_ch[i].reply) return i;
    return -1;
}

// TALK vom Display (Befehl TALK): in allen betretenen Kanaelen sprechen. Werde ich gerade direkt gerufen (und darf
// antworten), spricht sie nur in dieser Verbindung (= antworten). Eigene Direktverbindungen schaltet der Server.
void com_talk_all(bool on)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const int rc = reply_channel_locked();
    xSemaphoreGive(s_lock);
    for (int i = 0; i < COM_MAX_CH; i++) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        const bool use = i < s_st.nch && (rc >= 0 ? i == rc : !s_ch[i].direct);
        const bool want = use && s_ch[i].joined && s_ch[i].talk != on;
        xSemaphoreGive(s_lock);
        if (want) com_talk(i, on);
    }
}

static int find_channel_locked(int id)
{
    for (int i = 0; i < s_st.nch; i++) if (s_ch[i].id == id && !s_ch[i].direct) return i;
    return -1;
}

bool com_channel_state(int id, bool *joined, bool *talk)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const int i = find_channel_locked(id);
    if (joined) *joined = i >= 0 && s_ch[i].joined;
    if (talk) *talk = i >= 0 && s_ch[i].joined && s_ch[i].talk;
    xSemaphoreGive(s_lock);
    return i >= 0;
}

void com_talk_id(int id, bool on)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const int i = find_channel_locked(id);
    xSemaphoreGive(s_lock);
    if (i >= 0) com_talk(i, on);
}

// ---------------------------------------------------------------- Direkt-Knoepfe
bool com_get_direct(int idx, com_direct_t *out)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool ok = idx >= 0 && idx < s_st.ndirect;
    if (ok) *out = s_dir[idx];
    xSemaphoreGive(s_lock);
    return ok;
}

// Knopf i druecken / loslassen (halten) bzw. beim Druecken umschalten (toggle). Lock muss gehalten sein.
static bool direct_event_locked(int i, bool down, cmd_t *c)
{
    int value;
    if (s_dir[i].toggle) {
        if (!down) return false;
        value = !s_dir[i].active;
    } else {
        value = down;
        if (s_dir[i].active == value) return false;
    }
    s_dir[i].active = (uint8_t)value;
    s_dir_pending[i] = esp_timer_get_time() + 2000000;
    dir_changed_locked();
    *c = (cmd_t){ .cmd = "direct", .ch_id = s_dir[i].id, .value = value };
    return true;
}

static void direct_send(int (*find)(int), int arg, bool down)
{
    cmd_t c;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const int i = s_st.state == COM_ONLINE ? find(arg) : -1;
    const bool send = i >= 0 && direct_event_locked(i, down, &c);
    xSemaphoreGive(s_lock);
    if (send && xQueueSend(s_q, &c, 0) != pdTRUE) ESP_LOGW(TAG, "Befehlswarteschlange voll");
}

static int find_key_locked(int key) { for (int i = 0; i < s_st.ndirect; i++) if (s_dir[i].key == key) return i; return -1; }
static int find_id_locked(int id)   { for (int i = 0; i < s_st.ndirect; i++) if (s_dir[i].id == id) return i; return -1; }

bool com_key(int key, bool down)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool mine = s_st.state == COM_ONLINE && find_key_locked(key) >= 0;
    xSemaphoreGive(s_lock);
    if (mine) direct_send(find_key_locked, key, down);
    return mine;
}

bool com_key_direct(int key)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool y = find_key_locked(key) >= 0;
    xSemaphoreGive(s_lock);
    return y;
}

bool com_key_active(int key)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const int i = find_key_locked(key);
    const bool y = i >= 0 && s_dir[i].active;
    xSemaphoreGive(s_lock);
    return y;
}

void com_direct_press(int id, bool down) { direct_send(find_id_locked, id, down); }

// Anlegen / Aendern / Loeschen laeuft im Befehls-Task (POST /device/v1/direct)
static com_direct_t s_dsave;
static bool s_dsave_del, s_dsave_key;
static volatile bool s_dsave_pending, s_users_pending;

void com_direct_save(const com_direct_t *d)
{
    if (s_dsave_pending) { link_send_note("Bitte warten, die letzte Änderung läuft noch"); return; }
    s_dsave = *d;
    s_dsave_del = false;
    s_dsave_key = false;
    s_dsave_pending = true;
    cmd_t c = { .cmd = "dsave", .ch_id = -3 };
    xQueueSend(s_q, &c, 0);
}

void com_direct_delete(int id)
{
    if (s_dsave_pending) { link_send_note("Bitte warten, die letzte Änderung läuft noch"); return; }
    memset(&s_dsave, 0, sizeof(s_dsave));
    s_dsave.id = id;
    s_dsave_del = true;
    s_dsave_key = false;
    s_dsave_pending = true;
    cmd_t c = { .cmd = "dsave", .ch_id = -3 };
    xQueueSend(s_q, &c, 0);
}

void com_direct_key(int id, int key)
{
    if (s_dsave_pending) { link_send_note("Bitte warten, die letzte Änderung läuft noch"); return; }
    memset(&s_dsave, 0, sizeof(s_dsave));
    s_dsave.id = id;
    s_dsave.key = (int8_t)(key >= 1 && key <= 9 ? key : 0);
    s_dsave_del = false;
    s_dsave_key = true;
    s_dsave_pending = true;
    cmd_t c = { .cmd = "dsave", .ch_id = -3 };
    xQueueSend(s_q, &c, 0);
}

void com_users_request(void)
{
    if (s_users_pending) return;
    s_users_pending = true;
    cmd_t c = { .cmd = "users", .ch_id = -4 };
    xQueueSend(s_q, &c, 0);
}

// Externe Ein-/Ausgaenge bedienen: sofort lokal uebernehmen (Anzeige, Senden), Befehl an den Server
void com_io(const char *cmd, int idx, int value)
{
    const bool is_out = cmd[0] == 'o', is_vol = strstr(cmd, "vol") != NULL;
    cmd_t c = { .value = value };
    strlcpy(c.cmd, cmd, sizeof(c.cmd));
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool off = !is_vol && value == 0;                            // ausschalten geht immer
    if (idx < 0 || idx >= (is_out ? s_st.nout : s_st.nin) || s_st.state != COM_ONLINE ||
        (!off && (is_out ? s_out[idx].st : s_in[idx].st) != 0)) {     // fehlt oder deaktiviert: nicht bedienbar
        xSemaphoreGive(s_lock);
        return;
    }
    if (is_out) {
        c.ch_id = s_out[idx].id;
        if (is_vol) s_out[idx].vol = (uint8_t)(value < 0 ? 0 : value > 200 ? 200 : value);
        else s_out[idx].talk = value != 0;
        c.value = is_vol ? s_out[idx].vol : value != 0;
    } else {
        c.ch_id = s_in[idx].id;
        if (is_vol) s_in[idx].vol = (uint8_t)(value < 0 ? 0 : value > 100 ? 100 : value);
        else s_in[idx].on = value != 0;
        c.value = is_vol ? s_in[idx].vol : value != 0;
    }
    s_io_pending[is_out][idx] = esp_timer_get_time() + 1500000;
    io_changed_locked();
    update_talk_locked();
    xSemaphoreGive(s_lock);
    if (xQueueSend(s_q, &c, 0) != pdTRUE) ESP_LOGW(TAG, "Befehlswarteschlange voll");
}

// ---------------------------------------------------------------- eigenes Profil aendern
static char s_prof_field[12], s_prof_val[66];
static volatile bool s_prof_pending;

void com_profile(const char *field, const char *value)
{
    if (s_prof_pending) { link_send_note("Bitte warten, die letzte Änderung läuft noch"); return; }
    strlcpy(s_prof_field, field, sizeof(s_prof_field));
    strlcpy(s_prof_val, value ? value : "", sizeof(s_prof_val));
    s_prof_pending = true;
    if (s_q) { cmd_t c = { .cmd = "prof", .ch_id = -2 }; xQueueSend(s_q, &c, 0); }   // weckt den Befehls-Task
}

static void profile_run(void)
{
    static char resp[256];
    char url[96], body[220], val[140];
    s_prof_pending = false;
    if (!s_token[0] || s_st.state != COM_ONLINE) { link_send_note("Nicht angemeldet"); return; }
    const bool nopw = !strcmp(s_prof_field, "nopassword");
    json_str(val, sizeof(val), s_prof_val);
    snprintf(url, sizeof(url), "%s/profile", s_base);
    if (nopw) snprintf(body, sizeof(body), "{\"token\":\"%s\",\"removePassword\":true}", s_token);
    else snprintf(body, sizeof(body), "{\"token\":\"%s\",\"%s\":%s}", s_token, s_prof_field, val);
    const int st = http_req(url, body, resp, sizeof(resp), 4000);
    char err[24] = "";
    js_str(js_find(resp, "error"), err, sizeof(err));
    if (st == 200) {
        const char *user = js_find(resp, "user");
        xSemaphoreTake(s_lock, portMAX_DELAY);
        char name[sizeof(s_st.user)];
        if (js_str(js_find(user, "name"), name, sizeof(name)) && name[0]) strlcpy(s_st.user, name, sizeof(s_st.user));
        const char *hp = js_find(user, "hasPassword");
        if (hp) s_st.has_pw = js_true(hp);
        else if (!strcmp(s_prof_field, "password")) s_st.has_pw = 1;
        else if (nopw) s_st.has_pw = 0;
        s_st.rev++;
        xSemaphoreGive(s_lock);
        // neue PIN bzw. neues Passwort merken, sonst klappt die naechste Anmeldung nicht
        if (!strcmp(s_prof_field, "pin")) { strlcpy(g_set.com_pin, s_prof_val, sizeof(g_set.com_pin)); settings_save(); }
        else if (!strcmp(s_prof_field, "password")) { strlcpy(g_set.com_pw, s_prof_val, sizeof(g_set.com_pw)); settings_save(); }
        else if (nopw) { g_set.com_pw[0] = 0; settings_save(); }
        link_send_note("Gespeichert");
    } else if (st == 404 && !err[0]) {
        link_send_note("Der Server kann das noch nicht (Update nötig)");
    } else if (st == 400 && !strcmp(err, "pin-taken")) {
        link_send_note("Diese PIN ist schon vergeben");
    } else if (st == 400) {
        link_send_note(!strcmp(s_prof_field, "pin") ? "PIN ungültig" : "Ungültige Eingabe");
    } else if (st == 403) {
        link_send_note("Ändern ist für diesen Benutzer nicht erlaubt");
    } else if (check_replaced(st, resp)) {
        link_send_note("Auf einem anderen Bodypack angemeldet");
    } else if (st == 401) {
        s_relogin = true;
        link_send_note("Sitzung abgelaufen, bitte noch einmal");
    } else {
        char m[48];
        snprintf(m, sizeof(m), "Fehler beim Speichern (HTTP %d)", st);
        link_send_note(m);
    }
}

// Der Server hat einen Ein-/Ausgangs-Befehl abgelehnt: lokale Aenderung zuruecknehmen (vor allem: nicht weitersenden)
static void io_rejected(const cmd_t *c, int status)
{
    const bool is_out = c->cmd[0] == 'o', is_vol = strstr(c->cmd, "vol") != NULL;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int i = 0; i < (is_out ? s_st.nout : s_st.nin); i++) {
        if ((is_out ? s_out[i].id : s_in[i].id) != c->ch_id) continue;
        s_io_pending[is_out][i] = 0;
        if (!is_vol && c->value) { if (is_out) s_out[i].talk = false; else s_in[i].on = false; }
    }
    io_changed_locked();
    update_talk_locked();
    xSemaphoreGive(s_lock);
    link_send_note(status == 403 ? "Kein Recht für diesen Ein-/Ausgang" : status == 409 ? "Ein-/Ausgang ist deaktiviert" :
                   status == 503 ? "Tonweg am Server nicht bereit" : "Server hat den Befehl abgelehnt");
}

// Antwort auf "direct": wer nicht erreichbar war, bzw. Fehler (dann lokal zuruecknehmen)
static void direct_result(const cmd_t *c, int st, const char *resp)
{
    if (st == 200) {
        char m[96] = "", nm[COM_NAME_LEN];
        for (const char *o = js_first(js_find(resp, "offline")); o; o = js_next(o)) {
            if (!js_str(o, nm, sizeof(nm))) continue;
            strlcat(m, m[0] ? ", " : "Nicht erreichbar: ", sizeof(m));
            strlcat(m, nm, sizeof(m));
        }
        if (m[0]) link_send_note(m);
        return;
    }
    if (st == 401) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const int i = find_id_locked(c->ch_id);
    if (i >= 0 && c->value) { s_dir[i].active = 0; s_dir_pending[i] = 0; dir_changed_locked(); }
    xSemaphoreGive(s_lock);
    link_send_note(st == 409 ? "Niemand erreichbar" : st == 404 ? "Diesen Direkt-Knopf gibt es nicht mehr"
                                                    : "Server hat den Direkt-Knopf abgelehnt");
}

static void direct_save_run(void)
{
    static char resp[200];
    char url[96], body[420], name[80], tg[COM_DIRECT_TGT * 12 + 4] = "";
    com_direct_t d = s_dsave;
    const bool del = s_dsave_del, keyonly = s_dsave_key;
    s_dsave_pending = false;
    if (!s_token[0] || s_st.state != COM_ONLINE) { link_send_note("Nicht angemeldet"); return; }
    snprintf(url, sizeof(url), "%s/direct", s_base);
    if (del) {
        snprintf(body, sizeof(body), "{\"token\":\"%s\",\"op\":\"delete\",\"button\":{\"id\":%d}}", s_token, d.id);
    } else if (keyonly) {                                 // nur die Taste (NR_Com: mit id aendert save nur die Felder darin)
        char key[8] = "null";
        if (d.key >= 1 && d.key <= 9) snprintf(key, sizeof(key), "%d", d.key);
        snprintf(body, sizeof(body), "{\"token\":\"%s\",\"op\":\"save\",\"button\":{\"id\":%d,\"key\":%s}}", s_token,
                 d.id, key);
    } else {
        json_str(name, sizeof(name), d.name);
        for (int i = 0; i < d.nt && i < COM_DIRECT_TGT; i++) {
            char t[14];
            snprintf(t, sizeof(t), "%s%d", i ? "," : "", d.targets[i]);
            strlcat(tg, t, sizeof(tg));
        }
        char idf[24] = "", key[8] = "null";
        if (d.id > 0) snprintf(idf, sizeof(idf), "\"id\":%d,", d.id);
        if (d.key >= 1 && d.key <= 9) snprintf(key, sizeof(key), "%d", d.key);
        snprintf(body, sizeof(body),
                 "{\"token\":\"%s\",\"op\":\"save\",\"button\":{%s\"name\":%s,\"targets\":[%s],\"isolate\":%s,"
                 "\"duck\":%d,\"reply\":%s,\"mode\":\"%s\",\"key\":%s}}",
                 s_token, idf, name, tg, d.isolate ? "true" : "false", d.duck < 0 ? 30 : d.duck,
                 d.reply ? "true" : "false", d.toggle ? "toggle" : "ptt", key);
    }
    const int st = http_req(url, body, resp, sizeof(resp), 4000);
    char err[16] = "", msg[96] = "";
    js_str(js_find(resp, "error"), err, sizeof(err));
    js_str(js_find(resp, "message"), msg, sizeof(msg));
    if (st == 200) link_send_note(del ? "Direkt-Knopf gelöscht" : keyonly ? "Taste belegt" : "Direkt-Knopf gespeichert");
    else if (check_replaced(st, resp)) link_send_note("Auf einem anderen Bodypack angemeldet");
    else if (st == 401) { s_relogin = true; link_send_note("Sitzung abgelaufen, bitte noch einmal"); }
    else if (st == 400 && msg[0]) link_send_note(msg);
    else if (st == 404 && !err[0]) link_send_note("Der Server kann das noch nicht (Update nötig)");
    else if (st == 404) link_send_note("Diesen Direkt-Knopf gibt es nicht mehr");
    else {
        char m[48];
        snprintf(m, sizeof(m), "Fehler beim Speichern (HTTP %d)", st);
        link_send_note(m);
    }
    if (st == 200) s_force_poll = true;                  // neue Liste gleich abholen
}

// Personenliste (GET /device/v1/users): geht ohne Zwischenspeicher zeilenweise ans Display
void link_send_user(int i, int id, const char *name);   // link.c
void link_send_users_end(int n, bool ok);
static void users_run(void)
{
    char url[160];
    s_users_pending = false;
    if (!s_token[0] || s_st.state != COM_ONLINE) { link_send_users_end(0, false); return; }
    const int max = 2560;                                // 50 Namen (je ~40 Byte); nur waehrend der Abfrage belegt
    char *resp = malloc(max);
    if (!resp) { link_send_note("Zu wenig Speicher für die Personenliste"); link_send_users_end(0, false); return; }
    snprintf(url, sizeof(url), "%s/users?token=%s", s_base, s_token);
    const int st = http_req(url, NULL, resp, max, 4000);
    int n = 0;
    if (st == 200 && js_valid(resp)) {
        for (const char *u = js_first(js_find(resp, "users")); u && n < 50; u = js_next(u), n++) {
            char nm[32];
            js_name(js_find(u, "name"), nm, sizeof(nm), "?");
            link_send_user(n, (int)js_int(js_find(u, "id"), 0), nm);
        }
        link_send_users_end(n, true);
    } else {
        if (check_replaced(st, resp)) link_send_note("Auf einem anderen Bodypack angemeldet");
        else if (st == 404) link_send_note("Der Server kann das noch nicht (Update nötig)");
        else if (st != 200) { char m[48]; snprintf(m, sizeof(m), "Personenliste: HTTP %d", st); link_send_note(m); }
        link_send_users_end(0, false);
    }
    free(resp);
}

static void cmd_task(void *arg)
{
    static char resp[160];
    char url[96], body[160];
    cmd_t c;
    bool speaking_sent = false;
    bool speaking_supported = true;      // Server kennt 'speaking' nicht -> nicht mehr schicken (Anzeige ueber Talk)
    static char speaking_tok[sizeof(s_token)];   // Sitzung, fuer die der Stand gilt (neue Sitzung: neu melden)
    while (1) {
        // Sprech-Anzeige (gruenes Licht im Browser): "spricht", solange Talk an und das Mikrofon-Gate offen ist
        if (xQueueReceive(s_q, &c, pdMS_TO_TICKS(50)) != pdTRUE) {
            audio_stats_t as;
            audio_get_stats(&as);
            const bool voice = s_st.state == COM_ONLINE && g_talk &&
                               (g_set.gate_db < 0 ? as.gate_gain_db > -3.0f : as.mic_peak_db > -45.0f);
            static int64_t last_voice;                     // Nachlauf 500 ms: Sprechpausen schalten den Punkt nicht aus
            const int64_t tn = esp_timer_get_time();
            if (voice) last_voice = tn;
            bool speaking = voice || (g_talk && s_st.state == COM_ONLINE && tn - last_voice < 500000);
            if (!s_token[0]) { speaking_tok[0] = 0; continue; }
            if (strcmp(s_token, speaking_tok)) {
                // neue Sitzung (Login, Neu-Login): neu pruefen und den Stand einmal melden, auch "spricht nicht".
                // Sonst gilt beim Server "Talk an = spricht", bis zum ersten "speaking 1".
                strlcpy(speaking_tok, s_token, sizeof(speaking_tok));
                speaking_supported = true;
                speaking_sent = !speaking;
            }
            if (!speaking_supported || speaking == speaking_sent) continue;
            speaking_sent = speaking;
            c = (cmd_t){ .cmd = "speaking", .ch_id = -1, .value = speaking };
        }
        if (c.ch_id == -2) { if (s_prof_pending) profile_run(); continue; }    // Profil aendern
        if (c.ch_id == -3) { if (s_dsave_pending) direct_save_run(); continue; }   // Direkt-Knopf speichern
        if (c.ch_id == -4) { if (s_users_pending) users_run(); continue; }       // Personenliste
        if (c.ch_id == -5) {                                                     // ausschalten: sofort abmelden
            if (s_token[0]) {
                snprintf(url, sizeof(url), "%s/logout", s_base);
                snprintf(body, sizeof(body), "{\"token\":\"%s\"}", s_token);
                http_req(url, body, resp, sizeof(resp), 1200);
            }
            s_stopped = true;
            continue;
        }
        if (!s_token[0]) continue;
        snprintf(url, sizeof(url), "%s/cmd", s_base);
        if (!strcmp(c.cmd, "direct"))
            snprintf(body, sizeof(body), "{\"token\":\"%s\",\"cmd\":\"direct\",\"button\":%d,\"value\":%d}", s_token,
                     c.ch_id, c.value);
        else if (c.ch_id < 0)
            snprintf(body, sizeof(body), "{\"token\":\"%s\",\"cmd\":\"%s\",\"value\":%d}", s_token, c.cmd, c.value);
        else
            snprintf(body, sizeof(body), "{\"token\":\"%s\",\"cmd\":\"%s\",\"channel\":%d,\"value\":%d}", s_token,
                     c.cmd, c.ch_id, c.value);
        int st = http_req(url, body, resp, sizeof(resp), 3000);
        if (st == 401 && !check_replaced(st, resp)) s_relogin = true;
        if (!strcmp(c.cmd, "speaking") && st != 200) {
            char err[16] = "";
            js_str(js_find(resp, "error"), err, sizeof(err));
            // Nur ein alter Server kennt den Befehl nicht: 400 "cmd" (bzw. "channel" bei NR_Com vor a86a83f,
            // dort lief "speaking" ohne Kanal in die Kanalpruefung). Dann bis zum naechsten Login nicht mehr senden.
            if (st == 400 && (!strcmp(err, "cmd") || !strcmp(err, "channel"))) {
                speaking_supported = false;
                ESP_LOGI(TAG, "Server kennt 'speaking' nicht: Sprechanzeige laeuft dort ueber Talk");
            } else if (st <= 0 || st >= 500) {
                speaking_sent = !c.value;                // nicht angekommen: beim naechsten Durchlauf noch einmal
            }
            continue;
        }
        if (st == 400 && !strcmp(c.cmd, "watch")) continue;      // aelterer Server: kennt keine Teilnehmerliste
        const bool io_cmd = !strncmp(c.cmd, "in", 2) || !strncmp(c.cmd, "out", 3);
        if (io_cmd && st != 200 && st != 401) io_rejected(&c, st);
        if (!strcmp(c.cmd, "direct")) direct_result(&c, st, resp);
        else if (!strcmp(c.cmd, "talk") && c.ch_id >= COM_DIRECT_BASE && st != 200 && st != 401)
            link_send_note(st == 403 ? "Antworten ist an diesem Knopf aus" : st == 404 ? "Die Direktverbindung ist schon beendet"
                                                                               : "Server hat den Befehl abgelehnt");
        if (st != 200) ESP_LOGW(TAG, "Befehl %s Kanal %d: HTTP %d %s", c.cmd, c.ch_id, st, resp);
    }
}

// ---------------------------------------------------------------- Ablauf
static bool login(const char *ip, uint16_t *rtp_port)
{
    static char resp[384];
    char url[96], body[320], mac[13], jpin[40], jpw[140];
    net_get_mac_hex(mac);
    snprintf(url, sizeof(url), "%s/login", s_base);
    json_str(jpin, sizeof(jpin), g_set.com_pin);
    json_str(jpw, sizeof(jpw), g_set.com_pw);
    const bool force = s_force;
    s_force = false;
    snprintf(body, sizeof(body),
             "{\"pin\":%s,%s%s%s%s\"deviceId\":\"%s\",\"deviceName\":\"Bodypack %s\",\"rtpPort\":%u,\"ssrc\":%lu}",
             jpin, g_set.com_pw[0] ? "\"password\":" : "", g_set.com_pw[0] ? jpw : "", g_set.com_pw[0] ? "," : "",
             force ? "\"force\":true," : "", mac, mac + 8, g_set.local_port, (unsigned long)rtp_get_ssrc());
    int st = http_req(url, body, resp, sizeof(resp), 4000);
    if (st == 409) {
        // "in-use": mit dieser PIN ist schon ein ANDERES Bodypack angemeldet -> am Display nachfragen
        char name[40] = "";
        js_str(js_find(js_find(resp, "device"), "name"), name, sizeof(name));
        s_hold = true;
        set_state(COM_IN_USE, name[0] ? name : "anderes Bodypack");
        return false;
    }
    if (st == 401) {
        // "pin": PIN unbekannt. "password-required": PIN stimmt, Passwort fehlt. "password": Passwort falsch.
        char err[24] = "";
        js_str(js_find(resp, "error"), err, sizeof(err));
        if (!strcmp(err, "password-required")) set_state(COM_PASSWORD, "Passwort erforderlich");
        else if (!strcmp(err, "password")) set_state(COM_PASSWORD, "Passwort falsch");
        else set_state(COM_PIN_WRONG, "PIN falsch");
        return false;
    }
    if (st != 200) {
        char m[48], err[24] = "";
        js_str(js_find(resp, "error"), err, sizeof(err));
        snprintf(m, sizeof(m), "Login: HTTP %d %s", st, err);
        set_state(COM_ERROR, m);
        return false;
    }
    if (!js_valid(resp)) { set_state(COM_ERROR, "Login-Antwort unvollstaendig"); return false; }
    const char *tok = js_find(resp, "token"), *rtp = js_find(resp, "rtp"), *user = js_find(resp, "user");
    const long port = js_int(js_find(rtp, "port"), -1);
    if (!js_str(tok, s_token, sizeof(s_token)) || port <= 0 || port > 65535) {
        s_token[0] = 0;
        set_state(COM_ERROR, "Login-Antwort unvollstaendig");
        return false;
    }
    *rtp_port = (uint16_t)port;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (!js_str(js_find(user, "name"), s_st.user, sizeof(s_st.user))) s_st.user[0] = 0;
    s_st.user_id = (int)js_int(js_find(user, "id"), -1);
    const char *hp = js_find(user, "hasPassword");
    s_st.has_pw = hp ? js_true(hp) : -1;                   // aeltere Server liefern das nicht
    if (!js_str(js_find(user, "role"), s_st.role, sizeof(s_st.role))) s_st.role[0] = 0;
    strlcpy(s_st.server_ip, ip, sizeof(s_st.server_ip));
    xSemaphoreGive(s_lock);
    return true;
}

// ---------------------------------------------------------------- Anlernen: WLAN-Daten von der Box holen
#define PAIR_MAX_US 330000000LL      // die Box sendet das Anlern-Netz 5 Minuten lang

static void set_pair(com_pair_t p)
{
    static const char *const MSG[] = { "", "An der Box Bodypacks anlernen antippen", "Suche Connect Server",
                                       "Code an der Box zulassen", "An der Box abgelehnt", "Server kennt das Anlernen nicht",
                                       "Server nimmt die Anfrage nicht an" };
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_st.pair = (uint8_t)p;
    if (!s_st.code[0]) snprintf(s_st.code, sizeof(s_st.code), "%04lu", (unsigned long)(esp_random() % 10000));
    xSemaphoreGive(s_lock);
    set_state(COM_PAIR, MSG[p]);
}

static void pair_done(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_st.pair = PAIR_NONE;
    xSemaphoreGive(s_lock);
    s_pair_req = false;
}

// Ein Schritt, danach schaut com_task wieder nach, ob sich etwas geaendert hat
static void pair_step(void)
{
    static com_server_t sv;
    static bool have;
    static char resp[256];
    if (s_pair_req && g_set.ssid[0] && esp_timer_get_time() - s_pair_t > PAIR_MAX_US) {
        pair_done();
        link_send_note("Anlernen beendet");
        net_setup(false);
        return;
    }
    if (!net_is_connected()) { have = false; set_pair(PAIR_SEARCH); nap(300); return; }
    if (!have) {
        set_pair(PAIR_SERVER);
        have = com_discover(&sv, 1, 1600) > 0;
        if (!have) { nap(300); return; }
    }
    char url[64], body[200], mac[13], code[5];
    net_get_mac_hex(mac);
    memcpy(code, s_st.code, sizeof(code));
    snprintf(url, sizeof(url), "http://%s:%u/device/v1/pair", sv.ip, sv.port);
    snprintf(body, sizeof(body), "{\"deviceId\":\"%s\",\"deviceName\":\"Bodypack %s\",\"version\":\"%.32s\",\"code\":\"%s\"}",
             mac, mac + 8, esp_app_get_description()->version, code);
    const int st = http_req(url, body, resp, sizeof(resp), 3000);
    if (st == 200) {
        char ssid[34], pw[65];
        const bool ok = js_str(js_find(resp, "ssid"), ssid, sizeof(ssid)) && js_str(js_find(resp, "password"), pw, sizeof(pw));
        memset(resp, 0, sizeof(resp));                     // Passwort nicht liegen lassen
        const size_t ls = ok ? strlen(ssid) : 0, lp = ok ? strlen(pw) : 0;
        if (ls < 1 || ls > 32 || lp < 8 || lp > 63) {
            ESP_LOGW(TAG, "Anlernen: Antwort der Box unbrauchbar");
            nap(2000);
            return;
        }
        strlcpy(g_set.ssid, ssid, sizeof(g_set.ssid));
        strlcpy(g_set.pass, pw, sizeof(g_set.pass));
        memset(pw, 0, sizeof(pw));
        if (g_set.band == BAND_2G) g_set.band = BAND_5G;   // das Netz der Box gibt es nur auf 5 GHz
        strlcpy(g_set.com_host, COM_HOST_AUTO, sizeof(g_set.com_host));      // jede Box finden, nicht nur eine bestimmte
        settings_save();
        ESP_LOGI(TAG, "angelernt: WLAN '%s'", g_set.ssid);
        link_send_note("Angelernt, verbinde ...");
        have = false;
        pair_done();
        set_state(COM_NO_WIFI, "warte auf WLAN");
        net_setup(false);
    } else if (st == 202) {
        set_pair(PAIR_WAIT);
        nap(1000);
    } else if (st == 403) {
        char err[16] = "";
        js_str(js_find(resp, "error"), err, sizeof(err));
        set_pair(!strcmp(err, "rejected") ? PAIR_REJECTED : PAIR_SEARCH);
        nap(3000);
    } else if (st == 404) {
        set_pair(PAIR_OLD);
        nap(5000);
    } else {                                               // 429 = zu viele oder zu schnell, sonst Server weg
        if (st <= 0) have = false;
        else if (st != 429) {
            ESP_LOGW(TAG, "Anlernen: HTTP %d %.80s", st, resp);
            set_pair(PAIR_ERROR);
        }
        nap(2000);
    }
}

// Werte fuer die Anzeige an der Box, haengen an jeder Abfrage von /state. Was unbekannt ist, fehlt.
static void add_link_info(char *url, size_t max)
{
    static uint32_t rx0, lost0;
    net_info_t ni;
    net_get_info(&ni);
    if (!ni.connected || !ni.channel) return;
    size_t n = strlen(url);
    const uint8_t *b = ni.bssid;
    n += snprintf(url + n, max - n, "&rssi=%d&ch=%d&ap=%02x%02x%02x%02x%02x%02x&roams=%lu", ni.rssi, ni.channel,
                  b[0], b[1], b[2], b[3], b[4], b[5], (unsigned long)ni.roams);
    rtp_stats_t rs;
    rtp_get_stats(&rs);
    const uint32_t rx = rs.rx_packets - rx0, lost = rs.rx_lost - lost0;
    if (rs.rx_packets < rx0 || rs.rx_lost < lost0) { rx0 = rs.rx_packets; lost0 = rs.rx_lost; return; }    // Statistik zurueckgesetzt
    if (rx + lost < 100) return;                           // unter 1 s Ton: noch nicht aussagekraeftig, weiter sammeln
    rx0 = rs.rx_packets;
    lost0 = rs.rx_lost;
    if (n < max) snprintf(url + n, max - n, "&loss=%.1f", 100.0 * lost / (rx + lost));
}

// "Funk einmessen": Kanaele abhoeren und die Kurzwerte an den Server schicken. buf dient als Arbeitsspeicher.
static void do_survey(int id, char *buf, size_t max)
{
    static net_sv_t sv[40];
    s_survey_done = id;                                    // dieselbe Nummer nur einmal, auch wenn etwas schiefgeht
    ESP_LOGI(TAG, "Funk einmessen (Auftrag %d)", id);
    link_send_note("Funk wird eingemessen");
    const int cnt = net_survey(sv, 40);
    if (cnt < 0) return;
    size_t n = (size_t)snprintf(buf, max, "{\"token\":\"%s\",\"id\":%d,\"nets\":[", s_token, id);
    for (int i = 0; i < cnt && n + 32 < max; i++)
        n += (size_t)snprintf(buf + n, max - n, "%s[%d,%d,%d,%d]", i ? "," : "", sv[i].ch, sv[i].rssi, sv[i].width, sv[i].own);
    snprintf(buf + n, max - n, "]}");
    char url[96], resp[48];
    snprintf(url, sizeof(url), "%s/survey", s_base);
    const int st = http_req(url, buf, resp, sizeof(resp), 4000);
    ESP_LOGI(TAG, "Funk eingemessen: %d Netze, HTTP %d", cnt, st);
}

static void com_task(void *arg)
{
    static char buf[9216];                     // Kanalliste (16 Kanaele), Teilnehmer EINES Kanals, 16 + 16 Ein-/Ausgaenge,
                                               // eigene Direkt-Knoepfe
    char ip[16], url[256];
    while (1) {
        s_restart = false;
        s_relogin = false;
        if (!g_set.com_on || s_stop) { set_state(COM_OFF, ""); nap(2000); continue; }
        if (s_pair_req != net_setup_requested()) net_setup(s_pair_req);
        if (net_in_setup()) { pair_step(); continue; }
        if (!net_is_connected()) {
            static int64_t t_kick;
            const int64_t tk = esp_timer_get_time();
            if (tk - t_kick > 15000000) { if (t_kick) net_kick(); t_kick = tk; }
            set_state(COM_NO_WIFI, "warte auf WLAN");
            nap(100);
            continue;
        }
        if (!g_set.com_host[0]) strlcpy(g_set.com_host, COM_HOST_AUTO, sizeof(g_set.com_host));
        if (!g_set.com_pin[0]) { set_state(COM_NO_PIN, "PIN am Display eingeben"); nap(60000); continue; }
        if (s_hold) { nap(600000); continue; }    // Zustand IN_USE/REPLACED bleibt stehen, bis das Display antwortet

        const bool autom = !strcmp(g_set.com_host, COM_HOST_AUTO);
        uint16_t http_port;
        if (s_token[0] && s_srv_ip[0]) {               // laufende Sitzung: direkt zum bekannten Server, ohne Suche
            strlcpy(ip, s_srv_ip, sizeof(ip));
            http_port = s_srv_port;
        } else if (set_state(COM_SEARCH, autom ? "suche im Netzwerk" : g_set.com_host), !find_server(ip, &http_port)) {
            set_state(COM_SEARCH, autom ? "kein Server im Netzwerk gefunden" : "Servername nicht gefunden");
            nap(500);
            continue;
        }
        snprintf(s_base, sizeof(s_base), "http://%s:%u/device/v1", ip, http_port);
        snprintf(url, sizeof(url), "%s/hello", s_base);
        if (!s_token[0] && http_req(url, NULL, buf, sizeof(buf), 3000) != 200) {
            set_state(COM_SEARCH, "Server antwortet nicht");
            nap(1000);
            continue;
        }

        uint16_t rtp_port = 0;
        bool resumed = false;
        if (s_token[0] && !strcmp(s_srv_ip, ip)) {      // laufende Sitzung beim selben Server fortsetzen
            int rs = resume(&rtp_port);
            if (rs == 1) {
                resumed = true;
                ESP_LOGI(TAG, "Sitzung fortgesetzt (kein Ab-/Anmelden)");
            } else if (rs == -2) {
                go_offline();
                continue;
            } else if (rs == 0) {
                ESP_LOGW(TAG, "Sitzung nicht mehr bekannt, melde neu an");
                go_offline();
            } else {
                char m[48];
                if (s_resume_http) snprintf(m, sizeof(m), "Fortsetzen: Server meldet HTTP %d", s_resume_http);
                else snprintf(m, sizeof(m), "Server antwortet nicht");
                set_state(COM_SEARCH, m);
                nap(s_resume_http ? 2000 : 1000);
                continue;
            }
        }
        if (!resumed) {
            if (!login(ip, &rtp_port)) {
                // PIN oder Passwort falsch: erst nach einer neuen Eingabe wieder versuchen (com_restart weckt)
                const bool auth = s_st.state == COM_PIN_WRONG || s_st.state == COM_PASSWORD;
                nap(auth ? 600000 : 1500);
                continue;
            }
            strlcpy(s_srv_ip, ip, sizeof(s_srv_ip));
            s_srv_port = http_port;
            s_survey_done = -1;                       // neue Sitzung, vielleicht ein anderer Server: Nummern beginnen neu
        }
        my_ip(s_sess_ip);

        // Audio: Opus an den PlainTransport des Servers, Mix kommt auf unserem RTP-Port zurueck
        if (g_set.codec != CODEC_OPUS) { g_set.codec = CODEC_OPUS; rtp_codec_changed(); }
        rtp_set_target(ip, rtp_port);
        if (g_set.mode != MODE_RTP) { g_set.mode = MODE_RTP; audio_set_mode(MODE_RTP); }
        set_state(COM_ONLINE, "");
        net_remember();

        uint32_t since = 0;
        int fails = 0;
        bool expired = false;
        s_watch_sent = 0;                         // neue oder fortgesetzte Sitzung: Beobachtung neu melden
        s_watch_off = false;
        while (!s_restart && !s_relogin && g_set.com_on && !s_stop) {
            char now_ip[16];
            my_ip(now_ip);
            if (now_ip[0] && strcmp(now_ip, s_sess_ip)) {   // neue eigene Adresse (z. B. Basisstation) -> fortsetzen
                ESP_LOGI(TAG, "eigene Adresse %s -> %s, setze Sitzung fort", s_sess_ip, now_ip);
                break;
            }
            const bool force = s_force_poll;
            s_force_poll = false;
            snprintf(url, sizeof(url), "%s/state?token=%s&since=%lu&wait=%d&io=1&direct=1", s_base, s_token,
                     (unsigned long)(force ? 0 : since), force ? 0 : 5000);
            add_link_info(url, sizeof(url));
            int st = http_req(url, NULL, buf, sizeof(buf), 9000);
            if (st == 200 && parse_state(buf, &since)) {
                fails = 0;
                if (s_survey >= 0 && s_survey != s_survey_done) do_survey(s_survey, buf, sizeof(buf));
                continue;
            }
            if (st == 200 && s_watch >= 0) {          // Antwort nicht lesbar (zu gross?): Teilnehmerliste abbestellen
                ESP_LOGW(TAG, "Kanalliste nicht lesbar (%d Byte), bestelle die Teilnehmerliste ab", (int)strlen(buf));
                s_watch_off = true;
                com_watch(-1);
                nap(300);
                continue;
            }
            if (check_replaced(st, buf)) { ESP_LOGW(TAG, "von einem anderen Bodypack abgeloest"); expired = true; break; }
            if (st == 401) { ESP_LOGW(TAG, "Sitzung abgelaufen, neu anmelden"); expired = true; break; }
            if (++fails >= 3) { set_state(COM_SEARCH, "Verbindung unterbrochen, setze fort ..."); break; }
            nap(1000);
        }
        if (s_restart || !g_set.com_on || s_stop) {         // Server/PIN geaendert oder Intercom aus: echt abmelden
            if (s_token[0]) {
                char body[80];
                snprintf(url, sizeof(url), "%s/logout", s_base);
                snprintf(body, sizeof(body), "{\"token\":\"%s\"}", s_token);
                http_req(url, body, buf, 64, 2000);
            }
            go_offline();
            s_srv_ip[0] = 0;
        } else if (expired || s_relogin) {
            go_offline();
        }
        // sonst: Token und Kanalliste bleiben, naechster Durchlauf setzt die Sitzung fort
    }
}

// ---------------------------------------------------------------- Schnittstelle
void com_logout(void)                // Display "Abmelden": sofort als abgemeldet zeigen, der Task meldet am Server ab
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_st.user[0] = 0;
    s_st.role[0] = 0;
    s_st.user_id = -1;
    s_st.has_pw = -1;
    xSemaphoreGive(s_lock);
    set_state(COM_NO_PIN, "Abgemeldet");
    com_restart();
}

void com_stop(int ms)
{
    if (!s_q) return;
    s_stop = true;
    // ueber den Befehls-Task: der Haupttask haengt gerade bis zu 5 s in der Abfrage an den Server
    cmd_t c = { .cmd = "stop", .ch_id = -5 };
    xQueueReset(s_q);
    xQueueSend(s_q, &c, 0);
    for (int t = 0; t < ms && !s_stopped; t += 20) vTaskDelay(pdMS_TO_TICKS(20));
    com_restart();
}

void com_pair(bool on)
{
    s_pair_t = esp_timer_get_time();
    s_pair_req = on;
    if (on) {
        g_set.com_on = 1;
        set_pair(PAIR_SEARCH);                             // sofort zeigen, der Task meldet sich noch beim Server ab
    }
    com_restart();
}

void com_force(void)
{
    s_force = true;
    com_restart();
}

void com_restart(void)                // nur nach einer Eingabe (Display, Konsole): gibt auch IN_USE/REPLACED frei
{
    s_hold = false;
    s_restart = true;
    if (s_task) xTaskNotifyGive(s_task);
}

void com_get_status(com_status_t *st)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *st = s_st;
    xSemaphoreGive(s_lock);
}

int com_get_channels(com_channel_t *out, int max)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int n = s_st.nch < max ? s_st.nch : max;
    memcpy(out, s_ch, n * sizeof(com_channel_t));
    xSemaphoreGive(s_lock);
    return n;
}

bool com_get_in(int idx, com_in_t *out)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool ok = idx >= 0 && idx < s_st.nin;
    if (ok) *out = s_in[idx];
    xSemaphoreGive(s_lock);
    return ok;
}

bool com_get_out(int idx, com_out_t *out)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool ok = idx >= 0 && idx < s_st.nout;
    if (ok) *out = s_out[idx];
    xSemaphoreGive(s_lock);
    return ok;
}

bool com_get_channel(int idx, com_channel_t *out)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool ok = idx >= 0 && idx < s_st.nch;
    if (ok) *out = s_ch[idx];
    xSemaphoreGive(s_lock);
    return ok;
}

// Dem Server sagen, fuer welchen Kanal er die Teilnehmer mitschicken soll. Nur bei Aenderung, sonst alle 10 s
// zur Sicherheit (z. B. nach einem Neustart des Servers).
void com_watch(int idx)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const int id = idx >= 0 && idx < s_st.nch && !s_watch_off ? s_ch[idx].id : -1;
    const int64_t now = esp_timer_get_time();
    const bool send = s_st.state == COM_ONLINE && (id != s_watch ? true : id >= 0 && now - s_watch_sent > 10000000);
    if (id != s_watch) { s_watch = id; s_mem_ch = -1; s_mem_n = 0; }
    if (send) s_watch_sent = now;
    xSemaphoreGive(s_lock);
    if (!send) return;
    cmd_t c = { .cmd = "watch", .ch_id = id, .value = id >= 0 };
    if (xQueueSend(s_q, &c, 0) != pdTRUE) ESP_LOGW(TAG, "Befehlswarteschlange voll");
}

int com_get_members(int idx, com_member_t *out, int max)
{
    int n = -1;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (idx >= 0 && idx < s_st.nch && s_ch[idx].id == s_mem_ch) {
        n = s_mem_n < max ? s_mem_n : max;
        memcpy(out, s_mem, (size_t)n * sizeof(com_member_t));
    }
    xSemaphoreGive(s_lock);
    return n;
}

bool com_online(void)
{
    return s_st.state == COM_ONLINE;
}

esp_err_t com_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    s_q = xQueueCreate(32, sizeof(cmd_t))   /* eine Taste: bis zu 8 Kanaele ein und gleich wieder aus */;
    s_st.user_id = -1;
    s_st.has_pw = -1;
    if (!s_lock || !s_q) return ESP_ERR_NO_MEM;
    if (xTaskCreate(com_task, "com", 6144, NULL, 5, &s_task) != pdPASS ||
        xTaskCreate(cmd_task, "com_cmd", 6144, NULL, 5, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
