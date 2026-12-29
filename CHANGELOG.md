# Changelog - Papilio OS

All notable changes to the Papilio OS CLI framework will be documented in this file.

## [0.4.0] - unreleased

### Added
- Machine mode: framed JSON on the serial port for AI control. A request is one line `@papilio {"id":1,"op":"call",...}`; the reply is one line `@papilio {"id":1,"ok":true,...}`. Ops: `hello`, `list`, `call`. Works whether or not the CLI is open (`PAPILIO_OS_ENABLE_MACHINE`, default on)
- `registerCommand(..., readOnly, hidden)` and `setHidden()`: hidden commands (interactive tutorials) are not listed or run in machine mode; the built-in commands (module "") are always hidden there
- `PAPILIO_OS_MACHINE_READONLY` build flag: machine calls to commands not marked read-only are refused
- `sys info`, `sys pause`, `sys resume`, `sys continue`, `sys breakpoints [on|off]`; `PapilioOS.isPaused()`, `pause()`, `resume()` and `PapilioOS.breakpoint("name")` (cooperative; the sketch keeps calling `handle()`)
- `PapilioExecStatus` value `PAPILIO_EXEC_HIDDEN`; `PAPILIO_OS_VERSION`, `PAPILIO_OS_PROTOCOL`
- `examples/MachineMode`, `tests/hw/machine_test.py` (hardware test from the PC)

### Changed
- `startTutorial()` refuses to start from a machine-mode call
- 0.3.x plugins work unchanged (new overloads only)

## [0.3.0] - unreleased

### Added
- Safe registration from global plugin objects (static, zero-initialised command table)
- `process()` and `update()` aliases for `handle()`
- `PapilioOS.startTutorial()`: shared non-blocking tutorial helper
- `PapilioOS.out()`: output goes to Serial, or to a capture buffer inside `execute()`
- Per-command argument specs and a read-only flag (`registerCommand` overload)
- `PapilioOS.execute(line, output, readOnlyOnly)` and `PapilioOS.describeJson()` for the AI control phase
- `examples/GlobalPlugin`

### Changed
- Documented that `ENABLE_PAPILIO_OS` must be a build flag, not a `#define` in the sketch (BasicCLI fixed)
- `executeCommand` alias expansion now compiles when `PAPILIO_OS_ENABLE_ALIASES` is 1 (was `#ifdef`, always true)
- The interactive CLI is unchanged for people

## [0.2.0] - 2026-01-16

### Added
- **ESC Key Toggle**: Press ESC (0x1B) to instantly enter/exit CLI mode
- **Tab Completion**: Smart completion with common prefix expansion
  - Completes module names and commands automatically
  - Shows all matches when ambiguous
- **Command History**: Navigate with Ctrl+B (previous) and Ctrl+N (next)
  - Circular buffer stores last 10 commands
  - Persistent across CLI sessions
- **ANSI Colors**: Colorized output for better readability
  - Green prompts and success messages
  - Yellow module names
  - Cyan commands and informational text
  - Red error messages
  - Configurable via `PAPILIO_OS_ENABLE_COLORS`
- **Command Aliases**: Create shortcuts with `alias` command
  - `alias <name> <expansion>` to create
  - `unalias <name>` to remove
  - Up to 16 aliases (configurable)
- **Startup Pause**: 3-second pause with ESC detection for immediate CLI access
- **AI_SKILL.md**: Comprehensive guide for AI assistants

### Changed
- **Responsive ESC Detection**: No longer requires delays in main loop
- **Color Support**: Added color helper functions for consistent styling
- **Tutorial Format**: Libraries now use colored tutorials for better UX
- **Prompt Customization**: Can change prompt via `setPrompt()`

### Fixed
- **Blocking Delays**: Removed all delays that prevented ESC responsiveness
- **Tab Completion Edge Cases**: Handles empty input, no matches, and ambiguous matches correctly
- **Color Bleeding**: Proper reset codes prevent color from affecting subsequent output

### Documentation
- Updated README.md with all new features
- Added AI_SKILL.md for AI assistant guidance
- Expanded troubleshooting section
- Added configuration reference

## [0.1.0] - Initial Release

### Added
- Keyword activation ("papilio")
- Auto-registration pattern for library plugins
- Command dispatch system
- Built-in help and modules commands
- Tutorial framework
- Zero-overhead design when disabled
- Basic command line editing
