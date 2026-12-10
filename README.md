# hyprtools

Three small Hyprland helpers, in C. Each is one thread and about 2 MB; none of them polls
unless it has to.

- **hyprev**: Hyprland's event socket on stdout, one `EVENT>>DATA` line per event. For shell
  scripts: `hyprev | while read -r event; do ...; done`.
- **ws-listener**: per-monitor workspace lists for waybar `custom` modules. It writes
  `$XDG_RUNTIME_DIR/waybar-ws.json` when workspaces change and signals the bars
  (SIGRTMIN+11). Workspace buttons made this way work with Hyprland's Lua configuration, where
  waybar's own `hyprland/workspaces` clicks do not. See `examples/`.
- **bar-peek**: shows waybar over a true fullscreen window when the pointer pushes against the
  top edge, and hides it again when the pointer leaves or rests. The copy is a second waybar
  on the overlay layer, so Hyprland's layer animations fade it. It expects
  `~/.config/waybar/config` (the normal bar, its `margin-top` is read) and
  `~/.config/waybar/config-hypr` (what the copy includes).

## Build

Needs gcc, make, jansson.

    make check                               # unit tests under ASan + UBSan
    make install-flat DEST=~/.local/lib/hyprtools   # one directory in your home
    sudo make install PREFIX=/usr/local               # or system-wide (links in bin/)

The build is strict on purpose (`strict.mk`): every warning is an error, the static analyzer
runs, the binaries are hardened.

## Packaging

`packaging/PKGBUILD` builds the tagged release for Arch Linux (`makepkg -si` in that folder).

## Licence

Copyright (C) 2026 Côme Plantin-Carrenard

GPL-3.0-or-later (see `LICENSE`).

Personal tooling published as it is: patches welcome, no support promise.
