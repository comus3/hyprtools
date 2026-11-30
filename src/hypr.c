#include "hypr.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#define ANSWER_MAX (8U << 20)

bool ht_hypr_path(char *path, size_t len, const char *name)
{
    const char *runtime = getenv("XDG_RUNTIME_DIR");
    const char *instance = getenv("HYPRLAND_INSTANCE_SIGNATURE");
    if (runtime == NULL || runtime[0] == '\0' || instance == NULL || instance[0] == '\0') {
        return false;
    }
    int n = snprintf(path, len, "%s/hypr/%s/%s", runtime, instance, name);
    return n > 0 && (size_t)n < len;
}

static int connect_to(const char *name)
{
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof addr);
    addr.sun_family = AF_UNIX;
    if (!ht_hypr_path(addr.sun_path, sizeof addr.sun_path, name)) {
        return -1;
    }
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return -1;
    }
    if (connect(fd, (const struct sockaddr *)&addr, sizeof addr) != 0) {
        (void)close(fd);
        return -1;
    }
    return fd;
}

char *ht_hypr_request(const char *command)
{
    int fd = connect_to(".socket.sock");
    if (fd < 0) {
        return NULL;
    }
    struct timeval limit = {.tv_sec = 2, .tv_usec = 0};
    size_t len = strlen(command);
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit) != 0
        || setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit) != 0
        || send(fd, command, len, MSG_NOSIGNAL) != (ssize_t)len) {
        (void)close(fd);
        return NULL;
    }
    size_t cap = 16384;
    size_t used = 0;
    char *out = malloc(cap);
    while (out != NULL) {
        if (used + 1 == cap) {
            if (cap >= ANSWER_MAX) {
                free(out);
                out = NULL;
                break;
            }
            char *grown = realloc(out, cap * 2);
            if (grown == NULL) {
                free(out);
                out = NULL;
                break;
            }
            out = grown;
            cap *= 2;
        }
        ssize_t n = recv(fd, out + used, cap - used - 1, 0);
        if (n == 0) {
            out[used] = '\0';
            break;
        }
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            free(out);
            out = NULL;
            break;
        }
        used += (size_t)n;
    }
    (void)close(fd);
    return out;
}

int ht_hypr_events(void)
{
    return connect_to(".socket2.sock");
}

void ht_lines_init(struct ht_lines *lines)
{
    lines->used = 0;
    lines->skipping = false;
}

void ht_lines_feed(struct ht_lines *lines, const char *data, size_t len, ht_line_fn fn, void *ctx)
{
    for (size_t i = 0; i < len; i++) {
        char c = data[i];
        if (c == '\n') {
            if (!lines->skipping) {
                lines->buf[lines->used] = '\0';
                fn(lines->buf, ctx);
            }
            lines->used = 0;
            lines->skipping = false;
        } else if (!lines->skipping) {
            if (lines->used + 1 < sizeof lines->buf) {
                lines->buf[lines->used++] = c;
            } else {
                lines->skipping = true; /* no event we care about is this long */
                lines->used = 0;
            }
        }
    }
}

bool ht_event_is(const char *line, const char *const *names, size_t count)
{
    const char *sep = strstr(line, ">>");
    size_t len = sep != NULL ? (size_t)(sep - line) : strlen(line);
    for (size_t i = 0; i < count; i++) {
        if (strlen(names[i]) == len && strncmp(line, names[i], len) == 0) {
            return true;
        }
    }
    return false;
}
