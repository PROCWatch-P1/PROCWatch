/*
 * json.h - minimal JSON helpers for procwatch-core.
 *
 * Input:  a single *flat* JSON object, e.g.
 *         {"action":"signal","pid":1234,"signal":"SIGTERM"}
 *         Values may be strings, integers, true/false/null.
 * Output: small helpers that write correctly escaped JSON to a FILE*.
 */
#ifndef PROCWATCH_JSON_H
#define PROCWATCH_JSON_H

#include <stdio.h>

#define JSON_MAX_FIELDS 16
#define JSON_MAX_KEY 32
#define JSON_MAX_STR 128

typedef enum { JV_STRING, JV_NUMBER, JV_BOOL, JV_NULL } json_vtype;

typedef struct {
    char key[JSON_MAX_KEY];
    json_vtype type;
    char str[JSON_MAX_STR]; /* JV_STRING */
    long long num;          /* JV_NUMBER, JV_BOOL (0/1) */
} json_field;

typedef struct {
    json_field fields[JSON_MAX_FIELDS];
    int count;
} json_object;

/* Parse text into obj. Returns 0 on success, -1 on error (err gets a message). */
int json_parse_flat(const char *text, json_object *obj, char *err, size_t errlen);

/* Lookups. Return NULL / -1 when the key is absent or has a different type. */
const char *json_get_string(const json_object *obj, const char *key);
int json_get_int(const json_object *obj, const char *key, long long *out);
int json_has(const json_object *obj, const char *key);

/* Output helpers. */
void json_write_string(FILE *out, const char *s);

#endif
