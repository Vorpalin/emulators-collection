import { useEffect } from 'react';
import { integerScaleSize } from '../lib/integerScale';

/** Keep the emulator canvas at an integer pixel scale when the screen allows it. */
export function useIntegerScaleCanvas(
  canvas: HTMLCanvasElement | null,
  enabled: boolean,
): void {
  useEffect(() => {
    if (!canvas) return;
    const screen = canvas.parentElement;
    if (!screen) return;

    const resize = () => {
      if (!enabled || canvas.width <= 0 || canvas.height <= 0) {
        canvas.style.width = '100%';
        canvas.style.height = '100%';
        return;
      }

      const bounds = screen.getBoundingClientRect();
      const size = integerScaleSize(
        bounds.width,
        bounds.height,
        canvas.width,
        canvas.height,
      );
      canvas.style.width = size?.width ?? '100%';
      canvas.style.height = size?.height ?? '100%';
    };

    const resizeObserver = new ResizeObserver(resize);
    const dimensionObserver = new MutationObserver(resize);
    resizeObserver.observe(screen);
    dimensionObserver.observe(canvas, {
      attributes: true,
      attributeFilter: ['width', 'height'],
    });
    resize();

    return () => {
      resizeObserver.disconnect();
      dimensionObserver.disconnect();
    };
  }, [canvas, enabled]);
}
