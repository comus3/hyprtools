#!/bin/bash
# Workspace button #I for waybar (custom/wsI), only this bar's monitor.
#   ws-item.sh I        print waybar JSON for the I-th workspace of $WAYBAR_OUTPUT_NAME
#                       (empty text = hidden); re-run on SIGRTMIN+11 from ws-listener
#   ws-item.sh click I  switch to it
# waybar config, once per button (I = 1, 2, 3...):
#   "custom/ws1": { "exec": "~/.config/waybar/ws-item.sh 1", "return-type": "json",
#                   "signal": 11, "interval": "once",
#                   "on-click": "~/.config/waybar/ws-item.sh click 1" }
LISTENER=${HYPRTOOLS_DIR:-$HOME/.local/lib/hyprtools}/ws-listener
rt=${XDG_RUNTIME_DIR:-/run/user/$UID}
st=$rt/waybar-ws.json
slot() { jq -c --arg m "$WAYBAR_OUTPUT_NAME" --argjson i "$1" '.[$m][$i-1] // {text:""}' "$st" 2>/dev/null || echo '{"text":""}'; }
if [[ $1 == click ]]; then
    # waybar does not export WAYBAR_OUTPUT_NAME to on-click commands: the bar that was
    # clicked is the one on the monitor under the pointer
    if [[ -z $WAYBAR_OUTPUT_NAME ]]; then
        read -r cx cy < <(hyprctl -j cursorpos | jq -r '"\(.x|floor) \(.y|floor)"')
        WAYBAR_OUTPUT_NAME=$(hyprctl -j monitors | jq -r --argjson x "$cx" --argjson y "$cy" \
            'first(.[] | select($x >= .x and $y >= .y and $x < .x + (.width / .scale) and $y < .y + (.height / .scale)) | .name) // empty')
    fi
    n=$(slot "$2" | jq -r '.text')
    # (with a Lua configuration, replace this by your own way of switching workspaces)
    [[ -n $n ]] && exec hyprctl dispatch workspace "name:$n"
    exit 0
fi
# waybar itself: the listener signals every recorded bar
mkdir -p "$rt/waybar-ws.pids" && : > "$rt/waybar-ws.pids/$PPID"
# one shared listener for all buttons (flock); it signals waybar on changes
if [[ $1 == 1 ]] && ! pgrep -u "$UID" -x ws-listener >/dev/null; then
    setsid -f flock -n "$rt/waybar-ws.lock" "$LISTENER" </dev/null >/dev/null 2>&1
    sleep 0.3
fi
slot "$1"
