// porttool_cmd.c
//
// Command line parsing - see porttool_cmd.h.

#include "porttool_cmd.h"
#include "porttool.h"       /* PORTTOOL_ENABLE */

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#if PORTTOOL_ENABLE

static int is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

/* Finds "<key>=" as a whole token, so period= does not match myperiod=. */
static const char *find_key(const char *args, const char *key)
{
    size_t klen = strlen(key);
    const char *p = args;

    while (*p != '\0') {
        while (is_space(*p)) { p++; }
        if (*p == '\0') { break; }

        const char *tok = p;
        /* Step over this token, honouring quotes so a quoted value that
         * contains "key=" is not mistaken for the next parameter. */
        int quoted = 0;
        while (*p != '\0' && (quoted || !is_space(*p))) {
            if (*p == '"') { quoted = !quoted; }
            p++;
        }

        if ((size_t)(p - tok) > klen &&
            strncmp(tok, key, klen) == 0 && tok[klen] == '=') {
            return tok + klen + 1;
        }
    }
    return NULL;
}

int PortCmd_GetStr(const char *args, const char *key, char *out, uint32_t out_len)
{
    const char *v = find_key(args, key);
    uint32_t n = 0;

    if (v == NULL || out_len == 0U) {
        return 0;
    }

    if (*v == '"') {
        v++;
        while (*v != '\0' && *v != '"' && n + 1U < out_len) { out[n++] = *v++; }
    } else {
        while (*v != '\0' && !is_space(*v) && n + 1U < out_len) { out[n++] = *v++; }
    }
    out[n] = '\0';
    return 1;
}

int PortCmd_GetU32(const char *args, const char *key, uint32_t *out)
{
    char buf[24];
    uint32_t v = 0;
    int digits = 0;

    if (!PortCmd_GetStr(args, key, buf, sizeof(buf))) {
        return 0;
    }
    for (const char *p = buf; *p != '\0'; p++) {
        if (*p < '0' || *p > '9') {
            return 0;
        }
        v = v * 10U + (uint32_t)(*p - '0');
        digits++;
    }
    if (digits == 0) {
        return 0;
    }
    *out = v;
    return 1;
}

int PortCmd_GetMask(const char *args, const char *key, uint32_t max_ch, uint32_t *mask)
{
    char buf[64];
    uint32_t m = 0;
    uint32_t ch = 0;
    int digits = 0;

    if (!PortCmd_GetStr(args, key, buf, sizeof(buf))) {
        return 0;
    }

    for (const char *p = buf; ; p++) {
        if (*p >= '0' && *p <= '9') {
            ch = ch * 10U + (uint32_t)(*p - '0');
            digits++;
        } else if (*p == ',' || *p == '\0') {
            if (digits == 0 || ch < 1U || ch > max_ch) {
                return 0;
            }
            m |= 1U << (ch - 1U);
            ch = 0;
            digits = 0;
            if (*p == '\0') { break; }
        } else {
            return 0;
        }
    }

    *mask = m;
    return 1;
}

/* The "1:20,3:50" parse behind both pair getters. */
static int pairs_parse(const char *buf, uint32_t max_ch,
                       uint32_t val_max, uint32_t *vals, uint32_t *touched)
{
    /* Committed only once the whole value is good: refused means nothing moved. */
    uint32_t scratch[PORTTOOL_MAX_CHANNELS];
    uint32_t ch = 0, val = 0, seen = 0;
    int ch_digits = 0, val_digits = 0;
    int in_value = 0;

    if (max_ch == 0U || max_ch > PORTTOOL_MAX_CHANNELS) {
        return 0;
    }

    for (const char *p = buf; ; p++) {
        if (*p >= '0' && *p <= '9') {
            if (in_value) {
                val = val * 10U + (uint32_t)(*p - '0');
                val_digits++;
            } else {
                ch = ch * 10U + (uint32_t)(*p - '0');
                ch_digits++;
            }
        } else if (*p == ':') {
            /* A second colon in one entry, or a value before a channel. */
            if (in_value || ch_digits == 0) {
                return 0;
            }
            in_value = 1;
        } else if (*p == ',' || *p == '\0') {
            if (!in_value || ch_digits == 0 || val_digits == 0) {
                return 0;
            }
            if (ch < 1U || ch > max_ch || val > val_max) {
                return 0;
            }
            /* The same channel twice is refused rather than guessed. */
            if ((seen & (1U << (ch - 1U))) != 0U) {
                return 0;
            }
            seen |= 1U << (ch - 1U);
            scratch[ch - 1U] = val;

            ch = val = 0;
            ch_digits = val_digits = 0;
            in_value = 0;
            if (*p == '\0') { break; }
        } else {
            return 0;
        }
    }

    if (seen == 0U) {
        return 0;
    }

    for (uint32_t i = 0; i < max_ch; i++) {
        if ((seen & (1U << i)) != 0U) {
            vals[i] = scratch[i];
        }
    }
    if (touched != NULL) {
        *touched = seen;
    }
    return 1;
}

int PortCmd_GetPairs(const char *args, const char *key, uint32_t max_ch,
                     uint32_t val_max, uint32_t *vals, uint32_t *touched)
{
    char buf[96];
    if (!PortCmd_GetStr(args, key, buf, sizeof(buf))) {
        return 0;
    }
    return pairs_parse(buf, max_ch, val_max, vals, touched);
}

int PortCmd_GetWordPairs(const char *args, const char *key, uint32_t max_ch,
                         const char *const *words, uint32_t n_words,
                         uint32_t *vals, uint32_t *touched)
{
    char buf[96];
    char num[96];
    uint32_t n = 0;

    if (n_words == 0U || n_words > 10U || !PortCmd_GetStr(args, key, buf, sizeof(buf))) {
        return 0;
    }
    /* Each word after a colon becomes its index, then the numeric parse runs. */
    for (const char *p = buf; *p != '\0'; ) {
        const char *colon = strchr(p, ':');
        if (colon == NULL) {
            return 0;
        }
        const char *end = strchr(colon + 1, ',');
        uint32_t len = (end != NULL) ? (uint32_t)(end - colon - 1) : (uint32_t)strlen(colon + 1);
        uint32_t w = 0;
        while (w < n_words && !(strlen(words[w]) == len && strncmp(words[w], colon + 1, len) == 0)) {
            w++;
        }
        uint32_t head = (uint32_t)(colon - p) + 1U;
        if (w == n_words || n + head + 3U > sizeof(num)) {
            return 0;
        }
        memcpy(num + n, p, head);
        n += head;
        num[n++] = (char)('0' + w);
        if (end == NULL) {
            break;
        }
        num[n++] = ',';
        p = end + 1;
    }
    num[n] = '\0';
    return pairs_parse(num, max_ch, n_words - 1U, vals, touched);
}

void PortCmd_FormatPairs(const uint32_t *vals, uint32_t mask, uint32_t max_ch,
                         char *out, uint32_t out_len)
{
    uint32_t n = 0;
    int first = 1;

    if (out_len == 0U) {
        return;
    }
    out[0] = '\0';

    for (uint32_t i = 0; i < max_ch; i++) {
        if ((mask & (1U << i)) == 0U) { continue; }
        int w = snprintf(out + n, out_len - n, "%s%lu:%lu",
                         first ? "" : ",",
                         (unsigned long)(i + 1U), (unsigned long)vals[i]);
        if (w < 0 || (uint32_t)w >= out_len - n) { break; }
        n += (uint32_t)w;
        first = 0;
    }
}

void PortCmd_FormatMask(uint32_t mask, uint32_t max_ch, char *out, uint32_t out_len)
{
    uint32_t n = 0;
    int first = 1;

    if (out_len == 0U) {
        return;
    }
    out[0] = '\0';

    for (uint32_t i = 0; i < max_ch; i++) {
        if ((mask & (1U << i)) == 0U) { continue; }
        int w = snprintf(out + n, out_len - n, "%s%lu",
                         first ? "" : ",", (unsigned long)(i + 1U));
        if (w < 0 || (uint32_t)w >= out_len - n) { break; }
        n += (uint32_t)w;
        first = 0;
    }
}

int PortCmd_GetChannels(const char *args, char *probe, uint32_t probe_len,
                        uint32_t max_ch, uint32_t *mask, char *err, uint32_t err_len)
{
    uint32_t v;

    if (!PortCmd_GetStr(args, "ch", probe, probe_len)) {
        return 1;
    }
    if (!PortCmd_GetMask(args, "ch", max_ch, &v) || v == 0U) {
        snprintf(err, err_len, "ch=\"%s\" must be channels 1..%d separated by commas",
                 probe, (int)max_ch);
        return 0;
    }
    *mask = v;
    return 1;
}

int PortCmd_GetPeriod(const char *args, char *probe, uint32_t probe_len,
                      uint32_t *period, char *err, uint32_t err_len)
{
    uint32_t v;

    if (!PortCmd_GetStr(args, "period", probe, probe_len)) {
        return 1;
    }
    if (!PortCmd_GetU32(args, "period", &v)) {
        snprintf(err, err_len, "period=\"%s\" is not a number", probe);
        return 0;
    }
    *period = PortTool_ClampPeriod(v);
    return 1;
}

int PortCmd_GetChoice(const char *args, const char *key,
                      const char *const *words, uint32_t n_words, const char *verb,
                      uint32_t *idx, char *err, uint32_t err_len)
{
    char probe[64];
    char list[96];

    if (!PortCmd_GetStr(args, key, probe, sizeof(probe))) {
        return 1;
    }
    for (uint32_t i = 0; i < n_words; i++) {
        if (strcmp(probe, words[i]) == 0) {
            *idx = i;
            return 1;
        }
    }
    PortCmd_FormatWords(words, n_words, ", ", " or ", list, sizeof(list));
    snprintf(err, err_len, "%s=\"%s\" %s %s", key, probe, verb, list);
    return 0;
}

portcmd_vals_t PortCmd_GetVals(const char *args, const char *key, char *probe,
                               uint32_t probe_len, uint32_t n_ch, uint32_t lo,
                               uint32_t hi, uint32_t *vals)
{
    uint32_t tmp[PORTTOOL_MAX_CHANNELS];
    uint32_t touched = 0U;
    uint32_t v;

    if (!PortCmd_GetStr(args, key, probe, probe_len)) {
        return PORTCMD_VALS_OK;
    }
    if (n_ch == 0U || n_ch > PORTTOOL_MAX_CHANNELS) {
        return PORTCMD_VALS_BAD_PAIRS;
    }
    for (uint32_t i = 0; i < n_ch; i++) {
        tmp[i] = vals[i];
    }
    if (strchr(probe, ':') != NULL) {
        if (!PortCmd_GetPairs(args, key, n_ch, hi, tmp, &touched)) {
            return PORTCMD_VALS_BAD_PAIRS;
        }
        for (uint32_t i = 0; i < n_ch; i++) {
            if ((touched & (1U << i)) != 0U && tmp[i] < lo) {
                return PORTCMD_VALS_BAD_PAIRS;
            }
        }
    } else {
        if (!PortCmd_GetU32(args, key, &v) || v < lo || v > hi) {
            return PORTCMD_VALS_BAD_ONE;
        }
        for (uint32_t i = 0; i < n_ch; i++) {
            tmp[i] = v;
        }
    }
    for (uint32_t i = 0; i < n_ch; i++) {
        vals[i] = tmp[i];
    }
    return PORTCMD_VALS_OK;
}

void PortCmd_FormatWords(const char *const *words, uint32_t n_words, const char *sep,
                         const char *last, char *out, uint32_t out_len)
{
    uint32_t n = 0;

    if (out_len == 0U) {
        return;
    }
    out[0] = '\0';
    for (uint32_t i = 0; i < n_words; i++) {
        PortCmd_Append(out, out_len, &n, "%s%s",
                       (i == 0U) ? "" : (i + 1U == n_words) ? last : sep, words[i]);
    }
}

void PortCmd_Append(char *out, uint32_t out_len, uint32_t *n, const char *fmt, ...)
{
    va_list ap;
    int w;

    if (*n + 1U >= out_len) {
        return;
    }
    va_start(ap, fmt);
    w = vsnprintf(out + *n, out_len - *n, fmt, ap);
    va_end(ap);
    if (w < 0) {
        return;
    }
    *n = ((uint32_t)w < out_len - *n) ? *n + (uint32_t)w : out_len - 1U;
}

int PortCmd_HexDigit(char c)
{
    if (c >= '0' && c <= '9') { return c - '0'; }
    if (c >= 'A' && c <= 'F') { return c - 'A' + 10; }
    if (c >= 'a' && c <= 'f') { return c - 'a' + 10; }
    return -1;
}

const char *PortCmd_Word(const char *line, char *out, uint32_t out_len, const char **rest)
{
    uint32_t n = 0;

    while (is_space(*line)) { line++; }
    while (*line != '\0' && !is_space(*line) && n + 1U < out_len) {
        out[n++] = *line++;
    }
    out[n] = '\0';

    while (is_space(*line)) { line++; }
    if (rest != NULL) { *rest = line; }
    return out;
}

#endif /* PORTTOOL_ENABLE */
