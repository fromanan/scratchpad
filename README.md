# Scratchpad

A lightweight, 25x fast, Windows notepad alternative built with C++17 and Win32 API which I made because microsoft wont stop adding AI bloatware to notepad.exe.

<img width="752" height="242" alt="image" src="https://github.com/user-attachments/assets/bca18796-b088-4488-a445-649a549ddace" />
<img width="738" height="243" alt="image" src="https://github.com/user-attachments/assets/e9ba9361-d1ea-41ee-a18d-f38fb9bdb546" />

## Screenshot:

<img width="986" height="735" alt="image" src="https://github.com/user-attachments/assets/939cbb8b-a770-449c-9d9d-e93e076787d3" />

## Features

- **Multi-encoding text**: UTF-8, UTF-8 BOM, UTF-16 LE/BE, ANSI with line-ending selection.
- **Rich editing**: word wrap toggle, font selection, zoom, time/date stamp, find/replace/goto.
- **Backgrounds**: optional image with tile/stretch/fit/fill/anchor modes and opacity control. (known issues)
- **Always on top**: window pinning support.
- **Printing**: print and page setup dialogs.
- **Customizable icon**: change the application icon from `.ico` files or icon libraries such as `.exe`, `.dll`, `.icl`, and `.mun`.

## Requisites

Building Scratchpad requires:

- **Operating System**: Windows 7 SP1 or newer (Windows 10/11 recommended for full UI feature support).
- **Build System**: [CMake](https://cmake.org/download/) 3.16 or higher.
- **Compiler**: A C++17 compatible toolchain:
  - **MinGW-w64**: Tested with GCC 13.2.0 (standard for lightweight builds).
  - **MSVC**: Visual Studio 2022 or higher.
- **SDKs**: Windows SDK (included with Visual Studio or available via MSYS2 for MinGW).
- **Dependencies**: The app uses standard Windows components: `GDI+`, `RichEdit 4.1` (`Msftedit.dll`), `Common Controls`, and `DWM`.

## Build & Installation

### Using MinGW (Recommended for GCC)

Ensure your MinGW `bin` folder is in your system `PATH`.

```powershell
# 1. Clone the repository
git clone https://github.com/ForLoopCodes/legacy-notepad.git
cd legacy-notepad

# 2. Create and enter build directory
mkdir build
cd build

# 3. Configure and build
cmake -G "MinGW Makefiles" ..
mingw32-make -j$(nproc)

# 4. Run the application
.\scratchpad.exe
```

### Using Visual Studio (MSVC)

1. Open the folder in Visual Studio 2022.
2. Visual Studio will automatically detect `CMakeLists.txt` and configure the project.
3. Select `scratchpad.exe` in the startup item dropdown.
4. Press `F5` to build and run.

Alternatively, via command line:

```powershell
cmake -B build -S .
cmake --build build --config Release
```

### Build options

| Option                        | Default | Effect                                                                    |
| ----------------------------- | ------- | ------------------------------------------------------------------------- |
| `-DLEGACY_NOTEPAD_WERROR=ON`  | `OFF`   | Treat compiler warnings as errors with GCC/Clang (MSVC always uses `/WX`). |

For example, with Ninja and MinGW:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DLEGACY_NOTEPAD_WERROR=ON
cmake --build build
```

### Running the unit tests

The unit tests are registered with CTest under the `unit` label. After building, run:

```powershell
ctest --test-dir build -C Release --output-on-failure -L unit
```

`-C Release` selects the configuration for multi-config generators such as Visual Studio. Single-config generators (Ninja, Makefiles) ignore it.

## Architecture

- **Entry**: `src/main.cpp` - window class, message loop, wiring modules.
- **Core**: `src/core` - shared types and globals.
- **Modules** (`src/modules`): `theme` (dark mode), `editor` (RichEdit handling), `file` (I/O & encodings), `ui` (title/status/layout), `background` (GDI+), `dialog` (find/replace/font/transparency), `commands` (menu actions).
- **Resources**: `src/notepad.rc`, `src/resource.h`, icons/menus/accelerators.

## Repository tree

```
src/
  core/           # types, globals
  modules/        # theme, editor, file, ui, background, dialog, commands
  main.cpp
  notepad.rc
CMakeLists.txt
```

## File quicklook

| File/Folder                        | Purpose                                         |
| ---------------------------------- | ----------------------------------------------- |
| `src/main.cpp`                     | Win32 entry point, WndProc, module wiring       |
| `src/core/types.h`                 | Enums, structs, app constants                   |
| `src/core/globals.*`               | Shared handles/state definitions                |
| `src/core/safe_write.*`            | Saving without damaging the previous file       |
| `src/modules/editor.*`             | RichEdit setup, word wrap, zoom                 |
| `src/modules/file.*`               | Load/save, encoding + line endings, recent list |
| `src/modules/ui.*`                 | Title/status updates, layout sizing             |
| `src/modules/theme.*`              | Dark mode title/menu/status, theming            |
| `src/modules/background.*`         | GDI+ background image/opacity/position          |
| `src/modules/dialog.*`             | Find/replace/goto, font, transparency dialogs   |
| `src/modules/commands.*`           | Menu command handlers                           |
| `src/modules/recovery.*`           | Drafts, restart recovery, `--exit`              |
| `src/notepad.rc`, `src/resource.h` | Menus, accelerators, icons                      |

## Draft recovery

Scratchpad writes verified recovery snapshots of unsaved changes to `%LOCALAPPDATA%\Scratchpad\Recovery` on a background worker. While you type, it takes a new snapshot about once a second when the worker is free. Documents over 1 MB are snapshotted less often while you keep typing: about one second apart per MB, at most 30 seconds apart. Closing, signing out, restarting and `--exit` always write the latest changes first. After a crash, any edits since the last completed snapshot can be lost.

**Restarts.** Each window registers with Windows application restart, so after a crash, a hang, an update, or a restart with **Settings → Accounts → Sign-in options → Automatically save my restartable apps** turned on, Windows reopens every window as it was: a window with unsaved changes comes back with its draft, a window showing a saved file reopens that file, and an empty window reopens empty. Each window returns to its position and size, still maximized or minimized if it was; a position on a monitor that is gone moves onto a connected one. Windows reopened this way do not take the focus. When Windows signs out, restarts, or an installer closes Scratchpad, it backs up the latest edits without asking. If unsaved changes cannot be backed up, Scratchpad holds up the restart and Windows shows why.

**Closing.** Closing a window with unsaved changes asks whether to save them. Choosing **No** sets the draft aside: it no longer reopens, but stays in **File → Recover Draft**, labeled "(closed)", for 3 days (the newest 20 are kept). **File → New** and **File → Open** set the current draft aside the same way. An emptied untitled document is not kept.

**Startup.** Opening Scratchpad without a file restores drafts that no window holds, such as those left by a crash or power loss: this window takes the newest, each other one opens in its own window, where its window last was. Opening a file also reopens those drafts in their own windows. Startup deletes expired closed drafts and files left behind by interrupted writes; a draft that would reopen is never deleted, however old. A draft that cannot be read is reported and kept.

**Exiting on request.** `scratchpad.exe --exit` asks every running Scratchpad window to back up its unsaved changes and close, without prompts, as signing out does; their drafts reopen the next time you start Scratchpad. A window with a dialog or a save prompt open declines, as does one whose changes cannot be backed up. The command shows nothing; it waits up to 30 seconds and exits with 0 when every window closed, or 1 when any declined or did not finish. Installers and deploy scripts can use it before replacing the executable.

Recovered documents preserve the source filename, encoding, and line endings. The first Save opens Save As. A successful Save removes that document's recovery snapshot.

Each draft is `{id}.draft` (or `{id}.cleared` once set aside), with its window placement in `{id}.window`. Command lines Windows uses to restart a window: `--recover={id}` reopens one draft, `--window=left,top,right,bottom,show,flags ["path"]` reopens a window without a draft, and `--restore-session` (registered by earlier builds) reopens drafts no window holds and exits if there are none.

## Saving

Saving never damages the file that was there before. Scratchpad writes the new contents to a temporary file beside it, reads it back to check it, and swaps it in with Windows' replace operation, which keeps the file's attributes, creation time and permissions. The previous file is held as a backup until the saved file is read back and checked, and is put back if the check fails. Hard links and symbolic links are written in place so they stay links, as is a file in a folder that does not allow new files; the previous contents are first copied to a backup beside the file (else under `%LOCALAPPDATA%\Scratchpad\Backups`), and a failed write is undone from it. If no backup can be made, nothing is written. A read-only or locked file is left as it was. If a failed save cannot put the previous contents back, the error names the file that holds them.

## License

MIT License - see [LICENSE](LICENSE).

## Known issues

- Windows Defender has flagged the 32-bit build (released before the rename as `legacy-notepad-x86.exe`; now `scratchpad.exe` in the Win32 release files); see issue #26: https://github.com/ForLoopCodes/legacy-notepad/issues/26

## Notes

- Windows-only (Win32 API + GDI+). Use Wine/Proton at your own risk.
- Background image modes may vary slightly across DPI/scaling settings.
- Unsigned Windows binaries can occasionally trigger heuristic antivirus detections; always verify published SHA-256 hashes.

## Queries

[x.com/forloopcodes](https://x.com/forloopcodes)
