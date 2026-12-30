export interface MenuItem {
  label: string;
  select(): void;
}

export interface Screen {
  title: string;
  text?: string;
  items: MenuItem[];
  preview?: { src: string; alt: string; intensity: 'discreet' | 'normal' | 'expressive' };
  brand?: { spiritSrc: string };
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
    buttons.forEach((entry, itemIndex) =>
      entry.classList.toggle('is-selected', itemIndex === selected),
    );
  }

  function show(next: Screen): void {
    screen = next;
    armed = false;
    const brand = document.createElement('header');
    brand.className = 'origins-brand';
    const title = document.createElement('h1');
    title.className = 'origins-brand__title';
    title.setAttribute('aria-label', 'PortalByte Origins');
    const spirit = next.brand ? document.createElement('img') : null;
    if (spirit && next.brand) {
      spirit.className = 'origins-brand__spirit';
      spirit.src = next.brand.spiritSrc;
      spirit.alt = '';
      spirit.setAttribute('aria-hidden', 'true');
    }
    const wordmark = document.createElement('span');
    wordmark.className = 'origins-brand__wordmark';
    const portalbyte = document.createElement('span');
    portalbyte.className = 'origins-brand__portalbyte';
    for (const [index, character] of Array.from('PORTALBYTE').entries()) {
      const glyph = document.createElement('span');
      glyph.textContent = character;
      glyph.className = 'origins-brand__glyph';
      glyph.style.animationDelay = `${450 + index * 50}ms`;
      portalbyte.append(glyph);
    }
    const origins = document.createElement('span');
    origins.className = 'origins-brand__origins';
    origins.textContent = 'ORIGINS';
    wordmark.append(portalbyte, origins);
    if (spirit) brand.append(spirit);
    brand.append(wordmark);
    title.append(brand);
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
      button.className = 'origins-menu__item';
      const marker = document.createElement('span');
      marker.className = 'origins-menu__marker';
      marker.textContent = '›';
      marker.setAttribute('aria-hidden', 'true');
      const label = document.createElement('span');
      label.textContent = item.label;
      button.append(marker, label);
      button.addEventListener('click', item.select);
      button.addEventListener('focus', () => {
        selected = index;
        buttons.forEach((entry) => entry.classList.toggle('is-selected', entry === button));
      });
      return button;
    });
    root.replaceChildren(title, text, ...(preview ? [preview] : []), ...buttons);
    root.classList.add('origins-menu--ascii');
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
