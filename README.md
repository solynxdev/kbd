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
| Ctrl+U | Clear what you’ve typed |
| Ctrl+] | Change layout |
| Ctrl+G | Change theme |
| Ctrl+Q | Quit |

Use the arrow keys in settings and press **S** to save. Use **Tab** to see credits or **Esc** to go back. The menu lets you change the key spacing, turn off effects, and hide the typing line. You can also put custom themes in `~/.config/kbd/themes/`. Set `background = terminal` in a theme to use your terminal’s background.

## Terminals

Kitty, Ghostty, foot, and Alacritty can report when you release a key through the [Kitty keyboard protocol](https://sw.kovidgoyal.net/kitty/keyboard-protocol/). kbd turns this on when the terminal supports it. With older terminals, keys flash briefly and **F2** opens the menu. You can use `--legacy` to force that mode.

Terminal or desktop shortcuts can intercept keystrokes. Some keyboards handle Fn internally and send only the resulting function key. kbd reads keys from its own terminal and keeps the typing line in memory for the current session.

Inspired by [Monkeytype](https://monkeytype.com/) and the quiet terminal layout of [pfetch](https://github.com/dylanaraps/pfetch).
