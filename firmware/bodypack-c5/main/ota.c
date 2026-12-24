// Updates ueber WLAN (OTA) fuer C5 und S3, siehe ota.h
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>
#include <errno.h>
#include "ota.h"
#include "settings.h"
#include "net.h"
#include "com.h"
#include "link.h"
#include "codec.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_app_desc.h"
#include "esp_http_client.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "lwip/sockets.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "ota";

static int s_sock = -1;
static struct sockaddr_in s_peer;        // wer das Update angestossen hat (bekommt den Fortschritt)
static volatile bool s_busy;
static volatile bool s_s3_busy;          // das Display laedt gerade
static volatile uint32_t s_s3_ms;        // letzte "O"-Zeile vom Display (ms seit Start)
static TaskHandle_t s_udp_task;
#define UDP_STACK     4608
#define S3_TIMEOUT_MS 60000              // so lange darf das Display schweigen

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

unsigned ota_stack_free(void)
{
    return s_udp_task ? (unsigned)uxTaskGetStackHighWaterMark(s_udp_task) : 0;
}

static void s3_finished(void)
{
    s_s3_busy = false;
    s_busy = false;
    ESP_LOGI(TAG, "Update-Task: Stack min. %u von %d Byte frei, RAM frei %u, minimal %u Byte", ota_stack_free(), UDP_STACK,
             (unsigned)esp_get_free_heap_size(), (unsigned)esp_get_minimum_free_heap_size());
}
static char s_url[200];
static char s_s3_ver[40];

const char *ota_s3_version(void)
{
    return s_s3_ver;
}

static void reply_to(const struct sockaddr_in *to, const char *fmt, ...)
{
    if (s_sock < 0 || !to) return;
    char b[320];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    if (n > 0) sendto(s_sock, b, n < (int)sizeof(b) ? n : (int)sizeof(b) - 1, 0, (const struct sockaddr *)to, sizeof(*to));
}

#define report(...) reply_to(&s_peer, __VA_ARGS__)

// ---------------------------------------------------------------- C5 selbst aktualisieren
// Im Normalbetrieb bleiben nur wenige KB RAM frei (Opus, Audio, Intercom). Kommt der Download dazu, bekommt das WLAN keinen
// Speicher mehr fuer seine Sendepakete: die Anfrage kam erst nach 10 s oder gar nicht am Server an. Darum merkt sich der C5
// den Auftrag, startet neu und laeuft dann nur mit WLAN, Display-Verbindung und Update (ota_mode() in main.c).
// Der Merker wird beim Start sofort geloescht: geht etwas schief, startet das Geraet danach wieder normal.
#define JOB_MAGIC     0x4E524F54u
#define TRIES         3
#define HTTP_MS       15000
#define DEADLINE_MS   300000             // laenger darf das ganze Update nicht dauern
typedef struct {
    uint32_t magic, ip, port, sum;
    char url[200];
} job_t;
static RTC_NOINIT_ATTR job_t s_job;
static bool s_mode;
static volatile int s_pct = -1;

bool ota_mode(void) { return s_mode; }
int  ota_c5_progress(void) { return s_pct; }

static uint32_t job_sum(const job_t *j)
{
    uint32_t h = 2166136261u ^ j->ip ^ (j->port << 8);
    for (size_t i = 0; i < sizeof(j->url); i++) h = (h ^ (uint8_t)j->url[i]) * 16777619u;
    return h;
}

bool ota_mode_begin(void)
{
    s_mode = s_job.magic == JOB_MAGIC && s_job.sum == job_sum(&s_job);
    if (s_mode) {
        s_job.url[sizeof(s_job.url) - 1] = 0;
        strlcpy(s_url, s_job.url, sizeof(s_url));
        s_peer.sin_family = AF_INET;
        s_peer.sin_addr.s_addr = s_job.ip;
        s_peer.sin_port = (in_port_t)s_job.port;
        s_busy = true;
        s_pct = 0;
    }
    memset(&s_job, 0, sizeof(s_job));
    return s_mode;
}

static void job_start(void)              // Auftrag merken und neu starten
{
    esp_ota_mark_app_valid_cancel_rollback();      // der Befehl kam ueber WLAN: diese Version laeuft (sonst Ruecksprung beim Neustart)
    memset(&s_job, 0, sizeof(s_job));
    strlcpy(s_job.url, s_url, sizeof(s_job.url));
    s_job.ip = s_peer.sin_addr.s_addr;
    s_job.port = s_peer.sin_port;
    s_job.sum = job_sum(&s_job);
    s_job.magic = JOB_MAGIC;
    s_pct = 0;                                     // das Display zeigt "Update laeuft"
    codec_mute(true);
    vTaskDelay(pdMS_TO_TICKS(300));                // Antwort und Anzeige hinausschicken
    esp_restart();
}

// Ein Versuch. true = neue Version steht bereit, sonst steht der Grund in why.
static bool c5_download(char *why, size_t max, int64_t deadline)
{
    const size_t bsz = 4096;
    char *buf = malloc(bsz);
    const esp_partition_t *part = esp_ota_get_next_update_partition(NULL);
    esp_http_client_config_t cfg = { .url = s_url, .timeout_ms = HTTP_MS, .buffer_size = 2048 };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    esp_ota_handle_t h = 0;
    esp_err_t err = ESP_OK;
    bool ok = false;
    int got = 0;
    if (!part || !c || !buf) { snprintf(why, max, "Update nicht moeglich"); goto out; }
    errno = 0;
    if ((err = esp_http_client_open(c, 0)) != ESP_OK) {
        snprintf(why, max, "Download-Adresse nicht erreichbar (errno %d)", errno);
        goto out;
    }
    const int total = (int)esp_http_client_fetch_headers(c);
    const int status = esp_http_client_get_status_code(c);
    if (status <= 0) { snprintf(why, max, "Server antwortet nicht (errno %d)", errno); goto out; }
    if (status != 200) { snprintf(why, max, "Server meldet HTTP %d", status); goto out; }
    if (total > (int)part->size) { snprintf(why, max, "Programm zu gross (%d Byte)", total); goto out; }
    // Flash stueckweise beim Schreiben loeschen, nicht vorab alles: sonst steht der Download 10 s und laenger still
    if ((err = esp_ota_begin(part, OTA_WITH_SEQUENTIAL_WRITES, &h)) != ESP_OK) { h = 0; snprintf(why, max, "Update-Bereich nicht bereit"); goto out; }
    ESP_LOGI(TAG, "Update C5: %s -> %s (%d Byte)", s_url, part->label, total);
    int last_pct = 0;
    while (1) {
        const int r = esp_http_client_read(c, buf, (int)bsz);
        if (r < 0) { snprintf(why, max, "Download abgebrochen nach %d Byte", got); goto out; }
        if (r == 0) break;
        if ((err = esp_ota_write(h, buf, (size_t)r)) != ESP_OK) { snprintf(why, max, "Schreiben fehlgeschlagen"); goto out; }
        got += r;
        const int pct = total > 0 ? (int)((int64_t)got * 100 / total) : 0;
        s_pct = pct;
        if (pct >= last_pct + 5) {
            last_pct = pct;
            report("{\"ota\":\"progress\",\"target\":\"c5\",\"pct\":%d}", pct);
        }
        if (esp_timer_get_time() > deadline) { snprintf(why, max, "Download zu langsam (%d Byte)", got); goto out; }
    }
    if (got == 0 || (total > 0 && got != total)) { snprintf(why, max, "Download unvollstaendig (%d von %d Byte)", got, total); goto out; }
    err = esp_ota_end(h);
    h = 0;
    if (err != ESP_OK) { snprintf(why, max, "Programm ungueltig"); goto out; }
    if ((err = esp_ota_set_boot_partition(part)) != ESP_OK) { snprintf(why, max, "Umschalten fehlgeschlagen"); goto out; }
    ok = true;
    ESP_LOGI(TAG, "Update C5 fertig (%d Byte)", got);

out:
    if (!ok) {
        // vor dem Freigeben messen: so knapp war es wirklich
        const size_t n = strlen(why);
        snprintf(why + n, max - n, "%s%s, RAM frei %u, Block %u", err != ESP_OK ? ", " : "", err != ESP_OK ? esp_err_to_name(err) : "",
                 (unsigned)esp_get_free_heap_size(), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    }
    if (h) esp_ota_abort(h);
    if (c) { esp_http_client_close(c); esp_http_client_cleanup(c); }
    free(buf);
    return ok;
}

static bool wait_wifi(int ms)
{
    for (int t = 0; t < ms; t += 100) {
        if (net_is_connected()) return true;
        if (t % 15000 == 14900) net_kick();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    return net_is_connected();
}

static void c5_ota_task(void *arg)
{
    char why[150] = "kein WLAN";
    const int64_t deadline = esp_timer_get_time() + (int64_t)DEADLINE_MS * 1000;
    ESP_LOGI(TAG, "Update-Modus: RAM frei %u Byte", (unsigned)esp_get_free_heap_size());
    for (int i = 1; i <= TRIES && esp_timer_get_time() < deadline; i++) {
        if (!wait_wifi(i == 1 ? 45000 : 15000)) continue;
        s_pct = 0;
        report("{\"ota\":\"progress\",\"target\":\"c5\",\"pct\":0}");       // haelt auch das Zeitlimit am Server an
        if (c5_download(why, sizeof(why), deadline)) {
            s_pct = 100;
            report("{\"ota\":\"done\",\"target\":\"c5\"}");
            vTaskDelay(pdMS_TO_TICKS(500));
            esp_restart();
        }
        ESP_LOGE(TAG, "Update C5, Versuch %d von %d: %s", i, TRIES, why);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    report("{\"ota\":\"error\",\"target\":\"c5\",\"msg\":\"%s\"}", why);
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();                                 // zurueck in den Normalbetrieb
}

// ---------------------------------------------------------------- S3: Fortschritt kommt ueber die UART
void ota_s3_line(const char *line)
{
    if (line[0] == 'V') {                                  // "V ver=<version>"
        const char *v = strstr(line, "ver=");
        if (v) {
            size_t n = strcspn(v + 4, " \r\n");
            if (n >= sizeof(s_s3_ver)) n = sizeof(s_s3_ver) - 1;
            memcpy(s_s3_ver, v + 4, n);
            s_s3_ver[n] = 0;
        }
        return;
    }
    // "O p=<pct>" | "O ok" | "O err=<text>"
    s_s3_ms = now_ms();
    const char *p = strstr(line, "p=");
    if (p) { report("{\"ota\":\"progress\",\"target\":\"s3\",\"pct\":%d}", atoi(p + 2)); return; }
    if (strstr(line, " ok")) { report("{\"ota\":\"done\",\"target\":\"s3\"}"); s3_finished(); return; }
    const char *e = strstr(line, "err=");
    if (e) {
        char m[64];
        size_t n = strcspn(e + 4, "\r\n");
        if (n >= sizeof(m)) n = sizeof(m) - 1;
        memcpy(m, e + 4, n);
        m[n] = 0;
        for (char *q = m; *q; q++) if (*q == '"' || *q == '\\') *q = '\'';
        report("{\"ota\":\"error\",\"target\":\"s3\",\"msg\":\"%s\"}", m);
        s3_finished();
    }
}

// ---------------------------------------------------------------- UDP-Befehle
static void udp_task(void *arg)
{
    char buf[300];
    while (1) {
        struct sockaddr_in from;
        socklen_t fl = sizeof(from);
        int len = recvfrom(s_sock, buf, sizeof(buf) - 1, 0, (struct sockaddr *)&from, &fl);   // hoechstens 1 s
        if (s_s3_busy && (int32_t)(now_ms() - s_s3_ms) > S3_TIMEOUT_MS) {
            ESP_LOGE(TAG, "Update S3: Display antwortet nicht");
            report("{\"ota\":\"error\",\"target\":\"s3\",\"msg\":\"Display antwortet nicht\"}");
            s3_finished();
        }
        if (len <= 0) {
            if (len < 0 && errno != EAGAIN && errno != EWOULDBLOCK) vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        buf[len] = 0;
        buf[strcspn(buf, "\r\n")] = 0;
        if (!strncmp(buf, "NRBP?", 5)) {
            char mac[13], ip[16] = "";
            net_info_t ni;
            net_get_info(&ni);
            net_get_mac_hex(mac);
            if (ni.connected) strlcpy(ip, ni.ip, sizeof(ip));
            com_status_t cs;
            memset(&cs, 0, sizeof(cs));
            if (!s_mode) com_get_status(&cs);
            for (char *q = cs.user; *q; q++) if (*q == '"' || *q == '\\') *q = '\'';
            reply_to(&from,
                     "{\"nrbp\":1,\"name\":\"Bodypack %s\",\"mac\":\"%s\",\"ip\":\"%s\",\"c5\":\"%s\",\"s3\":\"%s\","
                     "\"user\":\"%s\",\"busy\":%d}",
                     mac + 8, mac, ip, esp_app_get_description()->version, s_s3_ver, cs.user, s_busy ? 1 : 0);
        } else if (!strncmp(buf, "NRBP_OTA ", 9)) {
            char code[20] = "", target[4] = "", url[200] = "";
            if (sscanf(buf + 9, "%19s %3s %199s", code, target, url) != 3) {
                reply_to(&from, "{\"ota\":\"error\",\"msg\":\"Befehl unvollstaendig\"}");
                continue;
            }
            if (strcmp(code, g_set.ota_code)) {
                ESP_LOGW(TAG, "Update abgelehnt: falscher Update-Code von %s", inet_ntoa(from.sin_addr));
                reply_to(&from, "{\"ota\":\"error\",\"msg\":\"Update-Code falsch\"}");
                continue;
            }
            if (s_busy) { reply_to(&from, "{\"ota\":\"error\",\"msg\":\"Update laeuft schon\"}"); continue; }
            s_peer = from;
            strlcpy(s_url, url, sizeof(s_url));
            s_busy = true;
            if (!strcmp(target, "c5")) {
                reply_to(&from, "{\"ota\":\"start\",\"target\":\"c5\"}");
                job_start();
            } else if (!strcmp(target, "s3")) {
                reply_to(&from, "{\"ota\":\"start\",\"target\":\"s3\"}");
                s_s3_ms = now_ms();
                s_s3_busy = true;
                link_s3_ota(url);
            } else {
                s_busy = false;
                reply_to(&from, "{\"ota\":\"error\",\"msg\":\"Ziel unbekannt\"}");
            }
        }
    }
}

// Neue Version nach einem Update: erst nach erfolgreicher WLAN-Verbindung als gut markieren,
// sonst nach 90 s auf die alte zurueckspringen.
static void verify_task(void *arg)
{
    for (int i = 0; i < 90; i++) {
        if (net_is_connected()) {
            vTaskDelay(pdMS_TO_TICKS(3000));               // kurz stabil laufen lassen
            esp_ota_mark_app_valid_cancel_rollback();
            ESP_LOGI(TAG, "neue Version bestaetigt");
            vTaskDelete(NULL);
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    ESP_LOGE(TAG, "neue Version ohne WLAN -> zurueck zur vorherigen");
    esp_ota_mark_app_invalid_rollback_and_reboot();
    vTaskDelete(NULL);
}

esp_err_t ota_init(void)
{
    esp_ota_img_states_t st;
    const esp_partition_t *run = esp_ota_get_running_partition();
    if (run && esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        ESP_LOGI(TAG, "erste Start nach Update (%s), pruefe ...", run->label);
        xTaskCreate(verify_task, "ota_ok", 2560, NULL, 3, NULL);
    }
    s_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s_sock < 0) return ESP_FAIL;
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(OTA_UDP_PORT), .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (bind(s_sock, (struct sockaddr *)&a, sizeof(a)) != 0) return ESP_FAIL;
    const struct timeval tv = { .tv_sec = 1 };              // damit das Zeitlimit fuer das Display laeuft
    setsockopt(s_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    if (xTaskCreate(udp_task, "ota_udp", UDP_STACK, NULL, 4, &s_udp_task) != pdPASS) return ESP_ERR_NO_MEM;
    if (s_mode && xTaskCreate(c5_ota_task, "ota", 6144, NULL, 5, NULL) != pdPASS) esp_restart();
    ESP_LOGI(TAG, "Update ueber WLAN bereit (UDP %d), laeuft aus %s", OTA_UDP_PORT, run ? run->label : "?");
    return ESP_OK;
}
