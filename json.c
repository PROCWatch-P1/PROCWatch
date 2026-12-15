/*
 * json.c - a deliberately small, strict parser for one flat JSON object.
 * Nested objects/arrays are rejected: the core's request format never needs them.
 */
#include "json.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static const char *skip_ws(const char *p)
{
    while (*p && isspace((unsigned char)*p))
        p++;
    return p;
}

/* Parse a JSON string starting at the opening quote. Writes at most cap-1 bytes. */
static const char *parse_string(const char *p, char *dst, size_t cap, int *ok)
{
    size_t n = 0;
    *ok = 0;
    if (*p != '"')
        return p;
    p++;
    while (*p && *p != '"') {
        char c = *p++;
        if ((unsigned char)c < 0x20)
            return p; /* raw control characters are invalid in JSON */
        if (c == '\\') {
            char e = *p++;
            switch (e) {
            case '"': c = '"'; break;
            case '\\': c = '\\'; break;
            case '/': c = '/'; break;
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case 'n': c = '\n'; break;
            case 'r': c = '\r'; break;
            case 't': c = '\t'; break;
            case 'u':
                /* Keep it simple: accept \uXXXX but store '?' for non-ASCII. */
                for (int i = 0; i < 4; i++) {
                    if (!isxdigit((unsigned char)p[i]))
                        return p;
                }
                {
                    char hex[5] = {p[0], p[1], p[2], p[3], 0};
                    long v = strtol(hex, NULL, 16);
                    c = (v > 0 && v < 0x80) ? (char)v : '?';
                }
                p += 4;
                break;
            default:
                return p; /* invalid escape (also catches '\0') */
            }
        }
        if (n + 1 >= cap)
            return p; /* too long */
        dst[n++] = c;
    }
    if (*p != '"')
        return p; /* unterminated */
    dst[n] = '\0';
    *ok = 1;
    return p + 1;
}

int json_parse_flat(const char *text, json_object *obj, char *err, size_t errlen)
{
    const char *p;
    int ok;

    memset(obj, 0, sizeof(*obj));
    if (text == NULL) {
        snprintf(err, errlen, "empty request");
        return -1;
    }
    p = skip_ws(text);
    if (*p == '\0') {
        snprintf(err, errlen, "empty request");
        return -1;
    }
    if (*p != '{') {
        snprintf(err, errlen, "request must be a JSON object");
        return -1;
    }
    p = skip_ws(p + 1);
    if (*p == '}')
        goto done;

    for (;;) {
        json_field *f;
        if (obj->count >= JSON_MAX_FIELDS) {
            snprintf(err, errlen, "too many fields (max %d)", JSON_MAX_FIELDS);
            return -1;
        }
        f = &obj->fields[obj->count];

        p = parse_string(p, f->key, sizeof(f->key), &ok);
        if (!ok) {
            snprintf(err, errlen, "expected a quoted key (max %d chars)", JSON_MAX_KEY - 1);
            return -1;
        }
        p = skip_ws(p);
        if (*p != ':') {
            snprintf(err, errlen, "expected ':' after key \"%s\"", f->key);
            return -1;
        }
        p = skip_ws(p + 1);

        if (*p == '"') {
            p = parse_string(p, f->str, sizeof(f->str), &ok);
            if (!ok) {
                snprintf(err, errlen, "invalid string value for \"%s\"", f->key);
                return -1;
            }
            f->type = JV_STRING;
        } else if (*p == '-' || isdigit((unsigned char)*p)) {
            char *end;
            errno = 0;
            f->num = strtoll(p, &end, 10);
            if (errno == ERANGE || end == p) {
                snprintf(err, errlen, "invalid number for \"%s\"", f->key);
                return -1;
            }
            if (*end == '.' || *end == 'e' || *end == 'E') {
                snprintf(err, errlen, "\"%s\" must be an integer", f->key);
                return -1;
            }
            p = end;
            f->type = JV_NUMBER;
        } else if (strncmp(p, "true", 4) == 0) {
            f->type = JV_BOOL; f->num = 1; p += 4;
        } else if (strncmp(p, "false", 5) == 0) {
            f->type = JV_BOOL; f->num = 0; p += 5;
        } else if (strncmp(p, "null", 4) == 0) {
            f->type = JV_NULL; p += 4;
        } else {
            snprintf(err, errlen, "unsupported value for \"%s\" (nested objects/arrays are not accepted)", f->key);
            return -1;
        }
        obj->count++;

        p = skip_ws(p);
        if (*p == ',') {
            p = skip_ws(p + 1);
            continue;
        }
        if (*p == '}')
            break;
        snprintf(err, errlen, "expected ',' or '}'");
        return -1;
    }
done:
    p = skip_ws(p + 1);
    if (*p != '\0') {
        snprintf(err, errlen, "unexpected data after JSON object");
        return -1;
    }
    return 0;
}

static const json_field *find(const json_object *obj, const char *key)
{
    for (int i = 0; i < obj->count; i++)
        if (strcmp(obj->fields[i].key, key) == 0)
            return &obj->fields[i];
    return NULL;
}

int json_has(const json_object *obj, const char *key)
{
    return find(obj, key) != NULL;
}

const char *json_get_string(const json_object *obj, const char *key)
{
    const json_field *f = find(obj, key);
    return (f && f->type == JV_STRING) ? f->str : NULL;
}

int json_get_int(const json_object *obj, const char *key, long long *out)
{
    const json_field *f = find(obj, key);
    if (!f || f->type != JV_NUMBER)
        return -1;
    *out = f->num;
    return 0;
}

void json_write_string(FILE *out, const char *s)
{
    fputc('"', out);
    for (; s && *s; s++) {
        unsigned char c = (unsigned char)*s;
        switch (c) {
        case '"': fputs("\\\"", out); break;
        case '\\': fputs("\\\\", out); break;
        case '\n': fputs("\\n", out); break;
        case '\r': fputs("\\r", out); break;
        case '\t': fputs("\\t", out); break;
        default:
            if (c < 0x20)
                fprintf(out, "\\u%04x", c);
            else
                fputc(c, out);
        }
    }
    fputc('"', out);
}
