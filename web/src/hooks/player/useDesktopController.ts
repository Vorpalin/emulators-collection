import { useEffect, useRef, useState } from 'react';
import type { Game } from '../../types';
import type { useSettings } from '../useSettings';
import type { PlayerStatus } from './useGameLoader';

interface Options {
  gameId: string | undefined;
  game: Game | null;
  status: PlayerStatus;
  paused: boolean;
  isTouch: boolean;
  bindingsFor: ReturnType<typeof useSettings>['bindingsFor'];
  pressAction: (actionId: string, pressed: boolean) => void;
}

/** State of the on-screen desktop controller, mirroring physical keyboard input. */
export function useDesktopController({
  gameId,
  game,
  status,
  paused,
  isTouch,
  bindingsFor,
  pressAction,
}: Options) {
  const [desktopControllerOpen, setDesktopControllerOpen] = useState(false);
  const [desktopPressedActions, setDesktopPressedActions] = useState<string[]>([]);
  const [desktopKeyboardActions, setDesktopKeyboardActions] = useState<string[]>([]);
  const desktopPhysicalKeysRef = useRef<Set<string>>(new Set());

  useEffect(() => {
    if (status === 'playing' && !paused) return;
    setDesktopPressedActions([]);
    setDesktopKeyboardActions([]);
    desktopPhysicalKeysRef.current.clear();
  }, [status, paused, gameId]);

  // Mirror physical keyboard input in the on-screen controller. The emulator
  // session handles the actual game input; this effect only drives the UI.
  useEffect(() => {
    if (!desktopControllerOpen || isTouch || status !== 'playing' || paused || !game) {
      desktopPhysicalKeysRef.current.clear();
      setDesktopKeyboardActions([]);
      return;
    }

    const systemId = game.system;
    const bindings = bindingsFor(systemId);
    const updateActiveActions = () => {
      const pressedKeys = desktopPhysicalKeysRef.current;
      const active = Object.entries(bindings)
        .filter(([, keys]) => keys.some((code) => pressedKeys.has(code)))
        .map(([actionId]) => actionId);
      setDesktopKeyboardActions((current) =>
        current.length === active.length &&
        current.every((action, index) => action === active[index])
          ? current
          : active,
      );
    };

    const onKeyDown = (event: KeyboardEvent) => {
      if (event.code === '' || event.repeat) return;
      if (
        event.target instanceof Element &&
        event.target.closest('input, select, textarea, button, [contenteditable="true"]')
      ) {
        return;
      }
      desktopPhysicalKeysRef.current.add(event.code);
      updateActiveActions();
    };

    const onKeyUp = (event: KeyboardEvent) => {
      desktopPhysicalKeysRef.current.delete(event.code);
      updateActiveActions();
    };

    const releasePhysicalKeys = () => {
      desktopPhysicalKeysRef.current.clear();
      setDesktopKeyboardActions([]);
    };

    window.addEventListener('keydown', onKeyDown);
    window.addEventListener('keyup', onKeyUp);
    window.addEventListener('blur', releasePhysicalKeys);
    document.addEventListener('visibilitychange', releasePhysicalKeys);

    return () => {
      window.removeEventListener('keydown', onKeyDown);
      window.removeEventListener('keyup', onKeyUp);
      window.removeEventListener('blur', releasePhysicalKeys);
      document.removeEventListener('visibilitychange', releasePhysicalKeys);
      releasePhysicalKeys();
    };
  }, [status, paused, game?.system, game, desktopControllerOpen, isTouch, bindingsFor]);

  return {
    open: desktopControllerOpen,
    toggle: () => setDesktopControllerOpen((open) => !open),
    activeActions: [...new Set([...desktopPressedActions, ...desktopKeyboardActions])],
    press: (actionId: string) => {
      setDesktopPressedActions((current) =>
        current.includes(actionId) ? current : [...current, actionId],
      );
      pressAction(actionId, true);
    },
    release: (actionId: string) => {
      setDesktopPressedActions((current) => current.filter((id) => id !== actionId));
      pressAction(actionId, false);
    },
  };
}
