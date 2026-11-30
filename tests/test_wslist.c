/* wslist.c on what Hyprland sends (trimmed to the keys that matter, plus extras). */
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "wslist.h"

static const char MONITORS[] =
    "[{\"id\":0,\"name\":\"eDP-1\",\"focused\":false,\"activeWorkspace\":{\"id\":2,\"name\":\"2\"}},"
    " {\"id\":1,\"name\":\"DP-1\",\"focused\":true,\"activeWorkspace\":{\"id\":10,\"name\":\"10\"},"
    "  \"specialWorkspace\":{\"id\":0,\"name\":\"\"}}]";

static const char WORKSPACES[] =
    "[{\"id\":10,\"name\":\"10\",\"monitor\":\"DP-1\"},"
    " {\"id\":-98,\"name\":\"special:magic\",\"monitor\":\"DP-1\"},"
    " {\"id\":3,\"name\":\"3\",\"monitor\":\"DP-1\"},"
    " {\"id\":-1337,\"name\":\"mail\",\"monitor\":\"DP-1\"},"
    " {\"id\":-1338,\"name\":\"chat\",\"monitor\":\"DP-1\"},"
    " {\"id\":2,\"name\":\"2\",\"monitor\":\"eDP-1\"},"
    " {\"id\":1,\"name\":\"1\",\"monitor\":\"eDP-1\"}]";

static void expect(const char *monitors, const char *workspaces, const char *want)
{
    char *got = ht_ws_compute(monitors, workspaces);
    CHECK(got != NULL);
    if (got != NULL) {
        if (strcmp(got, want) != 0) {
            fprintf(stderr, "got:  %s\nwant: %s\n", got, want);
        }
        CHECK(strcmp(got, want) == 0);
    }
    free(got);
}

int main(void)
{
    /* monitors in Hyprland's order; numbers numerically (3 before 10), names after, special
     * left out; the shown workspace is "focused" only on the focused monitor */
    expect(MONITORS, WORKSPACES,
           "{\"eDP-1\":[{\"text\":\"1\",\"class\":[\"ws\"]},{\"text\":\"2\",\"class\":[\"ws\",\"visible\"]}],"
           "\"DP-1\":[{\"text\":\"3\",\"class\":[\"ws\"]},{\"text\":\"10\",\"class\":[\"ws\",\"focused\"]},"
           "{\"text\":\"chat\",\"class\":[\"ws\"]},{\"text\":\"mail\",\"class\":[\"ws\"]}]}");

    /* a monitor without workspaces still has its (empty) list */
    expect("[{\"name\":\"HDMI-A-1\",\"focused\":true,\"activeWorkspace\":{\"id\":1,\"name\":\"1\"}}]", "[]",
           "{\"HDMI-A-1\":[]}");
    expect("[]", "[]", "{}");

    /* both monitors showing a workspace of the same name: only the focused monitor's is "focused"
     * by name, as before */
    expect("[{\"name\":\"A\",\"focused\":true,\"activeWorkspace\":{\"name\":\"1\"}}]",
           "[{\"name\":\"1\",\"monitor\":\"A\"},{\"name\":\"1\",\"monitor\":\"B\"}]",
           "{\"A\":[{\"text\":\"1\",\"class\":[\"ws\",\"focused\"]}]}");

    /* not what Hyprland sends: no answer rather than a wrong bar */
    CHECK(ht_ws_compute("{}", "[]") == NULL);
    CHECK(ht_ws_compute("[]", "nope") == NULL);
    CHECK(ht_ws_compute("", "") == NULL);
    CHECK(ht_ws_compute("[{\"focused\":true}]", "[]") == NULL); /* a monitor without a name */
    char *odd = ht_ws_compute("[{\"name\":\"A\"}]", "[{\"monitor\":\"A\"},{\"name\":\"7\",\"monitor\":\"A\"}]");
    CHECK(odd != NULL && strcmp(odd, "{\"A\":[{\"text\":\"7\",\"class\":[\"ws\"]}]}") == 0);
    free(odd);
    return check_result("test_wslist");
}
