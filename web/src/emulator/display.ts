/**
 * Pure helpers shared by the multi-display renderer and its Node.js tests.
 */

export interface FramebufferLayout {
  width: number;
  height: number;
  strideBytes: number;
}

/** Maps a pointer position from a canvas CSS rectangle into native display pixels. */
export function mapPointerCoordinates(
  clientX: number,
  clientY: number,
  rect: { left: number; top: number; width: number; height: number },
  display: Pick<FramebufferLayout, 'width' | 'height'>,
): { x: number; y: number } | null {
  if (rect.width <= 0 || rect.height <= 0 || display.width <= 0 || display.height <= 0) {
    return null;
  }

  return {
    x: Math.max(
      0,
      Math.min(display.width - 1, Math.floor(((clientX - rect.left) * display.width) / rect.width)),
    ),
    y: Math.max(
      0,
      Math.min(
        display.height - 1,
        Math.floor(((clientY - rect.top) * display.height) / rect.height),
      ),
    ),
  };
}

/**
 * Copies a possibly padded RGBA framebuffer into a tightly packed ImageData-like
 * destination. Returns false when the supplied layout or buffers are invalid.
 */
export function copyRgbaFramebuffer(
  source: Uint8Array,
  destination: Uint8ClampedArray,
  layout: FramebufferLayout,
): boolean {
  const { width, height, strideBytes } = layout;
  const rowBytes = width * 4;
  const stride = strideBytes || rowBytes;
  if (
    !Number.isInteger(width) ||
    !Number.isInteger(height) ||
    width <= 0 ||
    height <= 0 ||
    !Number.isInteger(stride) ||
    stride < rowBytes ||
    source.byteLength < stride * height ||
    destination.length < rowBytes * height
  ) {
    return false;
  }

  for (let y = 0; y < height; y++) {
    destination.set(source.subarray(y * stride, y * stride + rowBytes), y * rowBytes);
  }
  return true;
}
