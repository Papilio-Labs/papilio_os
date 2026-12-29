#include "PapilioOS.h"

#ifdef ENABLE_PAPILIO_OS

#include <stdarg.h>

// Command table: static storage, zero-initialised before any constructor runs,
// so plugin objects constructed before PapilioOS (global init order is
// unspecified across files) can still register safely.
PapilioCommand PapilioOSClass::_commands[PAPILIO_OS_MAX_COMMANDS];
int PapilioOSClass::_commandCount = 0;
Print* PapilioOSClass::_out = nullptr;

// Global instance
PapilioOSClass PapilioOS;

PapilioOSClass::PapilioOSClass()
    : _initialized(false)
    , _inCLIMode(false)
    , _keyword(PAPILIO_OS_DEFAULT_KEYWORD)
    , _prompt("[papilio] ")
    , _keywordIndex(0)
    , _cmdIndex(0)
#if PAPILIO_OS_ENABLE_HISTORY
    , _historyCount(0)
    , _historyIndex(-1)
    , _historyNavigating(-1)
#endif
#if PAPILIO_OS_ENABLE_ALIASES
    , _aliasCount(0)
#endif
#if PAPILIO_OS_ENABLE_MULTILINE
    , _inMultilineMode(false)
    , _multilineIndex(0)
#endif
#if PAPILIO_OS_ENABLE_COLORS
    , _colorsEnabled(true)  // Default: colors on
#endif
    , _escState(ESC_NONE)
    , _escIndex(0)
    , _paused(false)
    , _bpEnabled(false)
    , _bpName(nullptr)
    , _machineExec(false)
#if PAPILIO_OS_ENABLE_MACHINE
    , _mLen(0)
    , _mMatch(0)
    , _mActive(false)
    , _mOverflow(false)
    , _mAtLineStart(true)
#endif
{
    memset(_keywordBuffer, 0, sizeof(_keywordBuffer));
    memset(_cmdBuffer, 0, sizeof(_cmdBuffer));
    memset(&_tutorial, 0, sizeof(_tutorial));
    memset(_escBuffer, 0, sizeof(_escBuffer));
    
#if PAPILIO_OS_ENABLE_HISTORY
    memset(_history, 0, sizeof(_history));
#endif
#if PAPILIO_OS_ENABLE_ALIASES
    memset(_aliases, 0, sizeof(_aliases));
#endif
#if PAPILIO_OS_ENABLE_MULTILINE
    memset(_multilineBuffer, 0, sizeof(_multilineBuffer));
#endif
}

bool PapilioOSClass::begin(const char* keyword) {
    if (keyword) {
        _keyword = keyword;
    }
    
    _initialized = true;
    _inCLIMode = false;
    _keywordIndex = 0;
    _cmdIndex = 0;
    
    // Register built-in commands
    registerCommand("", "help", handleHelp, "Show this help message");
    registerCommand("", "exit", handleExit, "Exit Papilio OS CLI");
    registerCommand("", "quit", handleExit, "Exit Papilio OS CLI");
    registerCommand("", "modules", handleModules, "List all registered modules");
    static const PapilioArgSpec bpArgs[] = {{"state", PAPILIO_ARG_FLAG, false, "on or off; omit to show"}};
    registerCommand("sys", "info", handleSysInfo, "Firmware, Papilio OS version, modules, pause state",
                    nullptr, 0, true);
    registerCommand("sys", "pause", handleSysPause, "Pause the sketch (it must check isPaused())",
                    nullptr, 0, false);
    registerCommand("sys", "resume", handleSysResume, "Resume after sys pause or a breakpoint",
                    nullptr, 0, false);
    registerCommand("sys", "continue", handleSysResume, "Continue from a breakpoint (same as sys resume)",
                    nullptr, 0, false);
    registerCommand("sys", "breakpoints", handleSysBreakpoints, "Turn breakpoints on or off, or show the state",
                    bpArgs, 1, false);
    
#if PAPILIO_OS_ENABLE_ALIASES
    registerCommand("", "alias", handleAlias, "Define alias: alias <name> <expansion>");
    registerCommand("", "unalias", handleUnalias, "Remove alias: unalias <name>");
#endif

#if PAPILIO_OS_ENABLE_COLORS
    registerCommand("", "color", handleColor, "Toggle color mode: color [on|off]");
#endif
    
#if PAPILIO_OS_ENABLE_STARTUP_PAUSE
    // Show startup prompt with pause
    out().println("\n========================================");
    out().println("   Papilio OS v" PAPILIO_OS_VERSION);
    out().println("========================================");
#if PAPILIO_OS_ENABLE_ESC_TOGGLE
    out().println("Press ESC to enter CLI (3 seconds)...");
#else
    out().println("Type 'papilio' to enter CLI (3 seconds)...");
#endif
    out().println();
    
    unsigned long startTime = millis();
    while (millis() - startTime < PAPILIO_OS_STARTUP_PAUSE_MS) {
        // Check frequently for better ESC responsiveness
        while (Serial.available()) {
            char c = Serial.read();
#if PAPILIO_OS_ENABLE_ESC_TOGGLE
            if (c == 0x1B) {  // ESC key
                _inCLIMode = true;
                printWelcome();
                return true;
            }
#endif
            // Also check for keyword
            processKeywordChar(c);
            if (_inCLIMode) {
                return true;
            }
        }
        delay(10);  // Small delay to prevent tight loop
    }
    out().println("Continuing without CLI...\n");
#endif
    
    return true;
}

void PapilioOSClass::handle() {
    if (!_initialized) return;
    
    while (Serial.available()) {
        char c = Serial.read();
#if PAPILIO_OS_ENABLE_MACHINE
        if (machineFeed(c)) continue;
#endif
        handleNormalChar(c);
    }
}

void PapilioOSClass::handleNormalChar(char c) {
#if PAPILIO_OS_ENABLE_ESC_TOGGLE
    // Check for ESC key to toggle CLI
    if (c == 0x1B) {  // ESC key
        _inCLIMode = !_inCLIMode;
        if (_inCLIMode) {
            out().println();
            printWelcome();
        } else {
            out().println("\n[Exited CLI mode]");
            out().println("Press ESC to re-enter CLI\n");
        }
        return;
    }
#endif

    if (_inCLIMode) {
        processCommandChar(c);
    } else {
        processKeywordChar(c);
    }
}

bool PapilioOSClass::isInCLIMode() const {
    return _inCLIMode;
}

bool PapilioOSClass::registerCommand(const char* module, const char* command,
                                      PapilioCommandHandler handler, const char* help) {
    return registerCommand(module, command, handler, help, nullptr, 0, false);
}

bool PapilioOSClass::registerCommand(const char* module, const char* command,
                                      PapilioCommandHandler handler, const char* help,
                                      const PapilioArgSpec* args, uint8_t argCount, bool readOnly) {
    return registerCommand(module, command, handler, help, args, argCount, readOnly, false);
}

bool PapilioOSClass::setHidden(const char* module, const char* command, bool hidden) {
    PapilioCommand* cmd = findCommand(module ? module : "", command ? command : "");
    if (!cmd) return false;
    cmd->hidden = hidden;
    return true;
}

bool PapilioOSClass::registerCommand(const char* module, const char* command,
                                      PapilioCommandHandler handler, const char* help,
                                      const PapilioArgSpec* args, uint8_t argCount, bool readOnly,
                                      bool hidden) {
    if (!module || !command) {
        return false;
    }

    // Check for duplicate
    for (int i = 0; i < _commandCount; i++) {
        if (strcmp(_commands[i].module, module) == 0 &&
            strcmp(_commands[i].command, command) == 0) {
            // Update existing
            _commands[i].handler = handler;
            _commands[i].help = help;
            _commands[i].args = args;
            _commands[i].argCount = argCount;
            _commands[i].readOnly = readOnly;
            _commands[i].hidden = hidden;
            return true;
        }
    }

    if (_commandCount >= PAPILIO_OS_MAX_COMMANDS) {
        return false;
    }

    _commands[_commandCount].module = module;
    _commands[_commandCount].command = command;
    _commands[_commandCount].handler = handler;
    _commands[_commandCount].help = help;
    _commands[_commandCount].args = args;
    _commands[_commandCount].argCount = argCount;
    _commands[_commandCount].readOnly = readOnly;
    _commands[_commandCount].hidden = hidden;
    _commandCount++;

    return true;
}

void PapilioOSClass::printIfNotCLI(const char* text) {
    if (!_inCLIMode) {
        out().print(text);
    }
}

void PapilioOSClass::printfIfNotCLI(const char* format, ...) {
    if (!_inCLIMode) {
        char buffer[256];
        va_list args;
        va_start(args, format);
        vsnprintf(buffer, sizeof(buffer), format, args);
        va_end(args);
        out().print(buffer);
    }
}

const char* PapilioOSClass::getPrompt() const {
    return _prompt;
}

void PapilioOSClass::setPrompt(const char* prompt) {
    _prompt = prompt;
}

void PapilioOSClass::exitCLI() {
    _inCLIMode = false;
    _cmdIndex = 0;
    out().println("\nExited Papilio OS. Type 'papilio' to return.\n");
}

int PapilioOSClass::getCommandCount() const {
    return _commandCount;
}

void PapilioOSClass::listModules() {
    out().println("\nRegistered modules:");
    
    // Find unique modules
    const char* seen[PAPILIO_OS_MAX_COMMANDS];
    int seenCount = 0;
    
    for (int i = 0; i < _commandCount; i++) {
        const char* mod = _commands[i].module;
        if (mod[0] == '\0') continue; // Skip built-in commands
        
        // Check if already seen
        bool found = false;
        for (int j = 0; j < seenCount; j++) {
            if (strcmp(seen[j], mod) == 0) {
                found = true;
                break;
            }
        }
        
        if (!found) {
            out().printf("  %s\n", mod);
            seen[seenCount++] = mod;
        }
    }
    
    if (seenCount == 0) {
        out().println("  (no modules registered)");
    }
    
    out().println("\nType '<module> help' for module-specific commands.");
}

void PapilioOSClass::listModuleCommands(const char* module) {
    out().printf("\nCommands for '%s':\n", module);
    
    bool found = false;
    for (int i = 0; i < _commandCount; i++) {
        if (strcmp(_commands[i].module, module) == 0) {
            out().printf("  %s %s", module, _commands[i].command);
            if (_commands[i].help) {
                out().printf(" - %s", _commands[i].help);
            }
            out().println();
            found = true;
        }
    }
    
    if (!found) {
        out().println("  (no commands found)");
    }
}

// Private methods

void PapilioOSClass::processKeywordChar(char c) {
    // Ignore non-printable except newline
    if (c < 32 && c != '\n' && c != '\r') return;
    
    // Check if this character matches the keyword
    int keywordLen = strlen(_keyword);
    
    if (tolower(c) == tolower(_keyword[_keywordIndex])) {
        _keywordBuffer[_keywordIndex] = c;
        _keywordIndex++;
        
        if (_keywordIndex >= keywordLen) {
            // Keyword matched!
            _inCLIMode = true;
            _keywordIndex = 0;
            _cmdIndex = 0;
            printWelcome();
        }
    } else if (c == '\n' || c == '\r') {
        // Reset on newline
        _keywordIndex = 0;
    } else {
        // Reset and check if this char starts keyword
        _keywordIndex = 0;
        if (tolower(c) == tolower(_keyword[0])) {
            _keywordBuffer[0] = c;
            _keywordIndex = 1;
        }
    }
}

void PapilioOSClass::processCommandChar(char c) {
    if (c == '\r') return; // Ignore CR
    
#if PAPILIO_OS_ENABLE_HISTORY
    // Ctrl+B (0x02) = back/previous command
    if (c == 0x02) {
        handleArrowUp();
        return;
    }
    // Ctrl+N (0x0E) = next command  
    if (c == 0x0E) {
        handleArrowDown();
        return;
    }
#endif

#if PAPILIO_OS_ENABLE_COMPLETION
    // Tab key = completion
    if (c == '\t' || c == 0x09) {
        handleTab();
        return;
    }
#endif
    
    if (c == '\n') {
        // Command complete
        out().println(); // Echo newline
        _cmdBuffer[_cmdIndex] = '\0';
        
        if (_cmdIndex > 0 || _tutorial.active) {
#if PAPILIO_OS_ENABLE_HISTORY
            if (_cmdIndex > 0) addToHistory(_cmdBuffer);  // Save to history
            _historyIndex = -1;  // Reset history navigation
#endif
            executeCommand();
        }
        
        _cmdIndex = 0;
        
        if (_inCLIMode && !_tutorial.active) {
#if PAPILIO_OS_ENABLE_COLORS
            out().printf("%s%s%s", color(PAPILIO_COLOR_PROMPT), _prompt, color(PAPILIO_COLOR_RESET));
#else
            out().print(_prompt);
#endif
        }
    } else if (c == 127 || c == 8) {
        // Backspace/Delete
        if (_cmdIndex > 0) {
            _cmdIndex--;
            out().print("\b \b"); // Erase character
        }
    } else if (c >= 32 && _cmdIndex < PAPILIO_OS_MAX_CMD_LENGTH - 1) {
        // Printable character
        _cmdBuffer[_cmdIndex++] = c;
        out().print(c); // Echo
    }
}

void PapilioOSClass::executeCommand() {
    if (_tutorial.active && !_tutorial.dispatching) {
        tutorialLine(_cmdBuffer);
        return;
    }
#if PAPILIO_OS_ENABLE_ALIASES
    // Expand alias before processing
    const char* expanded = expandAlias(_cmdBuffer);
    if (expanded != _cmdBuffer) {
        // Alias was expanded, copy back to buffer
        strncpy(_cmdBuffer, expanded, PAPILIO_OS_MAX_CMD_LENGTH - 1);
        _cmdBuffer[PAPILIO_OS_MAX_CMD_LENGTH - 1] = '\0';
    }
#endif
    
    // Tokenize command
    char* argv[PAPILIO_OS_MAX_ARGS];
    int argc = 0;
    
    char* token = strtok(_cmdBuffer, " \t");
    while (token && argc < PAPILIO_OS_MAX_ARGS) {
        argv[argc++] = token;
        token = strtok(nullptr, " \t");
    }
    
    if (argc == 0) return;
    
    // Check for built-in commands first (no module prefix)
    PapilioCommand* cmd = findCommand("", argv[0]);
    if (cmd && cmd->handler) {
        cmd->handler(argc, argv);
        return;
    }
    
    // Check for module commands
    if (argc >= 1) {
        const char* module = argv[0];
        
        // If only module name, show module help
        if (argc == 1) {
            // Check if module exists
            bool moduleExists = false;
            for (int i = 0; i < _commandCount; i++) {
                if (strcmp(_commands[i].module, module) == 0) {
                    moduleExists = true;
                    break;
                }
            }
            
            if (moduleExists) {
                listModuleCommands(module);
            } else {
#if PAPILIO_OS_ENABLE_COLORS
                out().printf("%sUnknown module: %s%s\n", color(PAPILIO_COLOR_ERROR), module, color(PAPILIO_COLOR_RESET));
#else
                out().printf("Unknown module: %s\n", module);
#endif
                out().println("Type 'modules' to see available modules, or 'help' for general help.");
            }
            return;
        }
        
        // Look for module + command
        const char* command = argv[1];
        cmd = findCommand(module, command);
        
        if (cmd && cmd->handler) {
            // Pass arguments starting from the command (skip module name)
            cmd->handler(argc - 1, &argv[1]);
            return;
        }
        
        // Command not found
#if PAPILIO_OS_ENABLE_COLORS
        out().printf("%sUnknown command: %s %s%s\n", color(PAPILIO_COLOR_ERROR), module, command, color(PAPILIO_COLOR_RESET));
#else
        out().printf("Unknown command: %s %s\n", module, command);
#endif
        out().printf("Type '%s help' for available commands.\n", module);
    }
}

void PapilioOSClass::printWelcome() {
    out().println("\n========================================");
#if PAPILIO_OS_ENABLE_COLORS
    out().printf("%s   Papilio OS v0.1.0%s\n", color(PAPILIO_COLOR_PROMPT), color(PAPILIO_COLOR_RESET));
#else
    out().println("   Papilio OS v" PAPILIO_OS_VERSION);
#endif
    out().println("========================================");
    out().println("Type 'help' for available commands");
    out().println("Type 'modules' to see registered modules");
    out().println("Type 'exit' to leave CLI mode\n");
#if PAPILIO_OS_ENABLE_COLORS
    out().printf("%s%s%s", color(PAPILIO_COLOR_PROMPT), _prompt, color(PAPILIO_COLOR_RESET));
#else
    out().print(_prompt);
#endif
}

void PapilioOSClass::printHelp() {
#if PAPILIO_OS_ENABLE_COLORS
    out().printf("\n%sPapilio OS - Interactive CLI Framework%s\n\n", color(PAPILIO_COLOR_PROMPT), color(PAPILIO_COLOR_RESET));
    out().printf("%sBuilt-in commands:%s\n", color(PAPILIO_COLOR_MODULE), color(PAPILIO_COLOR_RESET));
    out().printf("  %shelp%s              - Show this help message\n", color(PAPILIO_COLOR_COMMAND), color(PAPILIO_COLOR_RESET));
    out().printf("  %smodules%s           - List all registered modules\n", color(PAPILIO_COLOR_COMMAND), color(PAPILIO_COLOR_RESET));
    out().printf("  %sexit%s / %squit%s       - Exit Papilio OS CLI\n", color(PAPILIO_COLOR_COMMAND), color(PAPILIO_COLOR_RESET), color(PAPILIO_COLOR_COMMAND), color(PAPILIO_COLOR_RESET));
#else
    out().println("\nPapilio OS - Interactive CLI Framework\n");
    out().println("Built-in commands:");
    out().println("  help              - Show this help message");
    out().println("  modules           - List all registered modules");
    out().println("  exit / quit       - Exit Papilio OS CLI");
#endif
#ifdef PAPILIO_OS_ENABLE_ALIASES
#if PAPILIO_OS_ENABLE_COLORS
    out().printf("  %salias%s             - Define or list command aliases\n", color(PAPILIO_COLOR_COMMAND), color(PAPILIO_COLOR_RESET));
    out().printf("  %sunalias%s           - Remove a command alias\n", color(PAPILIO_COLOR_COMMAND), color(PAPILIO_COLOR_RESET));
#else
    out().println("  alias             - Define or list command aliases");
    out().println("  unalias           - Remove a command alias");
#endif
#endif
#ifdef PAPILIO_OS_ENABLE_COLORS
#if PAPILIO_OS_ENABLE_COLORS
    out().printf("  %scolor%s             - Toggle ANSI color output\n", color(PAPILIO_COLOR_COMMAND), color(PAPILIO_COLOR_RESET));
#else
    out().println("  color             - Toggle ANSI color output");
#endif
#endif
    out().println();
    
    // List modules with their commands
    const char* seen[PAPILIO_OS_MAX_COMMANDS];
    int seenCount = 0;
    
    for (int i = 0; i < _commandCount; i++) {
        const char* mod = _commands[i].module;
        if (mod[0] == '\0') continue; // Skip built-in
        
        bool found = false;
        for (int j = 0; j < seenCount; j++) {
            if (strcmp(seen[j], mod) == 0) {
                found = true;
                break;
            }
        }
        
        if (!found) {
            seen[seenCount++] = mod;
#if PAPILIO_OS_ENABLE_COLORS
            out().printf("%s%s%s commands:\n", color(PAPILIO_COLOR_MODULE), mod, color(PAPILIO_COLOR_RESET));
#else
            out().printf("%s commands:\n", mod);
#endif
            
            // Print all commands for this module
            for (int k = 0; k < _commandCount; k++) {
                if (strcmp(_commands[k].module, mod) == 0) {
#if PAPILIO_OS_ENABLE_COLORS
                    out().printf("  %s%s %s%s", color(PAPILIO_COLOR_MODULE), mod, _commands[k].command, color(PAPILIO_COLOR_RESET));
#else
                    out().printf("  %s %s", mod, _commands[k].command);
#endif
                    if (_commands[k].help) {
                        out().printf(" - %s", _commands[k].help);
                    }
                    out().println();
                }
            }
            out().println();
        }
    }
    
    if (seenCount == 0) {
#if PAPILIO_OS_ENABLE_COLORS
        out().printf("%sNo modules registered. Include a Papilio library with OS support.%s\n", color(PAPILIO_COLOR_ERROR), color(PAPILIO_COLOR_RESET));
#else
        out().println("No modules registered. Include a Papilio library with OS support.");
#endif
    }
}

void PapilioOSClass::printModuleHelp(const char* module) {
    listModuleCommands(module);
}

PapilioCommand* PapilioOSClass::findCommand(const char* module, const char* command) {
    for (int i = 0; i < _commandCount; i++) {
        if (strcasecmp(_commands[i].module, module) == 0 &&
            strcasecmp(_commands[i].command, command) == 0) {
            return &_commands[i];
        }
    }
    return nullptr;
}

// Built-in command handlers
void PapilioOSClass::handleHelp(int argc, char** argv) {
    PapilioOS.printHelp();
}

void PapilioOSClass::handleExit(int argc, char** argv) {
    PapilioOS.exitCLI();
}

void PapilioOSClass::handleModules(int argc, char** argv) {
    PapilioOS.listModules();
}

#if PAPILIO_OS_ENABLE_ALIASES
void PapilioOSClass::handleAlias(int argc, char** argv) {
    if (argc < 2) {
        PapilioOS.listAliases();
        return;
    }
    
    if (argc < 3) {
        out().println("Usage: alias <name> <expansion>");
        return;
    }
    
    // Reconstruct full expansion from remaining args
    char expansion[PAPILIO_OS_MAX_CMD_LENGTH];
    strcpy(expansion, argv[2]);
    for (int i = 3; i < argc; i++) {
        strcat(expansion, " ");
        strcat(expansion, argv[i]);
    }
    
    if (PapilioOS.defineAlias(argv[1], expansion)) {
        out().printf("Alias '%s' defined\n", argv[1]);
    } else {
        out().println("Error: Could not create alias");
    }
}

void PapilioOSClass::handleUnalias(int argc, char** argv) {
    if (argc < 2) {
        out().println("Usage: unalias <name>");
        return;
    }
    
    if (PapilioOS.removeAlias(argv[1])) {
        out().printf("Alias '%s' removed\n", argv[1]);
    } else {
        out().printf("Error: Alias '%s' not found\n", argv[1]);
    }
}
#endif

#if PAPILIO_OS_ENABLE_COLORS
void PapilioOSClass::handleColor(int argc, char** argv) {
    if (argc < 2) {
        out().printf("Colors: %s\n", PapilioOS._colorsEnabled ? "enabled" : "disabled");
        out().println("Usage: color [on|off]");
        return;
    }
    
    if (strcasecmp(argv[1], "on") == 0) {
        PapilioOS._colorsEnabled = true;
        out().println("Colors enabled");
    } else if (strcasecmp(argv[1], "off") == 0) {
        PapilioOS._colorsEnabled = false;
        out().println("Colors disabled");
    } else {
        out().println("Usage: color [on|off]");
    }
}

const char* PapilioOSClass::color(const char* colorCode) {
    return _colorsEnabled ? colorCode : "";
}
#endif

// Phase 2 feature implementations (stubs for now)

#if PAPILIO_OS_ENABLE_HISTORY
void PapilioOSClass::addToHistory(const char* cmd) {
    // Don't add empty or duplicate commands
    if (strlen(cmd) == 0) return;
    if (_historyCount > 0 && strcmp(_history[(_historyCount - 1) % PAPILIO_OS_HISTORY_SIZE], cmd) == 0) return;
    
    int index = _historyCount % PAPILIO_OS_HISTORY_SIZE;
    strncpy(_history[index], cmd, PAPILIO_OS_MAX_CMD_LENGTH - 1);
    _history[index][PAPILIO_OS_MAX_CMD_LENGTH - 1] = '\0';
    _historyCount++;
}

void PapilioOSClass::navigateHistory(int direction) {
    // Not used - we handle history directly in arrow handlers
}
#endif

#if PAPILIO_OS_ENABLE_COMPLETION
void PapilioOSClass::handleTab() {
    if (_cmdIndex == 0) return;  // Nothing to complete
    
    _cmdBuffer[_cmdIndex] = '\0';  // Null terminate for matching
    
    // Find all matches
    char matches[20][64];  // Max 20 matches
    int matchCount = findCompletions(_cmdBuffer, matches, 20);
    
    if (matchCount == 0) {
        // No matches, beep
        out().print('\a');
    } else if (matchCount == 1) {
        // Single match - complete it
        const char* completion = matches[0];
        
        // Clear current line and show completion
        clearLine();
        
        // Copy completion to buffer
        strncpy(_cmdBuffer, completion, PAPILIO_OS_MAX_CMD_LENGTH - 1);
        _cmdBuffer[PAPILIO_OS_MAX_CMD_LENGTH - 1] = '\0';
        _cmdIndex = strlen(_cmdBuffer);
        
        // Display completed command
        out().print(_cmdBuffer);
    } else {
        // Multiple matches - find common prefix
        char commonPrefix[64];
        int prefixLen = 0;
        
        // Find length of common prefix
        bool matching = true;
        for (int pos = 0; pos < 63 && matching; pos++) {
            char c = matches[0][pos];
            if (c == '\0') break;
            
            for (int i = 1; i < matchCount; i++) {
                if (matches[i][pos] != c) {
                    matching = false;
                    break;
                }
            }
            
            if (matching) {
                commonPrefix[prefixLen++] = c;
            }
        }
        commonPrefix[prefixLen] = '\0';
        
        // If common prefix is longer than current input, complete to it
        int currentLen = strlen(_cmdBuffer);
        if (prefixLen > currentLen) {
            clearLine();
            strncpy(_cmdBuffer, commonPrefix, PAPILIO_OS_MAX_CMD_LENGTH - 1);
            _cmdBuffer[PAPILIO_OS_MAX_CMD_LENGTH - 1] = '\0';
            _cmdIndex = strlen(_cmdBuffer);
            out().print(_cmdBuffer);
        } else {
            // Already at common prefix, show all matches
            out().println();
            out().println("Possible completions:");
            for (int i = 0; i < matchCount; i++) {
                out().printf("  %s\n", matches[i]);
            }
            
            // Redraw prompt and partial command
#if PAPILIO_OS_ENABLE_COLORS
            out().printf("%s%s%s", color(PAPILIO_COLOR_PROMPT), _prompt, color(PAPILIO_COLOR_RESET));
#else
            out().print(_prompt);
#endif
            out().print(_cmdBuffer);
        }
    }
}

int PapilioOSClass::findCompletions(const char* partial, char matches[][64], int maxMatches) {
    int matchCount = 0;
    int partialLen = strlen(partial);
    
    if (partialLen == 0) return 0;
    
    // Parse partial command to determine context
    char testBuffer[PAPILIO_OS_MAX_CMD_LENGTH];
    strncpy(testBuffer, partial, PAPILIO_OS_MAX_CMD_LENGTH - 1);
    testBuffer[PAPILIO_OS_MAX_CMD_LENGTH - 1] = '\0';
    
    char* argv[PAPILIO_OS_MAX_ARGS];
    int argc = 0;
    char* token = strtok(testBuffer, " \t");
    while (token && argc < PAPILIO_OS_MAX_ARGS) {
        argv[argc++] = token;
        token = strtok(nullptr, " \t");
    }
    
    // Check if we're completing the first word (module or built-in command)
    bool hasSpace = (partial[partialLen - 1] == ' ' || partial[partialLen - 1] == '\t');
    
    if (argc == 0 || (argc == 1 && !hasSpace)) {
        // Complete first word - could be module name or built-in command
        const char* searchStr = (argc > 0) ? argv[0] : "";
        int searchLen = strlen(searchStr);
        
        // Check built-in commands
        for (int i = 0; i < _commandCount && matchCount < maxMatches; i++) {
            if (_commands[i].module[0] == '\0') {  // Built-in
                if (strncmp(_commands[i].command, searchStr, searchLen) == 0) {
                    strncpy(matches[matchCount], _commands[i].command, 63);
                    matches[matchCount][63] = '\0';
                    matchCount++;
                }
            }
        }
        
        // Check module names
        const char* seenModules[PAPILIO_OS_MAX_COMMANDS];
        int seenCount = 0;
        
        for (int i = 0; i < _commandCount && matchCount < maxMatches; i++) {
            if (_commands[i].module[0] != '\0') {  // Has module
                // Check if already seen
                bool found = false;
                for (int j = 0; j < seenCount; j++) {
                    if (strcmp(seenModules[j], _commands[i].module) == 0) {
                        found = true;
                        break;
                    }
                }
                
                if (!found && strncmp(_commands[i].module, searchStr, searchLen) == 0) {
                    strncpy(matches[matchCount], _commands[i].module, 63);
                    matches[matchCount][63] = '\0';
                    matchCount++;
                    seenModules[seenCount++] = _commands[i].module;
                }
            }
        }
    } else if (argc >= 1) {
        // Complete second word (command within module)
        const char* module = argv[0];
        const char* searchStr = (argc > 1 && !hasSpace) ? argv[1] : "";
        int searchLen = strlen(searchStr);
        
        for (int i = 0; i < _commandCount && matchCount < maxMatches; i++) {
            if (strcmp(_commands[i].module, module) == 0) {
                if (strncmp(_commands[i].command, searchStr, searchLen) == 0) {
                    // Build full command: module + space + command
                    snprintf(matches[matchCount], 64, "%s %s", module, _commands[i].command);
                    matchCount++;
                }
            }
        }
    }
    
    return matchCount;
}
#endif

#if PAPILIO_OS_ENABLE_ALIASES
bool PapilioOSClass::defineAlias(const char* name, const char* expansion) {
    if (_aliasCount >= PAPILIO_OS_MAX_ALIASES) {
        return false;
    }
    
    // Check for existing alias
    for (int i = 0; i < _aliasCount; i++) {
        if (strcmp(_aliases[i].name, name) == 0) {
            // Update existing
            strncpy(_aliases[i].expansion, expansion, PAPILIO_OS_MAX_CMD_LENGTH - 1);
            _aliases[i].expansion[PAPILIO_OS_MAX_CMD_LENGTH - 1] = '\0';
            return true;
        }
    }
    
    // Create new
    strncpy(_aliases[_aliasCount].name, name, 31);
    _aliases[_aliasCount].name[31] = '\0';
    strncpy(_aliases[_aliasCount].expansion, expansion, PAPILIO_OS_MAX_CMD_LENGTH - 1);
    _aliases[_aliasCount].expansion[PAPILIO_OS_MAX_CMD_LENGTH - 1] = '\0';
    _aliasCount++;
    return true;
}

bool PapilioOSClass::removeAlias(const char* name) {
    for (int i = 0; i < _aliasCount; i++) {
        if (strcmp(_aliases[i].name, name) == 0) {
            // Shift remaining aliases down
            for (int j = i; j < _aliasCount - 1; j++) {
                _aliases[j] = _aliases[j + 1];
            }
            _aliasCount--;
            return true;
        }
    }
    return false;
}

void PapilioOSClass::listAliases() {
    if (_aliasCount == 0) {
        out().println("No aliases defined");
        return;
    }
    
    out().println("Defined aliases:");
    for (int i = 0; i < _aliasCount; i++) {
        out().printf("  %s -> %s\n", _aliases[i].name, _aliases[i].expansion);
    }
}

const char* PapilioOSClass::expandAlias(const char* cmd) {
    // Extract first word (potential alias name)
    char aliasName[32];
    int i = 0;
    while (cmd[i] && cmd[i] != ' ' && cmd[i] != '\t' && i < 31) {
        aliasName[i] = cmd[i];
        i++;
    }
    aliasName[i] = '\0';
    
    // Look for matching alias
    for (int j = 0; j < _aliasCount; j++) {
        if (strcmp(_aliases[j].name, aliasName) == 0) {
            return _aliases[j].expansion;
        }
    }
    
    return cmd; // No alias found, return original
}
#endif

void PapilioOSClass::processEscapeSequence() {
    // Placeholder for future ANSI color/formatting support
}

void PapilioOSClass::processEscapeChar(char c) {
    switch (_escState) {
        case ESC_NONE:
            if (c == 0x1B) {  // ESC
                _escState = ESC_START;
                _escIndex = 0;
                _escBuffer[_escIndex++] = c;
            }
            break;
            
        case ESC_START:
            _escBuffer[_escIndex++] = c;
            if (c == '[') {
                _escState = ESC_BRACKET;
            } else {
                _escState = ESC_NONE;  // Invalid sequence
            }
            break;
            
        case ESC_BRACKET:
            _escBuffer[_escIndex++] = c;
            if (c == 'A') {  // Up arrow
                handleArrowUp();
                _escState = ESC_NONE;
            } else if (c == 'B') {  // Down arrow
                handleArrowDown();
                _escState = ESC_NONE;
            } else {
                _escState = ESC_NONE;  // Not an arrow key we care about
            }
            break;
    }
}

void PapilioOSClass::handleArrowUp() {
    if (_historyCount == 0) return;  // No history
    
    // First up arrow press
    if (_historyIndex == -1) {
        _historyIndex = _historyCount - 1;
    } else if (_historyIndex > 0) {
        _historyIndex--;
    } else {
        return;  // Already at oldest command
    }
    
    // Get history entry (handle circular buffer)
    int actualIndex = _historyIndex % PAPILIO_OS_HISTORY_SIZE;
    
    // Clear current line and display history command
    clearLine();
    
    // Copy history command to buffer
    strncpy(_cmdBuffer, _history[actualIndex], PAPILIO_OS_MAX_CMD_LENGTH - 1);
    _cmdBuffer[PAPILIO_OS_MAX_CMD_LENGTH - 1] = '\0';
    _cmdIndex = strlen(_cmdBuffer);
    
    // Display the command
    out().print(_cmdBuffer);
}

void PapilioOSClass::handleArrowDown() {
    if (_historyCount == 0 || _historyIndex == -1) return;  // No history or not navigating
    
    if (_historyIndex < _historyCount - 1) {
        _historyIndex++;
        int actualIndex = _historyIndex % PAPILIO_OS_HISTORY_SIZE;
        
        // Clear current line and display history command
        clearLine();
        
        // Copy history command to buffer
        strncpy(_cmdBuffer, _history[actualIndex], PAPILIO_OS_MAX_CMD_LENGTH - 1);
        _cmdBuffer[PAPILIO_OS_MAX_CMD_LENGTH - 1] = '\0';
        _cmdIndex = strlen(_cmdBuffer);
        
        // Display the command
        out().print(_cmdBuffer);
    } else {
        // At newest, clear to empty
        _historyIndex = -1;
        clearLine();
        _cmdBuffer[0] = '\0';
        _cmdIndex = 0;
    }
}

void PapilioOSClass::clearLine() {
    // Move cursor to start of line and clear to end
    out().print("\r");  // Carriage return
#if PAPILIO_OS_ENABLE_COLORS
    out().printf("%s%s%s", color(PAPILIO_COLOR_PROMPT), _prompt, color(PAPILIO_COLOR_RESET));
#else
    out().print(_prompt);
#endif
    // Clear rest of line with spaces
    for (int i = 0; i < PAPILIO_OS_MAX_CMD_LENGTH; i++) {
        out().print(" ");
    }
    out().print("\r");  // Return to start
#if PAPILIO_OS_ENABLE_COLORS
    out().printf("%s%s%s", color(PAPILIO_COLOR_PROMPT), _prompt, color(PAPILIO_COLOR_RESET));
#else
    out().print(_prompt);
#endif
}

void PapilioOSClass::redrawLine() {
    out().print("\r");  // Carriage return to start
#if PAPILIO_OS_ENABLE_COLORS
    out().printf("%s%s%s", color(PAPILIO_COLOR_PROMPT), _prompt, color(PAPILIO_COLOR_RESET));
#else
    out().print(_prompt);
#endif
    out().print(_cmdBuffer);
}

// ---------------------------------------------------------------------------
// Output redirection, execute(), JSON description (AI control)
// ---------------------------------------------------------------------------

Print& PapilioOSClass::out() {
    return _out ? *_out : (Print&)Serial;
}

namespace {
class CaptureOutput : public Print {
public:
    explicit CaptureOutput(String& target) : _target(target) {}
    size_t write(uint8_t c) override { _target += (char)c; return 1; }
    size_t write(const uint8_t* buffer, size_t size) override {
        _target.concat((const char*)buffer, size);
        return size;
    }
private:
    String& _target;
};
}

// Find the command for a tokenised line. Built-ins have module "". Returns the
// handler arguments (argv[0] = command name) or nullptr.
PapilioCommand* PapilioOSClass::resolveCommand(int& argc, char** argv, char**& handlerArgv, int& handlerArgc) {
    PapilioCommand* cmd = findCommand("", argv[0]);
    if (cmd && cmd->handler) {
        handlerArgv = argv;
        handlerArgc = argc;
        return cmd;
    }
    if (argc >= 2) {
        cmd = findCommand(argv[0], argv[1]);
        if (cmd && cmd->handler) {
            handlerArgv = &argv[1];
            handlerArgc = argc - 1;
            return cmd;
        }
    }
    return nullptr;
}

PapilioExecStatus PapilioOSClass::execute(const char* line, String& output, bool readOnlyOnly) {
    return execInternal(line, output, readOnlyOnly, false);
}

PapilioExecStatus PapilioOSClass::execInternal(const char* line, String& output, bool readOnlyOnly, bool machine) {
    output = "";
    if (!line) return PAPILIO_EXEC_EMPTY;
    if (_out) return PAPILIO_EXEC_BUSY;

    char buffer[PAPILIO_OS_MAX_CMD_LENGTH];
    strncpy(buffer, line, sizeof(buffer) - 1);
    buffer[sizeof(buffer) - 1] = '\0';

    char* argv[PAPILIO_OS_MAX_ARGS];
    int argc = 0;
    char* token = strtok(buffer, " \t");
    while (token && argc < PAPILIO_OS_MAX_ARGS) {
        argv[argc++] = token;
        token = strtok(nullptr, " \t");
    }
    if (argc == 0) return PAPILIO_EXEC_EMPTY;

    char** handlerArgv = nullptr;
    int handlerArgc = 0;
    PapilioCommand* cmd = resolveCommand(argc, argv, handlerArgv, handlerArgc);
    if (!cmd) return PAPILIO_EXEC_UNKNOWN;
    if (machine && (cmd->hidden || cmd->module[0] == '\0')) return PAPILIO_EXEC_HIDDEN;
    if (readOnlyOnly && !cmd->readOnly) return PAPILIO_EXEC_NOT_READ_ONLY;

    int required = 0;
    for (uint8_t i = 0; i < cmd->argCount; i++) {
        if (cmd->args[i].required) required++;
    }
    if (handlerArgc - 1 < required) return PAPILIO_EXEC_BAD_ARGS;

    CaptureOutput capture(output);
    _out = &capture;
    _machineExec = machine;
    cmd->handler(handlerArgc, handlerArgv);
    _machineExec = false;
    _out = nullptr;
    return PAPILIO_EXEC_OK;
}

static void jsonString(Print& to, const char* text) {
    to.print('"');
    for (const char* p = text ? text : ""; *p; p++) {
        char c = *p;
        if (c == '"' || c == '\\') { to.print('\\'); to.print(c); }
        else if (c == '\n') to.print("\\n");
        else if ((uint8_t)c < 32) to.print(' ');
        else to.print(c);
    }
    to.print('"');
}

static void commandJson(Print& to, const PapilioCommand& c) {
    static const char* const typeNames[] = {"string", "int", "flag"};
    to.print("{\"module\":");  jsonString(to, c.module);
    to.print(",\"command\":"); jsonString(to, c.command);
    to.print(",\"help\":");    jsonString(to, c.help);
    to.print(",\"readOnly\":"); to.print(c.readOnly ? "true" : "false");
    to.print(",\"args\":[");
    for (uint8_t a = 0; a < c.argCount; a++) {
        if (a) to.print(',');
        to.print("{\"name\":"); jsonString(to, c.args[a].name);
        to.print(",\"type\":"); jsonString(to, typeNames[c.args[a].type <= PAPILIO_ARG_FLAG ? c.args[a].type : 0]);
        to.print(",\"required\":"); to.print(c.args[a].required ? "true" : "false");
        to.print(",\"help\":"); jsonString(to, c.args[a].help);
        to.print('}');
    }
    to.print("]}");
}

void PapilioOSClass::describeJson(Print& to) {
    to.print("{\"commands\":[");
    for (int i = 0; i < _commandCount; i++) {
        if (i) to.print(',');
        commandJson(to, _commands[i]);
    }
    to.print("]}\n");
}

// ---------------------------------------------------------------------------
// Non-blocking tutorial
// ---------------------------------------------------------------------------

bool PapilioOSClass::isTutorialActive() const {
    return _tutorial.active;
}

bool PapilioOSClass::startTutorial(const char* title, const PapilioTutorialStep* steps, size_t count,
                                   const char* outro) {
    if (!_inCLIMode || _machineExec || _tutorial.active || !steps || count == 0) {
        return false;
    }
    _tutorial.title = title;
    _tutorial.steps = steps;
    _tutorial.count = count;
    _tutorial.index = 0;
    _tutorial.outro = outro;
    _tutorial.dispatching = false;
    _tutorial.active = true;

    out().println("\n========================================");
    out().printf("   %s\n", title ? title : "Tutorial");
    out().println("========================================\n");
    out().println("Press Enter to run each step. Type 'exit' to quit the tutorial.");
    tutorialPrompt();
    return true;
}

void PapilioOSClass::tutorialPrompt() {
    const PapilioTutorialStep& step = _tutorial.steps[_tutorial.index];
    out().printf("\nStep %u of %u: %s\n", (unsigned)(_tutorial.index + 1), (unsigned)_tutorial.count,
                 step.description ? step.description : "");
    out().printf("Command: %s\n", step.command);
    out().print("Press Enter to run it (or type 'exit'): ");
}

void PapilioOSClass::tutorialLine(const char* line) {
    while (*line == ' ' || *line == '\t') line++;
    if (strcasecmp(line, "exit") == 0 || strcasecmp(line, "quit") == 0) {
        _tutorial.active = false;
        out().println("Tutorial exited.");
        return;
    }

    const PapilioTutorialStep& step = _tutorial.steps[_tutorial.index];
    out().printf("> %s\n", step.command);

    // Run the step through the normal dispatcher
    strncpy(_cmdBuffer, step.command, PAPILIO_OS_MAX_CMD_LENGTH - 1);
    _cmdBuffer[PAPILIO_OS_MAX_CMD_LENGTH - 1] = '\0';
    _tutorial.dispatching = true;
    executeCommand();
    _tutorial.dispatching = false;

    _tutorial.index++;
    if (_tutorial.index >= _tutorial.count) {
        _tutorial.active = false;
        out().println("\n========================================");
        out().println("   Tutorial complete");
        out().println("========================================");
        if (_tutorial.outro) out().println(_tutorial.outro);
    } else {
        tutorialPrompt();
    }
}



// ---------------------------------------------------------------------------
// Pause and breakpoints
// ---------------------------------------------------------------------------

bool PapilioOSClass::isPaused() const { return _paused; }
void PapilioOSClass::pause() { _paused = true; }
void PapilioOSClass::resume() { _paused = false; }
void PapilioOSClass::setBreakpointsEnabled(bool enabled) { _bpEnabled = enabled; }
bool PapilioOSClass::breakpointsEnabled() const { return _bpEnabled; }

bool PapilioOSClass::breakpoint(const char* name) {
    if (!_bpEnabled || !_initialized) return false;
    if (_out) return false;  // inside a captured call: nothing could resume it
    _paused = true;
    _bpName = name ? name : "";
#if PAPILIO_OS_ENABLE_MACHINE
    machineEvent("breakpoint", _bpName);
#else
    out().printf("[breakpoint %s]\n", _bpName);
#endif
    while (_paused) {
        handle();
        delay(2);
    }
    _bpName = nullptr;
    return true;
}

#if PAPILIO_OS_ENABLE_MACHINE

// ---------------------------------------------------------------------------
// Machine mode: "@papilio {json}" request lines, "@papilio {json}" reply lines
// ---------------------------------------------------------------------------

namespace {

struct MachineReq {
    long id;
    bool hasId;
    char op[12];
    char module[40];
    char command[40];
    char rest[PAPILIO_OS_MAX_CMD_LENGTH];
    size_t restLen;
    char line[PAPILIO_OS_MAX_CMD_LENGTH];
    bool hasLine;
    long from;
    bool argsTooLong;
};

const char* mSkip(const char* p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

// Parse a JSON string that starts at the opening quote. Returns the pointer after the
// closing quote, or nullptr (malformed, or longer than cap-1 bytes).
const char* mString(const char* p, char* out, size_t cap) {
    if (*p != '"') return nullptr;
    p++;
    size_t n = 0;
    while (*p && *p != '"') {
        char ch = *p++;
        if (ch == '\\') {
            if (!*p) return nullptr;
            char e = *p++;
            switch (e) {
                case 'n': ch = '\n'; break;
                case 't': ch = '\t'; break;
                case 'r': ch = '\r'; break;
                case 'b': ch = '\b'; break;
                case 'f': ch = '\f'; break;
                case '"': case '\\': case '/': ch = e; break;
                case 'u': {
                    unsigned v = 0;
                    for (int i = 0; i < 4; i++) {
                        char hx = *p++;
                        v <<= 4;
                        if (hx >= '0' && hx <= '9') v |= hx - '0';
                        else if (hx >= 'a' && hx <= 'f') v |= hx - 'a' + 10;
                        else if (hx >= 'A' && hx <= 'F') v |= hx - 'A' + 10;
                        else return nullptr;
                    }
                    if (v >= 0xD800 && v <= 0xDBFF) {  // high surrogate: a low one must follow
                        if (p[0] != '\\' || p[1] != 'u') return nullptr;
                        p += 2;
                        unsigned lo = 0;
                        for (int i = 0; i < 4; i++) {
                            char hx = *p++;
                            lo <<= 4;
                            if (hx >= '0' && hx <= '9') lo |= hx - '0';
                            else if (hx >= 'a' && hx <= 'f') lo |= hx - 'a' + 10;
                            else if (hx >= 'A' && hx <= 'F') lo |= hx - 'A' + 10;
                            else return nullptr;
                        }
                        if (lo < 0xDC00 || lo > 0xDFFF) return nullptr;
                        v = 0x10000 + ((v - 0xD800) << 10) + (lo - 0xDC00);
                    } else if (v >= 0xDC00 && v <= 0xDFFF) {
                        return nullptr;  // lone low surrogate
                    }
                    if (v == 0) return nullptr;  // NUL would end the string early
                    char enc[4];
                    int el = 0;
                    if (v < 0x80) enc[el++] = (char)v;
                    else if (v < 0x800) { enc[el++] = (char)(0xC0 | (v >> 6)); enc[el++] = (char)(0x80 | (v & 0x3F)); }
                    else if (v < 0x10000) { enc[el++] = (char)(0xE0 | (v >> 12)); enc[el++] = (char)(0x80 | ((v >> 6) & 0x3F)); enc[el++] = (char)(0x80 | (v & 0x3F)); }
                    else { enc[el++] = (char)(0xF0 | (v >> 18)); enc[el++] = (char)(0x80 | ((v >> 12) & 0x3F)); enc[el++] = (char)(0x80 | ((v >> 6) & 0x3F)); enc[el++] = (char)(0x80 | (v & 0x3F)); }
                    if (n + el + 1 > cap) return nullptr;
                    for (int i = 0; i < el; i++) out[n++] = enc[i];
                    continue;
                }
                default: return nullptr;
            }
        }
        if (n + 1 >= cap) return nullptr;
        out[n++] = ch;
    }
    if (*p != '"') return nullptr;
    out[n] = '\0';
    return p + 1;
}

// A number, true, false or null: read up to the next delimiter
const char* mLiteral(const char* p, char* out, size_t cap) {
    size_t n = 0;
    while (*p && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') {
        if (n + 1 >= cap) return nullptr;
        out[n++] = *p++;
    }
    if (n == 0) return nullptr;
    out[n] = '\0';
    // only JSON literals: true, false, null or a number
    if (strcmp(out, "true") && strcmp(out, "false") && strcmp(out, "null")) {
        bool digits = false;
        for (size_t i = 0; out[i]; i++) {
            char d = out[i];
            if (d >= '0' && d <= '9') digits = true;
            else if (d != '.' && d != 'e' && d != 'E' && d != '+' && d != '-') return nullptr;
        }
        if (!digits) return nullptr;
    }
    return p;
}

bool mAppendArg(MachineReq& r, const char* val) {
    if (!*val) return false;
    for (const char* q = val; *q; q++) {
        if ((uint8_t)*q <= ' ') return false;  // arguments cannot contain spaces or control characters
    }
    size_t len = strlen(val);
    if (r.restLen + 1 + len >= sizeof(r.rest)) { r.argsTooLong = true; return true; }
    r.rest[r.restLen++] = ' ';
    memcpy(r.rest + r.restLen, val, len);
    r.restLen += len;
    r.rest[r.restLen] = '\0';
    return true;
}

bool mParse(const char* json, MachineReq& r) {
    memset(&r, 0, sizeof(r));
    const char* p = mSkip(json);
    if (*p != '{') return false;
    p++;
    bool comma = false;
    for (;;) {
        p = mSkip(p);
        if (*p == '}') { if (comma) return false; break; }
        comma = false;
        char key[24];
        p = mString(p, key, sizeof(key));
        if (!p) return false;
        p = mSkip(p);
        if (*p != ':') return false;
        p = mSkip(p + 1);
        if (*p == '"') {
            char val[PAPILIO_OS_MAX_CMD_LENGTH];
            p = mString(p, val, sizeof(val));
            if (!p) return false;
            if (!strcmp(key, "op")) { if (strlen(val) >= sizeof(r.op)) return false; strcpy(r.op, val); }
            else if (!strcmp(key, "module")) { if (strlen(val) >= sizeof(r.module)) return false; strcpy(r.module, val); }
            else if (!strcmp(key, "command")) { if (strlen(val) >= sizeof(r.command)) return false; strcpy(r.command, val); }
            else if (!strcmp(key, "line")) { strcpy(r.line, val); r.hasLine = true; }
            else if (!strcmp(key, "id") || !strcmp(key, "from") || !strcmp(key, "args")) return false;  // wrong type
        } else if (*p == '[') {
            if (!strcmp(key, "op") || !strcmp(key, "module") || !strcmp(key, "command") || !strcmp(key, "line") ||
                !strcmp(key, "id") || !strcmp(key, "from")) return false;  // wrong type
            p++;
            bool acomma = false;
            for (;;) {
                p = mSkip(p);
                if (*p == ']') { if (acomma) return false; p++; break; }
                acomma = false;
                char val[48];
                p = (*p == '"') ? mString(p, val, sizeof(val)) : mLiteral(p, val, sizeof(val));
                if (!p) return false;
                if (!strcmp(key, "args") && !mAppendArg(r, val)) return false;
                p = mSkip(p);
                if (*p == ',') { p++; acomma = true; }
                else if (*p != ']') return false;
            }
        } else if (*p == '{') {
            return false;
        } else {
            if (!strcmp(key, "op") || !strcmp(key, "module") || !strcmp(key, "command") || !strcmp(key, "line") ||
                !strcmp(key, "args")) return false;  // wrong type
            char tok[24];
            p = mLiteral(p, tok, sizeof(tok));
            if (!p) return false;
            if (!strcmp(key, "id")) {
                char* end = nullptr;
                r.id = strtol(tok, &end, 10);
                if (*end) return false;
                r.hasId = true;
            } else if (!strcmp(key, "from")) {
                char* end = nullptr;
                r.from = strtol(tok, &end, 10);
                if (*end || r.from < 0) return false;
            }
        }
        p = mSkip(p);
        if (*p == ',') { p++; comma = true; }
        else if (*p != '}') return false;
    }
    p = mSkip(p + 1);
    return *p == '\0';  // nothing may follow the closing brace
}

// Append text to a JSON string: quotes, backslashes and control characters escaped
void mEscape(String& to, const char* text, size_t len) {
    to += '"';
    for (size_t i = 0; i < len; i++) {
        char ch = text[i];
        if (ch == '"') to += "\\\"";
        else if (ch == '\\') to += "\\\\";
        else if (ch == '\n') to += "\\n";
        else if (ch == '\r') to += "\\r";
        else if (ch == '\t') to += "\\t";
        else if ((uint8_t)ch < 32) {
            char b[8];
            snprintf(b, sizeof(b), "\\u%04x", (unsigned)(uint8_t)ch);
            to += b;
        } else to += ch;
    }
    to += '"';
}

const char* mStatusName(PapilioExecStatus s) {
    switch (s) {
        case PAPILIO_EXEC_OK: return "ok";
        case PAPILIO_EXEC_EMPTY: return "empty";
        case PAPILIO_EXEC_UNKNOWN: return "unknown";
        case PAPILIO_EXEC_NOT_READ_ONLY: return "not_read_only";
        case PAPILIO_EXEC_BAD_ARGS: return "bad_args";
        case PAPILIO_EXEC_BUSY: return "busy";
        case PAPILIO_EXEC_HIDDEN: return "hidden";
    }
    return "unknown";
}

bool gMachineCli = false;  // CLI open: a prompt may be on the current line

void mSend(const String& body) {
    String s;
    s.reserve(body.length() + 12);
    if (gMachineCli) s += '\n';
    s += "@papilio ";
    s += body;
    s += '\n';
    Serial.print(s);
}

void mFail(const MachineReq* r, const char* status) {
    String b = "{\"id\":";
    b += (r && r->hasId) ? String(r->id) : String(0);
    b += ",\"ok\":false,\"status\":\"";
    b += status;
    b += "\"}";
    mSend(b);
}

}  // namespace

bool PapilioOSClass::machineFeed(char c) {
    static const char kPrefix[] = "@papilio ";
    gMachineCli = _inCLIMode;
    if (_mActive) {
        if (c == '\n') {
            _mBuf[_mLen] = '\0';
            bool overflow = _mOverflow;
            _mActive = false;
            _mAtLineStart = true;
            _mLen = 0;
            _mOverflow = false;
            if (overflow) mFail(nullptr, "too_long");
            else machineLine(_mBuf);
        } else if (c != '\r') {
            if (_mLen < PAPILIO_OS_MACHINE_LINE - 1) _mBuf[_mLen++] = c;
            else _mOverflow = true;
        }
        return true;
    }
    if (_mMatch > 0) {
        if (c == kPrefix[_mMatch]) {
            _mMatch++;
            if (kPrefix[_mMatch] == '\0') {
                _mMatch = 0;
                _mActive = true;
                _mLen = 0;
                _mOverflow = false;
            }
            return true;
        }
        // Not a machine line after all: hand the held characters to the normal path
        int held = _mMatch;
        _mMatch = 0;
        _mAtLineStart = false;
        for (int i = 0; i < held; i++) handleNormalChar(kPrefix[i]);
        _mAtLineStart = (c == '\n' || c == '\r');
        return false;
    }
    if (_mAtLineStart && c == '@' && !(_inCLIMode && _cmdIndex > 0)) {
        _mMatch = 1;
        return true;
    }
    if (c != 0x1B) _mAtLineStart = (c == '\n' || c == '\r');  // ESC toggles the CLI; it is not line content
    return false;
}

void PapilioOSClass::machineEvent(const char* event, const char* name) {
    gMachineCli = _inCLIMode;
    String b = "{\"event\":";
    mEscape(b, event, strlen(event));
    b += ",\"name\":";
    mEscape(b, name ? name : "", strlen(name ? name : ""));
    b += '}';
    mSend(b);
}

void PapilioOSClass::machineLine(const char* json) {
    MachineReq r;
    if (!mParse(json, r) || !r.hasId) { mFail(r.hasId ? &r : nullptr, "bad_request"); return; }

    if (!strcmp(r.op, "hello")) {
        String b = "{\"id\":" + String(r.id) + ",\"ok\":true,\"protocol\":" + String(PAPILIO_OS_PROTOCOL);
        b += ",\"os\":\"" PAPILIO_OS_VERSION "\",\"build\":\"" __DATE__ " " __TIME__ "\"";
#ifdef PAPILIO_OS_MACHINE_READONLY
        b += ",\"readOnly\":true";
#else
        b += ",\"readOnly\":false";
#endif
        b += ",\"commands\":" + String(_commandCount);
        b += String(",\"paused\":") + (_paused ? "true" : "false");
        b += String(",\"breakpoints\":") + (_bpEnabled ? "true" : "false");
        b += ",\"uptimeMs\":" + String((unsigned long)millis()) + "}";
        mSend(b);
        return;
    }

    if (!strcmp(r.op, "list")) {
        String b = "{\"id\":" + String(r.id) + ",\"ok\":true,\"commands\":[";
        int i = (int)r.from;
        int emitted = 0;
        for (; i < _commandCount; i++) {
            const PapilioCommand& cmd = _commands[i];
            if (cmd.hidden || cmd.module[0] == '\0') continue;
            String entry;
            CaptureOutput cap(entry);
            commandJson(cap, cmd);
            if (emitted > 0 && b.length() + entry.length() > 400) break;
            if (emitted++) b += ',';
            b += entry;
        }
        b += ']';
        // next = index of the next visible command, if any
        for (; i < _commandCount; i++) {
            if (!_commands[i].hidden && _commands[i].module[0] != '\0') { b += ",\"next\":" + String(i); break; }
        }
        b += '}';
        mSend(b);
        return;
    }

    if (!strcmp(r.op, "call")) {
        char line[PAPILIO_OS_MAX_CMD_LENGTH];
        if (r.hasLine) {
            strcpy(line, r.line);
        } else {
            if (r.command[0] == '\0') { mFail(&r, "bad_request"); return; }
            size_t need = strlen(r.module) + 1 + strlen(r.command) + r.restLen + 1;
            if (r.argsTooLong || need > sizeof(line)) { mFail(&r, "too_long"); return; }
            line[0] = '\0';
            if (r.module[0]) { strcat(line, r.module); strcat(line, " "); }
            strcat(line, r.command);
            strcat(line, r.rest);
        }
        String output;
#ifdef PAPILIO_OS_MACHINE_READONLY
        PapilioExecStatus st = execInternal(line, output, true, true);
#else
        PapilioExecStatus st = execInternal(line, output, false, true);
#endif
        bool truncated = output.length() > 1200;
        size_t len = truncated ? 1200 : output.length();
        while (truncated && len > 0 && (((uint8_t)output[len]) & 0xC0) == 0x80) len--;  // keep UTF-8 whole
        String b = "{\"id\":" + String(r.id) + (st == PAPILIO_EXEC_OK ? ",\"ok\":true" : ",\"ok\":false");
        b += String(",\"status\":\"") + mStatusName(st) + "\",\"output\":";
        mEscape(b, output.c_str(), len);
        if (truncated) b += ",\"truncated\":true";
        b += '}';
        mSend(b);
        return;
    }

    mFail(&r, "bad_request");
}

#endif  // PAPILIO_OS_ENABLE_MACHINE

void PapilioOSClass::handleSysInfo(int, char**) {
    Print& o = PapilioOS.out();
    o.println("Papilio OS " PAPILIO_OS_VERSION " (machine protocol " "1" ")");
    o.println("Build: " __DATE__ " " __TIME__);
#ifdef ESP32
    o.printf("Chip: %s, %u MHz, free heap %u\n", ESP.getChipModel(), (unsigned)ESP.getCpuFreqMHz(), (unsigned)ESP.getFreeHeap());
#endif
    const char* seen[24];
    int counts[24];
    int n = 0;
    for (int i = 0; i < _commandCount; i++) {
        const char* m = _commands[i].module;
        if (!m[0]) continue;
        int k = 0;
        while (k < n && strcmp(seen[k], m)) k++;
        if (k == n && n < 24) { seen[n] = m; counts[n] = 0; n++; }
        if (k < n) counts[k]++;
    }
    o.print("Modules:");
    for (int k = 0; k < n; k++) o.printf(" %s(%d)", seen[k], counts[k]);
    o.println();
    o.printf("Paused: %s, breakpoints: %s\n", PapilioOS.isPaused() ? "yes" : "no", PapilioOS.breakpointsEnabled() ? "on" : "off");
}

void PapilioOSClass::handleSysPause(int, char**) {
    PapilioOS.pause();
    PapilioOS.out().println("Paused");
}

void PapilioOSClass::handleSysResume(int, char**) {
    PapilioOS.resume();
    PapilioOS.out().println("Resumed");
}

void PapilioOSClass::handleSysBreakpoints(int argc, char** argv) {
    if (argc >= 2) {
        if (!strcasecmp(argv[1], "on") || !strcmp(argv[1], "1")) PapilioOS.setBreakpointsEnabled(true);
        else if (!strcasecmp(argv[1], "off") || !strcmp(argv[1], "0")) PapilioOS.setBreakpointsEnabled(false);
        else { PapilioOS.out().println("Usage: sys breakpoints [on|off]"); return; }
    }
    PapilioOS.out().printf("Breakpoints: %s\n", PapilioOS.breakpointsEnabled() ? "on" : "off");
}


#else // ENABLE_PAPILIO_OS not defined

// Empty implementation when disabled
PapilioOSClass PapilioOS;

#endif // ENABLE_PAPILIO_OS
