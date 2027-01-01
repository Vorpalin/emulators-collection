export type LayoutMap = ReadonlyMap<string, string>;

const SPECIAL_NAMES: Record<string, string> = {
  ArrowUp: '↑',
  ArrowDown: '↓',
  ArrowLeft: '←',
  ArrowRight: '→',
  Space: 'Space',
  Enter: 'Enter',
  Backspace: 'Backspace',
  Tab: 'Tab',
  ShiftLeft: 'Shift left',
  ShiftRight: 'Shift right',
  ControlLeft: 'Ctrl left',
  ControlRight: 'Ctrl right',
  AltLeft: 'Alt left',
  AltRight: 'Alt right',
};

const FRENCH_SPECIAL_NAMES: Record<string, string> = {
  Space: 'Espace',
  Enter: 'Entrée',
  Backspace: 'Retour arrière',
  Tab: 'Tabulation',
  ShiftLeft: 'Maj gauche',
  ShiftRight: 'Maj droite',
  ControlLeft: 'Ctrl gauche',
  ControlRight: 'Ctrl droite',
  AltLeft: 'Alt gauche',
  AltRight: 'Alt droite',
};

/** Returns a readable keyboard label using the active physical layout when available. */
export function keyLabelFor(
  code: string,
  layout: LayoutMap | null,
  language: 'en' | 'fr' = 'en',
): string {
  if (SPECIAL_NAMES[code]) {
    return language === 'fr'
      ? (FRENCH_SPECIAL_NAMES[code] ?? SPECIAL_NAMES[code])
      : SPECIAL_NAMES[code];
  }
  const printed = layout?.get(code);
  if (printed) return printed.length === 1 ? printed.toUpperCase() : printed;
  if (code.startsWith('Key')) return code.slice(3);
  if (code.startsWith('Digit')) return code.slice(5);
  if (code.startsWith('Numpad')) return `Num ${code.slice(6)}`;
  return code;
}
