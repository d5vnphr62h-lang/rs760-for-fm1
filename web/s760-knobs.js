// FM-1 rotary encoders for the browser panel. Each encoder turns by drag
// (vertical in landscape, along the panel's up axis when the panel is rotated
// in portrait), mouse wheel, or arrow keys, and acts by driving the same DOM
// controls the on-screen display already uses, so there is one code path.
const PAGES = ['performance', 'patch', 'partial', 'sample', 'disk', 'system'];
const PX_PER_TICK = 7; // stage pixels of drag per encoder detent

function bumpRange(input, delta) {
  const min = Number(input.min), max = Number(input.max), step = Number(input.step) || 1;
  const next = Math.max(min, Math.min(max, Number(input.value) + delta * step));
  if (next === Number(input.value)) return false;
  input.value = String(next);
  input.dispatchEvent(new Event('input', { bubbles: true }));
  return true;
}
function bumpSelect(select, delta) {
  if (!select || select.options.length < 2) return false;
  const next = Math.max(0, Math.min(select.options.length - 1, select.selectedIndex + delta));
  if (next === select.selectedIndex) return false;
  select.selectedIndex = next;
  select.dispatchEvent(new Event('change', { bubbles: true }));
  return true;
}

export const ENCODER_ACTIONS = {
  master: (d, $) => bumpRange($('master'), d * 2),
  // SELECT is the physical page encoder; it cycles the six S-760 browser pages.
  select: (d, $, doc) => {
    const buttons = PAGES.map(mode => doc.querySelector(`.mode-button[data-mode="${mode}"]`));
    const current = Math.max(0, buttons.findIndex(button => button?.classList.contains('active')));
    const next = (current + (d > 0 ? 1 : -1) + PAGES.length) % PAGES.length;
    buttons[next]?.click();
    return true;
  },
  // PRESETS selects the active Performance; ALGORITHM selects its Part/Patch.
  bank: (d, $) => bumpSelect($('performanceSelect'), d),
  part: (d, $) => bumpSelect($('partSelect'), d),
  // KNOB4 is context-mapped to Volume selection in the S-760 browser.
  volume: (d, $) => bumpSelect($('volumeSelect'), d),
  root: (d, $) => bumpRange($('rootKey'), d),
  tune: (d, $) => bumpRange($('fineTune'), d * 2),
  loop: (d, $) => {
    const box = $('loopToggle');
    const want = d > 0;
    if (box.checked === want) return false;
    box.checked = want;
    box.dispatchEvent(new Event('change', { bubbles: true }));
    return true;
  },

};

export function wireEncoders({ doc = document, getScale, getOrientation }) {
  const $ = id => doc.getElementById(id);
  for (const node of doc.querySelectorAll('.enc[data-enc]')) {
    const action = ENCODER_ACTIONS[node.dataset.enc];
    if (!action) continue;
    const dial = node.querySelector('i');
    let angle = 0;
    let last = null;
    let acc = 0;
    const turn = ticks => {
      if (!ticks) return;
      action(Math.sign(ticks) * Math.min(Math.abs(ticks), 8), $, doc);
      angle += ticks * 12;
      if (dial) dial.style.transform = `rotate(${angle}deg)`;
    };
    const axisDelta = event => (getOrientation() === 'portrait' ? event.clientX - last.x : last.y - event.clientY);
    node.addEventListener('pointerdown', event => {
      event.preventDefault();
      node.setPointerCapture?.(event.pointerId);
      node.classList.add('dragging');
      last = { x: event.clientX, y: event.clientY };
      acc = 0;
    });
    node.addEventListener('pointermove', event => {
      if (!last) return;
      acc += axisDelta(event) / (getScale() || 1);
      last = { x: event.clientX, y: event.clientY };
      const ticks = Math.trunc(acc / PX_PER_TICK);
      if (ticks) { acc -= ticks * PX_PER_TICK; turn(ticks); }
    });
    const end = event => {
      if (event && node.hasPointerCapture?.(event.pointerId)) node.releasePointerCapture(event.pointerId);
      node.classList.remove('dragging');
      last = null;
    };
    node.addEventListener('pointerup', end);
    node.addEventListener('pointercancel', end);
    node.addEventListener('wheel', event => { event.preventDefault(); turn(event.deltaY < 0 ? 1 : -1); }, { passive: false });
    node.addEventListener('keydown', event => {
      if (event.key === 'ArrowUp' || event.key === 'ArrowRight') { turn(1); event.preventDefault(); }
      if (event.key === 'ArrowDown' || event.key === 'ArrowLeft') { turn(-1); event.preventDefault(); }
    });
  }
}
