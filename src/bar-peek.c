/* bar-peek: show the waybar over a fullscreen window on hover.
 *
 * On a monitor whose visible workspace holds a true fullscreen window (fullscreen mode 2:
 * the normal top-layer bar is hidden under it), pushing the pointer against the top edge,
 * in the middle half of the screen, starts a copy of the bar on the overlay layer for
 * that monitor. It stays while the pointer is over the bar band, and goes away when the
 * pointer leaves it or stays still for HT_STILL_HIDE seconds (peek.c has the rules).
 *
 * The fade is Hyprland's layer fade (layersIn / layersOut): the copy is a fresh waybar
 * process mapped on show and terminated on hide. waybar's own hide only moves the bar to
 * the bottom layer at opacity 0 instantly, so it cannot fade.
 *
 * Cost: with no fullscreen window anywhere the daemon only reads socket2 events. While
 * one exists it asks Hyprland for the cursor position at 20 / 30 Hz (one IPC request
 * each, no process spawned). Singleton through a flock in $XDG_RUNTIME_DIR. */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <jansson.h>

#include "hypr.h"
#include "peek.h"

#define POLL_IDLE_MS 50  /* between cursor reads while a fullscreen exists, bar hidden */
#define POLL_SHOWN_MS 33 /* between cursor reads while the bar is shown */
#define CONFIG_MAX (256 * 1024)

static const char *const FS_EVENTS[] = {
    "fullscreen", "workspace", "workspacev2", "focusedmon", "focusedmonv2", "openwindow", "closewindow",
    "movewindow", "movewindowv2", "monitoradded", "monitorremoved", "moveworkspace", "activespecial",
};

struct peek {
    pid_t pid; /* the bar copy, 0 when hidden */
    struct ht_monitor mon;
    char runtime[PATH_MAX];
    char base_config[PATH_MAX];   /* ~/.config/waybar/config-hypr */
    char shared_config[PATH_MAX]; /* ~/.config/waybar/config */
};

static volatile sig_atomic_t stop_requested;

static void on_term(int sig)
{
    (void)sig;
    stop_requested = 1;
}

static double monotonic(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0.0;
    }
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static void nap_ms(long ms)
{
    struct timespec ts = {.tv_sec = ms / 1000, .tv_nsec = (ms % 1000) * 1000000L};
    (void)nanosleep(&ts, NULL);
}

/* ---- the bar copy ---- */

static const struct ht_monitor *peek_shown_on(void *ctx)
{
    struct peek *p = ctx;
    if (p->pid > 0) {
        int status;
        pid_t r = waitpid(p->pid, &status, WNOHANG);
        if (r == p->pid || (r < 0 && errno == ECHILD)) { /* killed (a bar restart) or crashed */
            p->pid = 0;
        }
    }
    return p->pid > 0 ? &p->mon : NULL;
}

static long margin_top(const struct peek *p)
{
    long top = 15;
    FILE *f = fopen(p->shared_config, "re");
    if (f == NULL) {
        return top;
    }
    char *text = malloc(CONFIG_MAX + 1);
    if (text != NULL) {
        size_t n = fread(text, 1, CONFIG_MAX, f);
        text[n] = '\0';
        top = ht_bar_margin_top(text);
        free(text);
    }
    (void)fclose(f);
    return top;
}

static void peek_show(void *ctx, const struct ht_monitor *m)
{
    struct peek *p = ctx;
    char config[PATH_MAX];
    char tmp[PATH_MAX];
    if (p->pid > 0
        || snprintf(config, sizeof config, "%s/waybar-peek-%s.json", p->runtime, m->name) >= (int)sizeof config
        || snprintf(tmp, sizeof tmp, "%s.tmp", config) >= (int)sizeof tmp) {
        return;
    }
    long margin = ht_margin(ht_logical_width(m));
    /* A non-exclusive layer still stacks under the normal bar's exclusive zone
     * (reserved top): pull it back up so both land on the same spot. */
    long top = margin_top(p) - m->reserved_top;
    json_t *root = json_pack("{s:[s], s:s, s:s, s:s, s:b, s:I, s:I, s:I}", "include", p->base_config,
                             "output", m->name, "name", "peek", "layer", "overlay", "exclusive", 0,
                             "margin-top", (json_int_t)top, "margin-left", (json_int_t)margin,
                             "margin-right", (json_int_t)margin);
    bool written = root != NULL && json_dump_file(root, tmp, JSON_COMPACT) == 0 && rename(tmp, config) == 0;
    json_decref(root);
    if (!written) {
        return;
    }
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions) != 0) {
        return;
    }
    char arg0[] = "waybar";
    char arg1[] = "-c";
    char *const argv[] = {arg0, arg1, config, NULL};
    pid_t pid = 0;
    if (posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0) == 0
        && posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0) == 0
        && posix_spawn_file_actions_adddup2(&actions, STDOUT_FILENO, STDERR_FILENO) == 0
        && posix_spawnp(&pid, "waybar", &actions, NULL, argv, environ) == 0) {
        p->pid = pid;
        p->mon = *m;
    }
    (void)posix_spawn_file_actions_destroy(&actions);
}

static void peek_hide(void *ctx)
{
    struct peek *p = ctx;
    if (p->pid <= 0) {
        return;
    }
    int status;
    (void)kill(p->pid, SIGTERM);
    for (int waited = 0; waited < 2000; waited += 20) {
        pid_t r = waitpid(p->pid, &status, WNOHANG);
        if (r == p->pid || (r < 0 && errno != EINTR)) {
            p->pid = 0;
            return;
        }
        nap_ms(20);
    }
    (void)kill(p->pid, SIGKILL);
    while (waitpid(p->pid, &status, 0) < 0 && errno == EINTR) {
    }
    p->pid = 0;
}

/* ---- Hyprland ---- */

static void on_line(const char *line, void *ctx)
{
    bool *hit = ctx;
    if (ht_event_is(line, FS_EVENTS, sizeof FS_EVENTS / sizeof FS_EVENTS[0])) {
        *hit = true;
    }
}

/* Wait up to timeout_ms (-1: until something comes) for events and read them all.
 * 1: a fullscreen-related event came, 0: none, -1: Hyprland is gone. */
static int drain_events(int fd, struct ht_lines *lines, int timeout_ms)
{
    bool hit = false;
    for (;;) {
        struct pollfd pfd = {.fd = fd, .events = POLLIN, .revents = 0};
        int ready = poll(&pfd, 1, timeout_ms);
        if (ready < 0) {
            return errno == EINTR ? (hit ? 1 : 0) : -1;
        }
        if (ready == 0) {
            return hit ? 1 : 0;
        }
        char chunk[65536];
        ssize_t n = read(fd, chunk, sizeof chunk);
        if (n == 0 || (n < 0 && errno != EINTR)) {
            return -1;
        }
        if (n > 0) {
            ht_lines_feed(lines, chunk, (size_t)n, on_line, &hit);
        }
        timeout_ms = 0;
    }
}

static size_t fullscreen_now(struct ht_monitor *fs)
{
    char *monitors = ht_hypr_request("j/monitors");
    char *clients = ht_hypr_request("j/clients");
    int count = (monitors != NULL && clients != NULL)
        ? ht_fullscreen_monitors(monitors, clients, fs, HT_MONITORS_MAX) : -1;
    free(monitors);
    free(clients);
    return count > 0 ? (size_t)count : 0;
}

static bool cursor_now(long *x, long *y)
{
    char *text = ht_hypr_request("j/cursorpos");
    json_t *pos = text != NULL ? json_loads(text, 0, NULL) : NULL;
    free(text);
    const json_t *jx = json_object_get(pos, "x");
    const json_t *jy = json_object_get(pos, "y");
    bool ok = json_is_number(jx) && json_is_number(jy);
    if (ok) {
        *x = (long)json_number_value(jx);
        *y = (long)json_number_value(jy);
    }
    json_decref(pos);
    return ok;
}

int main(void)
{
    static struct peek peek;
    const char *runtime = getenv("XDG_RUNTIME_DIR");
    const char *home = getenv("HOME");
    char lock_path[PATH_MAX];
    if (runtime == NULL || home == NULL
        || snprintf(peek.runtime, sizeof peek.runtime, "%s", runtime) >= (int)sizeof peek.runtime
        || snprintf(peek.base_config, sizeof peek.base_config, "%s/.config/waybar/config-hypr", home)
               >= (int)sizeof peek.base_config
        || snprintf(peek.shared_config, sizeof peek.shared_config, "%s/.config/waybar/config", home)
               >= (int)sizeof peek.shared_config
        || snprintf(lock_path, sizeof lock_path, "%s/bar-peek.lock", runtime) >= (int)sizeof lock_path) {
        fprintf(stderr, "bar-peek: XDG_RUNTIME_DIR / HOME are not usable\n");
        return 1;
    }
    int lock = open(lock_path, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB) != 0) {
        return 0; /* another bar-peek is at work */
    }
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    (void)sigemptyset(&sa.sa_mask);
    sa.sa_handler = on_term;
    (void)sigaction(SIGTERM, &sa, NULL);
    (void)sigaction(SIGINT, &sa, NULL);

    int events = ht_hypr_events();
    if (events < 0) {
        fprintf(stderr, "bar-peek: no Hyprland event socket\n");
        return 1;
    }
    const struct ht_peek_ops ops = {.ctx = &peek, .shown_on = peek_shown_on, .show = peek_show, .hide = peek_hide};
    static struct ht_lines lines;
    static struct ht_monitor fs[HT_MONITORS_MAX];
    struct ht_hover hover;
    ht_lines_init(&lines);
    ht_hover_init(&hover, monotonic());
    size_t fs_count = fullscreen_now(fs);

    while (!stop_requested) {
        bool busy = fs_count > 0 || peek_shown_on(&peek) != NULL;
        int hit = drain_events(events, &lines, busy ? 0 : -1);
        if (hit < 0 || stop_requested) {
            break;
        }
        if (hit > 0) {
            nap_ms(50); /* let Hyprland settle the burst */
            if (drain_events(events, &lines, 0) < 0) {
                break;
            }
            fs_count = fullscreen_now(fs);
        }
        if (fs_count == 0) {
            peek_hide(&peek);
            continue;
        }
        long x = 0;
        long y = 0;
        if (!cursor_now(&x, &y)) {
            nap_ms(500);
            continue;
        }
        ht_hover_tick(&hover, &ops, fs, fs_count, x, y, monotonic());
        nap_ms(peek_shown_on(&peek) != NULL ? POLL_SHOWN_MS : POLL_IDLE_MS);
    }
    peek_hide(&peek);
    (void)close(events);
    return 0;
}
