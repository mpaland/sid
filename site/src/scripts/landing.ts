// \author (c) Marco Paland (info@paland.design)
//             2026, PALANDesign, LLC
//
// \license The MIT License (MIT)
//          This file is part of the sid library, see LICENSE.

// The landing page: hero scene, players, reveals, counters, card spotlight, tabs.

import { initHero } from './hero';
import { initPlayers } from './player';

export function initLanding(): void {
  navShadow();
  initPlayers();
  initHero();
  reveals();
  spotlight();
  document.querySelectorAll<HTMLElement>('[data-tabs]').forEach(tabs);
}


function navShadow(): void {
  const nav = document.querySelector('.top');
  if (!nav) return;
  const update = () => nav.classList.toggle('scrolled', window.scrollY > 10);
  update();
  window.addEventListener('scroll', update, { passive: true });
}


function reveals(): void {
  const els = document.querySelectorAll<HTMLElement>('.reveal');
  if (!('IntersectionObserver' in window)) {
    els.forEach((e) => e.classList.add('in'));
    return;
  }
  const io = new IntersectionObserver(
    (entries) => {
      for (const e of entries) {
        if (!e.isIntersecting) continue;
        e.target.classList.add('in');
        io.unobserve(e.target);
        e.target.querySelectorAll<HTMLElement>('[data-count]').forEach(countUp);
      }
    },
    { threshold: 0.15, rootMargin: '0px 0px -40px 0px' },
  );
  els.forEach((e) => io.observe(e));
  document.querySelectorAll<HTMLElement>('[data-count]').forEach((c) => (c.textContent = '0'));
}


function countUp(el: HTMLElement): void {
  const target = Number(el.dataset.count || '0');
  if (!target) {
    el.textContent = '0';
    return;
  }
  const t0 = performance.now();
  const tick = (t: number) => {
    const k = Math.min(1, (t - t0) / 1200);
    el.textContent = String(Math.round(target * (1 - Math.pow(1 - k, 3))));
    if (k < 1) requestAnimationFrame(tick);
  };
  requestAnimationFrame(tick);
}


function spotlight(): void {
  document.querySelectorAll<HTMLElement>('.card, .track').forEach((card) => {
    card.addEventListener('pointermove', (e) => {
      const r = card.getBoundingClientRect();
      card.style.setProperty('--mx', `${e.clientX - r.left}px`);
      card.style.setProperty('--my', `${e.clientY - r.top}px`);
    });
    card.addEventListener('pointerleave', () => {
      card.style.removeProperty('--mx');
      card.style.removeProperty('--my');
    });
  });
}


// a tab group: buttons [data-tab] and panels [data-panel] of the same name; a playing panel stops when it is left
function tabs(root: HTMLElement): void {
  const buttons = root.querySelectorAll<HTMLButtonElement>('[data-tab]');
  const panels = root.querySelectorAll<HTMLElement>('[data-panel]');
  buttons.forEach((b) =>
    b.addEventListener('click', () => {
      buttons.forEach((o) => o.setAttribute('aria-selected', String(o === b)));
      panels.forEach((p) => {
        p.hidden = p.dataset.panel !== b.dataset.tab;
        if (p.hidden) p.querySelectorAll('audio').forEach((a) => a.pause());
      });
    }),
  );
}
