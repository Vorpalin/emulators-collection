import {
  useCallback,
  useEffect,
  useRef,
  useState,
  type ChangeEvent,
  type KeyboardEvent as ReactKeyboardEvent,
} from 'react';
import { Gamepad2, RotateCcw, Keyboard, CheckCircle2, AlertCircle, Plus, X } from 'lucide-react';
import { useSettings } from '../hooks/useSettings';
import { SYSTEM_LIST, SYSTEMS, type SystemId } from '../emulator/systems';
import { useKeyLabel } from '../emulator/keyboardLayout';
import { useI18n } from '../i18n/I18nProvider';
import ControllerLayout from '../components/ControllerLayout';

interface ListeningTarget {
  actionId: string;
  index: number | null;
}

export default function ControlsPage() {
  const { settings, loading, update, bindingsFor, defaultsFor } = useSettings();
  const keyLabel = useKeyLabel();
  const { t } = useI18n();
  const [systemId, setSystemId] = useState<SystemId>('gameboy');
  const [listening, setListening] = useState<ListeningTarget | null>(null);
  const [saveError, setSaveError] = useState<string | null>(null);
  const [saving, setSaving] = useState(false);
  const [saved, setSaved] = useState(false);
  const [saveNotice, setSaveNotice] = useState<string | null>(null);
  const [testedKeys, setTestedKeys] = useState<string[]>([]);
  const [simulatedActions, setSimulatedActions] = useState<string[]>([]);
  const importInput = useRef<HTMLInputElement>(null);

  const exportBindings = () => {
    const payload = JSON.stringify({ version: 1, system: systemId, bindings }, null, 2);
    const url = URL.createObjectURL(new Blob([payload], { type: 'application/json' }));
    const anchor = document.createElement('a');
    anchor.href = url;
    anchor.download = 'emulators-collection-' + systemId + '-controls.json';
    anchor.click();
    window.setTimeout(() => URL.revokeObjectURL(url), 0);
  };

  const importBindings = async (event: ChangeEvent<HTMLInputElement>) => {
    const file = event.target.files?.[0];
    event.target.value = '';
    if (!file) return;
    try {
      const parsed: unknown = JSON.parse(await file.text());
      if (!parsed || typeof parsed !== 'object') throw new Error('Invalid JSON object.');
      const candidate = parsed as { bindings?: unknown; system?: unknown };
      if (candidate.system !== undefined && candidate.system !== systemId) {
        throw new Error(
          'This file contains controls for ' + String(candidate.system) + ', not ' + systemId + '.',
        );
      }
      const raw = candidate.bindings ?? parsed;
      if (!raw || typeof raw !== 'object' || Array.isArray(raw))
        throw new Error('Invalid bindings object.');
      const next: Record<string, string[]> = {};
      for (const action of system.actions) {
        const value = (raw as Record<string, unknown>)[action.id];
        if (value === undefined) continue;
        const codes = Array.isArray(value) ? value : [value];
        if (!codes.every((code) => typeof code === 'string' && code.length > 0)) {
          throw new Error('Invalid key binding for ' + action.id + '.');
        }
        const uniqueCodes = [...new Set(codes as string[])];
        for (const code of uniqueCodes) {
          const owner = Object.entries(next).find(([, assigned]) => assigned.includes(code));
          if (owner) {
            const ownerLabel =
              system.actions.find((item) => item.id === owner[0])?.label ?? owner[0];
            throw new Error(t('keyAlreadyAssigned', { key: keyLabel(code), action: ownerLabel }));
          }
        }
        next[action.id] = uniqueCodes;
      }
      if (Object.keys(next).length === 0)
        throw new Error('No bindings for this system were found.');

      const complete = { ...defaultsFor(systemId), ...next };
      const owners = new Map<string, string>();
      for (const action of system.actions) {
        for (const code of complete[action.id] ?? []) {
          const owner = owners.get(code);
          if (owner) {
            const ownerLabel = system.actions.find((item) => item.id === owner)?.label ?? owner;
            throw new Error(t('keyAlreadyAssigned', { key: keyLabel(code), action: ownerLabel }));
          }
          owners.set(code, action.id);
        }
      }
      await save(complete);
      setSaveNotice(null);
    } catch (error) {
      setSaveError(error instanceof Error ? error.message : String(error));
    }
  };

  const findActionForCode = (code: string) =>
    system.actions.find((action) => (bindings[action.id] ?? []).includes(code));

  const handleTestKeyDown = (event: ReactKeyboardEvent<HTMLDivElement>) => {
    const action = findActionForCode(event.code);
    if (!action) return;
    event.preventDefault();
    if (!event.repeat) {
      setTestedKeys((current) =>
        current.includes(event.code) ? current : [...current, event.code],
      );
    }
  };

  const handleTestKeyUp = (event: ReactKeyboardEvent<HTMLDivElement>) => {
    const action = findActionForCode(event.code);
    if (!action) return;
    event.preventDefault();
    setTestedKeys((current) => current.filter((code) => code !== event.code));
  };

  const system = SYSTEMS[systemId];
  const bindings = bindingsFor(systemId);

  const save = useCallback(
    async (next: Record<string, string[]>) => {
      setSaveError(null);
      setSaved(false);
      setSaving(true);
      try {
        await update({ key_bindings: { ...settings.key_bindings, [systemId]: next } });
        setSaved(true);
      } catch (err) {
        setSaveError(err instanceof Error ? err.message : String(err));
      } finally {
        setSaving(false);
      }
    },
    [settings.key_bindings, systemId, update],
  );

  useEffect(() => {
    if (!listening) return;
    const onKey = (event: KeyboardEvent) => {
      if (event.code === 'Escape') {
        event.preventDefault();
        event.stopPropagation();
        setListening(null);
        return;
      }

      const modifierKeys = [
        'ShiftLeft',
        'ShiftRight',
        'ControlLeft',
        'ControlRight',
        'AltLeft',
        'AltRight',
        'MetaLeft',
        'MetaRight',
      ];
      if (event.code === 'Tab' || modifierKeys.includes(event.code)) return;

      event.preventDefault();
      event.stopPropagation();

      const next = Object.fromEntries(
        Object.entries(bindings).map(([id, codes]) => [id, [...codes]]),
      ) as Record<string, string[]>;
      const { actionId, index } = listening;
      const duplicate = Object.entries(next).some(
        ([id, codes]) =>
          codes.includes(event.code) &&
          (id !== actionId || index === null || codes.indexOf(event.code) !== index),
      );

      if (duplicate) {
        const owner = system.actions.find(
          (action) => next[action.id]?.includes(event.code) && action.id !== actionId,
        );
        setSaveNotice(
          t('keyAlreadyAssigned', {
            key: keyLabel(event.code),
            action: owner?.label ?? t('sameAction'),
          }),
        );
        return;
      }

      const current = next[actionId] ?? [];
      if (index === null) current.push(event.code);
      else current[index] = event.code;
      next[actionId] = [...new Set(current)];
      setSaveNotice(null);
      void save(next);
      setListening(null);
    };
    window.addEventListener('keydown', onKey, true);
    return () => window.removeEventListener('keydown', onKey, true);
  }, [listening, bindings, system.actions, keyLabel, save, t]);

  const systemButton = (active: boolean) =>
    `rounded-xl px-4 py-2.5 text-sm font-semibold whitespace-nowrap transition focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 ${
      active
        ? 'bg-amber-400 text-slate-950 shadow-lg shadow-amber-500/15'
        : 'border border-slate-800 bg-slate-900 text-slate-400 hover:border-slate-700 hover:text-white'
    }`;

  return (
    <div className="mx-auto max-w-4xl space-y-7" data-arcade-system={systemId}>
      <header className="arcade-page-heading relative overflow-hidden rounded-3xl border border-slate-800 bg-slate-900/70 p-6 sm:p-8">
        <div className="pointer-events-none absolute -right-16 -top-20 h-56 w-56 rounded-full bg-teal-500/10 blur-3xl" />
        <div className="relative flex items-start gap-4">
          <div className="rounded-2xl bg-teal-500/10 p-3 text-teal-300 ring-1 ring-teal-400/20">
            <Gamepad2 className="h-6 w-6" />
          </div>
          <div>
            <p className="text-xs font-semibold uppercase tracking-[0.18em] text-teal-300">
              {t('personalSetup')}
            </p>
            <h1 className="mt-1 text-3xl font-bold tracking-tight text-white">{t('controls')}</h1>
            <p className="mt-2 max-w-xl text-sm leading-6 text-slate-400">
              {t('controlsDescription')}
            </p>
          </div>
        </div>
      </header>

      {saveError && (
        <div
          role="alert"
          className="flex items-center gap-2 rounded-xl border border-rose-500/30 bg-rose-500/10 p-3 text-sm text-rose-300"
        >
          <AlertCircle className="h-4 w-4" />
          {saveError}
        </div>
      )}

      <section className="space-y-3">
        <h2 className="text-sm font-semibold uppercase tracking-wider text-slate-400">
          {t('chooseSystem')}
        </h2>
        <div
          className="flex gap-2 overflow-x-auto pb-1"
          role="group"
          aria-label={t('chooseSystem')}
        >
          {SYSTEM_LIST.map((item) => (
            <button
              key={item.id}
              type="button"
              onClick={() => {
                setSystemId(item.id);
                setListening(null);
                setTestedKeys([]);
                setSimulatedActions([]);
                setSaveError(null);
                setSaved(false);
                setSaveNotice(null);
              }}
              aria-pressed={systemId === item.id}
              className={systemButton(systemId === item.id)}
            >
              {item.label}
            </button>
          ))}
        </div>
      </section>

      <div
        tabIndex={0}
        role="group"
        aria-label={t('testKeyboard')}
        className="rounded-2xl focus:outline-none focus-visible:ring-2 focus-visible:ring-amber-400/70"
        onPointerDownCapture={(event) => {
          if (event.button === 0) event.currentTarget.focus();
        }}
        onKeyDown={handleTestKeyDown}
        onKeyUp={handleTestKeyUp}
        onBlur={(event) => {
          if (!event.currentTarget.contains(event.relatedTarget as Node | null)) {
            setTestedKeys([]);
            setSimulatedActions([]);
          }
        }}
      >
        <ControllerLayout
          system={system}
          bindings={bindings}
          keyLabel={keyLabel}
          title={t('testKeyboard')}
          hint={t('pressKeysToTest')}
          pressedLabel={t('controllerPressed')}
          layoutLabel={t('controllerKeyboardLayout')}
          activeActions={[
            ...system.actions
              .filter((action) =>
                (bindings[action.id] ?? []).some((code) => testedKeys.includes(code)),
              )
              .map((action) => action.id),
            ...simulatedActions,
          ]}
          onActionPress={(actionId) =>
            setSimulatedActions((current) =>
              current.includes(actionId) ? current : [...current, actionId],
            )
          }
          onActionRelease={(actionId) =>
            setSimulatedActions((current) => current.filter((id) => id !== actionId))
          }
        />
      </div>

      <section className="overflow-hidden rounded-2xl border border-slate-800 bg-slate-900/60">
        <div className="flex flex-col gap-3 border-b border-slate-800 p-5 sm:flex-row sm:items-center sm:justify-between">
          <div>
            <h2 className="font-semibold text-white">
              {system.label} {t('keyboardLayout')}
            </h2>
            <p className="mt-1 text-xs text-slate-400">
              {system.actions.length} {t('actions')} · {t('multipleKeysHint')}
            </p>
          </div>
          <div className="flex flex-wrap gap-2">
            <button
              type="button"
              onClick={exportBindings}
              className="rounded-xl border border-slate-700 bg-slate-950 px-3 py-2 text-xs font-semibold text-slate-300 hover:border-slate-600 hover:text-white"
            >
              {t('exportBindings')}
            </button>
            <button
              type="button"
              onClick={() => importInput.current?.click()}
              className="rounded-xl border border-slate-700 bg-slate-950 px-3 py-2 text-xs font-semibold text-slate-300 hover:border-slate-600 hover:text-white"
            >
              {t('importBindings')}
            </button>
            <input
              ref={importInput}
              type="file"
              aria-label={t('importBindings')}
              accept="application/json,.json"
              onChange={(event) => void importBindings(event)}
              className="hidden"
            />
            <button
              type="button"
              disabled={loading || saving}
              onClick={() => {
                setListening(null);
                void save(defaultsFor(systemId));
              }}
              className="inline-flex items-center justify-center gap-2 rounded-xl border border-slate-800 bg-slate-950 px-3.5 py-2 text-xs font-semibold text-slate-300 transition hover:border-slate-700 hover:text-white disabled:opacity-50"
            >
              <RotateCcw className="h-3.5 w-3.5" />
              {t('restoreDefaults')}
            </button>
          </div>
        </div>

        {listening && (
          <div
            role="status"
            className="mx-5 mt-5 flex items-center gap-3 rounded-xl border border-amber-400/30 bg-amber-400/10 p-3.5 text-sm text-amber-200"
          >
            <span className="relative flex h-2.5 w-2.5">
              <span className="absolute inline-flex h-full w-full motion-safe:animate-ping rounded-full bg-amber-400 opacity-75" />
              <span className="relative inline-flex h-2.5 w-2.5 rounded-full bg-amber-400" />
            </span>
            {t('pressKeyFor')}{' '}
            <strong>
              {system.actions.find((action) => action.id === listening.actionId)?.label}
            </strong>
            . {t('escapeCancels')}
          </div>
        )}

        <div className={`grid gap-2 p-5 ${system.actions.length > 8 ? 'sm:grid-cols-2' : ''}`}>
          {system.actions.map((action) => {
            const codes = bindings[action.id] ?? [];
            return (
              <div
                key={action.id}
                className="flex items-center justify-between gap-3 rounded-xl border border-slate-800 bg-slate-950/60 p-3"
              >
                <div className="flex min-w-0 items-center gap-3">
                  <div className="flex h-8 w-8 shrink-0 items-center justify-center rounded-lg bg-slate-900 text-slate-400">
                    <Keyboard className="h-4 w-4" />
                  </div>
                  <span className="truncate text-sm font-medium text-slate-300">
                    {action.label}
                  </span>
                </div>
                <div className="flex flex-wrap items-center justify-end gap-1.5">
                  {codes.map((code, index) => {
                    const active = listening?.actionId === action.id && listening.index === index;
                    return (
                      <span key={`${code}-${index}`} className="inline-flex items-center gap-0.5">
                        <button
                          type="button"
                          disabled={loading || saving}
                          title={code}
                          aria-label={t('remapKey', { action: action.label })}
                          aria-pressed={active}
                          onClick={() => {
                            setListening({ actionId: action.id, index });
                            setSaveError(null);
                            setSaved(false);
                            setSaveNotice(null);
                          }}
                          className={`min-w-[34px] rounded-lg border px-2 py-2 font-mono text-xs font-semibold transition focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 disabled:opacity-50 ${active ? 'border-amber-300 bg-amber-400 text-slate-950' : 'border-slate-700 bg-slate-800 text-amber-300 hover:border-amber-400/40 hover:bg-slate-700'}`}
                        >
                          {keyLabel(code)}
                        </button>
                        {codes.length > 1 && (
                          <button
                            type="button"
                            disabled={loading || saving}
                            title={t('removeKey')}
                            aria-label={t('removeKey')}
                            onClick={() => {
                              const next = {
                                ...bindings,
                                [action.id]: codes.filter((_, i) => i !== index),
                              };
                              void save(next);
                            }}
                            className="rounded p-1 text-slate-500 hover:bg-slate-800 hover:text-rose-300 disabled:opacity-50"
                          >
                            <X className="h-3 w-3" />
                          </button>
                        )}
                      </span>
                    );
                  })}
                  <button
                    type="button"
                    disabled={loading || saving}
                    title={t('addKey')}
                    aria-label={t('addKey')}
                    onClick={() => {
                      setListening({ actionId: action.id, index: null });
                      setSaveError(null);
                      setSaved(false);
                      setSaveNotice(null);
                    }}
                    className="rounded-lg border border-dashed border-slate-700 p-2 text-slate-400 hover:border-amber-400/50 hover:text-amber-300 disabled:opacity-50"
                  >
                    <Plus className="h-3.5 w-3.5" />
                  </button>
                </div>
              </div>
            );
          })}
        </div>
        <div
          className="flex items-center gap-2 border-t border-slate-800 px-5 py-3 text-xs text-slate-400"
          role="status"
          aria-live="polite"
        >
          {saving ? (
            t('savingKeyboard')
          ) : saveNotice ? (
            <>
              <AlertCircle className="h-3.5 w-3.5 text-amber-400" />
              {saveNotice}
            </>
          ) : saved ? (
            <>
              <CheckCircle2 className="h-3.5 w-3.5 text-emerald-400" />
              {t('keyboardSaved')}
            </>
          ) : (
            t('keyboardAutoSaved')
          )}
        </div>
      </section>
    </div>
  );
}
