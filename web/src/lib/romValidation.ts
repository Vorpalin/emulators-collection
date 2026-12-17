import { localizedMessage } from './errors.ts';
import { SYSTEMS, type SystemId } from '../emulator/systems.ts';

/** Validates a ROM file before it is stored locally. */
export function validateRomFile(
  file: Pick<File, 'name' | 'size'>,
  system?: SystemId,
): string | null {
  if (file.size === 0) return localizedMessage('romFileEmpty', 'The file is empty.');
  if (system) {
    const extension = file.name.match(/\.[^.]+$/)?.[0].toLowerCase();
    if (!extension || !SYSTEMS[system].extensions.includes(extension)) {
      return localizedMessage(
        'romFileWrongSystem',
        'This ROM file extension is not supported by the selected system.',
      );
    }
  }
  return null;
}
