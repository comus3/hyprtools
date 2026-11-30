/* hypr: Hyprland's two sockets. Requests (.socket.sock, one connection per request,
 * JSON answers) and the event stream (.socket2.sock, one "EVENT>>DATA" line per event). */
#ifndef HT_HYPR_H
#define HT_HYPR_H

#include <stdbool.h>
#include <stddef.h>

#define HT_LINE_MAX 4096

/* "$XDG_RUNTIME_DIR/hypr/$HYPRLAND_INSTANCE_SIGNATURE/NAME" in path. false when the
 * environment lacks either variable or the path does not fit. */
bool ht_hypr_path(char *path, size_t len, const char *name);

/* Answer of a request ("j/monitors"): a malloc'd string, NULL on any failure
 * (no Hyprland, timeout after 2 s, answer over 8 MB). */
char *ht_hypr_request(const char *command);

/* Connected event socket (close-on-exec), or -1. */
int ht_hypr_events(void);

/* Splits a byte stream into lines. */
struct ht_lines {
    char buf[HT_LINE_MAX];
    size_t used;
    bool skipping; /* inside a line longer than the buffer: dropped whole */
};

typedef void (*ht_line_fn)(const char *line, void *ctx);

void ht_lines_init(struct ht_lines *lines);
/* Feed bytes; fn gets every complete line (no newline, NUL terminated). */
void ht_lines_feed(struct ht_lines *lines, const char *data, size_t len, ht_line_fn fn, void *ctx);

/* The line's event name ("workspace>>3" -> "workspace") is one of names. */
bool ht_event_is(const char *line, const char *const *names, size_t count);

#endif
