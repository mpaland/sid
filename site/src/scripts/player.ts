// \author (c) Marco Paland (info@paland.design)
//             2026, PALANDesign, LLC
//
// \license The MIT License (MIT)
//          This file is part of the sid library, see LICENSE.

// The WAV players (markup: src/lib/player.mjs). One sound at a time; the waveform shows where it is, a click or a
// drag on it seeks. Nothing is downloaded before the first play (preload="none").
// Before a player starts it sends 'sid:start' (detail: its <audio>) from its element, still inside the click: the
// hero scene connects its analyser there, which a browser allows only in reaction to the visitor.

import { clock } from '../lib/player.mjs';

let current: HTMLAudioElement | null = null;


/** Brings every player below root to life (again: the ones already alive are skipped) */
export function initPlayers(root: ParentNode = document): void {
  root.querySelectorAll<HTMLElement>('.sid-player:not(.ready)').forEach(setup);
}


function setup(el: HTMLElement): void {
  const audio = el.querySelector('audio');
  const btn = el.querySelector<HTMLButtonElement>('.sp-btn');
  const wave = el.querySelector<HTMLElement>('.sp-wave');
  const cur = el.querySelector<HTMLElement>('.sp-cur');
  if (!audio || !btn || !wave || !cur) return;
  el.classList.add('ready');
  audio.controls = false;
  const total = Number(el.dataset.duration) || 1;
  const length = () => (Number.isFinite(audio.duration) && audio.duration > 0 ? audio.duration : total);

  let raf = 0;
  const show = (time = audio.currentTime) => {
    const p = Math.min(1, Math.max(0, time / length()));
    el.style.setProperty('--p', p.toFixed(4));
    const text = clock(time);
    cur.textContent = text;
    wave.setAttribute('aria-valuenow', String(Math.round(time)));
    wave.setAttribute('aria-valuetext', text);
  };
  const tick = () => {
    show();
    raf = audio.paused ? 0 : requestAnimationFrame(tick);
  };
  const start = () => {
    el.dispatchEvent(new CustomEvent('sid:start', { bubbles: true, detail: audio }));
    audio.play().catch(() => el.classList.remove('playing'));
  };
  const toggle = () => (audio.paused ? start() : audio.pause());

  btn.addEventListener('click', toggle);
  audio.addEventListener('play', () => {
    if (current && current !== audio) current.pause();
    current = audio;
    el.classList.add('playing', 'started');
    btn.setAttribute('aria-label', btn.getAttribute('aria-label')!.replace(/^Play/, 'Pause'));
    if (!raf) raf = requestAnimationFrame(tick);
  });
  audio.addEventListener('pause', () => {
    el.classList.remove('playing');
    btn.setAttribute('aria-label', btn.getAttribute('aria-label')!.replace(/^Pause/, 'Play'));
    show();
  });
  audio.addEventListener('ended', () => {
    audio.currentTime = 0;
    el.classList.remove('started');
    show(0);
  });

  // seek: a click or a drag on the waveform, and it plays from there
  const seek = (e: PointerEvent) => {
    const r = wave.getBoundingClientRect();
    const time = Math.min(1, Math.max(0, (e.clientX - r.left) / r.width)) * length();
    audio.currentTime = time;
    el.classList.add('started');
    show(time);
  };
  wave.addEventListener('pointerdown', (e) => {
    wave.setPointerCapture(e.pointerId);
    seek(e);
    if (audio.paused) start();
  });
  wave.addEventListener('pointermove', (e) => {
    if (wave.hasPointerCapture(e.pointerId)) seek(e);
  });
  wave.addEventListener('keydown', (e) => {
    const step = { ArrowLeft: -5, ArrowRight: 5, PageDown: -15, PageUp: 15 }[e.key];
    if (step !== undefined) audio.currentTime = Math.min(length(), Math.max(0, audio.currentTime + step));
    else if (e.key === 'Home') audio.currentTime = 0;
    else if (e.key === ' ' || e.key === 'Enter') toggle();
    else return;
    e.preventDefault();
    el.classList.add('started');
    show();
  });
}
