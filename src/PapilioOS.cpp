#include "PapilioOS.h"

#ifdef ENABLE_PAPILIO_OS

#include <stdarg.h>

// Global instance
PapilioOSClass PapilioOS;

PapilioOSClass::PapilioOSClass()
    : _initialized(false)
    , _inCLIMode(false)
    , _keyword(PAPILIO_OS_DEFAULT_KEYWORD)
    , _prompt("[papilio] ")
    , _keywordIndex(0)
    , _cmdIndex(0)
    , _commandCount(0)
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
    , _escIndex(0) {
    memset(_keywordBuffer, 0, sizeof(_keywordBuffer));
    memset(_cmdBuffer, 0, sizeof(_cmdBuffer));
    memset(_commands, 0, sizeof(_commands));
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
    
#if PAPILIO_OS_ENABLE_ALIASES
    registerCommand("", "alias", handleAlias, "Define alias: alias <name> <expansion>");
    registerCommand("", "unalias", handleUnalias, "Remove alias: unalias <name>");
#endif

#if PAPILIO_OS_ENABLE_COLORS
    registerCommand("", "color", handleColor, "Toggle color mode: color [on|off]");
#endif
    
#if PAPILIO_OS_ENABLE_STARTUP_PAUSE
    // Show startup prompt with pause
    Serial.println("\n========================================");
    Serial.println("   Papilio OS v0.1.0");
    Serial.println("========================================");
#if PAPILIO_OS_ENABLE_ESC_TOGGLE
    Serial.println("Press ESC to enter CLI (3 seconds)...");
#else
    Serial.println("Type 'papilio' to enter CLI (3 seconds)...");
#endif
    Serial.println();
    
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
    Serial.println("Continuing without CLI...\n");
#endif
    
    return true;
}

void PapilioOSClass::handle() {
    if (!_initialized) return;
    
    while (Serial.available()) {
        char c = Serial.read();
        
#if PAPILIO_OS_ENABLE_ESC_TOGGLE
        // Check for ESC key to toggle CLI
        if (c == 0x1B) {  // ESC key
            _inCLIMode = !_inCLIMode;
            if (_inCLIMode) {
                Serial.println();
                printWelcome();
            } else {
                Serial.println("\n[Exited CLI mode]");
                Serial.println("Press ESC to re-enter CLI\n");
            }
            continue;
        }
#endif

        if (_inCLIMode) {
            processCommandChar(c);
        } else {
            processKeywordChar(c);
        }
    }
}

bool PapilioOSClass::isInCLIMode() const {
    return _inCLIMode;
}

bool PapilioOSClass::registerCommand(const char* module, const char* command,
                                      PapilioCommandHandler handler, const char* help) {
    if (_commandCount >= PAPILIO_OS_MAX_COMMANDS) {
        return false;
    }
    
    // Check for duplicate
    for (int i = 0; i < _commandCount; i++) {
        if (strcmp(_commands[i].module, module) == 0 &&
            strcmp(_commands[i].command, command) == 0) {
            // Update existing
            _commands[i].handler = handler;
            _commands[i].help = help;
            return true;
        }
    }
    
    _commands[_commandCount].module = module;
    _commands[_commandCount].command = command;
    _commands[_commandCount].handler = handler;
    _commands[_commandCount].help = help;
    _commandCount++;
    
    return true;
}

void PapilioOSClass::printIfNotCLI(const char* text) {
    if (!_inCLIMode) {
        Serial.print(text);
    }
}

void PapilioOSClass::printfIfNotCLI(const char* format, ...) {
    if (!_inCLIMode) {
        char buffer[256];
        va_list args;
        va_start(args, format);
        vsnprintf(buffer, sizeof(buffer), format, args);
        va_end(args);
        Serial.print(buffer);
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
    Serial.println("\nExited Papilio OS. Type 'papilio' to return.\n");
}

int PapilioOSClass::getCommandCount() const {
    return _commandCount;
}

void PapilioOSClass::listModules() {
    Serial.println("\nRegistered modules:");
    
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
            Serial.printf("  %s\n", mod);
            seen[seenCount++] = mod;
        }
    }
    
    if (seenCount == 0) {
        Serial.println("  (no modules registered)");
    }
    
    Serial.println("\nType '<module> help' for module-specific commands.");
}

void PapilioOSClass::listModuleCommands(const char* module) {
    Serial.printf("\nCommands for '%s':\n", module);
    
    bool found = false;
    for (int i = 0; i < _commandCount; i++) {
        if (strcmp(_commands[i].module, module) == 0) {
            Serial.printf("  %s %s", module, _commands[i].command);
            if (_commands[i].help) {
                Serial.printf(" - %s", _commands[i].help);
            }
            Serial.println();
            found = true;
        }
    }
    
    if (!found) {
        Serial.println("  (no commands found)");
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
        Serial.println(); // Echo newline
        _cmdBuffer[_cmdIndex] = '\0';
        
        if (_cmdIndex > 0) {
#if PAPILIO_OS_ENABLE_HISTORY
            addToHistory(_cmdBuffer);  // Save to history
            _historyIndex = -1;  // Reset history navigation
#endif
            executeCommand();
        }
        
        _cmdIndex = 0;
        
        if (_inCLIMode) {
#if PAPILIO_OS_ENABLE_COLORS
            Serial.printf("%s%s%s", color(PAPILIO_COLOR_PROMPT), _prompt, color(PAPILIO_COLOR_RESET));
#else
            Serial.print(_prompt);
#endif
        }
    } else if (c == 127 || c == 8) {
        // Backspace/Delete
        if (_cmdIndex > 0) {
            _cmdIndex--;
            Serial.print("\b \b"); // Erase character
        }
    } else if (c >= 32 && _cmdIndex < PAPILIO_OS_MAX_CMD_LENGTH - 1) {
        // Printable character
        _cmdBuffer[_cmdIndex++] = c;
        Serial.print(c); // Echo
    }
}

void PapilioOSClass::executeCommand() {
#ifdef PAPILIO_OS_ENABLE_ALIASES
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
                Serial.printf("%sUnknown module: %s%s\n", color(PAPILIO_COLOR_ERROR), module, color(PAPILIO_COLOR_RESET));
#else
                Serial.printf("Unknown module: %s\n", module);
#endif
                Serial.println("Type 'modules' to see available modules, or 'help' for general help.");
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
        Serial.printf("%sUnknown command: %s %s%s\n", color(PAPILIO_COLOR_ERROR), module, command, color(PAPILIO_COLOR_RESET));
#else
        Serial.printf("Unknown command: %s %s\n", module, command);
#endif
        Serial.printf("Type '%s help' for available commands.\n", module);
    }
}

void PapilioOSClass::printWelcome() {
    Serial.println("\n========================================");
#if PAPILIO_OS_ENABLE_COLORS
    Serial.printf("%s   Papilio OS v0.1.0%s\n", color(PAPILIO_COLOR_PROMPT), color(PAPILIO_COLOR_RESET));
#else
    Serial.println("   Papilio OS v0.1.0");
#endif
    Serial.println("========================================");
    Serial.println("Type 'help' for available commands");
    Serial.println("Type 'modules' to see registered modules");
    Serial.println("Type 'exit' to leave CLI mode\n");
#if PAPILIO_OS_ENABLE_COLORS
    Serial.printf("%s%s%s", color(PAPILIO_COLOR_PROMPT), _prompt, color(PAPILIO_COLOR_RESET));
#else
    Serial.print(_prompt);
#endif
}

void PapilioOSClass::printHelp() {
#if PAPILIO_OS_ENABLE_COLORS
    Serial.printf("\n%sPapilio OS - Interactive CLI Framework%s\n\n", color(PAPILIO_COLOR_PROMPT), color(PAPILIO_COLOR_RESET));
    Serial.printf("%sBuilt-in commands:%s\n", color(PAPILIO_COLOR_MODULE), color(PAPILIO_COLOR_RESET));
    Serial.printf("  %shelp%s              - Show this help message\n", color(PAPILIO_COLOR_COMMAND), color(PAPILIO_COLOR_RESET));
    Serial.printf("  %smodules%s           - List all registered modules\n", color(PAPILIO_COLOR_COMMAND), color(PAPILIO_COLOR_RESET));
    Serial.printf("  %sexit%s / %squit%s       - Exit Papilio OS CLI\n", color(PAPILIO_COLOR_COMMAND), color(PAPILIO_COLOR_RESET), color(PAPILIO_COLOR_COMMAND), color(PAPILIO_COLOR_RESET));
#else
    Serial.println("\nPapilio OS - Interactive CLI Framework\n");
    Serial.println("Built-in commands:");
    Serial.println("  help              - Show this help message");
    Serial.println("  modules           - List all registered modules");
    Serial.println("  exit / quit       - Exit Papilio OS CLI");
#endif
#ifdef PAPILIO_OS_ENABLE_ALIASES
#if PAPILIO_OS_ENABLE_COLORS
    Serial.printf("  %salias%s             - Define or list command aliases\n", color(PAPILIO_COLOR_COMMAND), color(PAPILIO_COLOR_RESET));
    Serial.printf("  %sunalias%s           - Remove a command alias\n", color(PAPILIO_COLOR_COMMAND), color(PAPILIO_COLOR_RESET));
#else
    Serial.println("  alias             - Define or list command aliases");
    Serial.println("  unalias           - Remove a command alias");
#endif
#endif
#ifdef PAPILIO_OS_ENABLE_COLORS
#if PAPILIO_OS_ENABLE_COLORS
    Serial.printf("  %scolor%s             - Toggle ANSI color output\n", color(PAPILIO_COLOR_COMMAND), color(PAPILIO_COLOR_RESET));
#else
    Serial.println("  color             - Toggle ANSI color output");
#endif
#endif
    Serial.println();
    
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
            Serial.printf("%s%s%s commands:\n", color(PAPILIO_COLOR_MODULE), mod, color(PAPILIO_COLOR_RESET));
#else
            Serial.printf("%s commands:\n", mod);
#endif
            
            // Print all commands for this module
            for (int k = 0; k < _commandCount; k++) {
                if (strcmp(_commands[k].module, mod) == 0) {
#if PAPILIO_OS_ENABLE_COLORS
                    Serial.printf("  %s%s %s%s", color(PAPILIO_COLOR_MODULE), mod, _commands[k].command, color(PAPILIO_COLOR_RESET));
#else
                    Serial.printf("  %s %s", mod, _commands[k].command);
#endif
                    if (_commands[k].help) {
                        Serial.printf(" - %s", _commands[k].help);
                    }
                    Serial.println();
                }
            }
            Serial.println();
        }
    }
    
    if (seenCount == 0) {
#if PAPILIO_OS_ENABLE_COLORS
        Serial.printf("%sNo modules registered. Include a Papilio library with OS support.%s\n", color(PAPILIO_COLOR_ERROR), color(PAPILIO_COLOR_RESET));
#else
        Serial.println("No modules registered. Include a Papilio library with OS support.");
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
        Serial.println("Usage: alias <name> <expansion>");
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
        Serial.printf("Alias '%s' defined\n", argv[1]);
    } else {
        Serial.println("Error: Could not create alias");
    }
}

void PapilioOSClass::handleUnalias(int argc, char** argv) {
    if (argc < 2) {
        Serial.println("Usage: unalias <name>");
        return;
    }
    
    if (PapilioOS.removeAlias(argv[1])) {
        Serial.printf("Alias '%s' removed\n", argv[1]);
    } else {
        Serial.printf("Error: Alias '%s' not found\n", argv[1]);
    }
}
#endif

#if PAPILIO_OS_ENABLE_COLORS
void PapilioOSClass::handleColor(int argc, char** argv) {
    if (argc < 2) {
        Serial.printf("Colors: %s\n", PapilioOS._colorsEnabled ? "enabled" : "disabled");
        Serial.println("Usage: color [on|off]");
        return;
    }
    
    if (strcasecmp(argv[1], "on") == 0) {
        PapilioOS._colorsEnabled = true;
        Serial.println("Colors enabled");
    } else if (strcasecmp(argv[1], "off") == 0) {
        PapilioOS._colorsEnabled = false;
        Serial.println("Colors disabled");
    } else {
        Serial.println("Usage: color [on|off]");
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
        Serial.print('\a');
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
        Serial.print(_cmdBuffer);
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
            Serial.print(_cmdBuffer);
        } else {
            // Already at common prefix, show all matches
            Serial.println();
            Serial.println("Possible completions:");
            for (int i = 0; i < matchCount; i++) {
                Serial.printf("  %s\n", matches[i]);
            }
            
            // Redraw prompt and partial command
#if PAPILIO_OS_ENABLE_COLORS
            Serial.printf("%s%s%s", color(PAPILIO_COLOR_PROMPT), _prompt, color(PAPILIO_COLOR_RESET));
#else
            Serial.print(_prompt);
#endif
            Serial.print(_cmdBuffer);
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
        Serial.println("No aliases defined");
        return;
    }
    
    Serial.println("Defined aliases:");
    for (int i = 0; i < _aliasCount; i++) {
        Serial.printf("  %s -> %s\n", _aliases[i].name, _aliases[i].expansion);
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
    Serial.print(_cmdBuffer);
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
        Serial.print(_cmdBuffer);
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
    Serial.print("\r");  // Carriage return
#if PAPILIO_OS_ENABLE_COLORS
    Serial.printf("%s%s%s", color(PAPILIO_COLOR_PROMPT), _prompt, color(PAPILIO_COLOR_RESET));
#else
    Serial.print(_prompt);
#endif
    // Clear rest of line with spaces
    for (int i = 0; i < PAPILIO_OS_MAX_CMD_LENGTH; i++) {
        Serial.print(" ");
    }
    Serial.print("\r");  // Return to start
#if PAPILIO_OS_ENABLE_COLORS
    Serial.printf("%s%s%s", color(PAPILIO_COLOR_PROMPT), _prompt, color(PAPILIO_COLOR_RESET));
#else
    Serial.print(_prompt);
#endif
}

void PapilioOSClass::redrawLine() {
    Serial.print("\r");  // Carriage return to start
#if PAPILIO_OS_ENABLE_COLORS
    Serial.printf("%s%s%s", color(PAPILIO_COLOR_PROMPT), _prompt, color(PAPILIO_COLOR_RESET));
#else
    Serial.print(_prompt);
#endif
    Serial.print(_cmdBuffer);
}

#else // ENABLE_PAPILIO_OS not defined

// Empty implementation when disabled
PapilioOSClass PapilioOS;

#endif // ENABLE_PAPILIO_OS
