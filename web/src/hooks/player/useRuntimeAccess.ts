import { useLayoutEffect, useRef, useState, type RefObject } from 'react';
import { BrowserRuntimeConnection } from '../../emulator/browserRuntimeConnection';
import type { EmulatorSession } from '../../emulator/session';
import { SYSTEMS } from '../../emulator/systems';
import type { ControlLease } from '../../emulator/protocol';
import type { Game } from '../../types';

interface Options {
  gameId: string | undefined;
  game: Game | null;
  playing: boolean;
  sessionRef: RefObject<EmulatorSession | null>;
  setError: (error: string | null) => void;
  setMessage: (message: string | null) => void;
}

/** Manages the optional remote (MCP) access to the running session. */
export function useRuntimeAccess({
  gameId,
  game,
  playing,
  sessionRef,
  setError,
  setMessage: setStateMessage,
}: Options) {
  const runtimeConnectionRef = useRef<BrowserRuntimeConnection | null>(null);
  const [runtimeEnabled, setRuntimeEnabled] = useState(false);
  const [runtimeConnecting, setRuntimeConnecting] = useState(false);
  const [agentLease, setAgentLease] = useState<ControlLease | null>(null);
  const [revokingLease, setRevokingLease] = useState(false);
  const [runtimeSessionId, setRuntimeSessionId] = useState<string | null>(null);
  const [sessionIdCopied, setSessionIdCopied] = useState(false);

  // Layout cleanup: the connection must close before the emulator session is destroyed.
  useLayoutEffect(
    () => () => {
      void runtimeConnectionRef.current?.close();
      runtimeConnectionRef.current = null;
      setRuntimeEnabled(false);
      setRuntimeConnecting(false);
      setAgentLease(null);
      setRuntimeSessionId(null);
    },
    [gameId],
  );

  const toggleRuntimeAccess = async () => {
    const current = runtimeConnectionRef.current;
    if (current) {
      runtimeConnectionRef.current = null;
      setRuntimeEnabled(false);
      setRuntimeConnecting(false);
      setAgentLease(null);
      setRuntimeSessionId(null);
      await current.close();
      return;
    }
    if (!game || !sessionRef.current || !playing) return;

    const activeSession = sessionRef.current;
    const activeSystem = SYSTEMS[game.system];
    if (!activeSystem) return;

    const connection = new BrowserRuntimeConnection({
      session: activeSession,
      systemId: game.system,
      actions: new Set(activeSystem.actions.map((action) => action.id)),
      onStateChange: (state) => {
        if (runtimeConnectionRef.current !== connection) return;
        setRuntimeEnabled(state === 'connected');
        if (state === 'connected') setRuntimeSessionId(connection.currentSessionId);
        if (state === 'disconnected') {
          setRuntimeConnecting(false);
          setAgentLease(null);
          setRuntimeSessionId(null);
          runtimeConnectionRef.current = null;
        }
      },
      onLeaseChange: (lease) => {
        if (runtimeConnectionRef.current === connection) setAgentLease(lease);
      },
      onError: (runtimeError) => {
        if (runtimeConnectionRef.current === connection) {
          setError(runtimeError.message);
        }
      },
    });

    runtimeConnectionRef.current = connection;
    setRuntimeConnecting(true);
    setStateMessage(null);
    try {
      await connection.connect();
      if (runtimeConnectionRef.current === connection) setRuntimeEnabled(true);
    } catch (runtimeError) {
      if (runtimeConnectionRef.current === connection) {
        runtimeConnectionRef.current = null;
        setRuntimeEnabled(false);
        setError(runtimeError instanceof Error ? runtimeError.message : String(runtimeError));
      }
    } finally {
      if (runtimeConnectionRef.current === connection) setRuntimeConnecting(false);
    }
  };

  const copySessionId = async () => {
    if (!runtimeSessionId) return;
    try {
      await navigator.clipboard.writeText(runtimeSessionId);
      setSessionIdCopied(true);
      window.setTimeout(() => setSessionIdCopied(false), 2000);
    } catch {
      // Clipboard access can be denied; the ID stays visible and selectable.
    }
  };

  const revokeAgentControl = async () => {
    const current = runtimeConnectionRef.current;
    if (!current || revokingLease) return;
    setRevokingLease(true);
    try {
      await current.revokeLease();
    } catch (revokeError) {
      setError(revokeError instanceof Error ? revokeError.message : String(revokeError));
    } finally {
      setRevokingLease(false);
    }
  };

  return {
    runtimeEnabled,
    runtimeConnecting,
    runtimeSessionId,
    sessionIdCopied,
    agentLease,
    revokingLease,
    toggleRuntimeAccess,
    copySessionId,
    revokeAgentControl,
  };
}
