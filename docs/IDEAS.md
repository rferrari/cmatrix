# Further developments

Ideas for glitchfall, not decided and not scheduled. Each one is reviewed before it is built. Add new ones at the end,
numbered, with who proposed it and when.

1. **Pioneer: true-colour mode** (adam, 2026-11-30)
   pioneer-cli's original intro has two styles: ASCII and half-block "pixels" in true colour. Our port draws the theme's
   glyphs in glitchfall's 9 colours. A second mode could draw the scene in half blocks with its real colours, for
   terminals that support true colour.
   Open: does it fit the rain's look? Does the inline band have enough rows for it?

2. **Pioneer: the trek follows the machine** (adam, 2026-11-30)
   Today only the walking speed follows the CPU, like the aquarium. The scene could carry more of the machine: snow
   for memory pressure, the lake's ripples for network traffic, stars for idle cores.
   Open: which signals read at a glance without a legend?

3. **Recorded demos from the repo** (adam, 2026-11-30)
   The README GIFs were cropped by hand from screen recordings. A `make demo` target could run a scene at a fixed
   size for a few seconds and write the GIF itself, so demos stay current when a scene changes.
   Open: record through a headless terminal (for example `asciinema` + `agg`), or render rainctl frames directly?

4. **More scenes from other terminal art** (adam, 2026-11-30)
   The Pioneer port showed that another project's terminal scene can live in the rain. Other candidates with an open
   licence could follow, each credited and keeping its notice.
   Open: which ones, and does each one still read with the theme's glyphs?

5. **Rain that follows the real weather** (adam, 2026-11-30)
   Set a location, and the rain follows the weather there: heavy rain when it's raining outside, a light drizzle or none
   when it's dry, maybe snow-like glyphs in snow. A weather scene could show the forecast in the rain's glyphs too.
   Open: which weather source (a free API with no key, such as Open-Meteo), and how often it's asked? glitchfall makes no
   network calls today, so this should be opt-in, off by default, with the location typed by the user (never looked up
   from the IP). What does it do offline?
