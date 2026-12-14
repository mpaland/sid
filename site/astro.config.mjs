// @ts-check
// \author (c) Marco Paland (info@paland.design)
//             2026, PALANDesign, LLC
//
// \license The MIT License (MIT)
//          This file is part of the sid library, see LICENSE.

import { defineConfig } from 'astro/config';
import starlight from '@astrojs/starlight';
import { base, branch, origin, repoUrl } from './scripts/docs-map.mjs';

// The docs pages are generated from the readme, the changelog and the examples by scripts/sync-assets.mjs.
/** @param {string} label @param {string} directory @param {boolean} [collapsed] */
const group = (label, directory, collapsed = false) => ({ label, collapsed, items: [{ autogenerate: { directory } }] });

// https://astro.build/config
export default defineConfig({
  site: origin,
  base,
  trailingSlash: 'always',
  integrations: [
    starlight({
      title: 'sid',
      description:
        'Sound for embedded systems in the style of home computers of the 80s: beeps, melodies, synthesizer and a sequencer - header-only C++11, no float, no heap',
      logo: { src: './src/assets/logo.svg', replacesTitle: false },
      favicon: '/favicon.svg',
      social: [{ icon: 'github', label: 'GitHub', href: repoUrl }],
      editLink: { baseUrl: `${repoUrl}/edit/${branch}/` },
      customCss: ['./src/styles/fonts.css', './src/styles/theme.css', './src/styles/player.css'],
      components: {
        ThemeProvider: './src/components/overrides/ThemeProvider.astro',
        ThemeSelect: './src/components/overrides/ThemeSelect.astro',
        MarkdownContent: './src/components/overrides/MarkdownContent.astro',
      },
      expressiveCode: { themes: ['github-dark-default'] },
      sidebar: [
        group('Getting started', 'getting-started'),
        group('The library', 'library'),
        group('Extensions', 'extensions'),
        group('Reference', 'reference'),
        group('Examples', 'examples', true),
        { slug: 'changelog' },
      ],
    }),
  ],
});
