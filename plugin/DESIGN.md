# Stroke Sound dialog

Use a standard Windows modal dialog in Filter > Drawing Sounds > Stroke Sound.
The single column uses the system dialog face, text, focus ring, Segoe UI 9 pt,
14 dialog units of outer padding and 6 units between adjacent buttons.
The dialog scales in font units with Windows. Center on the owner and keep
it smaller than 640 by 480 at 100%. No custom title bar or fixed pixel assets.

1. Sound source on top. A read-only filename without parent folders,
   followed by Browse. Long names scroll horizontally. Start with the original pencil included
   in the module. Browse opens a standard WAV picker. Pencil resets the source.
2. Volume percentage from 1 to 100 and Preview. Preview changes to Stop and
   returns after two seconds. Invalid files and playback errors show a
   dismissible message, leaving the previous session intact.
3. Explain pause and F9. Turn off on the left. Cancel and Enable on the
   right. Esc cancels. Turn off is disabled before the first activation.

Review at normal and enlarged system font sizes for clipped text, keyboard
reachability, active and inactive states, and long Unicode filenames.
No native Windows or Paint screenshots were available at design time.
