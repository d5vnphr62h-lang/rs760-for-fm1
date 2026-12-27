// Pure layout math for the 880x420 FM-1 panel. No DOM access, so it is unit-tested.
// Landscape: panel is scaled to fit and centred. Portrait: the whole panel is
// rotated 90 degrees so it uses the tall screen instead of shrinking to a strip.
export const PANEL_W = 880;
export const PANEL_H = 420;

export function computeStageFit(viewWidth, viewHeight) {
  const portrait = viewHeight > viewWidth;
  const boxW = portrait ? PANEL_H : PANEL_W;
  const boxH = portrait ? PANEL_W : PANEL_H;
  const scale = Math.max(0.1, Math.min(viewWidth / boxW, viewHeight / boxH));
  const left = (viewWidth - boxW * scale) / 2;
  const top = (viewHeight - boxH * scale) / 2;
  const transform = portrait
    ? `translate(${left + PANEL_H * scale}px, ${top}px) rotate(90deg) scale(${scale})`
    : `translate(${left}px, ${top}px) scale(${scale})`;
  return { portrait, scale, left, top, boxW, boxH, transform };
}
