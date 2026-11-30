/* wslist: the per-monitor workspace lists waybar's custom/wsN modules show. Pure. */
#ifndef HT_WSLIST_H
#define HT_WSLIST_H

/* From `hyprctl -j monitors` and `hyprctl -j workspaces`:
 *   {"MONITOR": [{"text": "1", "class": ["ws", "focused"]}, ...], ...}
 * Monitors in Hyprland's order; each monitor's workspaces (special ones left out)
 * numbered names first in numeric order, then the others by name; the shown one is
 * "focused" on the focused monitor, "visible" elsewhere.
 * A malloc'd JSON string, NULL when the input is not what Hyprland sends. */
char *ht_ws_compute(const char *monitors_json, const char *workspaces_json);

#endif
