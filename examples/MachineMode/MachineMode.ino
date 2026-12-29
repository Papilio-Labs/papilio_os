// Machine mode demo: an AI client (or the Papilio Loader MCP server) can list and call these commands
// over the USB serial port with "@papilio {json}" lines, while people can still use the CLI (ESC).
//
// Build flag required: -DENABLE_PAPILIO_OS
#include <Arduino.h>
#include <PapilioOS.h>

static int counter = 0;

static void handleCount(int argc, char** argv) {
    int step = (argc >= 2) ? (int)strtol(argv[1], nullptr, 0) : 1;
    counter += step;
    PapilioOS.out().printf("counter = %d\n", counter);
}

static void handleShow(int, char**) {
    PapilioOS.out().printf("counter = %d\n", counter);
}

static void handleTutorial(int, char**) {
    static const PapilioTutorialStep steps[] = {{"Count by one", "demo count"}};
    PapilioOS.startTutorial("Demo tutorial", steps, 1);
}

void setup() {
    Serial.begin(115200);
    delay(500);
    PapilioOS.begin();

    static const PapilioArgSpec countArgs[] = {{"step", PAPILIO_ARG_INT, false, "amount to add (default 1)"}};
    PapilioOS.registerCommand("demo", "count", handleCount, "Add to the counter", countArgs, 1, false);
    PapilioOS.registerCommand("demo", "show", handleShow, "Show the counter", nullptr, 0, true);
    // Interactive tutorials are for people: hide them from machine clients
    PapilioOS.registerCommand("demo", "tutorial", handleTutorial, "Interactive tutorial", nullptr, 0, true, true);
}

void loop() {
    PapilioOS.handle();
    if (PapilioOS.isPaused()) return;     // sys pause stops the work below
    PapilioOS.breakpoint("loop");         // does nothing unless: sys breakpoints on
    static uint32_t last = 0;
    if (millis() - last > 5000) {
        last = millis();
        Serial.printf("[tick %lu]\n", (unsigned long)last / 1000);
    }
}
