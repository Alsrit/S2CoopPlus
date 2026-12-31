#include "s2cp_json.h"

#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct s2cp_json_parser {
    size_t pos;
    int    toknext;
    int    toksuper;
} s2cp_json_parser_t;

static int alloc_tok(s2cp_json_parser_t *p,
                     s2cp_json_tok_t *tokens,
                     size_t max_tokens) {
    int idx = p->toknext++;
    if (tokens) {
        if ((size_t)idx >= max_tokens) {
            return S2CP_JSON_ERR_NOMEM;
        }
        tokens[idx].type   = S2CP_JSON_UNDEFINED;
        tokens[idx].start  = -1;
        tokens[idx].end    = -1;
        tokens[idx].size   = 0;
        tokens[idx].parent = -1;
    }
    return idx;
}

static bool is_hex_digit(char c, uint32_t *val) {
    if (c >= '0' && c <= '9') {
        *val = (uint32_t)(c - '0');
        return true;
    }
    if (c >= 'a' && c <= 'f') {
        *val = (uint32_t)(10 + (c - 'a'));
        return true;
    }
    if (c >= 'A' && c <= 'F') {
        *val = (uint32_t)(10 + (c - 'A'));
        return true;
    }
    return false;
}

static bool parse_hex4(const char *s, uint32_t *out) {
    uint32_t v = 0u;
    for (int i = 0; i < 4; ++i) {
        uint32_t d = 0u;
        if (!is_hex_digit(s[i], &d)) {
            return false;
        }
        v = (v << 4) | d;
    }
    *out = v;
    return true;
}

static int parse_string(s2cp_json_parser_t *p,
                        const char *js,
                        size_t len,
                        s2cp_json_tok_t *tokens,
                        size_t max_tokens) {
    size_t start = p->pos;
    p->pos++; /* skip opening '"' */

    while (p->pos < len) {
        unsigned char c = (unsigned char)js[p->pos];
        if (c == '"') {
            int idx = alloc_tok(p, tokens, max_tokens);
            if (idx < 0) {
                return idx;
            }
            if (tokens) {
                tokens[idx].type   = S2CP_JSON_STRING;
                tokens[idx].start  = (int)(start + 1u);
                tokens[idx].end    = (int)p->pos;
                tokens[idx].size   = 0;
                tokens[idx].parent = p->toksuper;
            }
            return 0;
        }
        if (c == '\\') {
            p->pos++;
            if (p->pos >= len) {
                return S2CP_JSON_ERR_PART;
            }
            switch (js[p->pos]) {
                case '"':
                case '/':
                case '\\':
                case 'b':
                case 'f':
                case 'r':
                case 'n':
                case 't':
                    break;
                case 'u': {
                    if (p->pos + 4u >= len) {
                        return S2CP_JSON_ERR_PART;
                    }
                    uint32_t unused = 0u;
                    if (!parse_hex4(&js[p->pos + 1u], &unused)) {
                        return S2CP_JSON_ERR_INVAL;
                    }
                    p->pos += 4u;
                    break;
                }
                default:
                    return S2CP_JSON_ERR_INVAL;
            }
        } else if (c < 0x20u) {
            return S2CP_JSON_ERR_INVAL;
        }
        p->pos++;
    }
    return S2CP_JSON_ERR_PART;
}

static int parse_primitive(s2cp_json_parser_t *p,
                           const char *js,
                           size_t len,
                           s2cp_json_tok_t *tokens,
                           size_t max_tokens) {
    size_t start = p->pos;
    while (p->pos < len) {
        char c = js[p->pos];
        if (c == '\t' || c == '\r' || c == '\n' || c == ' ' ||
            c == ',' || c == ']' || c == '}') {
            break;
        }
        if ((unsigned char)c < 0x20u || c == '"') {
            return S2CP_JSON_ERR_INVAL;
        }
        p->pos++;
    }

    size_t plen = p->pos - start;
    if (plen == 0u) {
        return S2CP_JSON_ERR_INVAL;
    }

    /* Validate primitive syntax: true, false, null, or JSON number. */
    bool valid = false;
    if ((plen == 4u && memcmp(&js[start], "true", 4u) == 0) ||
        (plen == 5u && memcmp(&js[start], "false", 5u) == 0) ||
        (plen == 4u && memcmp(&js[start], "null", 4u) == 0)) {
        valid = true;
    } else if (js[start] == '-' || (js[start] >= '0' && js[start] <= '9')) {
        size_t i = start;
        if (js[i] == '-') i++;
        if (i < p->pos && js[i] >= '0' && js[i] <= '9') {
            while (i < p->pos && js[i] >= '0' && js[i] <= '9') i++;
            if (i < p->pos && js[i] == '.') {
                i++;
                if (i < p->pos && js[i] >= '0' && js[i] <= '9') {
                    while (i < p->pos && js[i] >= '0' && js[i] <= '9') i++;
                } else {
                    i = start; /* force invalid */
                }
            }
            if (i > start && i < p->pos && (js[i] == 'e' || js[i] == 'E')) {
                i++;
                if (i < p->pos && (js[i] == '+' || js[i] == '-')) i++;
                if (i < p->pos && js[i] >= '0' && js[i] <= '9') {
                    while (i < p->pos && js[i] >= '0' && js[i] <= '9') i++;
                } else {
                    i = start;
                }
            }
            valid = (i == p->pos);
        }
    }
    if (!valid) {
        return S2CP_JSON_ERR_INVAL;
    }

    int idx = alloc_tok(p, tokens, max_tokens);
    if (idx < 0) {
        return idx;
    }
    if (tokens) {
        tokens[idx].type   = S2CP_JSON_PRIMITIVE;
        tokens[idx].start  = (int)start;
        tokens[idx].end    = (int)p->pos;
        tokens[idx].size   = 0;
        tokens[idx].parent = p->toksuper;
    }
    p->pos--; /* outer loop will increment */
    return 0;
}

int s2cp_json_parse(const char *js,
                    size_t len,
                    s2cp_json_tok_t *tokens,
                    size_t max_tokens) {
    if (!js || len == 0u) {
        return S2CP_JSON_ERR_INVAL;
    }

    s2cp_json_parser_t p;
    p.pos      = 0u;
    p.toknext  = 0;
    p.toksuper = -1;

    /* Skip UTF-8 BOM if present. */
    if (len >= 3u &&
        (unsigned char)js[0] == 0xEFu &&
        (unsigned char)js[1] == 0xBBu &&
        (unsigned char)js[2] == 0xBFu) {
        p.pos = 3u;
    }

    /* Stack of open container token indices for O(1) nesting without writing tokens if tokens==NULL. */
    int  stack[128];
    char stack_kind[128];
    int  depth = 0;

    for (; p.pos < len; p.pos++) {
        char c = js[p.pos];
        switch (c) {
            case '{':
            case '[': {
                if (depth >= 128) {
                    return S2CP_JSON_ERR_INVAL;
                }
                int idx = alloc_tok(&p, tokens, max_tokens);
                if (idx < 0) {
                    return idx;
                }
                if (tokens) {
                    if (p.toksuper != -1) {
                        tokens[p.toksuper].size++;
                    }
                    tokens[idx].type   = (c == '{') ? S2CP_JSON_OBJECT : S2CP_JSON_ARRAY;
                    tokens[idx].start  = (int)p.pos;
                    tokens[idx].end    = -1;
                    tokens[idx].parent = p.toksuper;
                }
                stack[depth]      = idx;
                stack_kind[depth] = c;
                depth++;
                p.toksuper = idx;
                break;
            }
            case '}':
            case ']': {
                char expected = (c == '}') ? '{' : '[';
                if (depth <= 0 || stack_kind[depth - 1] != expected) {
                    return S2CP_JSON_ERR_INVAL;
                }
                int open_idx = stack[--depth];
                if (tokens) {
                    tokens[open_idx].end = (int)(p.pos + 1u);
                }
                p.toksuper = (depth > 0) ? stack[depth - 1] : -1;
                /* If this container was the value of an object key, pop back to the enclosing object. */
                if (tokens && p.toksuper != -1 &&
                    tokens[p.toksuper].type == S2CP_JSON_STRING) {
                    p.toksuper = tokens[p.toksuper].parent;
                }
                break;
            }
            case '"': {
                int r = parse_string(&p, js, len, tokens, max_tokens);
                if (r < 0) {
                    return r;
                }
                if (tokens && p.toksuper != -1) {
                    tokens[p.toksuper].size++;
                }
                break;
            }
            case ':': {
                if (tokens && p.toknext > 0) {
                    int prev = p.toknext - 1;
                    if (tokens[prev].type != S2CP_JSON_STRING) {
                        return S2CP_JSON_ERR_INVAL;
                    }
                    p.toksuper = prev;
                }
                break;
            }
            case ',': {
                if (depth > 0) {
                    p.toksuper = stack[depth - 1];
                }
                break;
            }
            case '\t':
            case '\r':
            case '\n':
            case ' ':
                break;
            default: {
                int r = parse_primitive(&p, js, len, tokens, max_tokens);
                if (r < 0) {
                    return r;
                }
                if (tokens && p.toksuper != -1) {
                    tokens[p.toksuper].size++;
                }
                break;
            }
        }
    }

    if (depth != 0) {
        return S2CP_JSON_ERR_PART;
    }
    if (p.toknext <= 0) {
        return S2CP_JSON_ERR_INVAL;
    }
    return p.toknext;
}

int s2cp_json_skip(const s2cp_json_tok_t *toks, int count, int idx) {
    if (!toks || idx < 0 || idx >= count) {
        return count;
    }
    int end_off = toks[idx].end;
    int next = idx + 1;
    while (next < count && toks[next].start < end_off) {
        next++;
    }
    return next;
}

bool s2cp_json_tok_streq(const char *js, const s2cp_json_tok_t *tok, const char *s) {
    if (!js || !tok || !s || tok->start < 0 || tok->end < tok->start) {
        return false;
    }
    size_t tlen = (size_t)(tok->end - tok->start);
    size_t slen = strlen(s);
    if (tlen != slen) {
        return false;
    }
    return memcmp(js + tok->start, s, slen) == 0;
}

int s2cp_json_obj_get(const char *js,
                      const s2cp_json_tok_t *toks,
                      int count,
                      int obj_idx,
                      const char *key) {
    if (!js || !toks || !key || obj_idx < 0 || obj_idx >= count) {
        return -1;
    }
    if (toks[obj_idx].type != S2CP_JSON_OBJECT) {
        return -1;
    }
    int obj_end = toks[obj_idx].end;
    int i = obj_idx + 1;
    while (i < count && toks[i].start < obj_end) {
        if (toks[i].type != S2CP_JSON_STRING) {
            return -1;
        }
        int val_idx = i + 1;
        if (val_idx >= count || toks[val_idx].start >= obj_end) {
            return -1;
        }
        if (s2cp_json_tok_streq(js, &toks[i], key)) {
            return val_idx;
        }
        i = s2cp_json_skip(toks, count, val_idx);
    }
    return -1;
}

static bool append_utf8(uint32_t cp, char *out, size_t out_cap, size_t *pos) {
    if (cp <= 0x7Fu) {
        if (*pos + 1u >= out_cap) return false;
        out[(*pos)++] = (char)cp;
    } else if (cp <= 0x7FFu) {
        if (*pos + 2u >= out_cap) return false;
        out[(*pos)++] = (char)(0xC0u | (cp >> 6));
        out[(*pos)++] = (char)(0x80u | (cp & 0x3Fu));
    } else if (cp <= 0xFFFFu) {
        if (*pos + 3u >= out_cap) return false;
        out[(*pos)++] = (char)(0xE0u | (cp >> 12));
        out[(*pos)++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out[(*pos)++] = (char)(0x80u | (cp & 0x3Fu));
    } else if (cp <= 0x10FFFFu) {
        if (*pos + 4u >= out_cap) return false;
        out[(*pos)++] = (char)(0xF0u | (cp >> 18));
        out[(*pos)++] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
        out[(*pos)++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out[(*pos)++] = (char)(0x80u | (cp & 0x3Fu));
    } else {
        return false;
    }
    return true;
}

bool s2cp_json_unescape(const char *js,
                        const s2cp_json_tok_t *tok,
                        char *out,
                        size_t out_cap) {
    if (!js || !tok || !out || out_cap == 0u ||
        tok->type != S2CP_JSON_STRING ||
        tok->start < 0 || tok->end < tok->start) {
        return false;
    }
    size_t pos = 0u;
    int i = tok->start;
    while (i < tok->end) {
        char c = js[i++];
        if (c == '\\') {
            if (i >= tok->end) {
                out[0] = '\0';
                return false;
            }
            char esc = js[i++];
            switch (esc) {
                case '"':  c = '"';  break;
                case '\\': c = '\\'; break;
                case '/':  c = '/';  break;
                case 'b':  c = '\b'; break;
                case 'f':  c = '\f'; break;
                case 'n':  c = '\n'; break;
                case 'r':  c = '\r'; break;
                case 't':  c = '\t'; break;
                case 'u': {
                    if (i + 4 > tok->end) {
                        out[0] = '\0';
                        return false;
                    }
                    uint32_t cp = 0u;
                    if (!parse_hex4(&js[i], &cp)) {
                        out[0] = '\0';
                        return false;
                    }
                    i += 4;
                    /* Handle UTF-16 surrogate pair. */
                    if (cp >= 0xD800u && cp <= 0xDBFFu &&
                        i + 6 <= tok->end && js[i] == '\\' && js[i + 1] == 'u') {
                        uint32_t low = 0u;
                        if (parse_hex4(&js[i + 2], &low) &&
                            low >= 0xDC00u && low <= 0xDFFFu) {
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                            i += 6;
                        }
                    }
                    if (!append_utf8(cp, out, out_cap, &pos)) {
                        out[pos] = '\0';
                        return false;
                    }
                    continue;
                }
                default:
                    out[0] = '\0';
                    return false;
            }
        }
        if (pos + 1u >= out_cap) {
            out[pos] = '\0';
            return false;
        }
        out[pos++] = c;
    }
    out[pos] = '\0';
    return true;
}

bool s2cp_json_get_bool(const char *js, const s2cp_json_tok_t *tok, bool *out) {
    if (!js || !tok || !out || tok->type != S2CP_JSON_PRIMITIVE) {
        return false;
    }
    if (s2cp_json_tok_streq(js, tok, "true")) {
        *out = true;
        return true;
    }
    if (s2cp_json_tok_streq(js, tok, "false")) {
        *out = false;
        return true;
    }
    return false;
}

static bool copy_prim_buf(const char *js, const s2cp_json_tok_t *tok, char *buf, size_t cap) {
    if (!js || !tok || tok->type != S2CP_JSON_PRIMITIVE ||
        tok->start < 0 || tok->end <= tok->start) {
        return false;
    }
    size_t n = (size_t)(tok->end - tok->start);
    if (n >= cap) {
        return false;
    }
    memcpy(buf, js + tok->start, n);
    buf[n] = '\0';
    return true;
}

bool s2cp_json_get_i32(const char *js, const s2cp_json_tok_t *tok, int32_t *out) {
    char buf[64];
    if (!out || !copy_prim_buf(js, tok, buf, sizeof(buf))) {
        return false;
    }
    errno = 0;
    char *endp = NULL;
    long long v = strtoll(buf, &endp, 10);
    if (errno != 0 || !endp || *endp != '\0' || v < INT32_MIN || v > INT32_MAX) {
        return false;
    }
    *out = (int32_t)v;
    return true;
}

bool s2cp_json_get_u32(const char *js, const s2cp_json_tok_t *tok, uint32_t *out) {
    char buf[64];
    if (!out || !copy_prim_buf(js, tok, buf, sizeof(buf)) || buf[0] == '-') {
        return false;
    }
    errno = 0;
    char *endp = NULL;
    unsigned long long v = strtoull(buf, &endp, 10);
    if (errno != 0 || !endp || *endp != '\0' || v > UINT32_MAX) {
        return false;
    }
    *out = (uint32_t)v;
    return true;
}

bool s2cp_json_get_f32(const char *js, const s2cp_json_tok_t *tok, float *out) {
    char buf[64];
    if (!out || !copy_prim_buf(js, tok, buf, sizeof(buf))) {
        return false;
    }
    errno = 0;
    char *endp = NULL;
    float v = strtof(buf, &endp);
    if (errno != 0 || !endp || *endp != '\0' || !isfinite(v)) {
        return false;
    }
    *out = v;
    return true;
}
