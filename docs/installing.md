# Installing on a Kobo

> The app runs on top of the stock Kobo interface. It needs a way to launch a program: NickelMenu, or a launcher of your own.

1. Build the package (`make package`) or download a release. You get a `mathbook/` folder.
2. Connect the Kobo over USB and copy the folder to `.adds/mathbook/` on the Kobo drive (`.adds` is a hidden folder at the root).
3. Add a launcher entry.

   **With NickelMenu**, add this line to `.adds/nm/config` (or to any file in `.adds/nm/`):

   ```
   menu_item :main :Math Workbook :cmd_spawn :quiet :exec /mnt/onboard/.adds/mathbook/mathbook.sh
   ```

   **With your own launcher**, run `/mnt/onboard/.adds/mathbook/mathbook.sh`.
4. Eject the Kobo and open the app from the menu.

## Using it

- **Write** on the dotted paper with the stylus. Tap the pen again to change its width.
- **Erase** with the eraser tool, the eraser end of the stylus, or by holding the stylus button.
- The **arrow at the top right** folds the question away. Tap it again to bring the question back.
- **Page-turn buttons**: forward runs the main action (Continue, Next step, Solution), and back goes to the previous scratch page.
- The **power button** (or closing the cover) saves everything and quits.

## Files

Everything the app saves lives in `.adds/mathbook/data/`: progress, scratch work and a log. Delete this folder to start from scratch. Keep it when you update the app.

## Troubleshooting

- **Nothing happens when launching:** read `.adds/mathbook/data/launch.log` and `mathbook.log`.
- **The app freezes:** it quits by itself after 30 seconds. If it doesn't, hold the power button to restart the Kobo.
- **Something of the Kobo interface draws over the app:** launch it with `MATHBOOK_PAUSE_NICKEL=1`. This pauses Nickel while the app runs, and Nickel is always resumed afterwards.
