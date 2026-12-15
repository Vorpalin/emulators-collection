import type { SystemDef } from '../emulator/systems';

interface Props {
  system: SystemDef;
  bindings: Record<string, string[]>;
  keyLabel: (code: string) => string;
  activeActions: string[];
}

const LABELS: Record<string, string> = {
  RIGHT: '→', LEFT: '←', UP: '↑', DOWN: '↓',
  FIRE: 'Fire', RESET: 'Reset', SELECT: 'Select',
  START: 'Start', MODE: 'Mode',
};

function Control({
  id, label, bindings, keyLabel, active,
}: {
  id: string;
  label?: string;
  bindings: Record<string, string[]>;
  keyLabel: (code: string) => string;
  active: boolean;
}) {
  const keys = bindings[id] ?? [];
  return (
    <div
      className={`flex min-w-12 flex-col items-center justify-center gap-1 rounded-xl border px-2 py-2 transition ${active
        ? 'border-emerald-400 bg-emerald-400/20 text-emerald-200 shadow-lg shadow-emerald-500/10'
        : 'border-slate-700 bg-slate-800 text-slate-200'}`}
      title={`${id}: ${keys.map(keyLabel).join(' / ') || '—'}`}
      aria-label={`${label ?? id}: ${keys.map(keyLabel).join(', ') || 'unassigned'}`}
    >
      <span className="text-sm font-bold">{label ?? id}</span>
      <span className="max-w-20 truncate text-[10px] font-mono text-cyan-300">
        {keys.length ? keys.map(keyLabel).join(' · ') : '—'}
      </span>
    </div>
  );
}

function DPad({ ...props }: Omit<Props, 'system'>) {
  return (
    <div className="grid grid-cols-3 grid-rows-3 gap-1">
      <span />
      <Control id="UP" {...props} />
      <span />
      <Control id="LEFT" {...props} />
      <div className="rounded-lg bg-slate-800/80" />
      <Control id="RIGHT" {...props} />
      <span />
      <Control id="DOWN" {...props} />
      <span />
    </div>
  );
}

export default function ControllerLayout({ system, bindings, keyLabel, activeActions }: Props) {
  const shared = { bindings, keyLabel, active: false };
  const control = (id: string, label?: string) => (
    <Control key={id} id={id} label={label} bindings={bindings} keyLabel={keyLabel} active={activeActions.includes(id)} />
  );

  return (
    <section className="space-y-3 rounded-2xl border border-slate-800 bg-slate-900/60 p-5">
      <div>
        <h2 className="font-semibold text-white">{system.label} controller</h2>
        <p className="mt-1 text-xs text-slate-400">Live controller map · press a mapped key to highlight its button</p>
      </div>
      <div className="mx-auto flex min-h-40 max-w-xl items-center justify-between gap-5 rounded-[2rem] border border-slate-700 bg-slate-950/80 px-5 py-6 shadow-inner sm:px-10">
        {system.id === 'chip8' ? (
          <div className="grid grid-cols-4 gap-2">{'123C456D789EA0BF'.split('').map((id) => control(id))}</div>
        ) : system.id === 'atari2600' ? (
          <>
            <div className="relative flex h-28 w-28 items-center justify-center rounded-full border border-slate-700 bg-slate-900">
              <div className="h-14 w-14 rounded-full bg-slate-700" />
              <span className="absolute -top-1 text-xs text-slate-500">UP</span>
              <span className="absolute -bottom-1 text-xs text-slate-500">DOWN</span>
              <span className="absolute -left-2 text-xs text-slate-500">LEFT</span>
              <span className="absolute -right-2 text-xs text-slate-500">RIGHT</span>
            </div>
            <div className="flex flex-col items-center gap-2">{control('FIRE')}<div className="flex gap-2">{control('SELECT')}{control('RESET')}</div></div>
          </>
        ) : (
          <>
            <DPad bindings={bindings} keyLabel={keyLabel} active={false} />
            <div className="flex flex-col items-center gap-3">
              {system.id === 'megadrive' ? (
                <>
                  <div className="flex gap-1">{control('X')}{control('Y')}{control('Z')}</div>
                  <div className="flex gap-1">{control('A')}{control('B')}{control('C')}</div>
                  <div className="flex gap-1">{control('MODE')}{control('START')}</div>
                </>
              ) : (
                <>
                  <div className="flex gap-2">{control('A', system.id === 'mastersystem' || system.id === 'gamegear' ? '1' : 'A')}{control('B', system.id === 'mastersystem' || system.id === 'gamegear' ? '2' : 'B')}</div>
                  <div className="flex gap-2">{control('SELECT')}{control('START', system.id === 'mastersystem' ? 'Pause' : 'Start')}</div>
                </>
              )}
            </div>
          </>
        )}
      </div>
      <div className="flex flex-wrap gap-2 text-[11px] text-slate-400">
        <span className="rounded-md border border-slate-700 px-2 py-1">Highlighted = pressed</span>
        <span className="rounded-md border border-slate-700 px-2 py-1">Key labels follow your keyboard layout</span>
      </div>
    </section>
  );
}
