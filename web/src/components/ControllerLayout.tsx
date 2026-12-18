import type { SystemDef } from '../emulator/systems';

interface Props {
  system: SystemDef;
  bindings: Record<string, string[]>;
  keyLabel: (code: string) => string;
  activeActions: string[];
  title: string;
  hint: string;
  pressedLabel: string;
  layoutLabel: string;
  onActionPress: (actionId: string) => void;
  onActionRelease: (actionId: string) => void;
  side?: 'left' | 'right';
}

interface ControlProps {
  id: string;
  label?: string;
  bindings: Record<string, string[]>;
  keyLabel: (code: string) => string;
  active: boolean;
  onPress: () => void;
  onRelease: () => void;
  compact?: boolean;
}

function Control({
  id,
  label,
  bindings,
  keyLabel,
  active,
  onPress,
  onRelease,
  compact = false,
}: ControlProps) {
  const keys = bindings[id] ?? [];
  const isDirectional = ['UP', 'DOWN', 'LEFT', 'RIGHT'].includes(id);
  const stateClass = active
    ? 'border-emerald-400 bg-emerald-400/20 text-emerald-200 shadow-lg shadow-emerald-500/10'
    : 'border-slate-700 bg-slate-800 text-slate-200';

  return (
    <button
      type="button"
      onPointerDown={(event) => {
        event.preventDefault();
        onPress();
      }}
      onPointerUp={onRelease}
      onPointerLeave={onRelease}
      onPointerCancel={onRelease}
      onBlur={onRelease}
      onKeyDown={(event) => {
        if (event.key === ' ' || event.key === 'Enter') {
          event.preventDefault();
          if (!event.repeat) onPress();
        }
      }}
      onKeyUp={(event) => {
        if (event.key === ' ' || event.key === 'Enter') {
          event.preventDefault();
          onRelease();
        }
      }}
      className={
        'controller-control flex shrink-0 flex-col items-center justify-center gap-1 rounded-xl border transition focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 ' +
        (isDirectional
          ? 'h-16 w-full min-w-0 px-1 py-1 '
          : compact
            ? 'h-16 w-full min-w-0 px-1 py-2 '
            : 'min-w-12 px-2 py-2 ') +
        stateClass
      }
      title={id + ': ' + (keys.map(keyLabel).join(' / ') || '—')}
      aria-label={(label ?? id) + ': ' + (keys.map(keyLabel).join(', ') || 'unassigned')}
      aria-pressed={active}
      aria-keyshortcuts={keys.join(' ') || undefined}
    >
      <span className="text-sm font-bold">{label ?? id}</span>
      <span className="flex max-w-full flex-wrap items-center justify-center gap-1">
        {keys.length ? (
          keys.map((code) => (
            <span
              key={code}
              className={
                'controller-keycap rounded-md border px-1 py-0.5 text-[10px] leading-4 font-mono font-bold whitespace-nowrap transition-all duration-100 ' +
                (active
                  ? 'scale-105 border-emerald-200 bg-emerald-400 text-slate-950 shadow-[0_0_12px_rgba(52,211,153,0.85)] ring-2 ring-emerald-300/60'
                  : 'border-slate-600 bg-slate-950 text-amber-300')
              }
            >
              {keyLabel(code)}
            </span>
          ))
        ) : (
          <span className="text-[10px] font-mono text-slate-500">—</span>
        )}
      </span>
    </button>
  );
}

export default function ControllerLayout({
  system,
  bindings,
  keyLabel,
  activeActions,
  title,
  hint,
  pressedLabel,
  layoutLabel,
  onActionPress,
  onActionRelease,
  side,
}: Props) {
  const control = (id: string, label?: string) => (
    <Control
      key={id}
      id={id}
      label={label}
      bindings={bindings}
      keyLabel={keyLabel}
      active={activeActions.includes(id)}
      onPress={() => onActionPress(id)}
      onRelease={() => onActionRelease(id)}
      compact={Boolean(side)}
    />
  );

  const dpad = (
    <div className="grid w-full min-w-0 max-w-44 grid-cols-3 grid-rows-[repeat(3,4rem)] gap-1">
      <span />
      {control('UP', '↑')}
      <span />
      {control('LEFT', '←')}
      <div className="controller-dpad-center rounded-lg bg-slate-800/80" />
      {control('RIGHT', '→')}
      <span />
      {control('DOWN', '↓')}
      <span />
    </div>
  );

  const leftControls =
    system.id === 'chip8' ? (
      <div className="grid w-full min-w-0 grid-cols-4 gap-1">
        {'123C456D'.split('').map((id) => control(id))}
      </div>
    ) : (
      dpad
    );

  const rightControls =
    system.id === 'chip8' ? (
      <div className="grid w-full min-w-0 grid-cols-4 gap-1">
        {'789EA0BF'.split('').map((id) => control(id))}
      </div>
    ) : system.id === 'atari2600' ? (
      <div className="flex w-full min-w-0 flex-col items-center gap-2">
        {control('FIRE')}
        <div className="grid w-full min-w-0 grid-cols-2 gap-1">
          {control('SELECT')}
          {control('RESET')}
        </div>
      </div>
    ) : (
      <div className="flex w-full min-w-0 flex-col items-center gap-2">
        {system.id === 'megadrive' ? (
          <>
            <div className="grid w-full min-w-0 grid-cols-3 gap-1">
              {control('X')}
              {control('Y')}
              {control('Z')}
            </div>
            <div className="grid w-full min-w-0 grid-cols-3 gap-1">
              {control('A')}
              {control('B')}
              {control('C')}
            </div>
            <div className="grid w-full min-w-0 grid-cols-2 gap-1">
              {control('MODE')}
              {control('START')}
            </div>
          </>
        ) : (
          <>
            <div className="grid w-full min-w-0 grid-cols-2 gap-1">
              {control('A', system.id === 'mastersystem' || system.id === 'gamegear' ? '1' : 'A')}
              {control('B', system.id === 'mastersystem' || system.id === 'gamegear' ? '2' : 'B')}
            </div>
            <div className="grid w-full min-w-0 grid-cols-2 gap-1">
              {system.actions.some((action) => action.id === 'SELECT') && control('SELECT')}
              {control('START', system.id === 'mastersystem' ? 'Pause' : 'Start')}
            </div>
          </>
        )}
      </div>
    );

  if (side) {
    return (
      <section
        aria-label={side === 'left' ? 'Directional controls' : 'Action buttons'}
        className="controller-side-panel flex h-full min-h-40 w-full min-w-0 flex-col items-center justify-center gap-3 overflow-hidden rounded-2xl border border-slate-800 bg-slate-900/60 p-2 sm:p-3"
      >
        <div className="controller-well flex min-h-32 w-full min-w-0 items-center justify-center overflow-hidden rounded-xl border border-slate-700/80 bg-slate-950/80 p-2 shadow-inner">
          {side === 'left' ? leftControls : rightControls}
        </div>
      </section>
    );
  }

  return (
    <section className="controller-side-panel space-y-3 rounded-2xl border border-slate-800 bg-slate-900/60 p-5">
      <div>
        <h2 className="font-semibold text-white">
          {system.label} · {title}
        </h2>
        <p className="mt-1 text-xs text-slate-400">{hint}</p>
      </div>

      <div className="controller-well mx-auto flex min-h-40 max-w-xl items-center justify-between gap-5 rounded-[2rem] border border-slate-700 bg-slate-950/80 px-5 py-6 shadow-inner sm:px-10">
        {system.id === 'chip8' ? (
          <div className="grid grid-cols-4 gap-2">
            {'123C456D789EA0BF'.split('').map((id) => control(id))}
          </div>
        ) : system.id === 'atari2600' ? (
          <>
            {dpad}
            {rightControls}
          </>
        ) : (
          <>
            {dpad}
            {rightControls}
          </>
        )}
      </div>

      <div className="flex flex-wrap gap-2 text-[11px] text-slate-400">
        <span className="rounded-md border border-slate-700 px-2 py-1">{pressedLabel}</span>
        <span className="rounded-md border border-slate-700 px-2 py-1">{layoutLabel}</span>
      </div>
    </section>
  );
}
