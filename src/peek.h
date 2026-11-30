/* peek: bar-peek's decisions. Which monitors show a true fullscreen window, where the
 * pointer must push to call the bar, when the bar goes away. Pure: the bar itself
 * (a waybar process) is behind ht_peek_ops. */
#ifndef HT_PEEK_H
#define HT_PEEK_H

#include <stdbool.h>
#include <stddef.h>

#define HT_EDGE 2          /* px from the monitor's top edge that count as "against the top" */
#define HT_CENTER 0.25     /* trigger zone: from 25% to 75% of the monitor width */
#define HT_BAND 72         /* px below the top edge kept as "over the bar" while shown */
#define HT_SIDE_SLACK 24   /* px of slack left/right of the bar's margins */
#define HT_LEAVE_HIDE 0.35 /* s outside the band before hiding */
#define HT_STILL_HIDE 2.5  /* s without pointer motion before hiding */
#define HT_MONITORS_MAX 16

struct ht_monitor {
    char name[64];
    long x, y;          /* layout position */
    long width, height; /* mode, before transform and scale */
    long transform;
    double scale;
    long reserved_top;  /* what the normal bar reserves */
};

/* Width of the monitor in layout pixels. */
double ht_logical_width(const struct ht_monitor *m);

/* The bar's side margin on a monitor that wide: 500 px each side at 2560, scaled
 * (the bar's own margins must follow the same rule). */
long ht_margin(double logical_width);

/* Monitors whose visible workspace (or special workspace) shows a mode-2 fullscreen
 * window, from `hyprctl -j monitors` and `-j clients`. Their count, -1 on bad input. */
int ht_fullscreen_monitors(const char *monitors_json, const char *clients_json,
                           struct ht_monitor *out, size_t max);

/* "margin-top" of a waybar config's text (JSONC: only that key is read); 15 without one. */
long ht_bar_margin_top(const char *config_text);

struct ht_peek_ops {
    void *ctx;
    /* the monitor the bar is shown on, NULL when hidden (or its process died) */
    const struct ht_monitor *(*shown_on)(void *ctx);
    void (*show)(void *ctx, const struct ht_monitor *m);
    void (*hide)(void *ctx);
};

struct ht_hover {
    bool has_pos;
    long x, y;
    double last_move;
    bool outside;
    double outside_since;
    bool armed; /* a still-hide needs new motion before the bar may come back */
};

void ht_hover_init(struct ht_hover *h, double now);

/* One pointer sample: shows or hides through ops. */
void ht_hover_tick(struct ht_hover *h, const struct ht_peek_ops *ops, const struct ht_monitor *fs,
                   size_t fs_count, long x, long y, double now);

#endif
