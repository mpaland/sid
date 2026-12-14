// \author (c) Marco Paland (info@paland.design)
//             2026, PALANDesign, LLC
//
// \license The MIT License (MIT)
//          This file is part of the sid library, see LICENSE.

// The hero scene: an exploded view of how sid makes the sound of example 12, Bach's Invention 13. Four layers,
// from the top: the sequencer (the patterns of the song), the synthesizer (a voice per track, its waveform times
// its envelope), the filter (the resonant low pass of the bass, its cutoff sweeping on every note) and the output
// (the samples that go to the DAC). The notes are those of the song (src/generated/song.json, parsed from
// examples/data/invention13.h), so the scene plays in time with 12_song.wav: while the player of the hero plays,
// the clock is the audio and the output and the spectrum are measured by an AnalyserNode. Otherwise the song runs
// silently and the output is computed from the voices.
// ?t=<seconds> in the address freezes the scene at that time of the song.

import song from '../generated/song.json';

type Note = { s: number; l: number; k: number; p: number };
type Patch = {
  name: string;
  wave: string;
  level: number;
  attack: number;
  decay: number;
  sustain: number;
  release: number;
  pulse: number;
  pwm: number;
  sweep: number;
  filter: string;
  resonance: number;
  cutoff: number;
  cutoffEnd: number;
  cutoffMs: number;
};

const S = song as unknown as {
  rows: number;
  voices: number;
  steps: number;
  stepMs: number;
  names: string[];
  patches: Patch[];
  notes: Note[][];
};

const reduced = window.matchMedia('(prefers-reduced-motion: reduce)').matches;

const ACCENT = '#f5a524';
const WHITE = '#eef0f3';
const GRAY = '#8a8f99';
const COLORS = [ACCENT, WHITE, 'rgba(245, 165, 36, 0.5)', GRAY];      // lead, bass, echo, drums
const TOTAL = S.rows * S.steps;                                        // steps of the song
const SONG_S = (TOTAL * S.stepMs) / 1000;                             // its length [s]

// layer coordinates
const LW = 320;
const LH = 200;
const LAYERS = [
  { name: 'output', desc: 'int16 to the DAC' },
  { name: 'filter', desc: 'resonant low pass' },
  { name: 'synth', desc: '4 voices, envelopes' },
  { name: 'sequencer', desc: 'patterns of steps' },
];

// the piano roll: steps on the left of the playhead, steps ahead, the range of the keys
const BEHIND = 6;
const AHEAD = 22;
const ROLL_X0 = 14;
const ROLL_X1 = 306;
const STEP_W = (ROLL_X1 - ROLL_X0) / (BEHIND + AHEAD);
const PLAY_X = ROLL_X0 + BEHIND * STEP_W;
const melodic = S.notes.slice(0, 3).flat();
const KEY_LO = Math.min(...melodic.map((n) => n.k)) - 1;
const KEY_HI = Math.max(...melodic.map((n) => n.k)) + 1;
const ROLL_TOP = 16;
const ROLL_BOTTOM = 160;
const keyV = (k: number) => ROLL_BOTTOM - ((k - KEY_LO) / (KEY_HI - KEY_LO)) * (ROLL_BOTTOM - ROLL_TOP);
const DRUM_V: Record<string, number> = { kick: 186, snare: 178, hat: 170 };

// the filter: a log frequency axis
const F_LO = 40;
const F_HI = 11025;
const FX0 = 18;
const FX1 = 302;
const freqU = (f: number) => FX0 + (Math.log(f / F_LO) / Math.log(F_HI / F_LO)) * (FX1 - FX0);
const DB_TOP = 18;
const DB_BOTTOM = -36;
const dbV = (db: number) => 28 + ((DB_TOP - Math.min(DB_TOP, Math.max(DB_BOTTOM, db))) / (DB_TOP - DB_BOTTOM)) * 150;
const BARS = 44;

const freq = (k: number) => 440 * Math.pow(2, (k - 69) / 12);


// the envelope of a note at a step (fractional), 0 .. 1
function envelope(n: Note, at: number): number {
  const p = S.patches[n.p];
  const ms = (at - n.s) * S.stepMs;
  if (ms < 0) return 0;
  const sus = p.sustain / 255;
  const adsr = (x: number) =>
    x < p.attack ? x / Math.max(1, p.attack) : x < p.attack + p.decay ? 1 - ((1 - sus) * (x - p.attack)) / Math.max(1, p.decay) : sus;
  const len = n.l * S.stepMs;
  if (ms < len) return adsr(ms);
  const r = (ms - len) / Math.max(1, p.release);
  return r >= 1 ? 0 : adsr(len) * (1 - r);
}


// the note of a voice at a step: the last one that started (it may be in its release)
function noteAt(v: number, at: number): Note | null {
  const list = S.notes[v];
  let lo = 0;
  let hi = list.length - 1;
  let hit = -1;
  while (lo <= hi) {
    const mid = (lo + hi) >> 1;
    if (list[mid].s <= at) {
      hit = mid;
      lo = mid + 1;
    } else {
      hi = mid - 1;
    }
  }
  return hit < 0 ? null : list[hit];
}


// the cutoff of the bass filter at a step [Hz]
function cutoffAt(at: number): number {
  const n = noteAt(1, at);
  const p = S.patches[1];
  if (!n || p.filter === 'off') return p.cutoffEnd || 1000;
  const k = Math.min(1, ((at - n.s) * S.stepMs) / Math.max(1, p.cutoffMs));
  return p.cutoff * Math.pow(p.cutoffEnd / p.cutoff, k);
}


// the magnitude of a resonant 2 pole low pass at f [dB]
function lowPassDb(f: number, fc: number, resonance: number): number {
  const q = 0.707 + (resonance / 255) * 5;
  const x = f / fc;
  return -10 * Math.log10((1 - x * x) * (1 - x * x) + (x / q) * (x / q));
}


// one value of a waveform at phase (cycles), -1 .. 1
let noiseSeed = 1;
function wave(kind: string, phase: number, width: number): number {
  const f = phase - Math.floor(phase);
  switch (kind) {
    case 'saw':
      return 2 * f - 1;
    case 'pulse':
      return f < width ? 1 : -1;
    case 'triangle':
      return f < 0.5 ? 4 * f - 1 : 3 - 4 * f;
    default:
      noiseSeed ^= noiseSeed << 13;
      noiseSeed ^= noiseSeed >>> 17;
      noiseSeed ^= noiseSeed << 5;
      return ((noiseSeed >>> 0) / 4294967296) * 2 - 1;
  }
}


export function initHero(): void {
  const canvas = document.getElementById('scene') as HTMLCanvasElement | null;
  const ctx = canvas?.getContext('2d');
  if (!canvas || !ctx) return;
  const playerEl = document.querySelector<HTMLElement>('#hero .sid-player');
  const audio = playerEl?.querySelector('audio') ?? null;

  // the analyser, connected on the first play (inside the click, see src/scripts/player.ts)
  let analyser: AnalyserNode | null = null;
  let actx: AudioContext | null = null;
  let timeData: Float32Array<ArrayBuffer> | null = null;
  let freqData: Uint8Array<ArrayBuffer> | null = null;
  playerEl?.addEventListener('sid:start', () => {
    if (!audio) return;
    try {
      if (!actx) {
        actx = new AudioContext();
        const src = actx.createMediaElementSource(audio);
        analyser = actx.createAnalyser();
        analyser.fftSize = 2048;
        analyser.smoothingTimeConstant = 0.6;
        src.connect(analyser);
        analyser.connect(actx.destination);
        timeData = new Float32Array(analyser.fftSize);
        freqData = new Uint8Array(analyser.frequencyBinCount);
      }
      void actx.resume();
    } catch {
      analyser = null;      // no Web Audio: the scene runs on the clock of the audio, the output computed
    }
  });
  const live = () => Boolean(audio && !audio.paused && analyser && actx && actx.state === 'running');

  // ---------------------------------------------------------------------------- projection (as in vic's hero)
  const D = 1150;
  let W = 0;
  let H = 0;
  let F = 0;
  let cx = 0;
  let cy = 0;
  let labels = true;
  let cyaw = 1;
  let syaw = 0;
  let cp = 1;
  let sp = 0;
  let yOff = 0;

  const resize = () => {
    const dpr = Math.min(2, window.devicePixelRatio || 1);
    W = canvas.clientWidth;
    H = canvas.clientHeight;
    canvas.width = Math.round(W * dpr);
    canvas.height = Math.round(H * dpr);
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    labels = W >= 440;
    const span = labels ? Math.min(W - 215, W * 0.66, H * 0.84) : Math.min(W * 0.8, H * 0.8);
    F = (span * D) / LW;
    cx = labels ? 20 + span * 0.62 : W * 0.5;
    cy = H * 0.5;
  };

  // layer point (u, v) at height y -> screen; pt[2] is the scale world -> px
  const pt = [0, 0, 0];
  const P = (u: number, v: number, y: number) => {
    const x = u - LW / 2;
    const z = v - LH / 2;
    const xr = x * cyaw - z * syaw;
    const zr = x * syaw + z * cyaw;
    const ry = y - yOff - D * sp;
    const rz = zr - D * cp;
    const depth = -ry * sp - rz * cp;
    const sy = ry * cp - rz * sp;
    const k = F / depth;
    pt[0] = cx + xr * k;
    pt[1] = cy - sy * k;
    pt[2] = k;
    return pt;
  };
  const mv = (u: number, v: number, y: number) => {
    P(u, v, y);
    ctx.moveTo(pt[0], pt[1]);
  };
  const ln = (u: number, v: number, y: number) => {
    P(u, v, y);
    ctx.lineTo(pt[0], pt[1]);
  };
  const quad = (u0: number, v0: number, u1: number, v1: number, y: number) => {
    mv(u0, v0, y);
    ln(u1, v0, y);
    ln(u1, v1, y);
    ln(u0, v1, y);
    ctx.closePath();
  };

  // rounded layer outline
  const outline: number[] = [];
  {
    const r = 12;
    const corners = [
      [LW - r, r, -90],
      [LW - r, LH - r, 0],
      [r, LH - r, 90],
      [r, r, 180],
    ];
    for (const [ccu, ccv, a0] of corners) {
      for (let k = 0; k <= 6; k++) {
        const a = ((a0 + (k * 90) / 6) * Math.PI) / 180;
        outline.push(ccu + r * Math.cos(a), ccv + r * Math.sin(a));
      }
    }
  }
  const layerFill = (y: number, top: boolean) => {
    ctx.beginPath();
    for (let i = 0; i < outline.length; i += 2) (i ? ln : mv)(outline[i], outline[i + 1], y);
    ctx.closePath();
    ctx.fillStyle = top ? 'rgba(8, 9, 12, 0.94)' : 'rgba(8, 9, 12, 0.82)';
    ctx.fill();
    ctx.lineWidth = 1;
    ctx.strokeStyle = top ? 'rgba(255, 255, 255, 0.3)' : 'rgba(255, 255, 255, 0.14)';
    ctx.stroke();
  };
  const tag = (text: string, u: number, v: number, y: number, color = 'rgba(238, 240, 243, 0.42)') => {
    P(u, v, y);
    ctx.fillStyle = color;
    ctx.font = `${Math.max(8, 6.4 * pt[2]).toFixed(1)}px ui-monospace, "Cascadia Code", Consolas, monospace`;
    ctx.textBaseline = 'middle';
    ctx.fillText(text, pt[0], pt[1]);
  };

  // ---------------------------------------------------------------------------- state of a frame
  let at = 0;                                           // the step, fractional
  let time = 0;                                         // the time of the song [s]
  const current: (Note | null)[] = [null, null, null, null];
  const env = [0, 0, 0, 0];
  let fc = 1000;
  const bars = new Float32Array(BARS);
  const stems = new Float32Array(72);

  const update = (t: number) => {
    time = ((t % SONG_S) + SONG_S) % SONG_S;
    at = (time * 1000) / S.stepMs;
    for (let v = 0; v < S.voices; v++) {
      current[v] = noteAt(v, at);
      env[v] = current[v] ? envelope(current[v]!, at) : 0;
    }
    fc = cutoffAt(at);

    // the spectrum: measured while the audio plays, otherwise the harmonics of the voices
    const target = new Float32Array(BARS);
    if (live() && analyser && freqData && actx) {
      analyser.getByteFrequencyData(freqData);
      const hz = actx.sampleRate / analyser.fftSize;
      for (let b = 0; b < BARS; b++) {
        const f0 = F_LO * Math.pow(F_HI / F_LO, b / BARS);
        const f1 = F_LO * Math.pow(F_HI / F_LO, (b + 1) / BARS);
        let m = 0;
        for (let i = Math.floor(f0 / hz); i <= Math.ceil(f1 / hz) && i < freqData.length; i++) m = Math.max(m, freqData[i]);
        target[b] = Math.max(0, (m - 60) / 170);
      }
    } else {
      for (let v = 0; v < S.voices; v++) {
        const n = current[v];
        if (!n || env[v] < 0.01) continue;
        const p = S.patches[n.p];
        const a = env[v] * (p.level / 128);
        if (p.wave === 'noise') {
          for (let b = BARS * 0.45; b < BARS; b++) target[Math.floor(b)] += a * 0.35 * (0.5 + 0.5 * Math.random());
          continue;
        }
        const f0 = freq(n.k) * (p.sweep ? Math.pow(2, (p.sweep / 100) * Math.min(1, ((at - n.s) * S.stepMs) / 120)) : 1);
        const w = p.pulse / 256 || 0.5;
        for (let h = 1; h <= 24; h++) {
          const f = f0 * h;
          if (f >= F_HI) break;
          let amp = p.wave === 'saw' ? 1 / h : p.wave === 'pulse' ? (2 * Math.abs(Math.sin(Math.PI * h * w))) / (Math.PI * h) : h % 2 ? 1 / (h * h) : 0;
          if (p.filter === 'low') amp *= Math.pow(10, lowPassDb(f, fc, p.resonance) / 20);
          const b = Math.floor((Math.log(f / F_LO) / Math.log(F_HI / F_LO)) * BARS);
          if (b >= 0 && b < BARS) target[b] += a * amp;
        }
      }
      for (let b = 0; b < BARS; b++) target[b] = Math.max(0, 1 + (20 * Math.log10(target[b] + 1e-4)) / 42);
    }
    for (let b = 0; b < BARS; b++) bars[b] += (target[b] - bars[b]) * (target[b] > bars[b] ? 0.6 : 0.18);

    // the output: measured (triggered on a rising zero crossing, as a scope does), otherwise the sum of the voices
    if (live() && analyser && timeData && actx) {
      analyser.getFloatTimeDomainData(timeData);
      const span = Math.round(actx.sampleRate * 0.012);
      let start = 1;
      while (start < timeData.length - span - 1 && !(timeData[start - 1] < 0 && timeData[start] >= 0)) start++;
      if (start >= timeData.length - span - 1) start = 0;
      for (let i = 0; i < stems.length; i++) stems[i] = Math.max(-1, Math.min(1, timeData[start + Math.floor((i * span) / stems.length)] * 1.6));
    } else {
      noiseSeed = 0x9e3779b9 ^ Math.floor(at);
      for (let i = 0; i < stems.length; i++) {
        const dt = (i / stems.length) * 0.012;
        let sum = 0;
        for (let v = 0; v < S.voices; v++) {
          const n = current[v];
          if (!n || env[v] < 0.01) continue;
          const p = S.patches[n.p];
          sum += wave(p.wave, freq(n.k) * dt, p.pulse / 256 || 0.5) * env[v] * (p.level / 255);
        }
        stems[i] = Math.max(-1, Math.min(1, sum * 1.5));
      }
    }
  };

  // ---------------------------------------------------------------------------- the layers

  // sequencer: the piano roll of the song around the playhead
  const drawSequencer = (y: number) => {
    const first = Math.floor(at - BEHIND) - 1;
    const last = Math.ceil(at + AHEAD) + 1;
    const stepU = (s: number) => PLAY_X + (s - at) * STEP_W;
    const clipU = (u: number) => Math.min(ROLL_X1, Math.max(ROLL_X0, u));

    // bars and beats
    ctx.lineWidth = 1;
    for (let s = Math.ceil(first / 4) * 4; s <= last; s += 4) {
      const u = stepU(s);
      if (u < ROLL_X0 || u > ROLL_X1) continue;
      ctx.strokeStyle = s % S.steps === 0 ? 'rgba(255, 255, 255, 0.16)' : 'rgba(255, 255, 255, 0.05)';
      ctx.beginPath();
      mv(u, ROLL_TOP - 4, y);
      ln(u, 192, y);
      ctx.stroke();
      if (s % S.steps === 0) tag(String(s / S.steps + 1), u + 2, 9, y);
    }

    // the notes, the ones that sound are lit
    for (let v = S.voices - 1; v >= 0; v--) {
      for (const n of S.notes[v]) {
        if (n.s + n.l < first || n.s > last) continue;
        const u0 = clipU(stepU(n.s) + 0.6);
        const u1 = clipU(stepU(n.s + Math.max(n.l, 0.7)) - 0.6);
        if (u1 - u0 < 0.5) continue;
        const p = S.patches[n.p];
        const vc = v === 3 ? DRUM_V[p.name] ?? 186 : keyV(n.k);
        const h = v === 3 ? 2.6 : v === 2 ? 2.2 : 3.2;
        const on = n === current[v] && at < n.s + n.l;
        ctx.beginPath();
        quad(u0, vc - h, u1, vc + h, y);
        ctx.globalAlpha = on ? 1 : n.s > at ? 0.55 : 0.3;
        ctx.fillStyle = COLORS[v];
        if (on) {
          ctx.shadowColor = v === 1 ? 'rgba(255, 255, 255, 0.6)' : 'rgba(245, 165, 36, 0.7)';
          ctx.shadowBlur = 12;
        }
        ctx.fill();
        ctx.shadowBlur = 0;
      }
    }
    ctx.globalAlpha = 1;

    // the playhead
    ctx.strokeStyle = ACCENT;
    ctx.lineWidth = 1.2;
    ctx.beginPath();
    mv(PLAY_X, ROLL_TOP - 6, y);
    ln(PLAY_X, 194, y);
    ctx.stroke();
    P(PLAY_X, ROLL_TOP - 6, y);
    ctx.fillStyle = ACCENT;
    ctx.beginPath();
    ctx.arc(pt[0], pt[1], 2.4, 0, Math.PI * 2);
    ctx.fill();
  };

  // synth: one lane per voice, its waveform times its envelope
  const LANE = LH / 4;
  const drawSynth = (y: number) => {
    for (let v = 0; v < S.voices; v++) {
      const vc = LANE * v + LANE / 2;
      const n = current[v];
      ctx.strokeStyle = 'rgba(255, 255, 255, 0.06)';
      ctx.lineWidth = 1;
      ctx.beginPath();
      mv(52, vc, y);
      ln(308, vc, y);
      ctx.stroke();
      // the voice and the waveform of its note
      const p = n ? S.patches[n.p] : null;
      tag(`${S.names[v] ?? ''}${p ? ` ${p.wave}` : ''}`, 14, vc - LANE / 2 + 8, y, v === 1 ? 'rgba(238, 240, 243, 0.55)' : 'rgba(245, 165, 36, 0.7)');
      if (!n || !p) continue;
      const amp = env[v] * 17 * Math.min(1, 0.45 + p.level / 160);
      if (amp < 0.2) continue;
      // cycles across the lane grow with the pitch; the wave runs with the time
      const sweep = p.sweep ? Math.pow(2, (p.sweep / 100) * Math.min(1, ((at - n.s) * S.stepMs) / 120)) : 1;
      const cycles = Math.min(16, 1.4 * Math.pow(2, (n.k - 45) / 12) * sweep);
      const width = p.pulse ? p.pulse / 256 + (p.pwm / 512) * Math.sin(time * 2.4) : 0.5;
      const shift = time * 0.9 * (1 + v * 0.13);
      noiseSeed = 0x2545f491 ^ (Math.floor(at * 3) * 977 + v);
      ctx.beginPath();
      const N = p.wave === 'noise' ? 90 : 160;
      for (let i = 0; i <= N; i++) {
        const u = 52 + (i / N) * 256;
        let s = wave(p.wave, shift + (i / N) * cycles, width);
        if (p.wave === 'pulse' && i > 0) {
          // vertical edges of the pulse
          const prev = wave(p.wave, shift + ((i - 1) / N) * cycles, width);
          if (prev !== s) ln(u, vc - prev * amp, y);
        }
        (i ? ln : mv)(u, vc - s * amp, y);
      }
      ctx.strokeStyle = COLORS[v];
      ctx.lineWidth = v === 2 ? 1 : 1.4;
      ctx.globalAlpha = 0.35 + 0.65 * Math.min(1, env[v] * 1.4);
      ctx.stroke();
      ctx.globalAlpha = 1;
    }
  };

  // filter: the spectrum and the response of the bass filter with its cutoff
  const drawFilter = (y: number) => {
    // the spectrum
    const bw = (FX1 - FX0) / BARS;
    ctx.beginPath();
    for (let b = 0; b < BARS; b++) {
      const h = Math.min(1, bars[b]) * 120;
      if (h < 0.5) continue;
      quad(FX0 + b * bw + 0.8, 182 - h, FX0 + (b + 1) * bw - 0.8, 182, y);
    }
    ctx.fillStyle = 'rgba(238, 240, 243, 0.16)';
    ctx.fill();

    // grid: 100 Hz, 1 kHz, 10 kHz and 0 dB
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.07)';
    ctx.lineWidth = 1;
    ctx.beginPath();
    for (const f of [100, 1000, 10000]) {
      mv(freqU(f), 24, y);
      ln(freqU(f), 184, y);
    }
    mv(FX0, dbV(0), y);
    ln(FX1, dbV(0), y);
    ctx.stroke();
    tag('100 Hz', freqU(100) + 2, 190, y);
    tag('1 kHz', freqU(1000) + 2, 190, y);
    tag('10 kHz', freqU(10000) - 30, 190, y);

    // the response
    const p = S.patches[1];
    ctx.beginPath();
    for (let i = 0; i <= 120; i++) {
      const f = F_LO * Math.pow(F_HI / F_LO, i / 120);
      (i ? ln : mv)(freqU(f), dbV(lowPassDb(f, fc, p.resonance)), y);
    }
    ln(FX1, dbV(DB_BOTTOM), y);
    ln(FX0, dbV(DB_BOTTOM), y);
    ctx.closePath();
    ctx.fillStyle = 'rgba(245, 165, 36, 0.1)';
    ctx.fill();
    ctx.beginPath();
    for (let i = 0; i <= 120; i++) {
      const f = F_LO * Math.pow(F_HI / F_LO, i / 120);
      (i ? ln : mv)(freqU(f), dbV(lowPassDb(f, fc, p.resonance)), y);
    }
    ctx.strokeStyle = ACCENT;
    ctx.lineWidth = 1.6;
    ctx.shadowColor = 'rgba(245, 165, 36, 0.6)';
    ctx.shadowBlur = 10;
    ctx.stroke();
    ctx.shadowBlur = 0;

    // the cutoff
    const u = freqU(fc);
    ctx.setLineDash([2, 3]);
    ctx.strokeStyle = 'rgba(245, 165, 36, 0.6)';
    ctx.lineWidth = 1;
    ctx.beginPath();
    mv(u, 22, y);
    ln(u, 184, y);
    ctx.stroke();
    ctx.setLineDash([]);
    tag(`fc ${fc >= 1000 ? `${(fc / 1000).toFixed(2)} kHz` : `${Math.round(fc)} Hz`}`, u + 3, 18, y, 'rgba(245, 165, 36, 0.9)');
  };

  // output: the samples as stems, the way they go to the DAC
  const drawOutput = (y: number) => {
    const mid = LH / 2;
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.1)';
    ctx.lineWidth = 1;
    ctx.beginPath();
    mv(14, mid, y);
    ln(306, mid, y);
    ctx.stroke();
    const n = stems.length;
    const du = 284 / (n - 1);
    ctx.beginPath();
    for (let i = 0; i < n; i++) {
      const u = 18 + i * du;
      mv(u, mid, y);
      ln(u, mid - stems[i] * 78, y);
    }
    ctx.strokeStyle = 'rgba(238, 240, 243, 0.4)';
    ctx.stroke();
    ctx.beginPath();
    for (let i = 0; i < n; i++) {
      P(18 + i * du, mid - stems[i] * 78, y);
      const s = 3 * pt[2];
      ctx.rect(pt[0] - s / 2, pt[1] - s / 2, s, s);
    }
    ctx.fillStyle = ACCENT;
    ctx.fill();
    tag('int16', 14, 12, y);
    tag(live() ? 'measured' : 'computed', 268, 12, y);
  };

  // ---------------------------------------------------------------------------- a frame
  const CORNERS = [
    [0, 0],
    [LW, 0],
    [LW, LH],
    [0, LH],
  ];
  type Packet = { u: number; v: number; born: number; color: string };
  let packets: Packet[] = [];
  const started = [-1, -1, -1, -1];
  let lastAt = 0;

  const frame = (t: number, open: number, yaw: number, pitch: number) => {
    update(t);
    cyaw = Math.cos(yaw);
    syaw = Math.sin(yaw);
    cp = Math.cos(pitch);
    sp = Math.sin(pitch);
    const gap = 6 + 84 * open;
    yOff = gap * 1.5;
    ctx.clearRect(0, 0, W, H);

    const draw = [drawOutput, drawFilter, drawSynth, drawSequencer];
    for (let i = 0; i < 4; i++) {
      const y = i * gap;
      if (i) {
        ctx.setLineDash([2, 4]);
        ctx.lineWidth = 1;
        ctx.strokeStyle = 'rgba(255, 255, 255, 0.16)';
        ctx.beginPath();
        for (const [u, v] of CORNERS) {
          mv(u, v, y - gap);
          ln(u, v, y);
        }
        ctx.stroke();
        ctx.setLineDash([]);
      }
      layerFill(y, i === 3);
      draw[i](y);
    }

    // a packet falls through the layers for every note that starts (lead, bass, kick)
    if (Math.abs(at - lastAt) > 2) packets = [];
    lastAt = at;
    for (const v of [0, 1, 3]) {
      const n = current[v];
      if (!n || n.s === started[v]) continue;
      started[v] = n.s;
      if (at - n.s > 1) continue;
      const p = S.patches[n.p];
      if (v === 3 && p.name !== 'kick') continue;
      packets.push({ u: PLAY_X, v: v === 3 ? DRUM_V.kick : keyV(n.k), born: time, color: COLORS[v] });
    }
    const top = 3 * gap;
    const life = 0.85;
    packets = packets.filter((k) => time - k.born >= 0 && time - k.born < life);
    if (open > 0.6) {
      ctx.lineWidth = 1.5;
      for (const k of packets) {
        const ph = (time - k.born) / life;
        const yy = top - ph * top;
        ctx.globalAlpha = Math.sin(ph * Math.PI);
        ctx.strokeStyle = k.color;
        ctx.beginPath();
        mv(k.u, k.v, Math.min(top, yy + 24));
        ln(k.u, k.v, yy);
        ctx.stroke();
        P(k.u, k.v, yy);
        ctx.fillStyle = '#fff';
        ctx.beginPath();
        ctx.arc(pt[0], pt[1], 2.1, 0, Math.PI * 2);
        ctx.fill();
      }
      ctx.globalAlpha = 1;
    }

    // labels
    if (labels && open > 0.05) {
      ctx.globalAlpha = Math.min(1, open * 1.3);
      let lx = 0;
      for (let i = 0; i < 4; i++) {
        P(LW, LH / 2, i * gap);
        lx = Math.max(lx, pt[0]);
      }
      lx += 26;
      for (let i = 0; i < 4; i++) {
        P(LW, LH / 2, i * gap);
        ctx.strokeStyle = 'rgba(255, 255, 255, 0.22)';
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.moveTo(pt[0] + 6, pt[1]);
        ctx.lineTo(lx, pt[1]);
        ctx.stroke();
        ctx.fillStyle = i === 3 ? ACCENT : WHITE;
        ctx.beginPath();
        ctx.arc(lx, pt[1], 2.5, 0, Math.PI * 2);
        ctx.fill();
        ctx.textBaseline = 'middle';
        ctx.font = '600 13px ui-monospace, "Cascadia Code", Consolas, monospace';
        ctx.fillText(LAYERS[i].name, lx + 10, pt[1] - 8);
        ctx.fillStyle = GRAY;
        ctx.font = '12px Inter, system-ui, "Segoe UI", sans-serif';
        ctx.fillText(LAYERS[i].desc, lx + 10, pt[1] + 9);
      }
      ctx.globalAlpha = 1;
    }
  };

  // ---------------------------------------------------------------------------- the loop
  resize();
  let resizeTimer = 0;
  window.addEventListener('resize', () => {
    clearTimeout(resizeTimer);
    resizeTimer = window.setTimeout(() => {
      resize();
      still = false;      // a still picture is drawn again in the new size
    }, 100);
  });

  // pointer parallax
  let px = 0;
  let py = 0;
  let sx = 0;
  let sy = 0;
  if (!reduced && window.matchMedia('(pointer: fine)').matches) {
    window.addEventListener(
      'pointermove',
      (e) => {
        px = e.clientX / window.innerWidth - 0.5;
        py = e.clientY / window.innerHeight - 0.5;
      },
      { passive: true },
    );
  }

  const frozen = Number.parseFloat(new URLSearchParams(location.search).get('t') ?? '');
  let visible = true;
  new IntersectionObserver(([e]) => (visible = e.isIntersecting)).observe(canvas);
  const t0 = performance.now();
  let last = t0;
  let songT = Number.isFinite(frozen) ? frozen : 8.6;     // where the silent song starts: a busy bar
  let still = false;
  const loop = (now: number) => {
    requestAnimationFrame(loop);
    const dt = Math.min(0.1, (now - last) / 1000);
    last = now;
    if (!visible || document.hidden) return;
    const playing = Boolean(audio && !audio.paused);
    // the clock: the audio while it plays, otherwise the song goes on silently (still with reduced motion)
    if (playing) songT = audio!.currentTime;
    else if (!reduced && !Number.isFinite(frozen)) songT += dt;
    if (reduced && !playing && still) return;
    still = reduced && !playing;
    const t = (now - t0) / 1000;
    const k = Math.min(1, Math.max(0, (t - 0.4) / 1.8));
    const open = reduced || Number.isFinite(frozen) ? 1 : 1 - Math.pow(1 - k, 3);
    sx += (px - sx) * 0.05;
    sy += (py - sy) * 0.05;
    const drift = reduced ? 0 : 0.07 * Math.sin(t * 0.21);
    frame(songT, open, -0.5 + drift + sx * 0.3, 0.5 + sy * 0.1);
  };
  requestAnimationFrame(loop);
}
