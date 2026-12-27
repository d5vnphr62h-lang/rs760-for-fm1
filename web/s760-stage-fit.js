// Pure layout math for the 880x420 FM-1 panel. No DOM access, so it is unit-tested.
// Landscape: panel is scaled to fit and centred. Portrait: the whole panel is
// rotated 90 degrees so it uses the tall screen instead of shrinking to a strip.
// originX/originY place the stage inside the visible (possibly offset) viewport.
export const PANEL_W = 880;
export const PANEL_H = 420;

export function computeStageFit(viewWidth, viewHeight, originX = 0, originY = 0) {
  const width = Math.max(1, Number(viewWidth) || 1);
  const height = Math.max(1, Number(viewHeight) || 1);
  const portrait = height > width;
  const boxW = portrait ? PANEL_H : PANEL_W;
  const boxH = portrait ? PANEL_W : PANEL_H;
  const scale = Math.max(0.1, Math.min(width / boxW, height / boxH));
  const left = (width - boxW * scale) / 2;
  const top = (height - boxH * scale) / 2;
  const x = (Number(originX) || 0) + left;
  const y = (Number(originY) || 0) + top;
  const transform = portrait
    ? `translate(${x + PANEL_H * scale}px, ${y}px) rotate(90deg) scale(${scale})`
    : `translate(${x}px, ${y}px) scale(${scale})`;
  return { portrait, scale, left, top, boxW, boxH, originX: Number(originX) || 0, originY: Number(originY) || 0, transform };
}
