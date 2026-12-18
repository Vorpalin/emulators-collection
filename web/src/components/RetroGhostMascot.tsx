import { useEffect, useState } from 'react';
import './RetroGhostMascot.css';

type MascotVariant = 'hero' | 'logo' | 'companion';
type MascotReaction = 'idle' | 'happy' | 'teleport';

/**
 * Digital Spirit mascot.
 *
 * The approved master SVG is the single source of truth for the character's
 * silhouette, proportions, palette, and default expression. Motion is kept
 * on the surrounding HTML layer so the SVG remains reusable and crisp.
 */
export default function RetroGhostMascot({
  variant = 'hero',
  animated = variant === 'hero',
}: {
  variant?: MascotVariant;
  animated?: boolean;
}) {
  const [reducedMotion, setReducedMotion] = useState(
    () =>
      typeof window !== 'undefined' &&
      (window.matchMedia?.('(prefers-reduced-motion: reduce)').matches ?? false),
  );
  const [reaction, setReaction] = useState<MascotReaction>('idle');
  const motionEnabled = animated && !reducedMotion;

  useEffect(() => {
    const media = window.matchMedia?.('(prefers-reduced-motion: reduce)');
    if (!media) return;

    const update = (event: MediaQueryListEvent) => setReducedMotion(event.matches);
    setReducedMotion(media.matches);
    media.addEventListener('change', update);
    return () => media.removeEventListener('change', update);
  }, []);

  useEffect(() => {
    if (!motionEnabled || variant === 'logo') {
      setReaction('idle');
      return;
    }

    let timeout: number;
    let cancelled = false;

    const scheduleReaction = () => {
      timeout = window.setTimeout(() => {
        if (cancelled) return;
        setReaction('happy');
        timeout = window.setTimeout(() => {
          if (cancelled) return;
          setReaction('idle');
          timeout = window.setTimeout(() => {
            if (cancelled) return;
            setReaction('teleport');
            timeout = window.setTimeout(() => {
              if (cancelled) return;
              setReaction('idle');
              scheduleReaction();
            }, 900);
          }, 12000);
        }, 1250);
      }, 9000);
    };

    scheduleReaction();
    return () => {
      cancelled = true;
      window.clearTimeout(timeout);
    };
  }, [motionEnabled, variant]);

  return (
    <div
      className={`arcade-mascot arcade-mascot--${variant} arcade-mascot--${reaction}${motionEnabled ? '' : ' arcade-mascot--static'}`}
      aria-hidden="true"
    >
      <div className="arcade-mascot-aura" />
      <div className="arcade-mascot-stage">
        <img
          className="arcade-mascot-art"
          src={`${import.meta.env.BASE_URL}brand/mascot/mascot-master.svg`}
          alt=""
          draggable={false}
        />
        <span className="arcade-mascot-blink" />
      </div>
    </div>
  );
}
