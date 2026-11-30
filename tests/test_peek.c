/* peek.c: fullscreen detection, geometry, and the hover rules with a fake bar. */
#include <string.h>

#include "check.h"
#include "peek.h"

static const char MONITORS[] =
    "[{\"name\":\"eDP-1\",\"x\":0,\"y\":1027,\"width\":2880,\"height\":1800,\"scale\":1.5,\"transform\":0,"
    "  \"reserved\":[0,55,0,0],\"activeWorkspace\":{\"id\":1,\"name\":\"1\"},\"specialWorkspace\":{\"id\":0,\"name\":\"\"}},"
    " {\"name\":\"DP-1\",\"x\":1920,\"y\":0,\"width\":3440,\"height\":1440,\"scale\":1.0,\"transform\":0,"
    "  \"reserved\":[0,0,0,0],\"activeWorkspace\":{\"id\":3,\"name\":\"3\"},\"specialWorkspace\":{\"id\":-98,\"name\":\"special:magic\"}},"
    " {\"name\":\"HDMI-A-1\",\"x\":6000,\"y\":0,\"width\":1920,\"height\":1080,\"scale\":1.0,\"transform\":1,"
    "  \"reserved\":[0,0,0,0],\"activeWorkspace\":{\"id\":5,\"name\":\"5\"}}]";

static void test_fullscreen(void)
{
    struct ht_monitor fs[HT_MONITORS_MAX];
    /* nothing fullscreen; maximised (mode 1) is not it; a fullscreen on a hidden workspace neither */
    CHECK(ht_fullscreen_monitors(MONITORS, "[]", fs, HT_MONITORS_MAX) == 0);
    CHECK(ht_fullscreen_monitors(MONITORS,
        "[{\"workspace\":{\"id\":1},\"fullscreen\":1},{\"workspace\":{\"id\":9},\"fullscreen\":2}]",
        fs, HT_MONITORS_MAX) == 0);
    /* unmapped windows do not count */
    CHECK(ht_fullscreen_monitors(MONITORS, "[{\"workspace\":{\"id\":1},\"fullscreen\":2,\"mapped\":false}]",
                                 fs, HT_MONITORS_MAX) == 0);

    CHECK(ht_fullscreen_monitors(MONITORS, "[{\"workspace\":{\"id\":1},\"fullscreen\":2,\"mapped\":true}]",
                                 fs, HT_MONITORS_MAX) == 1);
    CHECK(strcmp(fs[0].name, "eDP-1") == 0);
    CHECK(fs[0].x == 0 && fs[0].y == 1027 && fs[0].width == 2880 && fs[0].reserved_top == 55);
    CHECK(ht_logical_width(&fs[0]) == 1920.0);
    CHECK(ht_margin(ht_logical_width(&fs[0])) == 375);

    /* on the special workspace shown over DP-1; and a rotated monitor's width is its height */
    CHECK(ht_fullscreen_monitors(MONITORS,
        "[{\"workspace\":{\"id\":-98},\"fullscreen\":2},{\"workspace\":{\"id\":5},\"fullscreen\":2}]",
        fs, HT_MONITORS_MAX) == 2);
    CHECK(strcmp(fs[0].name, "DP-1") == 0 && strcmp(fs[1].name, "HDMI-A-1") == 0);
    CHECK(ht_logical_width(&fs[1]) == 1080.0);
    CHECK(ht_margin(3440.0) == 671);

    /* no room for more than asked; garbage is refused */
    CHECK(ht_fullscreen_monitors(MONITORS,
        "[{\"workspace\":{\"id\":1},\"fullscreen\":2},{\"workspace\":{\"id\":3},\"fullscreen\":2}]", fs, 1) == 1);
    CHECK(ht_fullscreen_monitors("{}", "[]", fs, HT_MONITORS_MAX) == -1);
    CHECK(ht_fullscreen_monitors(MONITORS, "oops", fs, HT_MONITORS_MAX) == -1);
}

static void test_margin_top(void)
{
    CHECK(ht_bar_margin_top("{ // the bar\n  \"layer\": \"top\",\n  \"margin-top\": 15,\n}") == 15);
    CHECK(ht_bar_margin_top("{\"margin-top\"  :  -4}") == -4);
    CHECK(ht_bar_margin_top("{\"margin-top\":22,\"margin-top\":9}") == 22);
    CHECK(ht_bar_margin_top("{\"margin-left\": 3}") == 15);
    CHECK(ht_bar_margin_top("{\"margin-top\": \"x\"}") == 15);
    CHECK(ht_bar_margin_top("{\"margin-top\" 7}") == 15);
    CHECK(ht_bar_margin_top("") == 15);
    CHECK(ht_bar_margin_top(NULL) == 15);
}

/* ---- hover, with a fake bar ---- */

struct bar {
    bool on;
    struct ht_monitor mon;
    int shows, hides;
};

static const struct ht_monitor *b_shown_on(void *ctx)
{
    struct bar *b = ctx;
    return b->on ? &b->mon : NULL;
}

static void b_show(void *ctx, const struct ht_monitor *m)
{
    struct bar *b = ctx;
    b->on = true;
    b->mon = *m;
    b->shows++;
}

static void b_hide(void *ctx)
{
    struct bar *b = ctx;
    if (b->on) {
        b->hides++;
    }
    b->on = false;
}

/* a 1920 px wide monitor at (100, 50): trigger zone x 580..1539, y 50..51; margin 375 */
static const struct ht_monitor MON = {
    .name = "DP-1", .x = 100, .y = 50, .width = 1920, .height = 1080, .transform = 0, .scale = 1.0, .reserved_top = 0,
};

struct rig {
    struct bar bar;
    struct ht_peek_ops ops;
    struct ht_hover hover;
};

static void rig_init(struct rig *r)
{
    memset(r, 0, sizeof *r);
    r->ops = (struct ht_peek_ops){.ctx = &r->bar, .shown_on = b_shown_on, .show = b_show, .hide = b_hide};
    ht_hover_init(&r->hover, 0.0);
}

static void tick(struct rig *r, bool fullscreen, long x, long y, double now)
{
    ht_hover_tick(&r->hover, &r->ops, &MON, fullscreen ? 1 : 0, x, y, now);
}

static void test_trigger_zone(void)
{
    struct rig r;
    rig_init(&r);
    tick(&r, true, 1000, 300, 0.1);  /* in the middle of the screen */
    tick(&r, true, 1000, 52, 0.2);   /* near the top, not against it */
    tick(&r, true, 579, 50, 0.3);    /* against the top, left of the middle half */
    tick(&r, true, 1540, 50, 0.4);   /* right of it */
    tick(&r, true, 1000, 49, 0.5);   /* above this monitor (another one) */
    CHECK(r.bar.shows == 0);
    tick(&r, true, 580, 51, 0.6);    /* first pixel of the zone */
    CHECK(r.bar.shows == 1);
    CHECK(strcmp(r.bar.mon.name, "DP-1") == 0);

    rig_init(&r);
    tick(&r, true, 1539, 50, 0.1);   /* last pixel */
    CHECK(r.bar.shows == 1);

    rig_init(&r);
    tick(&r, false, 1000, 50, 0.1);  /* no fullscreen window: the normal bar is there */
    CHECK(r.bar.shows == 0);
}

static void test_stays_over_the_band(void)
{
    struct rig r;
    rig_init(&r);
    tick(&r, true, 1000, 50, 0.1);
    /* moving around over the bar: stays, however long */
    double t = 0.1;
    for (int i = 0; i < 100; i++) {
        t += 0.1;
        tick(&r, true, 600 + i * 5, 50 + i % 70, t);
    }
    CHECK(r.bar.on && r.bar.hides == 0);
    /* the band's edges: 72 px high, the bar's margins plus 24 px of slack */
    tick(&r, true, 100 + 375 - 24, 121, t + 0.1);
    tick(&r, true, 100 + 1920 - 375 + 23, 121, t + 0.6);
    CHECK(r.bar.on);
}

static void test_leaving_hides(void)
{
    struct rig r;
    rig_init(&r);
    tick(&r, true, 1000, 50, 0.1);
    tick(&r, true, 1000, 122, 1.0);  /* just below the band */
    tick(&r, true, 1001, 130, 1.3);
    CHECK(r.bar.on);                 /* 0.3 s outside: not yet */
    tick(&r, true, 1002, 60, 1.33);  /* back over it: forgiven */
    tick(&r, true, 1003, 200, 1.4);
    tick(&r, true, 1004, 201, 1.7);
    CHECK(r.bar.on);
    tick(&r, true, 1005, 202, 1.75); /* 0.35 s outside */
    CHECK(!r.bar.on && r.bar.hides == 1);

    /* outside sideways too */
    rig_init(&r);
    tick(&r, true, 1000, 50, 0.1);
    tick(&r, true, 100 + 375 - 25, 60, 1.0);
    tick(&r, true, 100 + 375 - 26, 60, 1.4);
    CHECK(!r.bar.on);
}

static void test_still_pointer_hides_and_needs_motion(void)
{
    struct rig r;
    rig_init(&r);
    tick(&r, true, 1000, 50, 0.1);
    tick(&r, true, 1000, 50, 1.0);
    tick(&r, true, 1000, 50, 2.5);
    CHECK(r.bar.on);
    tick(&r, true, 1000, 50, 2.6);   /* 2.5 s without motion, though over the bar */
    CHECK(!r.bar.on && r.bar.hides == 1);
    /* still against the top edge: it must not pop back by itself */
    tick(&r, true, 1000, 50, 2.7);
    tick(&r, true, 1000, 50, 9.0);
    CHECK(r.bar.shows == 1);
    /* new motion re-arms it */
    tick(&r, true, 1001, 50, 9.1);
    CHECK(r.bar.shows == 2);
}

static void test_fullscreen_ends(void)
{
    struct rig r;
    rig_init(&r);
    tick(&r, true, 1000, 50, 0.1);
    tick(&r, false, 1001, 51, 0.2);  /* the window left fullscreen: the normal bar is back */
    CHECK(!r.bar.on && r.bar.hides == 1);
}

static void test_bar_died(void)
{
    /* something restarted every bar: we notice and can show again */
    struct rig r;
    rig_init(&r);
    tick(&r, true, 1000, 50, 0.1);
    r.bar.on = false;
    tick(&r, true, 1001, 300, 0.2);
    tick(&r, true, 1002, 50, 0.3);
    CHECK(r.bar.shows == 2);
}

static void test_scaled_monitor(void)
{
    /* 2880 px at scale 1.5 is 1920 wide: zone 480..1439 */
    struct ht_monitor hidpi = MON;
    hidpi.x = 0;
    hidpi.y = 0;
    hidpi.width = 2880;
    hidpi.scale = 1.5;
    struct rig r;
    rig_init(&r);
    ht_hover_tick(&r.hover, &r.ops, &hidpi, 1, 1440, 0, 0.1);
    CHECK(r.bar.shows == 0);
    ht_hover_tick(&r.hover, &r.ops, &hidpi, 1, 1439, 1, 0.2);
    CHECK(r.bar.shows == 1);
}

int main(void)
{
    test_fullscreen();
    test_margin_top();
    test_trigger_zone();
    test_stays_over_the_band();
    test_leaving_hides();
    test_still_pointer_hides_and_needs_motion();
    test_fullscreen_ends();
    test_bar_died();
    test_scaled_monitor();
    return check_result("test_peek");
}
