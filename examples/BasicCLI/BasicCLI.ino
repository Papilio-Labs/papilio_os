/**
 * @file BasicCLI.ino
 * @brief Basic Papilio OS CLI example
 * 
 * This example demonstrates the core Papilio OS CLI functionality
 * without any additional library plugins.
 * 
 * CLI Commands (type "papilio" to enter CLI mode):
 *   help     - Show available commands
 *   modules  - List registered modules
 *   exit     - Exit CLI mode
 * 
 * When you include other Papilio libraries with OS support
 * (like papilio_wb_register or papilio_wb_bram), their commands
 * will automatically appear in the help system.
 */

// ENABLE_PAPILIO_OS must come from the build, not from a #define in this file:
//   platformio.ini:  build_flags = -DENABLE_PAPILIO_OS
#include <PapilioOS.h>

void setup() {
    Serial.begin(115200);
    while (!Serial) delay(10);
    
    Serial.println("\n=== Papilio OS Basic CLI Example ===\n");
    
    // Initialize Papilio OS CLI
    PapilioOS.begin();
    
    Serial.println("Papilio OS initialized.");
    Serial.println("Type 'papilio' to enter CLI mode.\n");
    
    // You can register custom commands too:
    // PapilioOS.registerCommand("myapp", "status", myStatusHandler, "Show app status");
}

void loop() {
    // Handle CLI input - call this frequently
    PapilioOS.handle();
    
    // Your application code here...
    
    // Suppress output during CLI mode
    static unsigned long lastPrint = 0;
    if (!PapilioOS.isInCLIMode() && millis() - lastPrint > 5000) {
        Serial.println("Application running... (type 'papilio' for CLI)");
        lastPrint = millis();
    }
}
