const en = {
  title: 'PortalByte Origins',
  newGame: (slot: number) => `Slot ${slot}: new game`,
  resumeSlot: (slot: number, found: number) => `Slot ${slot}: continue (${found}/8)`,
  finishedSlot: (slot: number, found: number) => `Slot ${slot}: finished (${found}/8)`,
  erase: (slot: number) => `Erase slot ${slot}`,
  confirmErase: (slot: number) => `Erase slot ${slot}? This cannot be undone.`,
  yes: 'Erase',
  no: 'Cancel',
  pause: 'Paused',
  resume: 'Resume',
  quit: 'Save and quit',
  complete: 'Sector rebooted',
  discoveries: (found: number) => `Discoveries: ${found}/8`,
  archives: 'Archives',
  archiveSlot: (slot: number) => `Slot ${slot}`,
  chooseArchiveSlot: 'Choose a save slot to inspect its archives.',
  archiveEmpty: 'No memories have been recovered in this slot yet.',
  archiveBack: 'Back to archives',
  toTitle: 'Back to title',
  saveFailed: 'The game could not be saved.',
  noStorage: 'Storage is unavailable: progress will be lost when the page closes.',
  startFailed: 'The game could not start.',
  controls: 'Move: A/D or Q/D · Jump: Space · Switch world: E · Restart: R · Pause: Escape',
};

const fr: typeof en = {
  title: 'PortalByte Origins',
  newGame: (slot) => `Emplacement ${slot} : nouvelle partie`,
  resumeSlot: (slot, found) => `Emplacement ${slot} : continuer (${found}/8)`,
  finishedSlot: (slot, found) => `Emplacement ${slot} : terminé (${found}/8)`,
  erase: (slot) => `Effacer l’emplacement ${slot}`,
  confirmErase: (slot) => `Effacer l’emplacement ${slot} ? Cette action est définitive.`,
  yes: 'Effacer',
  no: 'Annuler',
  pause: 'Pause',
  resume: 'Reprendre',
  quit: 'Sauvegarder et quitter',
  complete: 'Secteur redémarré',
  discoveries: (found) => `Découvertes : ${found}/8`,
  archives: 'Archives',
  archiveSlot: (slot) => `Emplacement ${slot}`,
  chooseArchiveSlot: 'Choisissez un emplacement pour consulter ses archives.',
  archiveEmpty: 'Aucun souvenir n’a encore été retrouvé dans cet emplacement.',
  archiveBack: 'Retour aux archives',
  toTitle: 'Retour au titre',
  saveFailed: 'La partie n’a pas pu être sauvegardée.',
  noStorage: 'Stockage indisponible : la progression sera perdue à la fermeture de la page.',
  startFailed: 'La partie n’a pas pu démarrer.',
  controls:
    'Bouger : A/D ou Q/D · Sauter : Espace · Changer de monde : E · Recommencer : R · Pause : Échap',
};

export type Strings = typeof en;

export function stringsFor(language: string): Strings {
  return language.toLowerCase().startsWith('fr') ? fr : en;
}
