# FieldLite 0.12.0 — Meridian

Meridian replaces Linebreak's interface with a restrained graphite-and-steel theme.
The title, operation setup, arsenal, deployment, settings, pause, scoreboard,
downed state, match report, and local career share the same Noto Sans font
and palette. The type atlas supports Latin and Cyrillic; the shipped interface
strings are English. The existing game world is used for the live title
backdrop. It has not been replaced by new photorealistic art.

## In-game changes

- Main menu has direct access to Play, Arsenal, map selection, Settings,
  career statistics, Exit, and the timed Quick Demo. Career records only
  finished local matches and does not send telemetry.
- The arsenal groups the existing 37 game profiles by class. Drag to rotate,
  scroll to zoom, and right click to reset the live 3D view. Comparison
  shows values against the previously selected item; numbers are arcade
  gameplay values, not real-world specifications. Modifications and paint
  remain editable before deployment and are retained between screens during
  this app session. Deployment offers the main base and friendly objectives.
- HUD: separate bottom vitals and magazine, map at bottom left, compass and
  objectives at top center, plus combat feed and short damage/hit cues.
  TAB shows the live scoreboard and L opens the loadout while downed.
- Persistent settings cover UI scale, HUD scale/opacity and individual HUD
  panels, field of view, sensitivity, camera shake, and decorative motion.
  Decorative motion off disables the menu camera drift, transition fades,
  automatic arsenal rotation and combat feed animation. No motion-blur
  effect is implemented or used.

## Resources

Noto Sans Regular and Bold are distributed with their SIL Open Font License.
See the included attribution in `ui-fonts/NOTO-LICENSE.txt` or the font
archive if using the GitHub checkout. Models remain the licensed stylized
proxies documented in [LINEBREAK.md](LINEBREAK.md); this UI update does not
change the existing weapon or movement simulation. Arcade model paints are
visible in the arsenal; optics and other add-ons change gameplay but are not
all independently modeled in the preview.

## Verification

The Windows archive is a self-contained x64 cross-build; this is not a
claim of hands-on Windows testing. Rendering and navigation were exercised
in the native Linux build under software OpenGL. The build does not make
a 60 FPS guarantee on user hardware.
