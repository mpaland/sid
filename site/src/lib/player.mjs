// \author (c) Marco Paland (info@paland.design)
//             2026, PALANDesign, LLC
//
// \license The MIT License (MIT)
//          This file is part of the sid library, see LICENSE.

// The markup of a WAV player, one line of HTML: the landing page renders it, and scripts/sync-assets.mjs writes it
// into the example pages (markdown keeps a block of HTML only while it has no empty line).
// src/scripts/player.ts brings it to life; without script the <audio> element shows its own controls.
//   example: { id, title, wav: { file, duration, channels, rate, bytes, peaks } }   (src/generated/examples.json)

const esc = (text) =>
  String(text).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');

/** m:ss of a time in seconds */
export const clock = (seconds) => {
  const s = Math.max(0, Math.round(seconds));
  return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
};

/** the facts of a WAV file: 22.05 kHz · mono · 1.9 MB */
export const facts = (wav) => {
  const khz = (wav.rate / 1000).toFixed(2).replace(/0$/, '').replace(/\.0$/, '');
  const size = wav.bytes >= 1048576 ? `${(wav.bytes / 1048576).toFixed(1)} MB` : `${Math.round(wav.bytes / 1024)} KB`;
  return `${khz} kHz · ${wav.channels === 2 ? 'stereo' : 'mono'} · ${size}`;
};

// the waveform as bars around the middle line: one path, 2 units wide and 1 apart
const BAR = 3;
const HEIGHT = 40;
const wavePath = (peaks) => {
  let d = '';
  peaks.forEach((p, i) => {
    const h = Math.max(1, Math.round(p * HEIGHT * 10) / 10);
    d += `M${i * BAR} ${((HEIGHT - h) / 2).toFixed(1)}h2v${h}h-2z`;
  });
  return d;
};

/**
 * The player of an example
 * @param {{ id: string, title: string, wav: { file: string, duration: number, channels: number, rate: number, bytes: number, peaks: number[] } }} example
 * @param {string} base The base path of the site, with its last slash
 * @param {{ label?: string, compact?: boolean }} [options] label: the text shown (default: the file name)
 * @returns {string} one line of HTML
 */
export function playerHtml(example, base, options = {}) {
  const { wav } = example;
  const src = `${base}audio/${wav.file}`;
  const label = options.label ?? wav.file;
  const path = wavePath(wav.peaks);
  const box = `0 0 ${wav.peaks.length * BAR - 1} ${HEIGHT}`;
  const svg = (cls) => `<svg class="${cls}" viewBox="${box}" preserveAspectRatio="none" aria-hidden="true"><path d="${path}"/></svg>`;
  return [
    // not-content: Starlight leaves the inside of the player alone (no margins between its parts)
    `<figure class="sid-player not-content${options.compact ? ' compact' : ''}" data-src="${esc(src)}" data-duration="${wav.duration.toFixed(2)}">`,
    `<button class="sp-btn" type="button" aria-label="Play ${esc(example.title)}">`,
    '<svg class="sp-play" viewBox="0 0 24 24" aria-hidden="true"><path d="M8 5.5v13l11-6.5z"/></svg>',
    '<svg class="sp-pause" viewBox="0 0 24 24" aria-hidden="true"><path d="M7 5h3.5v14H7zM13.5 5H17v14h-3.5z"/></svg>',
    '</button>',
    '<div class="sp-body">',
    `<div class="sp-head"><span class="sp-name">${esc(label)}</span><span class="sp-facts">${esc(facts(wav))}</span>`,
    `<span class="sp-time"><span class="sp-cur">0:00</span> / ${clock(wav.duration)}</span></div>`,
    `<div class="sp-wave" role="slider" tabindex="0" aria-label="Position in ${esc(wav.file)}" aria-valuemin="0" aria-valuemax="${Math.round(wav.duration)}" aria-valuenow="0" aria-valuetext="0:00">`,
    svg('sp-base'),
    svg('sp-fill'),
    '<span class="sp-head-line"></span>',
    '</div>',
    '</div>',
    `<audio preload="none" controls src="${esc(src)}"></audio>`,
    '</figure>',
  ].join('');
}
