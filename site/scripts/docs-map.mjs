// \author (c) Marco Paland (info@paland.design)
//             2026, PALANDesign, LLC
//
// \license The MIT License (MIT)
//          This file is part of the sid library, see LICENSE.

// The allow-list of the docs pages: which section of the readme becomes which page of the site.
// scripts/sync-assets.mjs generates src/content/docs/ from it. A new '## ' section of the readme must be added here
// (or to 'drop'): the sync stops with a message while one is missing.

export const repoUrl = 'https://github.com/mpaland/sid';
export const branch = 'main';        // the published branch: edit links and links to source files point to it
export const origin = 'https://mpaland.github.io';
export const base = '/sid';          // the path of the site on its host, no last slash

// The root readme is split at its '## ' headings: one page per section, the headings below move up one level.
export const readme = {
  src: 'readme.md',
  // text before the first section (the tagline and the story) opens this page
  intro: 'getting-started/introduction',
  sections: [
    { heading: 'Highlights', slug: 'getting-started/introduction', title: 'Introduction', order: 1 },
    { heading: 'What is SID _not_?', slug: 'getting-started/what-sid-is-not', title: 'What SID is not', order: 2 },
    { heading: 'Quick start', slug: 'getting-started/quick-start', order: 3 },
    { heading: 'Listen', slug: 'getting-started/listen', order: 4 },
    { heading: 'Use it in your project', slug: 'getting-started/installation', order: 5 },

    { heading: 'Sources and the output', slug: 'library/sources', order: 1 },
    // order 2: the chapter 'Chains of modules', see 'chapters'
    { heading: 'Tones, melodies and recorded clips', slug: 'library/tones', title: 'Tones, melodies, clips', order: 3 },
    { heading: 'The synthesizer', slug: 'library/synthesizer', order: 4 },
    { heading: 'The sequencer', slug: 'library/sequencer', order: 5 },

    { heading: 'MOD player (extension)', slug: 'extensions/mod', title: 'MOD player', order: 1 },
    { heading: 'MIDI player (extension)', slug: 'extensions/midi', title: 'MIDI player', order: 2 },
    { heading: 'MP3 decoder (extension)', slug: 'extensions/mp3', title: 'MP3 decoder', order: 3 },
    // order 4: the chapter 'Inside the MP3 decoder', see 'chapters'
    { heading: 'Mixer (extension)', slug: 'extensions/mixer', title: 'Mixer', order: 5 },
    { heading: 'Level meter (extension)', slug: 'extensions/meter', title: 'Level meter', order: 6 },
    { heading: 'Spectrum (extension)', slug: 'extensions/spectrum', title: 'Spectrum', order: 7 },
    { heading: 'Equalizer (extension)', slug: 'extensions/equalizer', title: 'Equalizer', order: 8 },
    { heading: 'Effects (extension)', slug: 'extensions/fx', title: 'Effects', order: 9 },
    { heading: 'Ring tones: RTTTL (extension)', slug: 'extensions/rtttl', title: 'Ring tones: RTTTL', order: 10 },
    { heading: 'Sound effects (extension)', slug: 'extensions/sfx', title: 'Sound effects', order: 11 },

    { heading: 'Porting: the device', slug: 'reference/porting', title: 'Porting', order: 1 },
    { heading: 'Options', slug: 'reference/options', order: 2 },
    { heading: 'Footprint', slug: 'reference/footprint', order: 3 },
    { heading: 'Tests', slug: 'reference/tests', order: 4 },
    { heading: 'Tools', slug: 'reference/tools', order: 5 },
    { heading: 'Releases', slug: 'reference/releases', order: 6 },
    { heading: 'Credits', slug: 'reference/credits', order: 7 },

    // the table of the examples opens the examples, one generated page per example follows
    { heading: 'Examples', slug: 'examples', index: true, title: 'Examples', label: 'Overview', order: 0 },
  ],
  // sections that make no sense on the site (the footer replaces them)
  drop: ['License'],
};

// The chapters: pages with a text of their own, for what is too long for the readme, which only points to them.
// A chapter is a markdown file of the repository: its first line ('# title') is left out, the title of the page is
// the one given here. Its links are relative to the file and are rewritten as those of the readme. A line
// '<!-- player: NN_name -->' becomes the player of that example.
export const chapters = [
  { src: 'site/chapters/chains.md', slug: 'library/chains', title: 'Chains of modules', order: 2 },
  { src: 'site/chapters/mp3-inside.md', slug: 'extensions/mp3-inside', title: 'Inside the MP3 decoder', order: 4 },
];

// The examples: one page each, made of examples/NN_name.cpp and the WAV it writes.
export const examples = {
  dir: 'examples',
  slug: 'examples',
};
