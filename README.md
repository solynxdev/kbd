# kbd

A lightweight, cozy terminal keyboard display.

Open it in a terminal and start typing. The keys move as you press them, and what you type appears underneath. Pick a 60%, 65%, 75%, TKL, or full-size layout.

## Run it

You’ll need a C++20 compiler, CMake, and ncurses. On Arch, the packages are `gcc`, `cmake`, `make`, and `ncurses`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/kbd
```

kbd creates `~/.config/kbd/config.conf` and a sample theme the first time you open it. It uses your existing config if you already have one and respects `XDG_CONFIG_HOME`.

## Controls

| Key | Action |
| --- | --- |
| Shift+Esc | Open settings |
| Left / Right | Move the typing cursor |
| Home / End | Move to the start or end of the line |
| Backspace / Delete | Delete before or after the cursor |
| Ctrl+Left / Ctrl+Right | Move by word |
| Ctrl+U | Clear what you’ve typed |
| Ctrl+] | Change layout |
| Ctrl+G | Change theme |
| Ctrl+Q | Quit |

The settings menu edits the same options as `config.conf`. Use the arrow keys to change a setting and press **S** to save. Use **Tab** to see credits or **Esc** to go back. Choose **Background → terminal** to inherit your terminal’s background or **theme** to use the selected theme’s background.

**Typing cursor** offers a bar, block, underline, or no cursor. **Cursor color** follows the theme accent by default. Press **Enter** on that setting and enter `#RRGGBB` or `theme`. Use **Cursor blink** to turn blinking on or off. Cursor shapes and colors depend on the terminal’s support.

Choose **Rounded corners → outline** for btop-style Unicode borders. Short keycaps use the stepped block style when there isn’t room for a border.

Choose **Rounded corners → pixels** for smooth, filled keycaps with centered labels that move with each cap. Pixel mode needs the [Kitty graphics protocol](https://sw.kovidgoyal.net/kitty/graphics-protocol/), plus FreeType and Fontconfig at build time. Otherwise kbd uses stepped Unicode caps. Press **S** to save the choice as `rounded = pixels`.

**Pixel radius** sets the corner radius as a percentage of one terminal cell’s width. **Shadow depth** sets how far the cap and label descend. Pixel mode uses the exact percentage of a cell’s height. The text modes use one row for a nonzero depth. Set it to 0% for keys that highlight in place.

**Pixel motion** sets the press and release duration, from 0 ms for instant motion to 500 ms. **Animation fps** controls how often the cap position updates.

**Pixel font** defaults to **Auto**. It uses Kitty’s active font when Kitty reports it and that face is installed, and otherwise uses the system monospace font. Use the arrows to pick an installed monospace family and **S** to save it. You can also set `pixel_font` in `config.conf`. The `KBD_PIXEL_FONT` environment override still works when the setting is **Auto**.

**Pixel font size** is relative to a standard keycap and defaults to 75%. Labels scale as the terminal resizes, stay centered, and shrink to fit on narrow caps.

Custom themes are `.conf` files in `~/.config/kbd/themes/`. You can mix hex colors and xterm palette numbers in the same file:

```ini
background = #28231f
cap = 237
accent = #ffb86c
```

Hex colors use 24-bit color when the terminal advertises it through a direct-color terminfo entry. On 256-color entries, kbd picks the closest xterm palette color. A theme can also set `background = terminal` as its own default.

## Terminals

Kitty, Ghostty, foot, and Alacritty can report when you release a key through the [Kitty keyboard protocol](https://sw.kovidgoyal.net/kitty/keyboard-protocol/). kbd turns this on when the terminal supports it. With older terminals, keys flash briefly and **F2** opens the menu. You can use `--legacy` to force that mode.

Terminal or desktop shortcuts can intercept keystrokes. Some keyboards handle Fn internally and send only the resulting function key. kbd reads keys from its own terminal and keeps the typing line in memory for the current session.

Inspired by [Monkeytype](https://monkeytype.com/) and the quiet terminal layout of [pfetch](https://github.com/dylanaraps/pfetch).
