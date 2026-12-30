export interface ArchiveEntry {
  id: string;
  title: string;
  body: string;
}

type LocalizedEntry = Omit<ArchiveEntry, 'id'>;

const ENTRIES: Record<string, { en: LocalizedEntry; fr: LocalizedEntry }> = {
  'fragment-1': {
    en: {
      title: 'A signal in the dust',
      body: 'The first boot log is incomplete. Someone left the system running, but no operator has answered in a very long time.',
    },
    fr: {
      title: 'Un signal dans la poussière',
      body: 'Le premier journal de démarrage est incomplet. Quelqu’un a laissé le système actif, mais aucun opérateur n’a répondu depuis très longtemps.',
    },
  },
  'fragment-2': {
    en: {
      title: 'The dormant protocol',
      body: 'The dormant layer was not designed to be empty. It is a safe copy, preserved for a system that no longer remembers what it was protecting.',
    },
    fr: {
      title: 'Le protocole dormant',
      body: 'La couche dormante n’a pas été conçue pour être vide. C’est une copie de secours, conservée pour un système qui ne se souvient plus de ce qu’il protégeait.',
    },
  },
  'anomaly-1': {
    en: {
      title: 'Unregistered echo',
      body: 'A response appears in the diagnostics, one cycle before the request. The source is listed as: inside the system.',
    },
    fr: {
      title: 'Écho non répertorié',
      body: 'Une réponse apparaît dans les diagnostics, un cycle avant la requête. La source indiquée est : à l’intérieur du système.',
    },
  },
  'fragment-3': {
    en: {
      title: 'A world asleep',
      body: 'The awake layer is still there, beneath the silence. Its structures are waiting for a signal strong enough to bring them back.',
    },
    fr: {
      title: 'Un monde endormi',
      body: 'La couche éveillée est toujours là, sous le silence. Ses structures attendent un signal assez puissant pour les ramener.',
    },
  },
  'fragment-4': {
    en: {
      title: 'Memory is not data',
      body: 'A fragment can be copied. A memory cannot. The distinction was removed from the system documentation, but not from this record.',
    },
    fr: {
      title: 'La mémoire n’est pas une donnée',
      body: 'Un fragment peut être copié. Un souvenir, non. Cette distinction a disparu de la documentation du système, mais pas de cet enregistrement.',
    },
  },
  'anomaly-2': {
    en: {
      title: 'The second voice',
      body: 'The echo has changed. It no longer repeats the signal. It is trying to complete it.',
    },
    fr: {
      title: 'La seconde voix',
      body: 'L’écho a changé. Il ne répète plus le signal. Il essaie de le compléter.',
    },
  },
  'fragment-5': {
    en: {
      title: 'A path forward',
      body: 'The two layers were never enemies. They are two states of the same place, and the way forward exists only between them.',
    },
    fr: {
      title: 'Un chemin possible',
      body: 'Les deux couches n’ont jamais été ennemies. Ce sont deux états d’un même lieu, et la suite n’existe qu’entre les deux.',
    },
  },
  'anomaly-3': {
    en: {
      title: 'Origin unknown',
      body: 'Final diagnostic: the system is responding. Identity of the signal remains unknown. A new process has started.',
    },
    fr: {
      title: 'Origine inconnue',
      body: 'Diagnostic final : le système répond. L’identité du signal reste inconnue. Un nouveau processus vient de démarrer.',
    },
  },
};

export function archiveEntries(found: readonly string[], language: string): ArchiveEntry[] {
  const locale = language.toLowerCase().startsWith('fr') ? 'fr' : 'en';
  return found.flatMap((id) => {
    const entry = ENTRIES[id];
    return entry ? [{ id, ...entry[locale] }] : [];
  });
}
