-- Register Sega Mega Drive / Genesis in the accepted game systems.
alter table public.games drop constraint if exists games_system_check;
alter table public.games add constraint games_system_check
  check (system in ('chip8', 'atari2600', 'gameboy', 'nes', 'mastersystem', 'gamegear', 'megadrive'));
