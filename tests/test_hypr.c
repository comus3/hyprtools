/* hypr.c: the line splitter and event names (the sockets need a Hyprland). */
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "hypr.h"

static char seen[8][64];
static int seen_count;

static void collect(const char *line, void *ctx)
{
    (void)ctx;
    if (seen_count < 8) {
        (void)snprintf(seen[seen_count], sizeof seen[0], "%s", line);
    }
    seen_count++;
}

static void test_lines(void)
{
    static struct ht_lines lines;
    ht_lines_init(&lines);
    seen_count = 0;
    const char *a = "workspace>>3\nfocused";
    const char *b = "mon>>DP-1,3\n\nopen";
    ht_lines_feed(&lines, a, strlen(a), collect, NULL);
    CHECK(seen_count == 1);
    ht_lines_feed(&lines, b, strlen(b), collect, NULL);
    CHECK(seen_count == 3); /* the split line, and the empty one */
    CHECK(strcmp(seen[0], "workspace>>3") == 0);
    CHECK(strcmp(seen[1], "focusedmon>>DP-1,3") == 0);
    CHECK(strcmp(seen[2], "") == 0);
    ht_lines_feed(&lines, "window>>x\n", 10, collect, NULL);
    CHECK(seen_count == 4);
    CHECK(strcmp(seen[3], "openwindow>>x") == 0);
}

static void test_long_line_dropped(void)
{
    /* a window title can be anything: an over-long line is dropped whole, the next one kept */
    static struct ht_lines lines;
    ht_lines_init(&lines);
    seen_count = 0;
    char *huge = malloc(3 * HT_LINE_MAX);
    CHECK(huge != NULL);
    if (huge == NULL) {
        return;
    }
    memset(huge, 'x', 3 * HT_LINE_MAX);
    ht_lines_feed(&lines, huge, 3 * HT_LINE_MAX, collect, NULL);
    ht_lines_feed(&lines, "\nworkspace>>1\n", 14, collect, NULL);
    CHECK(seen_count == 1);
    CHECK(strcmp(seen[0], "workspace>>1") == 0);

    /* the longest line that fits is kept */
    seen_count = 0;
    huge[HT_LINE_MAX - 1] = '\n';
    ht_lines_feed(&lines, huge, HT_LINE_MAX, collect, NULL);
    CHECK(seen_count == 1);
    CHECK(strlen(seen[0]) == sizeof seen[0] - 1); /* (cut by this test's own buffer) */
    free(huge);
}

static void test_event_names(void)
{
    const char *const names[] = {"workspace", "monitor"};
    CHECK(ht_event_is("workspace>>3", names, 2));
    CHECK(ht_event_is("monitor>>DP-1", names, 2));
    CHECK(ht_event_is("workspace", names, 2));
    CHECK(!ht_event_is("workspacev2>>3,3", names, 2)); /* a longer name is another event */
    CHECK(!ht_event_is("work>>space", names, 2));
    CHECK(!ht_event_is("activewindow>>kitty,workspace>>3", names, 2)); /* only the name counts */
    CHECK(!ht_event_is("", names, 2));
}

static void test_path(void)
{
    char path[128];
    CHECK(setenv("XDG_RUNTIME_DIR", "/run/user/1000", 1) == 0);
    CHECK(setenv("HYPRLAND_INSTANCE_SIGNATURE", "abc_1", 1) == 0);
    CHECK(ht_hypr_path(path, sizeof path, ".socket2.sock"));
    CHECK(strcmp(path, "/run/user/1000/hypr/abc_1/.socket2.sock") == 0);
    char tiny[16];
    CHECK(!ht_hypr_path(tiny, sizeof tiny, ".socket2.sock"));
    CHECK(unsetenv("HYPRLAND_INSTANCE_SIGNATURE") == 0);
    CHECK(!ht_hypr_path(path, sizeof path, ".socket2.sock"));
    CHECK(ht_hypr_request("j/monitors") == NULL); /* no Hyprland: no answer, no hang */
    CHECK(ht_hypr_events() == -1);
}

int main(void)
{
    test_lines();
    test_long_line_dropped();
    test_event_names();
    test_path();
    return check_result("test_hypr");
}
