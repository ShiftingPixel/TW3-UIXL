# VS Code

UIXL makes a JSON schema from the game's own UI files and the mods installed next to them. With it, VS Code
autocompletes file, class and method names while you type a hook, shows each method's signature, and underlines
mistakes before you start the game.

## Setup

1. Install the **YAML** extension by Red Hat.
2. Run once for your mod folder (the folder you open in VS Code):

   ```powershell
   uixl-cli schema --vscode "C:\path\to\modMyMod"
   ```

   This writes `.vscode\uixl.schema.json` and `.vscode\settings.json`. The settings link the schema to every
   `uixl\*.yaml` and register UIXL's tags (`!before`, `!wrap`, ...), so the extension accepts them instead of
   underlining them. If a `settings.json` already exists, it is left alone and the lines to add are printed.
3. Open the folder in VS Code (File → Open Folder).

Run the `schema` command again after a game update, a new UIXL version, or when you install a whole-file UI mod: the
schema lists what the files have.

## What it does

- **File names are autocompleted** under `swf`, with `"*"` among them.
- **Class names are autocompleted** under `class`, for the file above them.
- **Member keys are autocompleted** under a class (`configUI`, `get hudName`, `static strTrim`, ...); the hover text
  shows the member's signature, so you can write the function to match.
- **UIXL's own keys** (`$code`, `$requires`, `$incompatible`, `$if`, `$after`, `access`, `texture`) are completed
  and checked.
- **Texture names are autocompleted** under `texture`, for the file above them, as `uixl-cli textures` lists them.
- **Mistakes are underlined in red:** unknown files, classes and texture names, a wrong `$if` condition, and YAML
  syntax errors.

Some mistakes the schema does not see; `uixl-cli check` catches them, with a suggestion for the closest name
([Command-line tool](11-cli.md#check-mod-folder)):

- unknown members, because `!add` names new ones; also the keys for places inside a method (`call`, `const`, `read`,
  `write`) and `override`
- whether a texture's image exists and has the right size
- the function a hook names: whether the mod's `.swf` has it, and whether it takes the right arguments

## Writing AS3 in VS Code

For the ActionScript side, any editor with AS3 highlighting works. The compiler is FFDec through `uixl-cli compile`.

VS Code runs commands like this as **tasks**. A task is a named command, kept in `.vscode\tasks.json` of the folder
you open. Terminal → Run Task lists them, and the default build task runs with Ctrl+Shift+B; the output shows in VS
Code's terminal panel. This file makes compiling and checking the mod one key:

```json
{
  "version": "2.0.0",
  "tasks": [{
    "label": "compile mod",
    "type": "shell",
    "command": "uixl-cli compile src uixl\\mymod.swf; uixl-cli check .",
    "group": {"kind": "build", "isDefault": true},
    "problemMatcher": []
  }]
}
```

`label` is the name in the list, `command` what runs (here two commands, one after the other), and `group` makes it
the default build task. A `problemMatcher` could turn the output into entries of the Problems panel; left empty, the
output is only shown. `uixl-cli` must be on the `PATH`, or write its full path.

Next: [Troubleshooting](13-troubleshooting.md).
