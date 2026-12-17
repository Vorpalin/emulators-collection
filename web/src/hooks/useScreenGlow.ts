import { useEffect, useState } from 'react';
import { sampledGlowColor } from '../lib/screenGlow';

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
        const next = sampledGlowColor(context.getImageData(0, 0, 4, 4).data);
        if (next) setColor((current) => (current === next ? current : next));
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
