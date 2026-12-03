#include "jscan.h"
#include <string.h>
#include <stdlib.h>

static const char *ws(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    return p;
}

static const char *skip_str(const char *p)          // p auf '"', liefert Zeiger hinter das schliessende '"'
{
    for (p++; *p; p++) {
        if (*p == '\\') { if (!p[1]) return NULL; p++; }
        else if (*p == '"') return p + 1;
    }
    return NULL;
}

// ueberspringt einen Wert (p ohne fuehrende Leerzeichen), liefert Zeiger dahinter
static const char *skip(const char *p)
{
    if (*p == '"') return skip_str(p);
    if (*p == '{' || *p == '[') {
        int depth = 0;
        for (; *p; p++) {
            if (*p == '"') {
                p = skip_str(p);
                if (!p) return NULL;
                p--;
            } else if (*p == '{' || *p == '[') {
                depth++;
            } else if (*p == '}' || *p == ']') {
                if (--depth == 0) return p + 1;
            }
        }
        return NULL;
    }
    const char *s = p;                               // Zahl, true, false, null
    while (*p && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') p++;
    return p > s ? p : NULL;
}

bool js_valid(const char *text)
{
    const char *p = skip(ws(text));
    return p && *ws(p) == 0;
}

bool js_is_obj(const char *v) { return v && *v == '{'; }
bool js_is_arr(const char *v) { return v && *v == '['; }

const char *js_find(const char *obj, const char *key)
{
    if (!js_is_obj(obj)) return NULL;
    const size_t kl = strlen(key);
    const char *p = ws(obj + 1);
    while (*p == '"') {
        const char *ke = skip_str(p);
        if (!ke) return NULL;
        const bool hit = (size_t)(ke - p - 2) == kl && !memcmp(p + 1, key, kl);
        p = ws(ke);
        if (*p != ':') return NULL;
        p = ws(p + 1);
        if (hit) return p;
        p = skip(p);
        if (!p) return NULL;
        p = ws(p);
        if (*p != ',') return NULL;
        p = ws(p + 1);
    }
    return NULL;
}

const char *js_first(const char *arr)
{
    if (!js_is_arr(arr)) return NULL;
    const char *p = ws(arr + 1);
    return *p && *p != ']' ? p : NULL;
}

const char *js_next(const char *elem)
{
    if (!elem) return NULL;
    const char *p = skip(elem);
    if (!p) return NULL;
    p = ws(p);
    if (*p != ',') return NULL;
    p = ws(p + 1);
    return *p && *p != ']' ? p : NULL;
}

static int hex4(const char *p)
{
    int v = 0;
    for (int i = 0; i < 4; i++) {
        const char c = p[i];
        int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return -1;
        v = v * 16 + d;
    }
    return v;
}

bool js_str(const char *v, char *out, size_t max)
{
    if (max) out[0] = 0;
    if (!v || *v != '"' || max == 0) return false;
    size_t o = 0;
    for (const char *p = v + 1; *p && *p != '"';) {
        char buf[4];
        size_t n = 1;
        if (*p == '\\') {
            p++;
            switch (*p) {
            case 'n': buf[0] = '\n'; break;
            case 't': buf[0] = '\t'; break;
            case 'r': buf[0] = '\r'; break;
            case 'b': buf[0] = '\b'; break;
            case 'f': buf[0] = '\f'; break;
            case 'u': {
                long cp = hex4(p + 1);
                if (cp < 0) return false;
                p += 4;
                if (cp >= 0xD800 && cp < 0xDC00 && p[1] == '\\' && p[2] == 'u') {     // Ersatzzeichen-Paar
                    const int lo = hex4(p + 3);
                    if (lo >= 0xDC00 && lo < 0xE000) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); p += 6; }
                }
                if (cp < 0x80) { buf[0] = (char)cp; }
                else if (cp < 0x800) { buf[0] = (char)(0xC0 | (cp >> 6)); buf[1] = (char)(0x80 | (cp & 0x3F)); n = 2; }
                else if (cp < 0x10000) {
                    buf[0] = (char)(0xE0 | (cp >> 12)); buf[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
                    buf[2] = (char)(0x80 | (cp & 0x3F)); n = 3;
                } else {
                    buf[0] = (char)(0xF0 | (cp >> 18)); buf[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
                    buf[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); buf[3] = (char)(0x80 | (cp & 0x3F)); n = 4;
                }
                break;
            }
            case 0: return false;
            default: buf[0] = *p; break;             // \" \\ \/
            }
            p++;
        } else {
            const unsigned char c = (unsigned char)*p;         // rohes UTF-8: ganzes Zeichen auf einmal
            n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
            for (size_t i = 0; i < n; i++) {
                if (!p[i] || (i && ((unsigned char)p[i] & 0xC0) != 0x80)) { n = i ? i : 1; break; }
                buf[i] = p[i];
            }
            p += n;
        }
        if (o + n >= max) break;                     // passt nicht mehr ganz: an der Zeichengrenze aufhoeren
        memcpy(out + o, buf, n);
        o += n;
    }
    out[o] = 0;
    return true;
}

long js_int(const char *v, long def)
{
    if (!v || !((*v >= '0' && *v <= '9') || *v == '-')) return def;
    return strtol(v, NULL, 10);
}

bool js_true(const char *v)
{
    return v && !strncmp(v, "true", 4);
}
