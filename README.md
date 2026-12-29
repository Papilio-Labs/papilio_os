# Papilio OS - Interactive CLI Framework

Optional CLI framework for Papilio libraries that provides an interactive serial console for hardware discovery, testing, and learning.

## Features

- **ESC Key Toggle**: Press ESC to enter/exit CLI mode instantly
- **Auto-Registration**: Library plugins register automatically - no user setup needed
- **Command Dispatch**: Route commands to appropriate library handlers
- **Tab Completion**: Smart completion with common prefix expansion
- **Command History**: Navigate with Ctrl+B (previous) and Ctrl+N (next)
- **ANSI Colors**: Colorized prompts, modules, commands, and errors
- **Command Aliases**: Create shortcuts for frequently-used commands
- **Built-in Help**: Discover available modules and commands
- **Tutorial Support**: Libraries provide interactive step-by-step guides
- **Zero Overhead**: When disabled, compiles to nothing

## Quick Start

### 1. Enable Papilio OS

Add to your `platformio.ini`:

```ini
build_flags = 
    -D ENABLE_PAPILIO_OS

monitor_filters = colorize  # Enable ANSI color display
```

> **`ENABLE_PAPILIO_OS` must be a build flag.** The library's plugin code lives in
> `.cpp` files of the libraries, and those only see flags from `build_flags`.
> A `#define ENABLE_PAPILIO_OS` at the top of the sketch enables only the sketch's own
> view of the header and gives link errors such as `undefined reference to PapilioOSClass::begin`.

### 2. Include and Initialize

```cpp
// ENABLE_PAPILIO_OS comes from build_flags, not from a #define here
#include <PapilioOS.h>

void setup() {
    Serial.begin(115200);
    PapilioOS.begin();
    
    // Your other setup code...
}

void loop() {
    PapilioOS.handle();
    
    // Optional: suppress output during CLI mode
    if (!PapilioOS.isInCLIMode()) {
        Serial.println("Sensor data...");
    }
}
```

### 3. Use the CLI

Press **ESC** to enter CLI mode, or type "papilio" followed by Enter:

```
[Pressed ESC]

========================================
   Papilio OS v0.1.0
========================================
Type 'help' for available commands
Type 'modules' to see registered modules
Type 'exit' to leave CLI mode

[papilio] help
Papilio OS - Interactive CLI Framework

Built-in commands:
  help              - Show this help message
  modules           - List all registered modules
  alias <name> <cmd> - Create command alias
  unalias <name>    - Remove alias
  exit / quit       - Exit Papilio OS CLI

wb_register commands:
  wb_register list - List all registers
  wb_register read <addr> - Read register value
  wb_register write <addr> <value> - Write to register
  wb_register tutorial - Interactive tutorial

[papilio] w[TAB]    # Tab completion
wb_bram  wb_register

[papilio] wb_[TAB]  # Common prefix completed
[papilio] wb_b[TAB] # Unique match completed
[papilio] wb_bram info
BRAM Memory Info:
  Base Address: 0x8000
  Size: 4096 bytes

[papilio] [Ctrl+B]  # Previous command
[papilio] wb_bram info

[papilio] exit
[Exited CLI mode]
Press ESC to re-enter CLI
```

## Library Integration

Papilio libraries can provide OS plugins that automatically register commands when `ENABLE_PAPILIO_OS` is defined.

### Creating a Plugin

```cpp
// MyLibraryOS.h
#ifndef MY_LIBRARY_OS_H
#define MY_LIBRARY_OS_H

#ifdef ENABLE_PAPILIO_OS

#include <PapilioOS.h>
#include "MyLibrary.h"

class MyLibraryOS {
public:
    MyLibraryOS(MyLibrary* device);
    
private:
    MyLibrary* _device;
    void registerCommands();
    
    static void handleStatus(int argc, char** argv);
    static void handleTutorial(int argc, char** argv);
    
    static MyLibraryOS* _instance;
};

#endif // ENABLE_PAPILIO_OS
#endif // MY_LIBRARY_OS_H
```

```cpp
// MyLibraryOS.cpp
#include "MyLibraryOS.h"

#ifdef ENABLE_PAPILIO_OS

MyLibraryOS* MyLibraryOS::_instance = nullptr;

MyLibraryOS::MyLibraryOS(MyLibrary* device) : _device(device) {
    _instance = this;
    registerCommands();
}

void MyLibraryOS::registerCommands() {
    PapilioOS.registerCommand("mylib", "status", handleStatus, "Show status");
    PapilioOS.registerCommand("mylib", "tutorial", handleTutorial, "Interactive guide");
}

void MyLibraryOS::handleStatus(int argc, char** argv) {
    if (!_instance || !_instance->_device) {
        Serial.println("Error: Device not initialized");
        return;
    }
    Serial.printf("Status: 0x%02X\n", _instance->_device->getStatus());
}

void MyLibraryOS::handleTutorial(int argc, char** argv) {
    Serial.println("Welcome to the tutorial...");
    // Interactive tutorial implementation
}

#endif // ENABLE_PAPILIO_OS
```

### Global plugin objects are safe

The command table is statically allocated and zero-initialised, so a plugin object
declared as a global (`MyLibraryOS plugin(&device);` at file scope) may register
before the `PapilioOS` global has been constructed. C++ does not define the order of
global construction across files, and registering into a not-yet-constructed object used to
lose commands. Plugins registered in `setup()` still work as before.

### Tutorials without blocking

Use `PapilioOS.startTutorial()` from a `tutorial` command handler instead of waiting in a
`while (!Serial.available()) delay(10);` loop. Each Enter runs the current step's command line
through the normal dispatcher and shows the next step; `exit` or `quit` ends it.
`loop()` keeps running and nothing blocks.

```cpp
void MyLibraryOS::handleTutorial(int argc, char** argv) {
    static const PapilioTutorialStep steps[] = {
        {"Check the device status", "mylib status"},
        {"Read a value",            "mylib read 0"},
    };
    PapilioOS.startTutorial("MyLibrary tutorial", steps, 2, "Run 'mylib help' for more.");
}
```

### Print through `PapilioOS.out()`

Command handlers should print with `PapilioOS.out().println(...)` / `.printf(...)` instead of
`Serial`. It is `Serial` in the interactive CLI and the capture buffer inside `execute()`.

### Argument specs, read-only commands and captured output (for AI control)

Optional, and invisible in the interactive CLI:

```cpp
static const PapilioArgSpec readArgs[] = {
    {"addr", PAPILIO_ARG_INT, true, "Register address"},
};
PapilioOS.registerCommand("mylib", "read", handleRead, "Read a register",
                          readArgs, 1, /*readOnly=*/true);

String output;
PapilioExecStatus status = PapilioOS.execute("mylib read 3", output, /*readOnlyOnly=*/true);
// status: PAPILIO_EXEC_OK, _UNKNOWN, _NOT_READ_ONLY, _BAD_ARGS, _EMPTY or _BUSY
PapilioOS.describeJson(Serial);   // every command with help, readOnly and argument specs as JSON
```

Commands registered the old way (no specs) count as not read-only, so
`readOnlyOnly` refuses them. Output is captured only from handlers that print
through `PapilioOS.out()`.

### Command Handler Signature

```cpp
void handler(int argc, char** argv);
```

- `argc`: Number of arguments (including command name)
- `argv`: Array of argument strings

Example: `mylib status foo` → `argc=2`, `argv={"status", "foo"}`

## API Reference

### PapilioOSClass

#### Initialization

```cpp
bool begin(const char* keyword = "papilio");
```
Initialize the CLI framework. Call after `Serial.begin()`.

#### Main Loop

```cpp
void handle();
```
Process serial input. Call frequently in `loop()`. This is the one loop call;
`process()` and `update()` are aliases that do the same thing, so older sketches keep working.

#### State

```cpp
bool isInCLIMode() const;
```
Returns `true` if currently in CLI mode.

```cpp
void exitCLI();
```
Exit CLI mode programmatically.

#### Command Registration

```cpp
bool registerCommand(const char* module, const char* command,
                    PapilioCommandHandler handler, const char* help = nullptr);
```
Register a new command. Returns `false` if command limit reached.

#### Output Helpers

```cpp
void printIfNotCLI(const char* text);
void printfIfNotCLI(const char* format, ...);
```
Print only when not in CLI mode (convenience wrappers).

#### Configuration

```cpp
void setPrompt(const char* prompt);
const char* getPrompt() const;
```
Customize the CLI prompt (default: `[papilio] `).

## Configuration Options

Define before including PapilioOS.h:

| Define | Default | Description |
|--------|---------|-------------|
| `PAPILIO_OS_MAX_COMMANDS` | 64 | Maximum registered commands |
| `PAPILIO_OS_MAX_CMD_LENGTH` | 128 | Maximum command line length |
| `PAPILIO_OS_MAX_ARGS` | 16 | Maximum arguments per command |
| `PAPILIO_OS_KEYWORD_BUFFER_SIZE` | 16 | Keyword detection buffer |
| `PAPILIO_OS_DEFAULT_KEYWORD` | "papilio" | Default activation keyword |
| `PAPILIO_OS_ENABLE_HISTORY` | 1 | Enable command history (Ctrl+B/N) |
| `PAPILIO_OS_HISTORY_SIZE` | 10 | Number of commands to remember |
| `PAPILIO_OS_ENABLE_ALIASES` | 1 | Enable command aliases |
| `PAPILIO_OS_MAX_ALIASES` | 16 | Maximum number of aliases |
| `PAPILIO_OS_ENABLE_COLORS` | 1 | Enable ANSI color output |

## Enhanced CLI Features

### Tab Completion

Press TAB to auto-complete module names and commands:
- First TAB: Completes to common prefix or unique match
- Second TAB: Shows all possible completions if ambiguous

### Command History

Navigate previous commands:
- **Ctrl+B** (0x02): Previous command
- **Ctrl+N** (0x0E): Next command

Maintains 10 most recent commands by default.

### Command Aliases

Create shortcuts for frequently-used commands:
```
[papilio] alias r wb_register read
[papilio] r 0x0100
Register 0x0100 = 0x42
```

### ANSI Colors

Colorized output for better readability:
- **Green**: Prompts and success messages
- **Yellow**: Module names
- **Cyan**: Commands and informational text
- **Red**: Error messages

Enable in PlatformIO monitor: `monitor_filters = colorize`

## Zero Overhead Design

When `ENABLE_PAPILIO_OS` is not defined:

- All OS code is excluded via preprocessor
- `PapilioOS.handle()` compiles to empty function
- `PapilioOS.isInCLIMode()` always returns `false`
- `PapilioOS.printIfNotCLI()` directly calls `Serial.print()`
- No RAM or flash overhead
- No runtime cost

## Available Plugins

Libraries with OS support:

- **papilio_wb_register**: Commands for Wishbone register access
- **papilio_wb_bram**: Commands for BRAM read/write/dump

## Troubleshooting

### CLI doesn't activate
- Press ESC key or type "papilio" followed by Enter
- Ensure `ENABLE_PAPILIO_OS` is defined
- Call `PapilioOS.begin()` in setup
- Call `PapilioOS.handle()` in loop frequently (no blocking delays)

### Colors not showing
- Add `monitor_filters = colorize` to platformio.ini
- Ensure terminal supports ANSI escape sequences
- Check `PAPILIO_OS_ENABLE_COLORS` is defined (default: enabled)

### Tab completion not working
- Ensure `Serial.read()` is not called elsewhere in loop
- Check no blocking delays prevent `PapilioOS.handle()` execution
- Verify commands are registered before use

### No modules appear
- Include library headers with OS support
- Ensure libraries are compiled with `ENABLE_PAPILIO_OS`
- Check that library creates OS plugin instance

### Commands not working
- Type `modules` to see available modules
- Type `<module> help` for module commands
- Check command syntax in help output

## License

MIT License - See LICENSE file for details.

## Machine mode (AI control)

Papilio OS also speaks a framed JSON protocol on the same serial port, so a program (for example the Papilio Loader MCP server) can list and call commands without parsing human output. People can keep using the CLI.

- A request is one line starting with `@papilio ` followed by one JSON object with a numeric `id` and an `op`. Every reply is one line starting with `@papilio ` and carrying the same `id`. Any other line is ordinary output and is ignored by the protocol. A request line is at most 512 bytes.
- `{"id":1,"op":"hello"}` returns `protocol`, `os` (version), `build`, `readOnly`, `commands`, `paused`, `breakpoints`, `uptimeMs`. The protocol version is `PAPILIO_OS_PROTOCOL` (1).
- `{"id":2,"op":"list"}` returns the visible commands (module, command, help, readOnly, args). A long list is split: when a reply has `"next":N`, ask again with `{"op":"list","from":N}`.
- `{"id":3,"op":"call","module":"demo","command":"count","args":["2"]}` runs the command and returns `ok`, `status` and the printed `output` (at most 1200 bytes, then `"truncated":true`). `"line":"demo count 2"` works instead of module, command and args. Arguments cannot contain spaces.
- `status` is one of `ok`, `empty`, `unknown`, `bad_args`, `not_read_only`, `hidden`, `busy`, `too_long`, `bad_request`.
- Hidden commands (register with `hidden = true`, or `setHidden()`) and the built-in CLI commands are not listed and cannot be called. Mark interactive tutorials hidden.
- Build with `-DPAPILIO_OS_MACHINE_READONLY` to make a firmware refuse calls to commands not registered as read-only.
- Events are lines like `@papilio {"event":"breakpoint","name":"loop"}`.

Pause and breakpoints are cooperative: `sys pause` sets a flag that the sketch checks with `PapilioOS.isPaused()`; after `sys breakpoints on`, `PapilioOS.breakpoint("name")` stops the sketch, sends the event, and waits (still calling `handle()`) until `sys continue`. A sketch that never calls `handle()` cannot be paused or controlled.
