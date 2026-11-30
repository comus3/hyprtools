#include "peek.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include <jansson.h>

double ht_logical_width(const struct ht_monitor *m)
{
    long width = m->transform % 2 != 0 ? m->height : m->width;
    return m->scale > 0.0 ? (double)width / m->scale : (double)width;
}

long ht_margin(double logical_width)
{
    return (long)(logical_width * 500.0 / 2560.0);
}

static long integer_at(const json_t *object, const char *key, long fallback)
{
    const json_t *value = json_object_get(object, key);
    return json_is_integer(value) ? (long)json_integer_value(value) : fallback;
}

/* Does a client show fullscreen (mode 2) on one of these workspaces? */
static bool fullscreen_on(const json_t *clients, long active, long special)
{
    size_t index;
    json_t *client;
    json_array_foreach(clients, index, client) {
        long ws = integer_at(json_object_get(client, "workspace"), "id", 0);
        const json_t *mapped = json_object_get(client, "mapped");
        if ((ws == active || (special != 0 && ws == special)) && integer_at(client, "fullscreen", 0) == 2
            && (mapped == NULL || json_is_true(mapped))) {
            return true;
        }
    }
    return false;
}

int ht_fullscreen_monitors(const char *monitors_json, const char *clients_json,
                           struct ht_monitor *out, size_t max)
{
    json_t *monitors = json_loads(monitors_json, 0, NULL);
    json_t *clients = json_loads(clients_json, 0, NULL);
    int count = -1;
    if (json_is_array(monitors) && json_is_array(clients)) {
        count = 0;
        size_t index;
        json_t *monitor;
        json_array_foreach(monitors, index, monitor) {
            const char *name = json_string_value(json_object_get(monitor, "name"));
            const json_t *active = json_object_get(monitor, "activeWorkspace");
            if (name == NULL || strlen(name) >= sizeof out->name || !json_is_object(active)
                || (size_t)count >= max) {
                continue;
            }
            long special = integer_at(json_object_get(monitor, "specialWorkspace"), "id", 0);
            if (!fullscreen_on(clients, integer_at(active, "id", 0), special)) {
                continue;
            }
            struct ht_monitor *m = &out[count++];
            memset(m, 0, sizeof *m);
            memcpy(m->name, name, strlen(name) + 1);
            m->x = integer_at(monitor, "x", 0);
            m->y = integer_at(monitor, "y", 0);
            m->width = integer_at(monitor, "width", 0);
            m->height = integer_at(monitor, "height", 0);
            m->transform = integer_at(monitor, "transform", 0);
            m->scale = json_number_value(json_object_get(monitor, "scale"));
            if (m->scale <= 0.0) {
                m->scale = 1.0;
            }
            const json_t *top = json_array_get(json_object_get(monitor, "reserved"), 1);
            m->reserved_top = json_is_integer(top) ? (long)json_integer_value(top) : 0;
        }
    }
    json_decref(clients);
    json_decref(monitors);
    return count;
}

long ht_bar_margin_top(const char *config_text)
{
    static const char key[] = "\"margin-top\"";
    const char *p = config_text != NULL ? strstr(config_text, key) : NULL;
    if (p == NULL) {
        return 15;
    }
    p += sizeof key - 1;
    while (isspace((unsigned char)*p)) {
        p++;
    }
    if (*p != ':') {
        return 15;
    }
    p++;
    while (isspace((unsigned char)*p)) {
        p++;
    }
    char *end = NULL;
    long value = strtol(p, &end, 10);
    return end == p ? 15 : value;
}

void ht_hover_init(struct ht_hover *h, double now)
{
    memset(h, 0, sizeof *h);
    h->last_move = now;
    h->armed = true;
}

static const struct ht_monitor *find(const struct ht_monitor *fs, size_t count, const char *name)
{
    for (size_t i = 0; i < count; i++) {
        if (strcmp(fs[i].name, name) == 0) {
            return &fs[i];
        }
    }
    return NULL;
}

void ht_hover_tick(struct ht_hover *h, const struct ht_peek_ops *ops, const struct ht_monitor *fs,
                   size_t fs_count, long x, long y, double now)
{
    if (!h->has_pos || x != h->x || y != h->y) {
        if (h->has_pos) {
            h->armed = true;
        }
        h->has_pos = true;
        h->x = x;
        h->y = y;
        h->last_move = now;
    }
    bool still = now - h->last_move >= HT_STILL_HIDE;
    double fx = (double)x;

    const struct ht_monitor *m = ops->shown_on(ops->ctx);
    if (m != NULL) {
        double width = ht_logical_width(m);
        double margin = (double)ht_margin(width);
        bool over = m->y <= y && y < m->y + HT_BAND
            && (double)m->x + margin - HT_SIDE_SLACK <= fx && fx < (double)m->x + width - margin + HT_SIDE_SLACK;
        if (find(fs, fs_count, m->name) == NULL) {
            ops->hide(ops->ctx);
        } else if (still) {
            ops->hide(ops->ctx);
            h->armed = false;
        } else if (over) {
            h->outside = false;
        } else {
            if (!h->outside) {
                h->outside = true;
                h->outside_since = now;
            }
            if (now - h->outside_since >= HT_LEAVE_HIDE) {
                ops->hide(ops->ctx);
            }
        }
        return;
    }

    h->outside = false;
    if (h->armed && !still) {
        for (size_t i = 0; i < fs_count; i++) {
            double width = ht_logical_width(&fs[i]);
            if ((double)fs[i].x + width * HT_CENTER <= fx && fx < (double)fs[i].x + width * (1.0 - HT_CENTER)
                && fs[i].y <= y && y < fs[i].y + HT_EDGE) {
                ops->show(ops->ctx, &fs[i]);
                break;
            }
        }
    }
}
