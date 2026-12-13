# kbd

A C++20 and ncurses keyboard widget with 60%, 65%, 75%, TKL, and 100% ANSI layouts. The warm palette and typing line take cues from Monkeytype and Typeflo.

## Build and run

On Arch, install `gcc`, `cmake`, `make`, and `ncurses` if needed.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/kbd
```

| Shortcut | Action |
| --- | --- |
| Shift+Esc | Open or close the menu. Use F2 in legacy terminals. |
| Ctrl+U | Clear the typing line |
| Ctrl+] | Cycle layouts |
| Ctrl+G | Cycle themes |
| Ctrl+Q | Quit |

In the menu, use the arrow keys to select and change a setting, Tab to switch between settings and credits, and S to save. The typing line keeps recent input in memory for the current session. Backspace edits it, and typing in the menu stays out of it.

## Keyboard input

In Kitty and other terminals that support the [Kitty keyboard protocol](https://sw.kovidgoyal.net/kitty/keyboard-protocol/), the footer says `press / release`. Keycaps stay lit until release. Holding Shift updates the letters and punctuation on the keycaps. On compact layouts, the configured Fn key previews the function layer, and hardware F1–F12 events light the corresponding number-row positions. Firmware-managed Fn keys often only send the resulting function key.

The display receives input through its terminal. Window or compositor shortcuts may intercept a key first. When the terminal loses focus, kbd clears the held keys and ignores commands until focus returns. Terminals without release reporting use short flashes. Use `--legacy` to force that mode.

## Configuration

```sh
./build/kbd --init-config
```

This copies the [default config](config/config.conf) and a sample light theme to `~/.config/kbd/` (or `$XDG_CONFIG_HOME/kbd/`). It preserves existing files. Defaults are 60%, Ember, and Right Super as Fn. Command-line layout and theme flags override the file for one run.

The menu exposes layout, theme, input mode, spacing, shifted legends, rounded corners, typing and status visibility, release timing, particles, and animation FPS. Theme files in `themes/` use xterm palette indices. The built-in themes are Ember, Moon, Orchid, Amber, and Mono.

Set `background = terminal` in a theme file to inherit the terminal's background. Pressed keycaps move down one terminal row wherever there is room for travel. The cap and its legend keep their size.

Input and resizing redraw on demand. Optional particles use an animation timer capped at 60 FPS by default. The timer stops when the effect ends, and the program waits for input when idle.
