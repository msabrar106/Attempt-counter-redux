# Attempt Counter Redux

Replace the vanilla attempt counter with:

- a custom PNG banner
- a custom BMFont for the live number
- or both layered together

Add a neon colour pulse, drop shadow and a fade-in that triggers every time the level starts or resets. Everything is tunable from the mod settings page.

## How to use

1. Install the mod, open any level.
2. Open the mod settings and point **Banner PNG** at your .png, or **BMFont .fnt** at your .fnt (the matching .png must sit beside it with the same base name).
3. Tweak scale, opacity and offsets until it sits where you want.
4. Toggle the neon pulse, drop shadow and fade-in to taste.

If both file pickers are empty or the files fail to load, the vanilla label stays visible.

## Making a BMFont

Use Hiero, BMFont (AngelCode), or any online BMFont generator. Export as plain-text .fnt plus the sheet .png. Keep them in the same folder and pick the .fnt in settings.