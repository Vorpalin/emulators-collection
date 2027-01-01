import { useEffect, useState } from 'react';
import { keyLabelFor } from './keyboardLabels';
export { keyLabelFor } from './keyboardLabels';
export type { LayoutMap } from './keyboardLabels';
import type { LayoutMap } from './keyboardLabels';

/**
 * Represents a keyboard with a layout map.
 * This interface extends the EventTarget and provides a method to get the layout map.
 * @interface KeyboardWithLayout
 * @extends {Partial<EventTarget>}
 */
interface KeyboardWithLayout extends Partial<EventTarget> {
  /**
   * Returns a promise that resolves to the layout map of the keyboard.
   * @returns {Promise<LayoutMap>} A promise that resolves to the layout map.
   */
  getLayoutMap(): Promise<LayoutMap>;
}

/**
 * Returns the keyboard object with layout information if available.
 * @returns {KeyboardWithLayout | undefined} The keyboard object or undefined if not available.
 */
function getKeyboard(): KeyboardWithLayout | undefined {
  return (navigator as Navigator & { keyboard?: KeyboardWithLayout }).keyboard;
}

/**
 * A custom React hook that returns the current keyboard layout map, or null if not available.
 * @returns {LayoutMap | null} The current keyboard layout map or null if not available.
 */
export function useLayoutMap(): LayoutMap | null {
  const [layout, setLayout] = useState<LayoutMap | null>(null);

  useEffect(() => {
    const keyboard = getKeyboard();
    if (!keyboard?.getLayoutMap) return;

    let cancelled = false;
    const load = () => {
      keyboard
        .getLayoutMap()
        .then((map) => {
          if (!cancelled) setLayout(map);
        })
        .catch(() => {});
    };

    load();

    keyboard.addEventListener?.('layoutchange', load);
    window.addEventListener('focus', load);

    return () => {
      cancelled = true;
      keyboard.removeEventListener?.('layoutchange', load);
      window.removeEventListener('focus', load);
    };
  }, []);

  return layout;
}

/**
 * A custom React hook that returns a function to get the human-readable label for a given keyboard code.
 * @returns A function that takes a keyboard code and returns its human-readable label.
 */
export function useKeyLabel(language: 'en' | 'fr' = 'en'): (code: string) => string {
  const layout = useLayoutMap();
  return (code) => keyLabelFor(code, layout, language);
}
