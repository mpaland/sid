# The sid website

The website of sid is a static site built with [Astro Starlight](https://starlight.astro.build): a landing page
with an animated hero, code examples and the sound of every example, and the docs, generated from the readme.
`.github/workflows/pages.yml` builds it and deploys it to the GitHub Pages of this repository
(https://mpaland.github.io/sid/) on every push to `main` that changes what it shows, and by hand (Actions, Pages,
Run workflow). Setup, once: Settings, Pages, Source **GitHub Actions**.

```
cd site
npm install
npm run dev        # http://localhost:4321/sid/
npm run build      # the static site in dist/
```

Node.js 22 or newer is needed, and CMake with a C++ compiler: the examples write the WAV files the site plays.

## Nothing is written twice

`scripts/sync-assets.mjs` runs before `dev` and `build` and generates from the repository (all of it git-ignored):

| From | To |
|---|---|
| the examples, built in `../build-site` by CMake and run by CTest | `public/audio/*.wav`, the sound of every example |
| `examples/NN_*.cpp` and their WAVs | `src/generated/examples.json`: title and description (the `\brief` of the file), code, length and waveform |
| `examples/data/invention13.h` | `src/generated/song.json`: the notes of example 12 for the hero scene |
| `readme.md` | `src/content/docs/**`: one page per `##` section, after the allow-list `scripts/docs-map.mjs` |
| `site/chapters/*.md` | `src/content/docs/**`: one page per chapter, after the list `chapters` of `scripts/docs-map.mjs` |
| the examples | `src/content/docs/examples/`: one page each with the player, how to run it and the code |
| `CHANGELOG.md` | `src/content/docs/changelog.md` |

- `npm run dev` renders the WAVs only when some are missing, `npm run build` builds and runs the examples in any
  case. `SID_WAV_DIR=<folder>` takes them from a folder instead, e.g. the artifact `sid-examples-wav` of a CI run.
- A new `##` section of the readme must be added to `scripts/docs-map.mjs` (or to its drop list): the sync stops
  with a message while one is missing. A new example gets its page without a change here.
- A chapter is a text that is too long for the readme, which only points to it: a markdown file in `chapters/` with
  an entry in `scripts/docs-map.mjs`. A line `<!-- player: NN_name -->` in it becomes the player of that example.
- Links of the readme and of the chapters are rewritten: to the page of the site where the target has one (a
  section, an example, a chapter, the changelog), otherwise to the file on GitHub.
- Only files tracked by git are published.

To change the text of a docs page, edit the readme, the chapter or the comment at the top of the example it comes
from.

## The landing page

`src/pages/index.astro` with `src/styles/landing.css` and `src/scripts/landing.ts`. Its numbers are counted in the
repository (voices, extensions, examples, test cases) and its code is cut out of the examples at build time.

| File | Content |
|---|---|
| `src/scripts/hero.ts` | the hero scene: an exploded view of sequencer, synthesizer, filter and output playing the notes of example 12, in time with its WAV; while that plays, an `AnalyserNode` measures the output and the spectrum |
| `src/lib/player.mjs` | the markup of the WAV player, used by the landing page and the example pages |
| `src/scripts/player.ts` | the players: one sound at a time, seek on the waveform, nothing downloaded before play |

`?t=<seconds>` in the address shows the hero scene frozen at that time of the song. With the system setting
"reduced motion" the scene is a still picture until the song plays.

## Theme

Black only (`src/components/overrides/` removes the theme switch), one accent color: amber. The colors of the docs
are in `src/styles/theme.css`. The brand font Michroma (SIL Open Font License, `public/fonts/Michroma-OFL.txt`) is
the one of vic and turnkeyboard.
