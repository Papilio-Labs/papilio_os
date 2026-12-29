/**
 * @file GlobalPlugin.ino
 * @brief A plugin object that is a global, a non-blocking tutorial, and captured output
 *
 * Build with -DENABLE_PAPILIO_OS in platformio.ini build_flags (a #define in the
 * sketch does not reach the library .cpp files).
 *
 * Plugins may be globals: PapilioOS keeps its command table in static storage,
 * so registering from a global constructor is safe whatever the global
 * construction order is.
 */
#include <PapilioOS.h>

static void handleStatus(int argc, char** argv) {
    PapilioOS.out().println("demo: ok");   // print through out() so execute() can capture it
}

static void handleSet(int argc, char** argv) {
    PapilioOS.out().printf("demo: value set to %s\n", argv[1]);
}

static void handleTutorial(int argc, char** argv) {
    static const PapilioTutorialStep steps[] = {
        {"Check the status", "demo status"},
        {"Set a value",      "demo set 42"},
    };
    PapilioOS.startTutorial("Demo tutorial", steps, 2, "Done. Try 'demo help'.");
}

class DemoPlugin {
public:
    DemoPlugin() {
        static const PapilioArgSpec setArgs[] = {{"value", PAPILIO_ARG_INT, true, "New value"}};
        PapilioOS.registerCommand("demo", "status", handleStatus, "Show status", nullptr, 0, true);   // read-only
        PapilioOS.registerCommand("demo", "set", handleSet, "Set a value", setArgs, 1, false);
        PapilioOS.registerCommand("demo", "tutorial", handleTutorial, "Step-by-step tutorial");
    }
};

DemoPlugin demo;   // global: registers before setup()

void setup() {
    Serial.begin(115200);
    PapilioOS.begin();
}

void loop() {
    PapilioOS.handle();   // the one loop call (process() and update() are aliases)

    // Control from code (for example an AI bridge): run a read-only command and capture its output
    static bool done = false;
    if (!done && millis() > 5000) {
        done = true;
        String out;
        PapilioExecStatus st = PapilioOS.execute("demo status", out, true);
        Serial.printf("execute -> %d: %s", (int)st, out.c_str());
        PapilioOS.describeJson(Serial);
    }
}
