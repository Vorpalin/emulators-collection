import { useEffect, useState } from 'react';

/** Sample a tiny area of the emulator canvas to derive its ambient glow color. */
export function useScreenGlow(
  canvas: HTMLCanvasElement | null,
  enabled: boolean,
  active: boolean,
): string {
  const [color, setColor] = useState('rgba(80, 220, 160, .3)');

  useEffect(() => {
    if (!active || !enabled || !canvas) return;
    const sampleCanvas = document.createElement('canvas');
    sampleCanvas.width = sampleCanvas.height = 4;
    const context = sampleCanvas.getContext('2d', { willReadFrequently: true });
    if (!context) return;

    const sample = () => {
      if (canvas.width === 0 || canvas.height === 0) return;
      try {
        context.drawImage(canvas, 0, 0, 4, 4);
        const pixels = context.getImageData(0, 0, 4, 4).data;
        let red = 0;
        let green = 0;
        let blue = 0;
        let count = 0;
        for (let i = 0; i < pixels.length; i += 4) {
          if (pixels[i + 3] === 0) continue;
          red += pixels[i];
          green += pixels[i + 1];
          blue += pixels[i + 2];
          count++;
        }
        if (count) {
          const next = `rgba(${Math.round(red / count)}, ${Math.round(green / count)}, ${Math.round(blue / count)}, .38)`;
          setColor((current) => (current === next ? current : next));
        }
      } catch {
        // Canvas sampling may be unavailable in some browsers.
      }
    };

    sample();
    const interval = window.setInterval(sample, 700);
    return () => window.clearInterval(interval);
  }, [canvas, enabled, active]);

  return color;
}
