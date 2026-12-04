Fluxion for Linux (x86_64) 0.2.0, uber-beta
===========================================

this is the desktop version of the calculator app, and it is NOT officially
supported yet. it works on my machine (Arch, Hyprland, Wayland), nothing else
has been tried. it can be janky. the calculators (TI-84 Plus CE, TI-Nspire CX /
CX II) are what Fluxion is really for, that is where the releases go.

run it
------
    ./fluxion.sh

that's it. SDL3 is in lib/, nothing to install. it needs a desktop (X11 or
Wayland) and glibc 2.43 or newer (built on 2.44), so an older distro will
refuse to start it.

portable
--------
the file called `portable` next to the program makes it keep everything (history,
settings, zoom, stored variables) in fluxion-data/ right here and nowhere else.
move the folder, copy it, delete it, all fine. delete `portable` and it goes back
to saving in the folder you start it from (build-pc/store/), which you don't want.

keys
----
Enter           answer. Shift+Enter is the decimal form, Ctrl+Enter cycles the forms
Backspace       delete. Ctrl+Backspace clears the line
Left Right Up Down, Home, End, Ctrl+Left / Right (line ends), Shift+Left / Right (select)
Ctrl+C X V Z A  copy, cut, paste, undo, select all (copy and paste are plain text, so other programs and other Fluxions work, x^2 and 3×4 and sin^2(x) too)
Ctrl+Y          redo (Ctrl+Shift+Z too), what the last undo took back
Shift+Home/End  select to the start / end of the row the cursor is in
F1 to F5        the five folders: Algebra, Calculus, Functions, Templates, Tools
                (Tools has show steps: pick an answer with Up, F5, Enter)
Ctrl+K          the command palette: type a few letters, Enter does the match (a command, a menu entry)
Ctrl+Shift+K    the catalog, every function and command in one list
Alt+F E V H, F10  the menu bar along the top (File, Edit, View, Help), Left / Right move along it
F6              variables
F7              settings (answer form, degrees / radians, themes)
Tab             next box of a template (integral, limit, sum, fraction ...), out of it after the last one
Shift+Tab       the box before
Ctrl+Tab        symbols (= != < > <= >= ! inf degree theta)
Esc             back out of a menu or page
Ctrl + / - / 0  zoom in, out, back to 100% (remembered)
F11             fullscreen (the window's size is remembered too)
Ctrl+Q          quit
mouse           click the menu bar, the buttons, history entries, a line on a steps page

on a steps page: Up / Down moves along the lines, Right or Enter opens a line's
working, Left closes it. a line wider than the window slides with Left / Right.

what's missing (for now)
------------------------
no menu bar, no on-screen keypad, no command palette, no graphs. commands take
one strict form for now: riemann(f, a, b, n, side), not f, a <= x <= b. the
catalog doesn't explain how to use each function yet. only tested at a couple of
window sizes and zoom levels, on one machine.

licences
--------
Fluxion is MIT (LICENSE). the math engine started as PineappleCAS by Nathan
Farlow, MIT (LICENSE-PineappleCAS). the text is DejaVu Sans subsets
(LICENSE-DejaVu.txt). SDL3 in lib/ is zlib licensed (LICENSE-SDL3.txt).

https://github.com/Cloveian/fluxion
