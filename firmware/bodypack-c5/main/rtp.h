#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

// RTP-Audio ueber UDP, ein Socket fuer Senden und Empfangen (kompatibel zu mediasoup "comedia").
//   Opus: 48 kHz mono, Payload-Typ 111 (wie NR_Com / mediasoup)
//   L16 : 48 kHz mono unkomprimiert, Payload-Typ 96 (zum Vergleich)
// Empfang erkennt den Codec am Payload-Typ.
// Lokaler Codec-Test: "rtp 127.0.0.1 <lokaler port>" schickt die Pakete an sich selbst.

// Codec-Task: gemessen ~13 KB Stack bei Komplexitaet 2, ~15,5 KB bei 5 -> 24 KB mit Reserve.
// Hoehere Komplexitaet braucht mehr Stack (und mehr CPU, als der C5 hat), deshalb begrenzt.
#define CODEC_STACK     (24 * 1024)
#define OPUS_CPLX_MAX   5

#define RTP_PT_OPUS 111
#define RTP_PT_L16  96

typedef struct {
    uint32_t tx_packets;
    uint32_t tx_bytes;
    uint32_t rx_packets;
    uint32_t rx_lost;         // fehlende Pakete beim Abspielen
    uint32_t rx_fec;          // davon per Opus-FEC wiederhergestellt
    uint32_t rx_late;         // zu spaet angekommen (verworfen)
    uint32_t rx_dropped;      // verworfen, um Latenz abzubauen
    uint32_t rx_resyncs;
    uint32_t rx_bad;          // unbekannter Payload-Typ / Decoder-Fehler
    uint32_t rx_foreign;      // Pakete eines zweiten, gleichzeitigen Stroms (andere SSRC) -> verworfen
    uint32_t rx_ssrc_changes; // Wechsel auf einen neuen Strom (z. B. nach mixerRebuilt)
    uint32_t rx_rtcp;         // RTCP-Pakete (rtcpMux), ignoriert
    uint32_t rx_ssrc;         // SSRC des abgespielten Stroms
    uint32_t rx_payload_bytes;// Summe der Nutzdaten (Opus) -> mittlere Paketgroesse
    float    rx_peak_db;      // Spitzenpegel des dekodierten Empfangs (letzte ~0,5 s)
    uint32_t rx_silence;      // Stille-Pakete, ohne Decoder ausgegeben (spart CPU)
    uint32_t jb_depth_ms;     // aktuelle Fuellung des Jitterbuffers
    uint32_t jb_target_ms;    // aktuelles Ziel (passt sich dem Jitter an, mindestens g_set.jb_ms)
    uint32_t rx_underruns;    // Puffer leergelaufen, kurze Pause und neu vorgepuffert
    uint32_t rx_frame_ms;     // Paketlaenge des Empfangs
    float    jitter_ms;       // RFC-3550-Jitter
    uint32_t enc_us_avg, enc_us_max;   // Opus-Encoder Rechenzeit pro Paket
    uint32_t dec_us_avg, dec_us_max;   // Opus-Decoder Rechenzeit pro Paket
    uint32_t codec_stack_free;    // ungenutzter Stack des Codec-Tasks (Byte)
} rtp_stats_t;

esp_err_t rtp_init(void);
void      rtp_get_stats(rtp_stats_t *st);
void      rtp_reset_stats(void);
void      rtp_update_target(void);   // nach Aenderung von host/port
void      rtp_codec_changed(void);   // nach Aenderung von Codec/Bitrate/Komplexitaet/Frame
void      rtp_set_target(const char *ip, uint16_t port);   // Ziel zur Laufzeit (Intercom), ohne Speichern
void      rtp_target_str(char *out, int max);          // aktuelles Ziel "ip:port" oder "-"
uint32_t  rtp_get_ssrc(void);
bool      rtp_rx_quiet(void);        // gerade kommt kein Ton an (nur Stille-Pakete oder gar nichts)
