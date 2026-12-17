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

/** Returns a readable keyboard label using the active physical layout when available. */
export function keyLabelFor(code: string, layout: LayoutMap | null): string {
  if (SPECIAL_NAMES[code]) return SPECIAL_NAMES[code];
  const printed = layout?.get(code);
  if (printed) return printed.length === 1 ? printed.toUpperCase() : printed;
  if (code.startsWith('Key')) return code.slice(3);
  if (code.startsWith('Digit')) return code.slice(5);
  if (code.startsWith('Numpad')) return `Num ${code.slice(6)}`;
  return code;
}
