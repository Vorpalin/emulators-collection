import {
  useCallback,
  useEffect,
  useRef,
  useState,
  type CSSProperties,
  type KeyboardEvent,
  type PointerEvent,
  type ReactNode,
} from 'react';
import type { SystemDef } from '../emulator/systems';
import { useI18n } from '../i18n/I18nProvider';
import { transitionPressedActions } from '../emulator/touchInput';

/**
 * Custom hook to determine if the current device matches a given media query.
 * @param query - The media query string to evaluate.
 * @returns A boolean indicating whether the media query matches the current device.
 */
export function useMediaQuery(query: string): boolean {
  const [matches, setMatches] = useState(
    () => typeof window !== 'undefined' && window.matchMedia(query).matches,
  );

  useEffect(() => {
    const mql = window.matchMedia(query);
    const onChange = () => setMatches(mql.matches);
    onChange();
    mql.addEventListener('change', onChange);
    return () => mql.removeEventListener('change', onChange);
  }, [query]);

  return matches;
}

/**
 * Custom hook to determine if the current device is a touch device.
 * @returns A boolean indicating whether the current device is a touch device.
 */
export const useIsTouchDevice = () => useMediaQuery('(pointer: coarse)');

/**
 * Media query matching a phone held sideways: wide, but with very little vertical space.
 * In that situation the controls and the screen have to share a very short viewport.
 */
export const COMPACT_LANDSCAPE_QUERY = '(orientation: landscape) and (max-height: 600px)';

/**
 * SetAction type defines a function that sets the action state for a given control ID.
 * @param id - The ID of the control to set the action for.
 * @param pressed - A boolean indicating whether the control is pressed or released.
 */
type SetAction = (id: string, pressed: boolean) => void;

/**
 * Held type defines a read-only set of strings representing the currently held control IDs.
 */
type Held = ReadonlySet<string>;

const noGestures: CSSProperties = {
  touchAction: 'none',
  userSelect: 'none',
  WebkitUserSelect: 'none',
  WebkitTouchCallout: 'none',
};

const idle = 'bg-slate-700 text-slate-200';
const active = 'bg-amber-400 text-slate-950';

/**
 * PadButton component renders a button for a gamepad control.
 * @param id - The ID of the control.
 * @param label - The label to display on the button.
 * @param held - A set of currently held control IDs.
 * @param setAction - A function to set the action state for the control.
 * @param className - Additional CSS classes to apply to the button.
 * @returns The rendered PadButton component.
 */
function PadButton({
  id,
  label,
  held,
  setAction,
  className = '',
}: {
  id: string;
  label: string;
  held: Held;
  setAction: SetAction;
  className?: string;
}) {
  const down = (e: PointerEvent<HTMLButtonElement>) => {
    e.preventDefault();
    try {
      e.currentTarget.setPointerCapture(e.pointerId);
    } catch {}
    setAction(id, true);
  };
  const up = () => setAction(id, false);
  const keyDown = (e: KeyboardEvent<HTMLButtonElement>) => {
    if (e.key !== ' ' && e.key !== 'Enter') return;
    e.preventDefault();
    if (!e.repeat) setAction(id, true);
  };
  const keyUp = (e: KeyboardEvent<HTMLButtonElement>) => {
    if (e.key === ' ' || e.key === 'Enter') {
      e.preventDefault();
      setAction(id, false);
    }
  };

  return (
    <button
      type="button"
      onPointerDown={down}
      onPointerUp={up}
      onKeyDown={keyDown}
      onKeyUp={keyUp}
      onBlur={up}
      aria-label={label}
      aria-pressed={held.has(id)}
      onPointerCancel={up}
      onLostPointerCapture={up}
      onContextMenu={(e) => e.preventDefault()}
      style={noGestures}
      className={`ec-touch-button font-bold transition-colors ${held.has(id) ? active : idle} ${className}`}
    >
      {label}
    </button>
  );
}

const DIRECTIONS = ['UP', 'DOWN', 'LEFT', 'RIGHT'] as const;

/**
 * DPad component renders a directional pad for game controls.
 * @param held - A set of currently held control IDs.
 * @param setAction - A function to set the action state for the control.
 * @param compact - Whether to render a smaller pad (phone held in landscape).
 * @returns The rendered DPad component.
 */
function DPad({
  held,
  setAction,
  compact = false,
}: {
  held: Held;
  setAction: SetAction;
  compact?: boolean;
}) {
  const { t } = useI18n();
  const ref = useRef<HTMLDivElement>(null);
  const pointer = useRef<number | null>(null);
  const DEAD_ZONE = 0.28;

  const apply = (x: number, y: number) => {
    const el = ref.current;
    if (!el) return;
    const r = el.getBoundingClientRect();
    const dx = (x - (r.left + r.width / 2)) / (r.width / 2);
    const dy = (y - (r.top + r.height / 2)) / (r.height / 2);
    setAction('LEFT', dx < -DEAD_ZONE);
    setAction('RIGHT', dx > DEAD_ZONE);
    setAction('UP', dy < -DEAD_ZONE);
    setAction('DOWN', dy > DEAD_ZONE);
  };

  const release = () => {
    pointer.current = null;
    for (const id of DIRECTIONS) setAction(id, false);
  };

  const arm = (id: string, position: string) => (
    <div
      className={`absolute pointer-events-none transition-colors ${position} ${
        held.has(id) ? 'bg-amber-400' : 'bg-slate-700'
      }`}
    />
  );

  return (
    <div
      ref={ref}
      className={`relative ${compact ? 'w-28 h-28' : 'w-36 h-36'}`}
      role="group"
      aria-label={t('directionalPad')}
      style={noGestures}
      onContextMenu={(e) => e.preventDefault()}
      onPointerDown={(e) => {
        if (pointer.current !== null) return;
        e.preventDefault();
        pointer.current = e.pointerId;
        try {
          e.currentTarget.setPointerCapture(e.pointerId);
        } catch {}
        apply(e.clientX, e.clientY);
      }}
      onPointerMove={(e) => {
        if (e.pointerId === pointer.current) apply(e.clientX, e.clientY);
      }}
      onPointerUp={(e) => {
        if (e.pointerId === pointer.current) release();
      }}
      onPointerCancel={(e) => {
        if (e.pointerId === pointer.current) release();
      }}
      onLostPointerCapture={(e) => {
        if (e.pointerId === pointer.current) release();
      }}
    >
      {arm('UP', 'left-1/3 top-0 w-1/3 h-[38%] rounded-t-xl')}
      {arm('DOWN', 'left-1/3 bottom-0 w-1/3 h-[38%] rounded-b-xl')}
      {arm('LEFT', 'top-1/3 left-0 h-1/3 w-[38%] rounded-l-xl')}
      {arm('RIGHT', 'top-1/3 right-0 h-1/3 w-[38%] rounded-r-xl')}
      <div className="absolute pointer-events-none left-1/3 top-1/3 w-1/3 h-1/3 bg-slate-700" />
    </div>
  );
}

/**
 * Pills component renders a set of pill-shaped buttons.
 * @param ids - An array of objects defining the IDs and labels for each pill.
 * @param held - A set of currently held control IDs.
 * @param setAction - A function to set the action state for the control.
 * @param compact - Whether to render smaller pills (phone held in landscape).
 * @returns The rendered Pills component.
 */
function Pills({
  ids,
  held,
  setAction,
  compact = false,
}: {
  ids: { id: string; label: string }[];
  held: Held;
  setAction: SetAction;
  compact?: boolean;
}) {
  return (
    <div className={`flex justify-center ${compact ? 'gap-2' : 'gap-3'}`}>
      {ids.map((p) => (
        <PadButton
          key={p.id}
          id={p.id}
          label={p.label.toUpperCase()}
          held={held}
          setAction={setAction}
          className={`rounded-full text-[11px] tracking-wider ${compact ? 'px-3 py-1.5' : 'px-4 py-2'}`}
        />
      ))}
    </div>
  );
}

/**
 * GameBoyButtons component renders the buttons for a Game Boy-style controller
 * (also used by the NES: same A / B / Select / Start layout).
 * @param props - The properties for the GameBoyButtons component.
 * @returns The rendered GameBoyButtons component.
 */
function GameBoyButtons({
  compact = false,
  ...props
}: {
  held: Held;
  setAction: SetAction;
  compact?: boolean;
}) {
  return (
    <div className={compact ? 'space-y-2' : 'space-y-4'}>
      <div className={`relative mx-auto ${compact ? 'w-28 h-20' : 'w-32 h-24'}`}>
        <PadButton
          id="B"
          label="B"
          {...props}
          className={`absolute left-0 bottom-0 rounded-full ${compact ? 'w-12 h-12 text-base' : 'w-14 h-14 text-lg'}`}
        />
        <PadButton
          id="A"
          label="A"
          {...props}
          className={`absolute right-0 top-0 rounded-full ${compact ? 'w-12 h-12 text-base' : 'w-14 h-14 text-lg'}`}
        />
      </div>
      <Pills
        {...props}
        compact={compact}
        ids={[
          { id: 'SELECT', label: 'Select' },
          { id: 'START', label: 'Start' },
        ]}
      />
    </div>
  );
}

/** Game Boy Advance pad: the Game Boy layout plus the two shoulder buttons. */
function GameBoyAdvanceButtons(props: { held: Held; setAction: SetAction; compact?: boolean }) {
  const size = props.compact ? 'w-12 h-8 text-sm' : 'w-14 h-10 text-base';
  return (
    <div className={props.compact ? 'space-y-2' : 'space-y-3'}>
      <div className="flex justify-center gap-4">
        <PadButton id="L" label="L" {...props} className={`rounded-full ${size}`} />
        <PadButton id="R" label="R" {...props} className={`rounded-full ${size}`} />
      </div>
      <GameBoyButtons {...props} />
    </div>
  );
}

/**
 * SegaButtons component renders the buttons for a Master System / Game Gear
 * controller: two face buttons (1 and 2) and a Pause (Master System) or
 * Start (Game Gear) pill.
 * @param props - The properties for the SegaButtons component.
 * @returns The rendered SegaButtons component.
 */
function SegaButtons({
  compact = false,
  startLabel,
  ...props
}: {
  held: Held;
  setAction: SetAction;
  compact?: boolean;
  startLabel: string;
}) {
  const size = compact ? 'w-12 h-12 text-base' : 'w-14 h-14 text-lg';
  return (
    <div className={compact ? 'space-y-2' : 'space-y-4'}>
      <div className={`flex justify-center ${compact ? 'gap-3' : 'gap-4'}`}>
        <PadButton id="A" label="1" {...props} className={`rounded-full ${size}`} />
        <PadButton id="B" label="2" {...props} className={`rounded-full ${size}`} />
      </div>
      <Pills {...props} compact={compact} ids={[{ id: 'START', label: startLabel }]} />
    </div>
  );
}

/** Six-button Mega Drive pad, including the Mode switch used by six-button games. */
function MegaDriveButtons({
  compact = false,
  ...props
}: {
  held: Held;
  setAction: SetAction;
  compact?: boolean;
}) {
  const size = compact ? 'w-10 h-10 text-sm' : 'w-12 h-12 text-base';
  return (
    <div className={compact ? 'space-y-2' : 'space-y-3'}>
      <div className="flex justify-center gap-1">
        {(['X', 'Y', 'Z'] as const).map((id) => (
          <PadButton key={id} id={id} label={id} {...props} className={`rounded-full ${size}`} />
        ))}
      </div>
      <div className="flex justify-center gap-1">
        {(['A', 'B', 'C'] as const).map((id) => (
          <PadButton key={id} id={id} label={id} {...props} className={`rounded-full ${size}`} />
        ))}
      </div>
      <Pills
        {...props}
        compact={compact}
        ids={[
          { id: 'MODE', label: 'Mode' },
          { id: 'START', label: 'Start' },
        ]}
      />
    </div>
  );
}

/**
 * AtariButtons component renders the buttons for an Atari-style controller.
 * @param props - The properties for the AtariButtons component.
 * @returns The rendered AtariButtons component.
 */
function AtariButtons({
  compact = false,
  ...props
}: {
  held: Held;
  setAction: SetAction;
  compact?: boolean;
}) {
  return (
    <div className={compact ? 'space-y-2' : 'space-y-4'}>
      <div className="flex justify-center">
        <PadButton
          id="FIRE"
          label="FIRE"
          {...props}
          className={`rounded-full tracking-wider ${compact ? 'w-18 h-18 text-xs' : 'w-24 h-24 text-sm'}`}
        />
      </div>
      <Pills
        {...props}
        compact={compact}
        ids={[
          { id: 'SELECT', label: 'Select' },
          { id: 'RESET', label: 'Reset' },
        ]}
      />
    </div>
  );
}

const HEX_LAYOUT = ['1', '2', '3', 'C', '4', '5', '6', 'D', '7', '8', '9', 'E', 'A', '0', 'B', 'F'];

/**
 * HexPad component renders a hexadecimal pad for game controls.
 * @param props - The properties for the HexPad component.
 * @returns The rendered HexPad component.
 */
function HexPad({
  compact = false,
  ...props
}: {
  held: Held;
  setAction: SetAction;
  compact?: boolean;
}) {
  return (
    <div className={`grid grid-cols-4 ${compact ? 'gap-1' : 'gap-2'}`}>
      {HEX_LAYOUT.map((h) => (
        <PadButton
          key={h}
          id={h}
          label={h}
          {...props}
          className={`font-mono ${compact ? 'w-10 h-10 rounded-lg text-sm' : 'w-14 h-14 rounded-xl text-lg'}`}
        />
      ))}
    </div>
  );
}

/**
 * Props interface defines the properties for the TouchControls component.
 * @property system - The system definition for which the touch controls are being rendered.
 * @property enabled - A boolean indicating whether the touch controls are enabled.
 * @property disabled - An optional boolean indicating whether the touch controls are disabled.
 * @property onAction - A callback function that is called when a control action occurs.
 * @property children - The child elements to be rendered within the touch controls layout.
 */
interface Props {
  /** The system definition for which the touch controls are being rendered. */
  system: SystemDef | null;
  /** A boolean indicating whether the touch controls are enabled. */
  enabled: boolean;
  /** An optional boolean indicating whether the touch controls are disabled. */
  disabled?: boolean;
  /** A callback function that is called when a control action occurs. */
  onAction: (actionId: string, pressed: boolean) => void;
  /** The child elements to be rendered within the touch controls layout. */
  children: ReactNode;
}

/**
 * TouchControls component renders the touch controls layout for a given system, including directional pads and buttons.
 * It handles user interactions and invokes the provided onAction callback when control actions occur.
 * @param system - The system definition for which the touch controls are being rendered.
 * @param enabled - A boolean indicating whether the touch controls are enabled.
 * @param disabled - An optional boolean indicating whether the touch controls are disabled.
 * @param onAction - A callback function that is called when a control action occurs.
 * @param children - The child elements to be rendered within the touch controls layout.
 * @returns The rendered TouchControls component.
 */
export default function TouchControls({
  system,
  enabled,
  disabled = false,
  onAction,
  children,
}: Props) {
  const landscape = useMediaQuery('(orientation: landscape)');
  const shortLandscape = useMediaQuery(COMPACT_LANDSCAPE_QUERY);
  const heldRef = useRef(new Set<string>());
  const [held, setHeld] = useState<Held>(new Set());
  const onActionRef = useRef(onAction);

  useEffect(() => {
    onActionRef.current = onAction;
  }, [onAction]);

  const setAction = useCallback<SetAction>((id, pressed) => {
    const next = transitionPressedActions(heldRef.current, id, pressed);
    if (!next) return;
    heldRef.current = next;
    setHeld(next);
    onActionRef.current(id, pressed);
    if (pressed) navigator.vibrate?.(8);
  }, []);

  const releaseAll = useCallback(() => {
    for (const id of [...heldRef.current]) setAction(id, false);
  }, [setAction]);

  useEffect(() => {
    if (disabled || !enabled) releaseAll();
  }, [disabled, enabled, releaseAll]);

  useEffect(() => {
    const onHidden = () => {
      if (document.hidden) releaseAll();
    };
    window.addEventListener('blur', releaseAll);
    document.addEventListener('visibilitychange', onHidden);
    return () => {
      window.removeEventListener('blur', releaseAll);
      document.removeEventListener('visibilitychange', onHidden);
    };
  }, [releaseAll]);

  useEffect(() => () => releaseAll(), [releaseAll]);

  const touch = enabled && system !== null;
  const compact = touch && shortLandscape;
  // Full-size pads overlap below 360px, so shrink them without using the landscape layout.
  const narrow = useMediaQuery('(max-width: 359px)');

  const props = { held, setAction, compact: compact || (touch && narrow) };
  let left: ReactNode = null;
  let right: ReactNode = null;

  if (touch && system) {
    if (system.id === 'chip8') {
      left = <HexPad {...props} />;
    } else {
      left = <DPad {...props} />;
      right =
        system.id === 'megadrive' ? (
          <MegaDriveButtons {...props} />
        ) : system.id === 'gameboy' || system.id === 'nes' ? (
          <GameBoyButtons {...props} />
        ) : system.id === 'gba' ? (
          <GameBoyAdvanceButtons {...props} />
        ) : system.id === 'mastersystem' || system.id === 'gamegear' ? (
          <SegaButtons {...props} startLabel={system.id === 'gamegear' ? 'Start' : 'Pause'} />
        ) : (
          <AtariButtons {...props} />
        );
    }
  }

  const wrapper: CSSProperties | undefined = !touch
    ? undefined
    : landscape
      ? {
          display: 'grid',
          width: '100%',
          minWidth: 0,
          alignItems: 'center',
          gap: compact ? 4 : 8,
          gridTemplateColumns: right
            ? 'minmax(0, auto) minmax(0, 1fr) minmax(0, auto)'
            : 'minmax(0, auto) minmax(0, 1fr)',
          gridTemplateAreas: right ? '"left screen right"' : '"left screen"',
        }
      : {
          display: 'grid',
          width: '100%',
          minWidth: 0,
          gap: 12,
          gridTemplateColumns: right ? 'minmax(0, 1fr) minmax(0, 1fr)' : 'minmax(0, 1fr)',
          gridTemplateAreas: right ? '"screen screen" "left right"' : '"screen" "left"',
        };

  const cluster = (area: string): CSSProperties => ({
    gridArea: area,
    minWidth: 0,
    maxWidth: '100%',
    justifySelf: 'center',
    opacity: disabled ? 0.45 : 1,
    pointerEvents: disabled ? 'none' : 'auto',
    transition: 'opacity 150ms',
  });

  return (
    <div
      className={
        touch
          ? compact
            ? 'bg-black h-full w-full min-w-0 overflow-hidden px-2 pb-1'
            : 'bg-black w-full min-w-0 overflow-hidden px-2 pb-4'
          : undefined
      }
      style={wrapper}
    >
      <div style={{ gridArea: 'screen', minWidth: 0, minHeight: 0 }}>{children}</div>
      {left && <div style={cluster('left')}>{left}</div>}
      {right && <div style={cluster('right')}>{right}</div>}
    </div>
  );
}
