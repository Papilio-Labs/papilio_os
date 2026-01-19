#ifndef PAPILIO_OS_H
#define PAPILIO_OS_H

#include <Arduino.h>

// Only compile full implementation when enabled
#ifdef ENABLE_PAPILIO_OS

// Maximum number of registered commands
#ifndef PAPILIO_OS_MAX_COMMANDS
#define PAPILIO_OS_MAX_COMMANDS 64
#endif

// Maximum command line length
#ifndef PAPILIO_OS_MAX_CMD_LENGTH
#define PAPILIO_OS_MAX_CMD_LENGTH 128
#endif

// Maximum number of arguments per command
#ifndef PAPILIO_OS_MAX_ARGS
#define PAPILIO_OS_MAX_ARGS 16
#endif

// Keyword buffer size (for pattern detection)
#ifndef PAPILIO_OS_KEYWORD_BUFFER_SIZE
#define PAPILIO_OS_KEYWORD_BUFFER_SIZE 16
#endif

// Default activation keyword
#ifndef PAPILIO_OS_DEFAULT_KEYWORD
#define PAPILIO_OS_DEFAULT_KEYWORD "papilio"
#endif

// Enable ESC key to toggle CLI (recommended)
#ifndef PAPILIO_OS_ENABLE_ESC_TOGGLE
#define PAPILIO_OS_ENABLE_ESC_TOGGLE 1
#endif

// Enable startup pause with CLI prompt
#ifndef PAPILIO_OS_ENABLE_STARTUP_PAUSE
#define PAPILIO_OS_ENABLE_STARTUP_PAUSE 1
#endif

// Startup pause duration in milliseconds
#ifndef PAPILIO_OS_STARTUP_PAUSE_MS
#define PAPILIO_OS_STARTUP_PAUSE_MS 3000
#endif

// ============================================================================
// Phase 2 Features - Granular control via defines
// ============================================================================

// Enable command history (up/down arrows)
#ifndef PAPILIO_OS_ENABLE_HISTORY
#define PAPILIO_OS_ENABLE_HISTORY 1
#endif

// Command history depth
#ifndef PAPILIO_OS_HISTORY_SIZE
#define PAPILIO_OS_HISTORY_SIZE 10
#endif

// Enable tab completion
#ifndef PAPILIO_OS_ENABLE_COMPLETION
#define PAPILIO_OS_ENABLE_COMPLETION 1
#endif

// Enable command aliases
#ifndef PAPILIO_OS_ENABLE_ALIASES
#define PAPILIO_OS_ENABLE_ALIASES 1
#endif

// Maximum number of aliases
#ifndef PAPILIO_OS_MAX_ALIASES
#define PAPILIO_OS_MAX_ALIASES 16
#endif

// Enable multi-line editing
#ifndef PAPILIO_OS_ENABLE_MULTILINE
#define PAPILIO_OS_ENABLE_MULTILINE 1
#endif

// Enable ANSI color output
#ifndef PAPILIO_OS_ENABLE_COLORS
#define PAPILIO_OS_ENABLE_COLORS 1
#endif

// ============================================================================
// ANSI Color Codes
// ============================================================================

#if PAPILIO_OS_ENABLE_COLORS
    #define PAPILIO_COLOR_RESET   "\033[0m"
    #define PAPILIO_COLOR_PROMPT  "\033[1;32m"  // Bright green
    #define PAPILIO_COLOR_COMMAND "\033[1;36m"  // Bright cyan
    #define PAPILIO_COLOR_MODULE  "\033[1;33m"  // Bright yellow
    #define PAPILIO_COLOR_ERROR   "\033[1;31m"  // Bright red
    #define PAPILIO_COLOR_SUCCESS "\033[1;32m"  // Bright green
    #define PAPILIO_COLOR_VALUE   "\033[1;35m"  // Bright magenta
    #define PAPILIO_COLOR_ADDRESS "\033[0;36m"  // Cyan
    #define PAPILIO_COLOR_HELP    "\033[0;37m"  // White
#else
    #define PAPILIO_COLOR_RESET   ""
    #define PAPILIO_COLOR_PROMPT  ""
    #define PAPILIO_COLOR_COMMAND ""
    #define PAPILIO_COLOR_MODULE  ""
    #define PAPILIO_COLOR_ERROR   ""
    #define PAPILIO_COLOR_SUCCESS ""
    #define PAPILIO_COLOR_VALUE   ""
    #define PAPILIO_COLOR_ADDRESS ""
    #define PAPILIO_COLOR_HELP    ""
#endif

// Command handler function type
typedef void (*PapilioCommandHandler)(int argc, char** argv);

/**
 * @brief Registered command structure
 */
struct PapilioCommand {
    const char* module;      ///< Module name (e.g., "wb_register")
    const char* command;     ///< Command name (e.g., "list")
    PapilioCommandHandler handler; ///< Function to call
    const char* help;        ///< Help text for this command
};

#if PAPILIO_OS_ENABLE_ALIASES
/**
 * @brief Command alias structure
 */
struct PapilioAlias {
    char name[32];           ///< Alias name
    char expansion[PAPILIO_OS_MAX_CMD_LENGTH]; ///< Expanded command
};
#endif

/**
 * @brief Core Papilio OS CLI Framework
 * 
 * Provides an interactive CLI for discovering and interacting with FPGA
 * resources via serial connection. Users type a keyword (default: "papilio")
 * to enter CLI mode.
 * 
 * Features:
 * - Keyword detection in serial stream
 * - Auto-registration of library plugins
 * - Command parsing and dispatch
 * - Built-in help system
 * - Output suppression in CLI mode
 * 
 * Usage:
 * ```cpp
 * #define ENABLE_PAPILIO_OS
 * #include <PapilioOS.h>
 * 
 * void setup() {
 *     Serial.begin(115200);
 *     PapilioOS.begin();
 * }
 * 
 * void loop() {
 *     PapilioOS.handle();  // Process serial input
 *     
 *     // Optional: check CLI state before printing
 *     if (!PapilioOS.isInCLIMode()) {
 *         Serial.println("Sensor data...");
 *     }
 * }
 * ```
 */
class PapilioOSClass {
public:
    PapilioOSClass();

    /**
     * @brief Initialize the OS framework
     * 
     * Call this in setup() after Serial.begin()
     * 
     * @param keyword Optional custom activation keyword (default: "papilio")
     * @return true if initialization successful
     */
    bool begin(const char* keyword = PAPILIO_OS_DEFAULT_KEYWORD);

    /**
     * @brief Process serial input and handle CLI
     * 
     * Call this from your loop() to process serial input.
     * Lightweight - only processes available characters.
     */
    void handle();

    /**
     * @brief Check if currently in CLI mode
     * 
     * @return true if CLI is active (user typed keyword)
     */
    bool isInCLIMode() const;

    /**
     * @brief Register a command with the CLI
     * 
     * @param module Module name (e.g., "wb_register")
     * @param command Command name (e.g., "list")
     * @param handler Function to call when command is executed
     * @param help Help text for this command
     * @return true if registered successfully
     */
    bool registerCommand(const char* module, const char* command,
                        PapilioCommandHandler handler, const char* help = nullptr);

    /**
     * @brief Print text only when not in CLI mode
     * 
     * Convenience wrapper to suppress output during CLI session
     * 
     * @param text Text to print
     */
    void printIfNotCLI(const char* text);

    /**
     * @brief Print formatted text only when not in CLI mode
     * 
     * @param format Printf-style format string
     * @param ... Arguments
     */
    void printfIfNotCLI(const char* format, ...);

    /**
     * @brief Get the current CLI prompt
     */
    const char* getPrompt() const;

    /**
     * @brief Set a custom CLI prompt
     * 
     * @param prompt New prompt string (default: "[papilio] ")
     */
    void setPrompt(const char* prompt);

    /**
     * @brief Exit CLI mode programmatically
     */
    void exitCLI();

    /**
     * @brief Get number of registered commands
     */
    int getCommandCount() const;

    /**
     * @brief List all registered modules
     * 
     * Prints unique module names
     */
    void listModules();

    /**
     * @brief List all commands for a specific module
     * 
     * @param module Module name to list commands for
     */
    void listModuleCommands(const char* module);

#if PAPILIO_OS_ENABLE_ALIASES
    /**
     * @brief Define a command alias
     * 
     * @param name Alias name
     * @param expansion Full command to expand to
     * @return true if alias created successfully
     */
    bool defineAlias(const char* name, const char* expansion);

    /**
     * @brief Remove an alias
     * 
     * @param name Alias name to remove
     * @return true if alias was found and removed
     */
    bool removeAlias(const char* name);

    /**
     * @brief List all defined aliases
     */
    void listAliases();
#endif

private:
    // State
    bool _initialized;
    bool _inCLIMode;
    const char* _keyword;
    const char* _prompt;
    
    // Keyword detection
    char _keywordBuffer[PAPILIO_OS_KEYWORD_BUFFER_SIZE];
    int _keywordIndex;
    
    // Command line buffer
    char _cmdBuffer[PAPILIO_OS_MAX_CMD_LENGTH];
    int _cmdIndex;
    
    // Registered commands
    PapilioCommand _commands[PAPILIO_OS_MAX_COMMANDS];
    int _commandCount;

#if PAPILIO_OS_ENABLE_HISTORY
    // Command history
    char _history[PAPILIO_OS_HISTORY_SIZE][PAPILIO_OS_MAX_CMD_LENGTH];
    int _historyCount;
    int _historyIndex;      // Current position in history
    int _historyNavigating; // -1 when browsing history
#endif

#if PAPILIO_OS_ENABLE_ALIASES
    // Command aliases
    PapilioAlias _aliases[PAPILIO_OS_MAX_ALIASES];
    int _aliasCount;
#endif

#if PAPILIO_OS_ENABLE_MULTILINE
    // Multi-line editing
    bool _inMultilineMode;
    char _multilineBuffer[PAPILIO_OS_MAX_CMD_LENGTH * 4]; // Support 4 lines
    int _multilineIndex;
#endif

#if PAPILIO_OS_ENABLE_COLORS
    // Color state
    bool _colorsEnabled;
#endif

    // ANSI escape sequence parsing
    enum EscapeState {
        ESC_NONE,
        ESC_START,      // Received ESC
        ESC_BRACKET,    // Received ESC [
        ESC_COMPLETE    // Ready to process
    };
    EscapeState _escState;
    char _escBuffer[8];
    int _escIndex;
    
    // Internal methods
    void processKeywordChar(char c);
    void processCommandChar(char c);
    void processEscapeChar(char c);
    void executeCommand();
    void printWelcome();
    void printHelp();
    void printModuleHelp(const char* module);
    PapilioCommand* findCommand(const char* module, const char* command);
    
    // ANSI escape sequence handling
    void processEscapeSequence();
    void handleArrowUp();
    void handleArrowDown();
    void clearLine();
    void redrawLine();
    
#if PAPILIO_OS_ENABLE_HISTORY
    void addToHistory(const char* cmd);
    void navigateHistory(int direction); // -1 for up, +1 for down
#endif

#if PAPILIO_OS_ENABLE_COMPLETION
    void handleTab();
    int findCompletions(const char* partial, char matches[][64], int maxMatches);
#endif

#if PAPILIO_OS_ENABLE_ALIASES
    const char* expandAlias(const char* cmd);
#endif
    
    // Built-in command handlers
    static void handleHelp(int argc, char** argv);
    static void handleExit(int argc, char** argv);
    static void handleModules(int argc, char** argv);
    
#if PAPILIO_OS_ENABLE_ALIASES
    static void handleAlias(int argc, char** argv);
    static void handleUnalias(int argc, char** argv);
#endif

#if PAPILIO_OS_ENABLE_COLORS
    static void handleColor(int argc, char** argv);
    const char* color(const char* colorCode);
#endif
};

// Global instance
extern PapilioOSClass PapilioOS;

#else // ENABLE_PAPILIO_OS not defined

// When disabled, provide empty macros/stubs for zero overhead
class PapilioOSClass {
public:
    inline bool begin(const char* keyword = nullptr) { (void)keyword; return true; }
    inline void handle() {}
    inline bool isInCLIMode() const { return false; }
    inline bool registerCommand(const char*, const char*, void(*)(int, char**), const char* = nullptr) { return false; }
    inline void printIfNotCLI(const char* text) { Serial.print(text); }
    inline void exitCLI() {}
    inline int getCommandCount() const { return 0; }
};

extern PapilioOSClass PapilioOS;

#endif // ENABLE_PAPILIO_OS

#endif // PAPILIO_OS_H
