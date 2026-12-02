// porttool_cmd.h
//
// Parsing for one command line: "pt.start din ch=1,3,5 period=200".
//
// Values may be quoted when they contain spaces:
//   pt.set rs485 text="T={temp1} #{seq}" period=3000

#ifndef TESTCASE_PORTTOOL_PORTTOOL_CMD_H_
#define TESTCASE_PORTTOOL_PORTTOOL_CMD_H_

#include <stdint.h>

/* Copies the value of `key` into `out`. Returns 0 when the key is absent, so
 * a caller can tell "not given" from "given as empty". */
int PortCmd_GetStr(const char *args, const char *key, char *out, uint32_t out_len);

/* Returns 0 when the key is absent or the value is not a plain number. */
int PortCmd_GetU32(const char *args, const char *key, uint32_t *out);

/* Parses "1,3,5" into a bitmask with bit 0 = channel 1. Returns 0 when the key
 * is absent or any channel is outside 1..max_ch - a typo must not silently
 * become a different set of channels. */
int PortCmd_GetMask(const char *args, const char *key, uint32_t max_ch, uint32_t *mask);

/* Renders a channel bitmask back as "1,3,5" for replies and caps lines. */
void PortCmd_FormatMask(uint32_t mask, uint32_t max_ch, char *out, uint32_t out_len);

/* Parses "1:20,3:50" into vals[0..max_ch-1] and reports the named channels in
 * `touched`; others keep their value. Returns 0 for anything malformed (channel
 * out of range, value above val_max, missing half, channel twice) and then
 * writes nothing, so a refused parameter cannot half-apply. */
int PortCmd_GetPairs(const char *args, const char *key, uint32_t max_ch,
                     uint32_t val_max, uint32_t *vals, uint32_t *touched);

/* As PortCmd_GetPairs, with a word per channel: "1:hold,3:blink" gives each
 * named channel the index of its word in `words` (at most 10 words). */
int PortCmd_GetWordPairs(const char *args, const char *key, uint32_t max_ch,
                         const char *const *words, uint32_t n_words,
                         uint32_t *vals, uint32_t *touched);

/* Renders the channels in `mask` back as "1:20,3:50" for caps lines. */
void PortCmd_FormatPairs(const uint32_t *vals, uint32_t mask, uint32_t max_ch,
                         char *out, uint32_t out_len);

/* ---- Parameter getters shared by the sessions' apply() ------------------
 *
 * Each returns 1 when the key is absent or its value is good, 0 with the
 * refusal in `err` otherwise. `probe` is the caller's buffer for the raw value;
 * its size bounds how much of a bad value the refusal quotes. */

/* ch=1,3,5: a non-empty channel set within 1..max_ch. */
int PortCmd_GetChannels(const char *args, char *probe, uint32_t probe_len,
                        uint32_t max_ch, uint32_t *mask, char *err, uint32_t err_len);

/* period=<ms>, clamped by PortTool_ClampPeriod. */
int PortCmd_GetPeriod(const char *args, char *probe, uint32_t probe_len,
                      uint32_t *period, char *err, uint32_t err_len);

/* key=<word> out of `words`; *idx is its index. The refusal reads
 * "<key>=\"<value>\" <verb> a, b or c". */
int PortCmd_GetChoice(const char *args, const char *key,
                      const char *const *words, uint32_t n_words, const char *verb,
                      uint32_t *idx, char *err, uint32_t err_len);

/* key=v for every channel, or key=1:v,3:v per channel, each within lo..hi.
 * vals is written only when the whole value is good. The caller words the
 * refusal itself, from `probe`. */
typedef enum {
    PORTCMD_VALS_OK = 0,     /* absent, or applied */
    PORTCMD_VALS_BAD_ONE,    /* a single value that is not a number in lo..hi */
    PORTCMD_VALS_BAD_PAIRS,  /* pairs malformed, out of range, or a channel twice */
} portcmd_vals_t;

portcmd_vals_t PortCmd_GetVals(const char *args, const char *key, char *probe,
                               uint32_t probe_len, uint32_t n_ch, uint32_t lo,
                               uint32_t hi, uint32_t *vals);

/* Joins words as "a, b or c" (sep ", ", last " or ") or "a|b|c". */
void PortCmd_FormatWords(const char *const *words, uint32_t n_words, const char *sep,
                         const char *last, char *out, uint32_t out_len);

/* printf-appends at out + *n and advances *n, never past out_len - 1: once the
 * buffer is full further appends write nothing. */
void PortCmd_Append(char *out, uint32_t out_len, uint32_t *n, const char *fmt, ...)
    __attribute__((format(printf, 4, 5)));

/* Splits the first whitespace-delimited word off `line`, leaving `rest`
 * pointing at whatever follows it. */
const char *PortCmd_Word(const char *line, char *out, uint32_t out_len, const char **rest);

/* One hexadecimal digit, either case; -1 for anything else. */
int PortCmd_HexDigit(char c);

#endif /* TESTCASE_PORTTOOL_PORTTOOL_CMD_H_ */
