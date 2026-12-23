/** Lazily loaded game factories, so that no game code is downloaded before launch. */
export interface GameRegistry<Factory> {
  register(gameId: string, load: () => Promise<Factory>): void;
  get(gameId: string): Promise<Factory | undefined>;
  list(): string[];
}

export function createGameRegistry<Factory>(): GameRegistry<Factory> {
  const loaders = new Map<string, () => Promise<Factory>>();

  return {
    register(gameId, load) {
      if (loaders.has(gameId)) throw new Error(`Game already registered: ${gameId}`);
      loaders.set(gameId, load);
    },
    async get(gameId) {
      return loaders.get(gameId)?.();
    },
    list: () => [...loaders.keys()],
  };
}
