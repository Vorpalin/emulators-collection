export interface MenuItem {
  label: string;
  select(): void;
}

export interface Screen {
  title: string;
  text?: string;
  items: MenuItem[];
  preview?: { src: string; alt: string; intensity: 'discreet' | 'normal' | 'expressive' };
  /** Escape, or the east face button. */
  back?(): void;
}

export function wrapIndex(index: number, length: number): number {
  return ((index % length) + length) % length;
}

const UP = new Set(['ArrowUp', 'KeyW']);
const DOWN = new Set(['ArrowDown', 'KeyS']);
const CONFIRM = new Set(['Enter', 'Space']);

/**
 * A menu drawn over the canvas, usable with a keyboard, a gamepad or a pointer.
 * Confirming acts on release, so that the button is not still held when the game resumes.
 */
export function createMenu(root: HTMLElement, onStart: () => void) {
  let screen: Screen | null = null;
  let buttons: HTMLButtonElement[] = [];
  let selected = 0;
  let armed = false;

  function focus(index: number): void {
    if (!buttons.length) return;
    selected = wrapIndex(index, buttons.length);
    buttons[selected].focus();
  }

  function show(next: Screen): void {
    screen = next;
    armed = false;
    const title = document.createElement('h1');
    title.textContent = next.title;
    const text = document.createElement('p');
    text.textContent = next.text ?? '';
    const preview = next.preview ? document.createElement('img') : null;
    if (preview && next.preview) {
      preview.className = 'spirit-preview';
      preview.src = next.preview.src;
      preview.alt = next.preview.alt;
      preview.dataset.intensity = next.preview.intensity;
    }
    buttons = next.items.map((item, index) => {
      const button = document.createElement('button');
      button.type = 'button';
      button.textContent = item.label;
      button.addEventListener('click', item.select);
      button.addEventListener('focus', () => (selected = index));
      return button;
    });
    root.replaceChildren(title, text, ...(preview ? [preview] : []), ...buttons);
    root.hidden = false;
    focus(0);
  }

  function hide(): void {
    screen = null;
    buttons = [];
    root.hidden = true;
  }

  const confirm = () => setTimeout(() => screen?.items[selected]?.select());

  window.addEventListener('keydown', (event) => {
    if (!screen) return;
    const { code } = event;
    if (code === 'Escape') screen.back?.();
    else if (UP.has(code)) focus(selected - 1);
    else if (DOWN.has(code)) focus(selected + 1);
    else if (CONFIRM.has(code)) armed = !event.repeat || armed;
    else return;
    event.preventDefault();
  });
  window.addEventListener('keyup', (event) => {
    if (!screen || !CONFIRM.has(event.code)) return;
    event.preventDefault();
    if (armed) confirm();
    armed = false;
  });

  let previous = { up: false, down: false, confirm: false, back: false, start: false };
  function poll(): void {
    const pad = navigator.getGamepads().find((item) => item !== null);
    const pressed = (index: number) => pad?.buttons[index]?.pressed ?? false;
    const stick = pad?.axes[1] ?? 0;
    const now = {
      up: pressed(12) || stick < -0.5,
      down: pressed(13) || stick > 0.5,
      confirm: pressed(0),
      back: pressed(1),
      start: pressed(9),
    };
    if (now.start && !previous.start) onStart();
    else if (screen) {
      if (now.up && !previous.up) focus(selected - 1);
      if (now.down && !previous.down) focus(selected + 1);
      if (!now.confirm && previous.confirm) confirm();
      if (now.back && !previous.back) screen.back?.();
    }
    previous = now;
    requestAnimationFrame(poll);
  }
  poll();

  return { show, hide };
}
