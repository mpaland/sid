// \author (c) Marco Paland (info@paland.design)
//             2026, PALANDesign, LLC
//
// \license The MIT License (MIT)
//          This file is part of the sid library, see LICENSE.

// Generates what the site shows from the repository, so nothing is written twice. All of it is git-ignored.
//   the examples, built and run       ->  public/audio/*.wav          the sound the examples write
//   examples/NN_*.cpp + their WAVs    ->  src/generated/examples.json title, description, code, waveform
//   examples/data/invention13.h       ->  src/generated/song.json     the song of example 12 for the hero scene
//   readme.md (allow-list docs-map)   ->  src/content/docs/**         one page per '## ' section
//   site/chapters/*.md (docs-map)     ->  src/content/docs/**         one page per chapter
//   the examples                      ->  src/content/docs/examples/  one page each: player, how to run, code
//   CHANGELOG.md                      ->  src/content/docs/changelog.md
//
// The WAVs are rendered here by the examples themselves: CMake builds them in ../build-site, CTest runs them.
//   node scripts/sync-assets.mjs           renders the WAVs only if some are missing (npm run dev)
//   node scripts/sync-assets.mjs --fresh   builds and runs the examples in any case (npm run build)
//   SID_WAV_DIR=<folder>                   takes the WAVs from that folder instead (the CI artifact sid-examples-wav)
// Only files tracked by git are published.

import { execFileSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, posix, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import GithubSlugger from 'github-slugger';
import { base, branch, chapters, examples as exampleMap, origin, readme, repoUrl } from './docs-map.mjs';
import { playerHtml } from '../src/lib/player.mjs';

const site = join(dirname(fileURLToPath(import.meta.url)), '..');
const repo = join(site, '..');
const docsOut = join(site, 'src', 'content', 'docs');
const genOut = join(site, 'src', 'generated');
const audioOut = join(site, 'public', 'audio');
const fresh = process.argv.includes('--fresh');

const warnings = [];
const warn = (text) => warnings.push(text);
const fail = (text) => {
  console.error(`sync-assets: ${text}`);
  process.exit(1);
};

let tracked;
try {
  const list = execFileSync('git', ['ls-files', '-z'], { cwd: repo, encoding: 'utf8', maxBuffer: 1 << 26 });
  tracked = new Set(list.split('\0').filter(Boolean));
} catch {
  fail('git is needed: only files tracked by git are published');
}
const isTrackedDir = (dir) => [...tracked].some((f) => f.startsWith(`${dir}/`));
const read = (src) => {
  if (!tracked.has(src)) fail(`${src} is not tracked by git`);
  return readFileSync(join(repo, src), 'utf8').replace(/\r\n/g, '\n');
};


// ---------------------------------------------------------------------------------------------- the examples

// examples/NN_name.cpp: the header comment ends at its second line of slashes
function parseExample(src) {
  const id = posix.basename(src, '.cpp');
  const number = Number(id.slice(0, 2));
  const lines = read(src).split('\n');
  const rules = lines.reduce((a, l, i) => (/^\/{20,}$/.test(l) ? [...a, i] : a), []);
  if (rules.length < 2) fail(`${src}: no header comment between two lines of slashes`);
  const header = lines.slice(rules[0] + 1, rules[1]);
  const at = header.findIndex((l) => l.startsWith('// \\brief '));
  if (at < 0) fail(`${src}: no '\\brief' in the header`);
  const brief = /^\/\/ \\brief sid example \d+: (.*)$/.exec(header[at]);
  if (!brief) fail(`${src}: the brief is not 'sid example NN: <title>'`);

  // the description: lines at the indent of the text are paragraphs, deeper ones are commands
  const blocks = [];
  for (const line of header.slice(at + 1)) {
    const m = /^\/\/( *)(.*)$/.exec(line);
    if (!m || m[2] === '') break;
    const kind = m[1].length > 8 ? 'code' : 'text';
    const last = blocks[blocks.length - 1];
    if (last && last.kind === kind) last.lines.push(kind === 'code' ? m[1].slice(10) + m[2] : m[2]);
    else blocks.push({ kind, lines: [kind === 'code' ? m[1].slice(10) + m[2] : m[2]] });
  }

  const source = lines.slice(rules[1] + 1).join('\n').replace(/^\n+/, '').replace(/\n+$/, '\n');
  const run = /example::run\(argc, argv, "([^"]+)"/.exec(source);
  const file = /wav_file\s+\w+\("([^"]+\.wav)"/.exec(source);
  const wavFile = run ? `${run[1]}.wav` : file ? file[1] : fail(`${src}: which WAV file does it write?`);
  const data = [...source.matchAll(/#include "(data\/[^"]+)"/g)].map((m) => `examples/${m[1]}`);
  const text = blocks.filter((b) => b.kind === 'text').map((b) => b.lines.join(' '));
  return {
    id,
    number,
    slug: `${exampleMap.slug}/${id.replace(/_/g, '-')}`,
    src,
    title: brief[1],
    blocks,
    summary: summarize(text[0] ?? brief[1]),
    live: source.includes('example::run('),
    data,
    source,
    wavFile,
  };
}

// the first sentence or two, for a card
function summarize(text) {
  let s = '';
  for (const part of text.split(/(?<=[.:])\s+(?=[A-Z])/)) {
    if (s && (s + part).length > 150) break;
    s += (s ? ' ' : '') + part;
  }
  return s.replace(/:$/, '.');
}

const exampleSrcs = [...tracked].filter((f) => /^examples\/\d\d_[a-z0-9_]+\.cpp$/.test(f)).sort();
const examples = exampleSrcs.map(parseExample);


// ---------------------------------------------------------------------------------------------- the WAVs

const buildDir = join(repo, 'build-site');
const wavDir = process.env.SID_WAV_DIR ? resolve(process.env.SID_WAV_DIR) : join(buildDir, 'examples', 'wav');
const missing = () => examples.filter((e) => !existsSync(join(wavDir, e.wavFile)));

function sh(cmd, args) {
  console.log(`sync-assets: ${cmd} ${args.join(' ')}`);
  try {
    execFileSync(cmd, args, { cwd: repo, stdio: 'inherit' });
  } catch (e) {
    if (e.code === 'ENOENT') {
      fail(`${cmd} not found: CMake and a C++ compiler render the WAVs of the examples - or set SID_WAV_DIR to a ` +
        'folder with them (the artifact sid-examples-wav of a CI run)');
    }
    fail(`${cmd} failed`);
  }
}

if (process.env.SID_WAV_DIR) {
  if (missing().length) fail(`SID_WAV_DIR: ${missing().map((e) => e.wavFile).join(', ')} missing in ${wavDir}`);
} else if (fresh || missing().length) {
  if (!existsSync(join(buildDir, 'CMakeCache.txt'))) {
    sh('cmake', ['-S', '.', '-B', 'build-site', '-DSID_BUILD_TESTS=OFF', '-DSID_BUILD_EXAMPLES=ON', '-DCMAKE_BUILD_TYPE=Release']);
  }
  sh('cmake', ['--build', 'build-site', '--config', 'Release', '--parallel']);
  sh('ctest', ['--test-dir', 'build-site', '-C', 'Release', '-R', '^example_', '--output-on-failure']);
  if (missing().length) fail(`the examples did not write ${missing().map((e) => e.wavFile).join(', ')}`);
}

// format, length and a waveform of peaks of a PCM WAV file
const PEAKS = 180;
function readWav(path) {
  const b = readFileSync(path);
  if (b.toString('ascii', 0, 4) !== 'RIFF' || b.toString('ascii', 8, 12) !== 'WAVE') fail(`${path} is not a WAV file`);
  let fmt = null;
  let data = null;
  for (let p = 12; p + 8 <= b.length;) {
    const id = b.toString('ascii', p, p + 4);
    const size = b.readUInt32LE(p + 4);
    if (id === 'fmt ') fmt = { format: b.readUInt16LE(p + 8), channels: b.readUInt16LE(p + 10), rate: b.readUInt32LE(p + 12), bits: b.readUInt16LE(p + 22) };
    if (id === 'data') data = { at: p + 8, size: Math.min(size, b.length - p - 8) };
    p += 8 + size + (size & 1);
  }
  if (!fmt || !data || fmt.format !== 1 || (fmt.bits !== 8 && fmt.bits !== 16)) fail(`${path}: not 8 or 16 bit PCM`);
  const width = fmt.bits / 8;
  const frames = Math.floor(data.size / (width * fmt.channels));
  const sample = fmt.bits === 16 ? (i) => b.readInt16LE(data.at + i * 2) : (i) => (b[data.at + i] - 128) * 256;
  const peaks = new Array(PEAKS).fill(0);
  for (let f = 0; f < frames; f++) {
    const bin = Math.min(PEAKS - 1, Math.floor((f * PEAKS) / frames));
    for (let c = 0; c < fmt.channels; c++) {
      const v = Math.abs(sample(f * fmt.channels + c));
      if (v > peaks[bin]) peaks[bin] = v;
    }
  }
  const top = Math.max(1, ...peaks);
  return {
    channels: fmt.channels,
    rate: fmt.rate,
    bits: fmt.bits,
    duration: frames / fmt.rate,
    bytes: b.length,
    peaks: peaks.map((v) => Math.round((v / top) * 100) / 100),
  };
}

rmSync(audioOut, { recursive: true, force: true });
mkdirSync(audioOut, { recursive: true });
for (const e of examples) {
  copyFileSync(join(wavDir, e.wavFile), join(audioOut, e.wavFile));
  e.wav = { file: e.wavFile, ...readWav(join(wavDir, e.wavFile)) };
}


// ---------------------------------------------------------------------------------------------- the song

// examples/data/invention13.h: the patterns, the order and the patches of example 12, as notes per voice
function parseSong(src) {
  const text = read(src);
  const num = (t) => (t.trim() === 'sid::no_pattern' ? 255 : parseInt(t.trim().replace(/U$/, ''), 10));
  const head = /const sid::song song = \{ patches, patterns, order, (\d+)U, (\d+)U, (\d+)U, (\d+)U \};/.exec(text);
  if (!head) fail(`${src}: no 'const sid::song song = { ... }'`);
  const [rows, voices, steps, stepMs] = head.slice(1).map(Number);

  const patterns = [];
  for (const m of text.matchAll(/const sid::step pattern_(\d+)\[\d+\] = \{(.*)\};/g)) {
    patterns[Number(m[1])] = [...m[2].matchAll(/\{\s*(\d+)U,\s*(\d+)U\s*\}/g)].map((s) => [Number(s[1]), Number(s[2])]);
  }
  const orderText = /const sid::slot order\[\] = \{([\s\S]*?)\n\};/.exec(text);
  if (!orderText) fail(`${src}: no order`);
  const slots = [...orderText[1].matchAll(/\{\s*(\d+U|sid::no_pattern),\s*(-?\d+)\s*\}/g)].map((m) => [num(m[1]), Number(m[2])]);
  if (slots.length !== rows * voices) fail(`${src}: ${slots.length} slots, ${rows * voices} expected`);

  // the patches: wave and the numbers in the order of the column comment
  const patchText = /const sid::patch patches\[\] = \{([\s\S]*?)\n\};/.exec(text);
  if (!patchText) fail(`${src}: no patches`);
  const patches = [...patchText[1].matchAll(/\{ sid::osc_(\w+),(.*)\}[,\s]*\/\/ (\w+)/g)].map((m) => {
    const f = m[2].replace(/\{[^}]*\}/, 'ARP').split(',').map((t) => t.trim());
    const n = (i) => num(f[i]);
    return {
      name: m[3], wave: m[1], level: n(0), attack: n(1), decay: n(2), sustain: n(3), release: n(4), pulse: n(5),
      pwm: n(6), sweep: parseInt(f[10], 10), filter: f[16].replace('sid::filter_', ''), resonance: n(17),
      cutoff: n(18), cutoffEnd: n(19), cutoffMs: n(20),
    };
  });

  const names = (/\/\/ the song, one row per bar: (.*)/.exec(text)?.[1] ?? '').split(',').map((s) => s.trim());
  const notes = [];
  for (let v = 0; v < voices; v++) {
    const list = [];
    let open = null;
    const end = (at) => {
      if (open) open.l = at - open.s;
      open = null;
    };
    for (let r = 0; r < rows; r++) {
      const [pattern, transpose] = slots[r * voices + v];
      for (let s = 0; s < steps; s++) {
        const at = r * steps + s;
        if (pattern === 255) {
          end(at);
          continue;
        }
        const [key, patch] = patterns[pattern][s];
        if (key === 1) end(at);
        if (key >= 2) {
          end(at);
          open = { s: at, l: 0, k: key + transpose, p: patch };
          list.push(open);
        }
      }
    }
    end(rows * steps);
    notes.push(list);
  }
  return { src, rows, voices, steps, stepMs, names, patches, notes };
}


// ---------------------------------------------------------------------------------------------- docs: helpers

const isFence = (line) => /^ {0,3}(```|~~~)/.test(line);

// heading text as it is rendered: without code ticks, emphasis and link targets
const plain = (text) =>
  text
    .replace(/!?\[([^\]]*)\]\([^)]*\)/g, '$1')
    .replace(/`/g, '')
    .replace(/\*\*/g, '')
    .replace(/(^|\s)_([^_]+)_(?=\s|$|[?.,])/g, '$1$2')
    .trim();

function anchorsOf(lines) {
  const slugger = new GithubSlugger();
  const set = new Set();
  let fence = false;
  for (const line of lines) {
    if (isFence(line)) fence = !fence;
    else if (!fence && /^#{1,6} /.test(line)) set.add(slugger.slug(plain(line.replace(/^#+ /, ''))));
  }
  return set;
}

// the first paragraph as the page description
function describe(lines) {
  let fence = false;
  const text = [];
  for (const line of lines) {
    if (isFence(line)) fence = !fence;
    if (fence || isFence(line)) continue;
    if (line.trim() === '') {
      if (text.length) break;
      continue;
    }
    if (/^(#|\||!\[|<|\s*[-*] |```)/.test(line)) {
      if (text.length) break;
      continue;
    }
    text.push(line.trim());
  }
  let s = plain(text.join(' ')).replace(/\s+/g, ' ');
  if (s.length > 160) s = `${s.slice(0, 157).replace(/\s+\S*$/, '')}...`;
  return s;
}


// ---------------------------------------------------------------------------------------------- docs: pages

// a page: { src, slug, index, title, label, order, lines, anchors, editUrl }
const pages = [];
const readmeAnchors = new Map();    // anchor in the readme -> { page, anchor on that page ('' = its top) }
const exampleBySrc = new Map(examples.map((e) => [e.src, e]));

// the readme: one page per '## ' section, the headings below move up one level
{
  const lines = read(readme.src).split('\n');
  const sections = [];
  const preamble = [];
  const github = new GithubSlugger();
  let current = null;
  let fence = false;
  for (const line of lines) {
    if (isFence(line)) fence = !fence;
    const heading = !fence && /^#{1,6} /.test(line);
    const anchor = heading ? github.slug(plain(line.replace(/^#+ /, ''))) : '';
    if (heading && line.startsWith('## ')) {
      current = { heading: line.slice(3).trim(), anchor, lines: [], sub: [] };
      sections.push(current);
    } else if (current) {
      if (heading) current.sub.push({ anchor, text: plain(line.replace(/^#+ /, '')) });
      current.lines.push(heading ? line.slice(1) : line);
    } else if (line.startsWith('### ')) {
      preamble.push(`**${line.slice(4).trim()}**`);      // the tagline
    } else if (!line.startsWith('# ') && !line.startsWith('[![') && !line.includes(`](${origin}${base}/)`)) {
      preamble.push(line);              // the title, the badges and the link to the site are the site's own
    }
  }
  for (const s of sections) {
    if (readme.drop.includes(s.heading)) continue;
    const map = readme.sections.find((m) => m.heading === s.heading);
    if (!map) fail(`readme.md: section '${s.heading}' is neither mapped nor dropped in scripts/docs-map.mjs`);
    const intro = map.slug === readme.intro;
    const page = {
      src: readme.src,
      slug: map.slug,
      index: Boolean(map.index),
      title: map.title ?? plain(s.heading),
      label: map.label,
      order: map.order,
      lines: intro ? [...preamble, `## ${s.heading}`, ...s.lines] : s.lines,
      editUrl: `${repoUrl}/edit/${branch}/${readme.src}`,
    };
    page.anchors = anchorsOf(page.lines);
    pages.push(page);
    const local = new GithubSlugger();
    if (intro) readmeAnchors.set(s.anchor, { page, anchor: local.slug(plain(s.heading)) });
    else readmeAnchors.set(s.anchor, { page, anchor: '' });
    for (const h of s.sub) readmeAnchors.set(h.anchor, { page, anchor: local.slug(h.text) });
  }
  for (const m of readme.sections) {
    if (!sections.some((s) => s.heading === m.heading)) fail(`readme.md: mapped section '${m.heading}' not found`);
  }
}

// the chapters: one page each, a text of its own
const chapterBySrc = new Map();
for (const c of chapters) {
  const lines = read(c.src).split('\n');
  if (lines[0].startsWith('# ')) lines.shift();       // the title is the one of the page
  let fence = false;
  const body = lines.map((line) => {
    if (isFence(line)) fence = !fence;
    const player = fence ? null : /^<!-- player: (\w+) -->$/.exec(line.trim());
    if (!player) return line;
    const e = examples.find((x) => x.id === player[1]);
    if (!e) fail(`${c.src}: no example '${player[1]}' for a player`);
    return playerHtml(e, `${base}/`);
  });
  const page = {
    src: c.src,
    slug: c.slug,
    index: false,
    title: c.title,
    label: c.label,
    order: c.order,
    lines: body,
    editUrl: `${repoUrl}/edit/${branch}/${c.src}`,
  };
  page.anchors = anchorsOf(page.lines);
  pages.push(page);
  chapterBySrc.set(c.src, page);
}

// the examples: one page each
const blob = (p) => `${repoUrl}/blob/${branch}/${p}`;
for (const e of examples) {
  const exe = `sid_example_${e.id}`;
  const body = [];
  for (const b of e.blocks) {
    if (b.kind === 'text') body.push(b.lines.join(' '), '');
    else body.push('```sh', ...b.lines, '```', '');
  }
  body.push(playerHtml(e, `${base}/`), '');
  body.push(
    '## Run it',
    '',
    `Built with the library (\`cmake -S . -B build && cmake --build build --config Release\`), the example writes \`${e.wavFile}\` into the folder it is started in${e.live ? ', plays live on Windows and writes raw samples for a player on Linux and macOS' : ''}:`,
    '',
    '```sh',
  );
  body.push(`# writes ${e.wavFile}`, `build/examples/${exe}`);
  if (e.live) {
    body.push(
      '# live, Windows',
      `build\\examples\\Release\\${exe}.exe --play`,
      '# raw samples into a player, Linux and macOS',
      `build/examples/${exe} --stdout | aplay -f S16_LE -c 2 -r 22050`,
    );
  }
  body.push('```', '', '## The code', '');
  const data = e.data.map((d) => `[${d.replace('examples/', '')}](${blob(d)})`).join(', ');
  body.push(
    `[${e.src}](${blob(e.src)})${data ? `, with the data of ${data}` : ''}, the way to play is in [common.h](${blob('examples/common.h')}):`,
    '',
    `\`\`\`cpp title="${e.src}"`,
    e.source.replace(/\n$/, ''),
    '```',
  );
  const title = `${String(e.number).padStart(2, '0')} · ${e.title.charAt(0).toUpperCase()}${e.title.slice(1)}`;
  pages.push({
    src: e.src,
    slug: e.slug,
    index: false,
    title,
    label: title,
    order: e.number + 1,
    description: e.summary,
    lines: body,
    raw: true,
    anchors: new Set(),
    editUrl: `${repoUrl}/edit/${branch}/${e.src}`,
  });
}

// the changelog
{
  const log = read('CHANGELOG.md').replace(/^# .*\n+/, '');
  pages.push({
    src: 'CHANGELOG.md',
    slug: 'changelog',
    index: false,
    title: 'Changelog',
    description: 'Release history of sid, generated from CHANGELOG.md',
    lines: log.split('\n'),
    raw: true,
    anchors: new Set(),
    editUrl: false,
  });
}


// ---------------------------------------------------------------------------------------------- docs: links

const route = (page, anchor = '') => `${base}/${page.slug}/${anchor ? `#${anchor}` : ''}`;
let external = 0;

function resolveLink(href, page) {
  if (/^[a-z][a-z0-9+.-]*:/i.test(href) || href.startsWith('//')) return href;
  const hash = href.indexOf('#');
  const path = hash < 0 ? href : href.slice(0, hash);
  const anchor = hash < 0 ? '' : href.slice(hash + 1);

  const toReadme = () => {
    if (!anchor) return `${base}/${readme.intro}/`;
    const hit = readmeAnchors.get(anchor);
    if (!hit) {
      warn(`${page.src}: no heading '#${anchor}' in readme.md (or its section is not on the site)`);
      return `${blob(readme.src)}#${anchor}`;
    }
    return hit.page === page && hit.anchor ? `#${hit.anchor}` : route(hit.page, hit.anchor);
  };

  if (path === '') return page.src === readme.src ? toReadme() : href;

  const p = posix.normalize(posix.join(posix.dirname(page.src), decodeURIComponent(path))).replace(/\/$/, '');
  if (p.startsWith('..')) {
    warn(`${page.src}: link '${href}' leaves the repository`);
    return href;
  }
  if (p === readme.src) return toReadme();
  if (p === 'CHANGELOG.md') return `${base}/changelog/`;
  if (exampleBySrc.has(p)) return `${base}/${exampleBySrc.get(p).slug}/`;
  if (chapterBySrc.has(p)) return route(chapterBySrc.get(p), anchor);
  if (p === exampleMap.dir) return `${base}/${exampleMap.slug}/`;

  // everything else is shown on GitHub
  external++;
  const suffix = anchor ? `#${anchor}` : '';
  if (p === '.') return repoUrl;
  if (tracked.has(p)) return `${blob(p)}${suffix}`;
  if (isTrackedDir(p)) return `${repoUrl}/tree/${branch}/${p}`;
  warn(`${page.src}: link '${href}' -> '${p}' is not a tracked file or folder`);
  return `${blob(p)}${suffix}`;
}

const LINK = /(!?)\[((?:[^\]\\]|\\.)*)\]\(\s*<?([^)\s>]+)>?(\s+"[^"]*")?\s*\)/g;

function rewrite(line, page) {
  return line.replace(LINK, (all, bang, text, href, title = '', offset) => {
    // not inside a code span: an even number of ticks before the link
    if ((line.slice(0, offset).match(/`/g) ?? []).length % 2) return all;
    return `${bang}[${text}](${resolveLink(href, page)}${title})`;
  });
}


// ---------------------------------------------------------------------------------------------- output

rmSync(docsOut, { recursive: true, force: true });
rmSync(genOut, { recursive: true, force: true });
mkdirSync(genOut, { recursive: true });

for (const page of pages) {
  let fence = false;
  const body = page.raw
    ? page.lines
    : page.lines.map((line) => {
      if (isFence(line)) {
        fence = !fence;
        return line;
      }
      return fence ? line : rewrite(line, page);
    });

  const front = ['---', `title: ${JSON.stringify(page.title)}`];
  const description = page.description ?? describe(page.lines);
  if (description) front.push(`description: ${JSON.stringify(description)}`);
  front.push(`editUrl: ${page.editUrl ? JSON.stringify(page.editUrl) : 'false'}`);
  if (page.label !== undefined || page.order !== undefined) {
    front.push('sidebar:');
    if (page.label !== undefined) front.push(`  label: ${JSON.stringify(page.label)}`);
    if (page.order !== undefined) front.push(`  order: ${page.order}`);
  }
  front.push('---', '', `<!-- generated by scripts/sync-assets.mjs from ${page.src}, do not edit -->`, '');

  const file = join(docsOut, page.index ? `${page.slug}/index.md` : `${page.slug}.md`);
  mkdirSync(dirname(file), { recursive: true });
  writeFileSync(file, `${front.join('\n')}${body.join('\n').replace(/^\n+/, '')}\n`);
}

// the one page that has no source in the repository
writeFileSync(
  join(docsOut, '404.md'),
  [
    '---',
    'title: Page not found',
    'template: splash',
    'editUrl: false',
    'pagefind: false',
    '---',
    '',
    `This page does not exist. Go to the [start page](${base}/) or to the [introduction](${base}/${readme.intro}/).`,
    '',
  ].join('\n'),
);

const song = parseSong('examples/data/invention13.h');
const song12 = examples.find((e) => e.data.includes(song.src) && e.source.includes('sid::play(out, bach::song)'));
if (!song12) fail('no example plays the song of examples/data/invention13.h alone');
song.example = song12.id;
writeFileSync(join(genOut, 'song.json'), JSON.stringify(song));
writeFileSync(
  join(genOut, 'examples.json'),
  JSON.stringify(
    examples.map(({ blocks, wavFile, ...e }) => e),
    null,
    1,
  ),
);

for (const w of warnings) console.warn(`sync-assets: warning: ${w}`);
console.log(
  `sync-assets: ${examples.length} examples and WAVs, ${pages.length} pages, ${external} links to GitHub, ` +
    `song of ${song.rows} bars, ${warnings.length} warnings`,
);
