export interface IntegerScaleSize {
  width: string;
  height: string;
}

/**
 * Calculate the largest whole-number canvas scale that fits in its container.
 * Returns null when the source dimensions are invalid or the container is
 * smaller than one native pixel in either direction.
 */
export function integerScaleSize(
  containerWidth: number,
  containerHeight: number,
  canvasWidth: number,
  canvasHeight: number,
): IntegerScaleSize | null {
  const dimensions = [containerWidth, containerHeight, canvasWidth, canvasHeight];
  if (dimensions.some((value) => !Number.isFinite(value) || value <= 0)) return null;

  const scale = Math.floor(
    Math.min(containerWidth / canvasWidth, containerHeight / canvasHeight),
  );
  if (scale < 1) return null;

  return {
    width: `${canvasWidth * scale}px`,
    height: `${canvasHeight * scale}px`,
  };
}
