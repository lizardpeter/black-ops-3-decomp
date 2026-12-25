# The developer console

BO3's Store build has the whole console: the input line, completion with values and domains, history, the output window and the
engine's own printing. (BO2's Store build had most of it compiled out.) It could not be opened, though, and it was held to a list.

## The original

- `~` calls `Con_ToggleConsole` (1413DF2A0), which opens it only while a mod is loaded (`byte_158A58664`). This build has no mods.
- `sub_1413E6580` runs what is typed with `#dcr#` in front of each command. `142205E60` then runs a command or sets a dvar only when it
  is marked, and `sub_1413E6130` marks the 253 names of `1413E5290`.
- Completion (`Dvar_ForEachName`, 1423AC6E0) goes through the marked ones. Most dvars are registered by hash without a name, so
  marking also gives them one.

## The enhanced build (P0101)

| Key | Does |
| --- | --- |
| `~` | opens and closes it |
| Shift+`~` | the output window |
| Tab | completes; adds the `\` |
| Up, Down | history |
| Page Up, Page Down, mouse wheel | scroll the output |

- Everything typed runs. Completion offers every command and the 2,303 of 3,166 dvars whose names are known
  (`enhanced/universal/dvar_names.inc`, made by `tools/console/dvar_names.py` from the PS4 builds' names). The others work when typed.
- **Start a command with `\` or `/`.** Without it the line is chat whenever a server runs, and the menus run one. That is the original's
  rule (`Console_Key`, 1413EBB30).
- The `info` channel is shown from the first time the console opens (`status`, `cmdlist`, `Unknown command`). `con_channelhide info` hides
  it.
- Cheat-protected and read-only dvars still refuse a change.
- Remote commands (rcon) and files run with `exec` are still held to the original's list.

Checked in the game's menus with Wine and Vulkan. Not checked: in a match, on Windows, with other keyboard layouts.
