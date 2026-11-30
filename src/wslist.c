#include "wslist.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include <jansson.h>

struct entry {
    const char *name;
    bool numbered;
    long long number;
};

static bool all_digits(const char *s)
{
    size_t n = strlen(s);
    if (n == 0 || n > 18) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') {
            return false;
        }
    }
    return true;
}

static int by_order(const void *a, const void *b)
{
    const struct entry *x = a;
    const struct entry *y = b;
    if (x->numbered != y->numbered) {
        return x->numbered ? -1 : 1;
    }
    if (x->numbered && x->number != y->number) {
        return x->number < y->number ? -1 : 1;
    }
    return strcmp(x->name, y->name);
}

static const char *string_at(const json_t *object, const char *key)
{
    return json_string_value(json_object_get(object, key));
}

static const char *active_name(const json_t *monitor)
{
    return string_at(json_object_get(monitor, "activeWorkspace"), "name");
}

/* One monitor's items; NULL when out of memory. */
static json_t *monitor_items(const char *monitor, const char *shown, const char *focused, const json_t *workspaces)
{
    size_t total = json_array_size(workspaces);
    struct entry *entries = calloc(total > 0 ? total : 1, sizeof *entries);
    json_t *items = json_array();
    if (entries == NULL || items == NULL) {
        free(entries);
        json_decref(items);
        return NULL;
    }
    size_t count = 0;
    size_t index;
    json_t *ws;
    json_array_foreach(workspaces, index, ws) {
        const char *name = string_at(ws, "name");
        const char *on = string_at(ws, "monitor");
        if (name == NULL || on == NULL || strcmp(on, monitor) != 0 || strncmp(name, "special", 7) == 0) {
            continue;
        }
        entries[count].name = name;
        entries[count].numbered = all_digits(name);
        entries[count].number = entries[count].numbered ? strtoll(name, NULL, 10) : 0;
        count++;
    }
    qsort(entries, count, sizeof *entries, by_order);
    bool ok = true;
    for (size_t i = 0; i < count && ok; i++) {
        json_t *classes = json_array();
        ok = classes != NULL && json_array_append_new(classes, json_string("ws")) == 0;
        if (ok && shown != NULL && strcmp(entries[i].name, shown) == 0) {
            bool is_focused = focused != NULL && strcmp(entries[i].name, focused) == 0;
            ok = json_array_append_new(classes, json_string(is_focused ? "focused" : "visible")) == 0;
        }
        json_t *item = ok ? json_pack("{s:s, s:o}", "text", entries[i].name, "class", classes) : NULL;
        if (item == NULL) {
            if (ok) {
                classes = NULL; /* json_pack took it, even failing */
            }
            json_decref(classes);
            ok = false;
        } else {
            ok = json_array_append_new(items, item) == 0;
        }
    }
    free(entries);
    if (!ok) {
        json_decref(items);
        return NULL;
    }
    return items;
}

char *ht_ws_compute(const char *monitors_json, const char *workspaces_json)
{
    json_t *monitors = json_loads(monitors_json, 0, NULL);
    json_t *workspaces = json_loads(workspaces_json, 0, NULL);
    json_t *out = json_object();
    char *text = NULL;
    bool ok = json_is_array(monitors) && json_is_array(workspaces) && out != NULL;

    const char *focused = NULL;
    size_t index;
    json_t *monitor;
    if (ok) {
        json_array_foreach(monitors, index, monitor) {
            if (focused == NULL && json_is_true(json_object_get(monitor, "focused"))) {
                focused = active_name(monitor);
            }
        }
        json_array_foreach(monitors, index, monitor) {
            const char *name = string_at(monitor, "name");
            if (name == NULL) {
                ok = false;
                break;
            }
            json_t *items = monitor_items(name, active_name(monitor), focused, workspaces);
            if (items == NULL || json_object_set_new(out, name, items) != 0) {
                ok = false;
                break;
            }
        }
    }
    if (ok) {
        text = json_dumps(out, JSON_COMPACT);
    }
    json_decref(out);
    json_decref(workspaces);
    json_decref(monitors);
    return text;
}
