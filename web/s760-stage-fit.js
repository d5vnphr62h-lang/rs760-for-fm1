/**
 * Compute a contain-fit transform for the fixed 1200x675 FM-1 stage.
 * visualViewport offsets are relative to the layout viewport. The viewport
 * element is a padded grid, so its content-box centre must include the
 * asymmetric safe-area padding before the visible-viewport delta is applied.
 */
export function computeStageFit({
  layoutWidth,
  layoutHeight,
  visibleWidth = layoutWidth,
  visibleHeight = layoutHeight,
  offsetLeft = 0,
  offsetTop = 0,
  paddingLeft = 0,
  paddingRight = 0,
  paddingTop = 0,
  paddingBottom = 0,
  stageWidth = 1200,
  stageHeight = 675,
}) {
  const width = Math.max(1, visibleWidth - paddingLeft - paddingRight);
  const height = Math.max(1, visibleHeight - paddingTop - paddingBottom);
  const scale = Math.max(0.1, Math.min(width / stageWidth, height / stageHeight));
  const layoutCenterX = (layoutWidth + paddingLeft - paddingRight) / 2;
  const layoutCenterY = (layoutHeight + paddingTop - paddingBottom) / 2;
  const visibleCenterX = offsetLeft + visibleWidth / 2;
  const visibleCenterY = offsetTop + visibleHeight / 2;

  return {
    scale,
    translateX: visibleCenterX - layoutCenterX,
    translateY: visibleCenterY - layoutCenterY,
    renderedWidth: stageWidth * scale,
    renderedHeight: stageHeight * scale,
  };
}
