# Server Disk Capacity Monitor (C++17)

Reads daily disk/inode snapshots (CSV) and alert rules (JSON), and prints which
rule fired, on which day, for which host.

## Run (clean download)
Needs only `g++` with C++17 (MinGW on Windows). `json.hpp` (nlohmann) is included.
```
g++ -std=c++17 main.cpp csv_reader.cpp json_reader.cpp alert.cpp -o monitor
./monitor disk_usage.csv rules.json          (Windows: monitor.exe disk_usage.csv rules.json)
```
Output: `date  rule-id  host  reason`, sorted by date then rule id. Bad input prints `Error: ...` and exits with code 1.

## Tests
Plain C++17, nothing to install. After building `monitor` (above):
```
g++ -std=c++17 tests/run_tests.cpp -o run_tests
./run_tests                                   (Windows: run_tests.exe)
```
**61 tests**; each writes a small CSV + rules file, runs the real program and compares the printed lines. Expected
results were worked out by hand from the brief, not copied from the program. They cover: exact-boundary values (>= and
strictly-below), hysteresis re-arming, streak reset and a missing day, month/leap-year/year/daylight-saving date gaps,
rows in any order, flat or shrinking usage (no divide by zero), too little history, several hosts, rule-id ordering, a
full four-rule scenario, and 20+ bad-input cases (missing/empty files, bad numbers, zero capacity, inode > 100, broken
JSON, missing rule fields).

## How I used the AI assistant (prompts in brief)
Explain the brief; plan a 4-file C++ design; write CSV reader, JSON reader (nlohmann) and the four rules; fix compile
errors; list edge cases; draft this README. I reviewed the code and wrote the tests myself.

## What the assistant got wrong, and what I changed
Found by my tests, not by the assistant. The same tests fail on the original code in 4 places:
1. **Crash on text rule ids.** Alerts were sorted with `stoi(id)`; the brief says ids are strings, so id `"A1"` stopped
   the run with `Error: stoi` when two alerts shared a date. Now numeric ids sort as numbers, others as text.
2. **Missed exact thresholds.** `used/total*100` gives 28.999999999999996 for 29/100, so `>= 29%` did not fire. Now
   `used*100/total`, plus a 1e-9 tolerance on every comparison.
3. **Windows blank lines rejected.** A line holding only `\r` counted as a bad row. Whitespace-only lines are now skipped.

## Decisions and known limits
- `inode_divergence` fires on the first record if the gap is already large (the brief's "after being below" is ambiguous).
- Alerts fire once, then re-arm when the condition clears (hysteresis for rule 1; streak/flag for the others).
- Not handled: impossible dates such as 2026-13-45 (only the `YYYY-MM-DD` shape is checked); duplicate host+date
  rows; quoted CSV fields; unknown rule types are skipped silently. `days_to_full` counts the last N snapshots, so
  missing days widen its window (growth is still divided by the real number of days).
