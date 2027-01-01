const FRENCH: Record<string, string> = {
  Up: 'Haut',
  Down: 'Bas',
  Left: 'Gauche',
  Right: 'Droite',
};

/** Translates the direction words of an action label. */
export function actionLabel(label: string, language: string): string {
  return language === 'fr' ? (FRENCH[label] ?? label) : label;
}
