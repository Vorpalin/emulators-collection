const THUMBNAIL_WIDTH = 160;

/** Downscales the current game frame to a small PNG data URL, or null if impossible. */
export function captureThumbnail(source: HTMLCanvasElement | null): string | null {
  if (!source?.width || !source.height) return null;
  try {
    const canvas = document.createElement('canvas');
    canvas.width = Math.min(THUMBNAIL_WIDTH, source.width);
    canvas.height = Math.max(1, Math.round((canvas.width * source.height) / source.width));
    const context = canvas.getContext('2d');
    if (!context) return null;
    context.imageSmoothingEnabled = false;
    context.drawImage(source, 0, 0, canvas.width, canvas.height);
    return canvas.toDataURL('image/png');
  } catch {
    // A thumbnail is optional: never block the save itself.
    return null;
  }
}
