// Pure layout math for the 1080x660 FM-1 panel. No DOM access, so it is unit-tested.
//
// Position is NOT computed here. CSS centres the stage (left:50%; top:50%;
// translate(-50%,-50%)), so no browser-specific viewport origin or offset can
// shift it. This module only returns the scale and whether to rotate.
// Landscape: scale to fit. Portrait: rotate the whole panel 90 degrees so it
// uses the tall screen instead of shrinking to a strip.
export const PANEL_W = 1080;
export const PANEL_H = 660;

export function computeStageFit(viewWidth, viewHeight) {
  const width = Math.max(1, Number(viewWidth) || 1);
  const height = Math.max(1, Number(viewHeight) || 1);
  const portrait = height > width;
  const boxW = portrait ? PANEL_H : PANEL_W;
  const boxH = portrait ? PANEL_W : PANEL_H;
  const scale = Math.max(0.1, Math.min(width / boxW, height / boxH));
  const transform = `translate(-50%, -50%)${portrait ? ' rotate(90deg)' : ''} scale(${scale})`;
  return { portrait, scale, boxW, boxH, transform };
}
