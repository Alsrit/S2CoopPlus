#ifndef S2CP_JSON_H
#define S2CP_JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum s2cp_json_type {
    S2CP_JSON_UNDEFINED = 0,
    S2CP_JSON_OBJECT    = 1,
    S2CP_JSON_ARRAY     = 2,
    S2CP_JSON_STRING    = 3,
    S2CP_JSON_PRIMITIVE = 4
} s2cp_json_type_t;

typedef struct s2cp_json_tok {
    s2cp_json_type_t type;
    int              start;
    int              end;
    int              size;
    int              parent;
} s2cp_json_tok_t;

/* Error codes returned by s2cp_json_parse */
#define S2CP_JSON_ERR_INVAL   (-1)
#define S2CP_JSON_ERR_NOMEM   (-2)
#define S2CP_JSON_ERR_PART    (-3)

/*
 * Parse a JSON document into a flat token array (jsmn-style).
 * If tokens == NULL, counts and returns the required token count without writing.
 * Returns >= 1 (token count) on success, or negative error code on failure.
 */
int s2cp_json_parse(const char *js,
                    size_t len,
                    s2cp_json_tok_t *tokens,
                    size_t max_tokens);

/* Return token index immediately following the subtree rooted at idx. */
int s2cp_json_skip(const s2cp_json_tok_t *toks, int count, int idx);

/* Look up a key inside a JSON object token; returns value token index or -1. */
int s2cp_json_obj_get(const char *js,
                      const s2cp_json_tok_t *toks,
                      int count,
                      int obj_idx,
                      const char *key);

/* Compare an unescaped JSON string/primitive token against a C string. */
bool s2cp_json_tok_streq(const char *js, const s2cp_json_tok_t *tok, const char *s);

/* Unescape a JSON string token (including \uXXXX and surrogate pairs) into UTF-8. */
bool s2cp_json_unescape(const char *js,
                        const s2cp_json_tok_t *tok,
                        char *out,
                        size_t out_cap);

/* Primitive value extractors. */
bool s2cp_json_get_bool(const char *js, const s2cp_json_tok_t *tok, bool *out);
bool s2cp_json_get_i32(const char *js, const s2cp_json_tok_t *tok, int32_t *out);
bool s2cp_json_get_u32(const char *js, const s2cp_json_tok_t *tok, uint32_t *out);
bool s2cp_json_get_f32(const char *js, const s2cp_json_tok_t *tok, float *out);

#ifdef __cplusplus
}
#endif

#endif /* S2CP_JSON_H */
