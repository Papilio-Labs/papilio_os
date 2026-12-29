# AI Assistant Skills: Papilio OS CLI Framework

## Library Overview

**Papilio OS** is an optional interactive CLI framework for Papilio libraries. It provides:
- ESC key instant toggle (0x1B) for CLI entry/exit
- Tab completion with common prefix expansion
- Command history (Ctrl+B previous, Ctrl+N next)
- ANSI colors (green/yellow/cyan/red)
- Command aliases (shortcuts)
- Auto-registration pattern for library plugins

**Key Design**: Zero overhead when disabled. All code conditionally compiled via `#ifdef ENABLE_PAPILIO_OS`. `ENABLE_PAPILIO_OS` must be a **build flag** (`-DENABLE_PAPILIO_OS` in `build_flags`); a `#define` in the sketch gives link errors.

## When to Use This Library

- User wants interactive serial console for hardware testing
- Project needs CLI commands for Wishbone registers, BRAM, or custom hardware
- Debugging requires runtime inspection and control
- Creating tutorials or learning materials for hardware libraries

## Core Architecture

### Main Class: PapilioOSClass

**Singleton pattern**: Access via global `PapilioOS` object.

**Lifecycle:**
```cpp
void setup() {
    Serial.begin(115200);
    PapilioOS.begin();  // Initialize with default keyword "papilio"
}

void loop() {
    PapilioOS.handle();  // MUST call frequently, no blocking delays!
    
    if (!PapilioOS.isInCLIMode()) {
        // User code runs here when not in CLI
    }
}
```

**Critical**: `PapilioOS.handle()` must be called every loop iteration without delays. Blocking code (like `delay(1000)`) prevents ESC detection and makes CLI unresponsive.

### State Machine

1. **Startup**: 3-second pause checking for ESC key
2. **Keyword Detection**: Monitors for "papilio" + Enter or ESC (0x1B)
3. **CLI Active**: Processes commands, tab completion, history
4. **Exit**: Type "exit"/"quit" or press ESC

### Entry Methods

- **ESC key**: Instant entry/exit (0x1B character)
- **Keyword**: Type "papilio" then Enter (legacy method)

### Command Registration

Modules register commands at construction time:

```cpp
PapilioOS.registerCommand(
    "module_name",  // Module (e.g., "wb_bram")
    "command",      // Command (e.g., "read")
    handler,        // Function pointer
    "Help text"     // Optional help
);
```

## Library Plugin Pattern

All Papilio libraries with OS support follow this pattern:

### Header (MyLibraryOS.h)
```cpp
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
    
    // Static handlers
    static void handleCommand(int argc, char** argv);
    static void handleTutorial(int argc, char** argv);
    
    static MyLibraryOS* _instance;
};

#endif // ENABLE_PAPILIO_OS
#endif
```

### Implementation (MyLibraryOS.cpp)
```cpp
#include "MyLibraryOS.h"

#ifdef ENABLE_PAPILIO_OS

MyLibraryOS* MyLibraryOS::_instance = nullptr;

MyLibraryOS::MyLibraryOS(MyLibrary* device) : _device(device) {
    _instance = this;
    registerCommands();  // Auto-register
}

void MyLibraryOS::registerCommands() {
    PapilioOS.registerCommand("mylib", "status", handleStatus, "Show status");
    PapilioOS.registerCommand("mylib", "tutorial", handleTutorial, "Tutorial");
}

void MyLibraryOS::handleStatus(int argc, char** argv) {
    if (!_instance || !_instance->_device) {
        Serial.println("Error: Device not initialized");
        return;
    }
    // Use _instance->_device to access hardware
}

#endif // ENABLE_PAPILIO_OS
```

### Main Application
```cpp
#include <PapilioOS.h>
#include <MyLibrary.h>

MyLibrary myLib(0x1000);          // Programmatic API
MyLibraryOS myLibOS(&myLib);      // Auto-registers CLI commands

void setup() {
    Serial.begin(115200);
    PapilioOS.begin();
    myLib.begin();
}

void loop() {
    PapilioOS.handle();  // Always call this
}
```

## Command Handler Guidelines

### Handler Signature
```cpp
void handler(int argc, char** argv);
```

- `argc`: Argument count (includes module and command names)
- `argv[0]`: Module name
- `argv[1]`: Command name  
- `argv[2+]`: User arguments

Example: `wb_bram read 0x8000 32` → `argc=4`, `argv={"wb_bram", "read", "0x8000", "32"}`

### Required Commands

Every module MUST implement:
- `help` - Show available commands
- `tutorial` - Interactive step-by-step guide

### Tutorial Best Practices

1. **Always work**: Don't require pre-configuration
2. **Sequential steps**: Present one at a time with prompts
3. **Use colors**: Cyan titles, yellow steps, green completion
4. **Allow exit**: Check for "exit" or "quit" input
5. **Validate**: Confirm user progress before next step

Example tutorial structure:
```cpp
void handleTutorial(int argc, char** argv) {
    Serial.println("\033[1;36m=== Tutorial ===\033[0m");  // Cyan
    Serial.println("\033[1;33mStep 1:\033[0m Info command");  // Yellow
    // ... interactive steps
    Serial.println("\033[1;32mTutorial complete!\033[0m");  // Green
}
```

## ANSI Color Codes

Use `PapilioOS` color helper or raw codes:

```cpp
// Via helper
Serial.printf("%s%s%s", 
    PapilioOS.color(PAPILIO_COLOR_CYAN),
    "Text",
    PapilioOS.color(PAPILIO_COLOR_RESET));

// Raw ANSI
"\033[1;32m"  // Bright Green
"\033[1;33m"  // Bright Yellow (warnings)
"\033[1;36m"  // Bright Cyan (info)
"\033[1;31m"  // Bright Red (errors)
"\033[0m"     // Reset
```

**Important**: Always reset after colored text!

## Tab Completion

Completion automatically handles:
- Module names (first word)
- Commands within module (second word)
- Common prefix expansion

Example flow:
1. User types `w<TAB>` → completes to `wb_` (common prefix)
2. User types `b<TAB>` → completes to `wb_bram` (unique match)
3. User types `<TAB><TAB>` → shows all `wb_bram` commands

No plugin code needed - completion is automatic based on registered commands.

## Command History

- **Ctrl+B** (0x02): Previous command
- **Ctrl+N** (0x0E): Next command
- Circular buffer, 10 entries default

No plugin code needed - history is automatic.

## Common Tasks

### Adding New Command

```cpp
void MyLibraryOS::registerCommands() {
    PapilioOS.registerCommand("mylib", "newcmd", handleNewCmd, "Description");
}

void MyLibraryOS::handleNewCmd(int argc, char** argv) {
    if (argc < 3) {
        Serial.println("Usage: mylib newcmd <param>");
        return;
    }
    
    uint32_t param = strtoul(argv[2], nullptr, 0);
    _instance->_device->doSomething(param);
    Serial.printf("Result: 0x%08lX\n", _instance->_device->getResult());
}
```

### Parsing Arguments

```cpp
// Hex or decimal
uint32_t value = strtoul(argv[2], nullptr, 0);  // Auto-detects 0x prefix

// String comparison
if (strcmp(argv[2], "option") == 0) { ... }

// Validation
if (argc < 4) {
    Serial.println("Error: Missing required argument");
    return;
}
```

### Interactive Prompts

```cpp
Serial.println("Enter value (or 'exit' to quit): ");
while (!Serial.available()) {
    delay(10);
}

String input = Serial.readStringUntil('\n');
input.trim();

if (input == "exit" || input == "quit") {
    return;
}
```

## Debugging Issues

### ESC not responsive
**Cause**: Blocking delays in loop (e.g., `delay(1000)`)
**Fix**: Remove delays, use `millis()` timing instead

### Colors not showing
**Cause**: PlatformIO monitor doesn't filter by default
**Fix**: Add `monitor_filters = colorize` to platformio.ini

### Commands not found
**Check**: 
1. Module registered? Use `modules` command
2. Command registered? Use `<module> help`
3. Spelling correct? Tab completion helps

### Plugin not auto-registering
**Check**:
1. `#ifdef ENABLE_PAPILIO_OS` guards present?
2. OS plugin instance created in main?
3. Constructor called before `PapilioOS.begin()`?

## Configuration

All settings in PapilioOS.h with defaults:

```cpp
#define PAPILIO_OS_MAX_COMMANDS 64
#define PAPILIO_OS_MAX_CMD_LENGTH 128
#define PAPILIO_OS_ENABLE_HISTORY 1
#define PAPILIO_OS_HISTORY_SIZE 10
#define PAPILIO_OS_ENABLE_ALIASES 1
#define PAPILIO_OS_MAX_ALIASES 16
#define PAPILIO_OS_ENABLE_COLORS 1
```

Override by defining before including header.

## Reference Implementations

Study these for patterns:
- `papilio_wb_register` - Basic register access
- `papilio_wb_bram` - Memory operations with tutorial
- `papilio_wishbone_bus` - Test suite integration

## Common Mistakes to Avoid

1. ❌ Calling `Serial.read()` elsewhere in code (conflicts with handle())
2. ❌ Using `delay()` in main loop (blocks ESC detection)
3. ❌ Forgetting `#ifdef ENABLE_PAPILIO_OS` guards
3a. ❌ Using `#define ENABLE_PAPILIO_OS` in the sketch instead of `-DENABLE_PAPILIO_OS` in `build_flags`
3b. ❌ Blocking tutorials (`while (!Serial.available())`); use `PapilioOS.startTutorial()`
4. ❌ Missing color reset `\033[0m` (bleeds color to next output)
5. ❌ Storing `argc`/`argv` pointers (they're temporary)
6. ❌ Not checking `_instance` null in static handlers
7. ❌ Requiring hardware setup before tutorial runs

## Performance Notes

- `handle()` is lightweight when no input available
- ESC detection: ~10μs per loop iteration
- Tab completion: ~50μs to search 64 commands
- Command dispatch: ~100μs average
- No heap allocations in normal operation

## Future Enhancements (Not Yet Implemented)

- Multi-line editing
- Command scripting from files
- Telnet/network access
- Command output redirection

---

**For more information**: See [README.md](README.md) for user documentation.

## Plugin rules added in 0.3.0

- Global plugin objects are safe: the command table is static and zero-initialised.
- One loop call: `PapilioOS.handle()` (`process()` and `update()` are aliases).
- Print through `PapilioOS.out()`, not `Serial`, so `execute()` can capture the output.
- Tutorials: `PapilioOS.startTutorial(title, steps, count, outro)` from the `tutorial` handler; never wait for input in a handler.
- Register with specs where it helps: `registerCommand(module, cmd, handler, help, args, argCount, readOnly)`.
  Mark commands `readOnly` only if they never write hardware or change state.
- AI control: `PapilioOS.execute(line, output, readOnlyOnly)` and `PapilioOS.describeJson(Serial)`.
