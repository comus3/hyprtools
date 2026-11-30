/* ws-listener: the one Hyprland workspace listener behind waybar's custom/wsN modules.
 *
 * Reads the event socket (no polling), recomputes the per-monitor workspace list on
 * workspace-related events, writes it to $XDG_RUNTIME_DIR/waybar-ws.json and sends
 * SIGRTMIN+11 to the waybar PIDs recorded by the module script (examples/ws-item.sh) in waybar-ws.pids/ (never by
 * name): the main bar plus any bar-peek copy shown over a fullscreen window.
 * Started by the module script under flock (one instance); ends with Hyprland. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "hypr.h"
#include "wslist.h"

#define COALESCE_MS 50 /* a workspace switch emits several events */

static const char *const EVENTS[] = {
    "workspace", "createworkspace", "destroyworkspace", "renameworkspace", "moveworkspace",
    "focusedmon", "monitor", "openwindow", "closewindow", "movewindow",
};

static char state_path[PATH_MAX];
static char state_tmp[PATH_MAX];
static char pid_dir[PATH_MAX];
static char *last_published;

static bool is_waybar(const char *pid)
{
    char path[NAME_MAX + 16];
    char comm[32] = "";
    int len = snprintf(path, sizeof path, "/proc/%s/comm", pid);
    int fd = (len > 0 && (size_t)len < sizeof path) ? open(path, O_RDONLY | O_CLOEXEC) : -1;
    if (fd < 0) {
        return false;
    }
    ssize_t n = read(fd, comm, sizeof comm - 1);
    (void)close(fd);
    if (n <= 0) {
        return false;
    }
    comm[n] = '\0';
    comm[strcspn(comm, "\n")] = '\0';
    return strcmp(comm, "waybar") == 0;
}

static void signal_bars(void)
{
    DIR *dir = opendir(pid_dir);
    if (dir == NULL) {
        return;
    }
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] == '.') {
            continue;
        }
        char *end = NULL;
        errno = 0;
        long pid = strtol(entry->d_name, &end, 10);
        /* pid reuse guard: only a live waybar gets the signal */
        if (errno == 0 && end != entry->d_name && *end == '\0' && pid > 1 && pid <= INT_MAX
            && is_waybar(entry->d_name) && kill((pid_t)pid, SIGRTMIN + 11) == 0) {
            continue;
        }
        (void)unlinkat(dirfd(dir), entry->d_name, 0);
    }
    (void)closedir(dir);
}

static bool write_state(const char *text)
{
    int fd = open(state_tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) {
        return false;
    }
    size_t len = strlen(text);
    bool ok = write(fd, text, len) == (ssize_t)len;
    ok = close(fd) == 0 && ok;
    return ok && rename(state_tmp, state_path) == 0;
}

static void publish(void)
{
    char *monitors = ht_hypr_request("j/monitors");
    char *workspaces = ht_hypr_request("j/workspaces");
    char *text = (monitors != NULL && workspaces != NULL) ? ht_ws_compute(monitors, workspaces) : NULL;
    free(monitors);
    free(workspaces);
    if (text == NULL) {
        return;
    }
    if (last_published != NULL && strcmp(text, last_published) == 0) {
        free(text);
        return;
    }
    if (write_state(text)) {
        free(last_published);
        last_published = text;
        signal_bars();
    } else {
        free(text);
    }
}

static void on_line(const char *line, void *ctx)
{
    bool *hit = ctx;
    if (ht_event_is(line, EVENTS, sizeof EVENTS / sizeof EVENTS[0])) {
        *hit = true;
    }
}

/* Read what is there. false when Hyprland closed the socket. */
static bool drain(int fd, struct ht_lines *lines, bool *hit)
{
    char chunk[65536];
    ssize_t n;
    do {
        n = read(fd, chunk, sizeof chunk);
    } while (n < 0 && errno == EINTR);
    if (n <= 0) {
        return false;
    }
    ht_lines_feed(lines, chunk, (size_t)n, on_line, hit);
    return true;
}

int main(void)
{
    const char *runtime = getenv("XDG_RUNTIME_DIR");
    if (runtime == NULL || runtime[0] == '\0'
        || snprintf(state_path, sizeof state_path, "%s/waybar-ws.json", runtime) >= (int)sizeof state_path
        || snprintf(state_tmp, sizeof state_tmp, "%s/waybar-ws.json.tmp", runtime) >= (int)sizeof state_tmp
        || snprintf(pid_dir, sizeof pid_dir, "%s/waybar-ws.pids", runtime) >= (int)sizeof pid_dir) {
        fprintf(stderr, "ws-listener: XDG_RUNTIME_DIR is not usable\n");
        return 1;
    }
    int fd = ht_hypr_events();
    if (fd < 0) {
        fprintf(stderr, "ws-listener: no Hyprland event socket\n");
        return 1;
    }
    static struct ht_lines lines;
    ht_lines_init(&lines);
    publish();
    for (;;) {
        bool hit = false;
        if (!drain(fd, &lines, &hit)) {
            break;
        }
        if (!hit) {
            continue;
        }
        bool open = true;
        for (;;) { /* coalesce the burst */
            struct pollfd pfd = {.fd = fd, .events = POLLIN, .revents = 0};
            int ready = poll(&pfd, 1, COALESCE_MS);
            if (ready < 0 && errno == EINTR) {
                continue;
            }
            if (ready <= 0) {
                break;
            }
            if (!drain(fd, &lines, &hit)) {
                open = false;
                break;
            }
        }
        if (!open) {
            break;
        }
        publish();
    }
    (void)close(fd);
    free(last_published);
    return 0;
}
