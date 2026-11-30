/* hyprev: Hyprland's event socket on stdout, one line per event ("EVENT>>DATA").
 * Ends when Hyprland goes away or the reader does. For shell scripts:
 * `hyprev | while read -r event; do ...; done`. */
#include <errno.h>
#include <stdio.h>
#include <unistd.h>

#include "hypr.h"

static void emit(const char *line, void *ctx)
{
    int *failed = ctx;
    if (puts(line) == EOF) {
        *failed = 1;
    }
}

int main(void)
{
    int fd = ht_hypr_events();
    if (fd < 0) {
        fprintf(stderr, "hyprev: no Hyprland event socket\n");
        return 1;
    }
    static struct ht_lines lines;
    ht_lines_init(&lines);
    char chunk[65536];
    int failed = 0;
    while (!failed) {
        ssize_t n = read(fd, chunk, sizeof chunk);
        if (n == 0) {
            break;
        }
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        ht_lines_feed(&lines, chunk, (size_t)n, emit, &failed);
        if (fflush(stdout) == EOF) {
            failed = 1;
        }
    }
    (void)close(fd);
    return 0;
}
