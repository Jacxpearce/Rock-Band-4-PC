# Tools

- `list_imports.py <eboot.bin or .prx>`: lists a module's imports (library and NID) from its dynamic tables. It reads names only, no code. Run it on the player's own files, for example the copy in `_build\_dev_game_code_do_not_ship`, which is never shipped.
- `eboot_imports.tsv`: its output for Rock Band 4 2.21's eboot.bin.
- `eboot_imports_named.tsv`: the same, with names from shadPS4's NID table (`src/core/aerolib/aerolib.inl`).
