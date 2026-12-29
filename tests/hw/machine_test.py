"""Hardware test of Papilio OS machine mode, from the PC.

Flash examples/MachineMode (built with -DENABLE_PAPILIO_OS) first, then:
    python tests/hw/machine_test.py COM10
Needs pyserial. Prints PASS or FAIL lines and exits 1 on any failure.
"""
import json, sys, time
import serial

PORT = sys.argv[1] if len(sys.argv) > 1 else "COM10"
PREFIX = "@papilio "
fails = 0

ser = serial.Serial(PORT, 115200, timeout=0.2)
ser.dtr = False
ser.rts = False
_id = 100

def drain(seconds=0.3):
    end = time.time() + seconds
    lines = []
    while time.time() < end:
        l = ser.readline()
        if l:
            lines.append(l.decode("utf-8", "replace").rstrip("\r\n"))
    return lines

def send(obj=None, raw=None, wait=1.5):
    """Send one request line; return (reply dict or None, other lines)."""
    global _id
    if raw is None:
        _id += 1
        obj = dict(obj)
        obj.setdefault("id", _id)
        raw = PREFIX + json.dumps(obj)
    ser.write((raw + "\n").encode())
    end = time.time() + wait
    other, reply = [], None
    while time.time() < end and reply is None:
        l = ser.readline().decode("utf-8", "replace").rstrip("\r\n")
        if not l:
            continue
        if l.startswith(PREFIX):
            reply = json.loads(l[len(PREFIX):])
        else:
            other.append(l)
    return reply, other

def check(name, cond, detail=""):
    global fails
    print(("PASS " if cond else "FAIL ") + name + ("" if cond else "  " + str(detail)))
    if not cond:
        fails += 1

drain(0.5)
# The board may still be starting after the port opened: retry hello for a few seconds
r = None
for _ in range(6):
    r, _ = send({"op": "hello"}, wait=1)
    if r:
        break
check("hello", r and r["ok"] and r["protocol"] == 1 and r["os"].startswith("0.4"), r)
r, _ = send({"op": "hello", "id": 7})
check("reply carries the request id", r and r["id"] == 7, r)

def list_all():
    out, frm, pages = [], 0, 0
    while True:
        r, _ = send({"op": "list", "from": frm})
        if not r or not r.get("ok"):
            return None, pages
        out += r["commands"]
        pages += 1
        if "next" not in r:
            return out, pages
        frm = r["next"]

allc, pages = list_all()
r = allc
check("list is paged (more than one page)", pages > 1, pages)
cmds = {(c["module"], c["command"]): c for c in allc} if allc else {}
check("list has demo count with an int arg", ("demo", "count") in cmds and cmds[("demo", "count")]["args"][0]["type"] == "int", r)
check("list has demo show read-only", cmds.get(("demo", "show"), {}).get("readOnly") is True, r)
check("list omits the hidden tutorial", ("demo", "tutorial") not in cmds, sorted(cmds))
check("list omits built-ins (module '')", all(m != "" for m, _ in cmds), sorted(cmds))
check("list has sys info", ("sys", "info") in cmds, sorted(cmds))

r, _ = send({"op": "call", "module": "demo", "command": "count", "args": ["2"]})
check("call with args", r and r["ok"] and r["status"] == "ok" and "counter = 2" in r["output"], r)
r, _ = send({"op": "call", "module": "demo", "command": "count", "args": [3]})
check("call with a numeric arg", r and r["ok"] and "counter = 5" in r["output"], r)
r, _ = send({"op": "call", "line": "demo show"})
check("call with a line", r and r["ok"] and "counter = 5" in r["output"], r)
r, _ = send({"op": "call", "module": "demo", "command": "tutorial"})
check("hidden command refused", r and not r["ok"] and r["status"] == "hidden", r)
r, _ = send({"op": "call", "module": "", "command": "help"})
check("built-in command refused", r and not r["ok"] and r["status"] == "hidden", r)
r, _ = send({"op": "call", "module": "demo", "command": "nope"})
check("unknown command", r and r["status"] == "unknown", r)
r, _ = send({"op": "call", "module": "sys", "command": "breakpoints"})
check("sys breakpoints shows state", r and r["ok"] and "Breakpoints: off" in r["output"], r)
r, _ = send({"op": "call", "module": "sys", "command": "info"})
check("sys info", r and r["ok"] and "Papilio OS 0.4" in r["output"] and "demo(" in r["output"], r)
r, _ = send({"op": "bogus"})
check("bad op", r and r["status"] == "bad_request", r)
r, _ = send(raw=PREFIX + "{not json")
check("malformed json", r and r["status"] == "bad_request", r)
r, _ = send({"op": "call", "module": "demo", "command": "count", "args": ["a b"]})
check("argument with a space refused", r and r["status"] == "bad_request", r)
r, _ = send({"op": "call", "line": "demo show " + "x" * 200})
check("line too long for the command buffer", r is not None, r)

# Strict request syntax
for name, raw in [
    ("trailing text after the object", PREFIX + '{"id":1,"op":"hello"} x'),
    ("trailing comma in the object", PREFIX + '{"id":1,"op":"hello",}'),
    ("trailing comma in an array", PREFIX + '{"id":1,"op":"call","module":"demo","command":"count","args":["1",]}'),
    ("unquoted token in args", PREFIX + '{"id":1,"op":"call","module":"demo","command":"count","args":[garbage]}'),
    ("args is not an array", PREFIX + '{"id":1,"op":"call","module":"demo","command":"count","args":2}'),
    ("id is not a number", PREFIX + '{"id":"x","op":"hello"}'),
    ("op is a number", PREFIX + '{"id":1,"op":5}'),
    ("lone surrogate escape", PREFIX + '{"id":1,"op":"call","line":"demo show \\ud800"}'),
]:
    r, _ = send(raw=raw)
    check(name + " is bad_request", r and r["status"] == "bad_request", r)
r, _ = send({"op": "call", "module": "demo", "command": "show"})
shown = int(r["output"].split("counter = ")[1].split()[0])
r, _ = send(raw=PREFIX + '{"id":5,"op":"call","module":"demo","command":"count","args":["\\u0031"]}')
check("unicode escape is decoded, not replaced", r and r["ok"] and "counter = %d" % (shown + 1) in r["output"], r)
r, _ = send(raw=PREFIX + '{"id":6,"op":"call","module":"demo","command":"show","args":["caf\\u00e9","\\ud83d\\ude00"]}')
check("non-ASCII and surrogate pair accepted", r and r["status"] != "bad_request", r)
r, other = send({"op": "hello"})
check("replies start on their own line", r is not None and not any(l.startswith(PREFIX) for l in other), (r, other))

# Sketch prints between requests do not confuse the reader (the demo prints [tick N] every 5 s)
r, other = send({"op": "hello"}, wait=6)
check("reply found among ticks", r is not None and r["ok"], (r, other))

# Pause: the demo's loop stops ticking while paused
r, _ = send({"op": "call", "module": "sys", "command": "pause"})
check("pause", r and r["ok"], r)
r, _ = send({"op": "hello"})
check("hello shows paused", r and r["paused"] is True, r)
lines = drain(6)
check("no ticks while paused", not any(l.startswith("[tick") for l in lines), lines)
r, _ = send({"op": "call", "module": "sys", "command": "resume"})
check("resume", r and r["ok"], r)
lines = drain(6)
check("ticks again after resume", any(l.startswith("[tick") for l in lines), lines)

# Breakpoint: on, the loop stops at breakpoint("loop") and reports it
r, _ = send({"op": "call", "module": "sys", "command": "breakpoints", "args": ["on"]})
check("breakpoints on", r and r["ok"] and "on" in r["output"], r)
ev = None
end = time.time() + 3
while time.time() < end and ev is None:
    l = ser.readline().decode("utf-8", "replace").rstrip("\r\n")
    if l.startswith(PREFIX):
        d = json.loads(l[len(PREFIX):])
        if d.get("event") == "breakpoint":
            ev = d
check("breakpoint event", ev and ev["name"] == "loop", ev)
r, _ = send({"op": "hello"})
check("commands still answer while stopped at a breakpoint", r and r["paused"] is True, r)
r, _ = send({"op": "call", "module": "sys", "command": "breakpoints", "args": ["off"]})
r, _ = send({"op": "call", "module": "sys", "command": "continue"})
check("continue", r and r["ok"], r)
lines = drain(6)
check("loop runs after continue", any(l.startswith("[tick") for l in lines), lines)

print("RESULT:", "PASS" if fails == 0 else "FAIL (%d)" % fails)
sys.exit(1 if fails else 0)
