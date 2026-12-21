<p align="center"><img src="maze/MAZE-TERMINAL.png" width="128" alt="Maze Terminal"></p>

# Maze Terminal

The default terminal of [Maze Linux](https://mazelinux.berkkucukk.com.tr): a fork of
[QTerminal](https://github.com/lxqt/qterminal) 2.4.0 with a Maze OLED window and a few
privacy and safety features. The shell inside is yours — zsh, bash, fish, unchanged.

![Maze Terminal](screenshots/side-tabs.png)

## What it adds

- **Paste guard** — every paste (clipboard, middle click, drag and drop) is checked first.
  Escape sequences that end a bracketed paste early, invisible or direction-changing
  characters ("Trojan Source") and control characters are stopped and shown; download-and-run,
  `sudo`, `rm -rf /` and writes to disks are held for a look. Clean pastes go straight through.
  What is pasted is exactly what was checked: the clipboard is not read a second time.
  ![Paste guard](screenshots/paste-guard.png)
- **Tor tabs** (`Ctrl+Shift+O`, `maze-terminal --tor`) — the shell runs through
  `entropy-shield-run`, where Tor is the only way out. Needs Entropy Shield 4.3+. A link
  Ctrl+clicked there would open in your usual browser, outside Tor, so you are asked first.
- **Private tabs** (`Ctrl+Shift+I`, `maze-terminal --incognito`) — no shell history is written,
  even when your `.zshrc` / `.bashrc` sets `HISTFILE`; fish runs in private mode, and `less`,
  `node`, Python 3.13+, `sqlite3`, `psql`, `mysql` and `redis-cli` keep no history either.
- **Root warning** — a tab running a root shell or `sudo` is marked `ROOT`.
- **Hide mode** (`Ctrl+Shift+H`, or the eye button) — blurs the current tab so the people around
  you cannot read it; typing still works. Each tab has its own: one tab stays hidden while you
  work in another. In split panes each pane has its own eye too. The drop-down terminal has it
  as well.
- **Maze OLED window, four layouts** (☰ → Window → Layout, or Preferences → Window → Tabs):
  - a vertical session list on the side (default);
  - tabs on top as segments, with the terminal in a card and status chips below;
  - a bottom bar: tabs, split and hide buttons and the status in one row under the terminal;
  - split panes: tabs on top, and every new tab opens as two panes side by side, each with a
    header (program, folder, hide, close).

  Every layout can split a tab side by side or top and bottom from the header buttons;
  `Alt`+arrows move between panes.

  The frame is glass: KWin blurs the desktop behind it, the terminal itself stays black.
  ![Tabs on top](screenshots/window.png)
- **Konsole's font** — the desktop's fixed-width font (Hack 10 on Plasma).
- **Block characters drawn like Konsole** — `█ ▀ ▄ ░ ▒ ▓` and quadrants fill their cells,
  so fetch logos have no stripes.

Settings live in `~/.config/maze-terminal/`, apart from QTerminal's.

## Building

```bash
sudo pacman -S --needed cmake qt6-tools qt6-svg layer-shell-qt libcanberra ttf-hack
./build-pkg.sh
```

`build-pkg.sh` builds the Arch package from the working tree into `dist-pkg/` (the tests run in
`check()`) and prints the `pacman -U` command; it installs nothing itself.

## Bundled code

- `3rdparty/qtermwidget/` — QTermWidget 2.4.0 (LGPL-2.0-or-later), built in as a static library
  and patched for block-element drawing (changes marked `Maze:`). Its data goes under
  `/usr/share/maze-terminal/qtermwidget/`, so it never clashes with the `qtermwidget` package.
- `cmake/lxqt/` — three CMake modules from lxqt-build-tools (BSD-3-Clause).

## License

GPL-2.0-or-later, like QTerminal (see `LICENSE`). Bundled code keeps its own license.
QTerminal and QTermWidget are by the LXQt team; see `AUTHORS` and `CHANGELOG`.
