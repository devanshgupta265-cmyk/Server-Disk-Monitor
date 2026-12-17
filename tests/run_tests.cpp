// Tests for the Server Disk Capacity Monitor (plain C++17, no extra libraries).
//
// Build and run from the project folder, after building the monitor itself:
//   g++ -std=c++17 tests/run_tests.cpp -o run_tests
//   ./run_tests                  (Windows: run_tests.exe)
// To test another executable:  ./run_tests path/to/monitor
//
// Every expected result below was worked out BY HAND from the assessment
// brief, not copied from the program's output. Each test writes a tiny CSV and
// rules file, runs the real monitor executable, and compares the printed lines.
#include <bits/stdc++.h>
#ifdef _WIN32
#include <stdlib.h>
#else
#include <sys/wait.h>
#endif
using namespace std;
namespace fs = std::filesystem;

string EXE;
fs::path TMP;
const string HEADER = "date,host,used_gb,total_gb,inode_pct\n";

// ---------------- tiny test framework ----------------
vector<pair<string, function<void()>>> TESTS;
struct Register {
    Register(const string& n, function<void()> f) { TESTS.push_back({n, f}); }
};
#define TEST(name) \
    void name(); static Register reg_##name(#name, name); void name()

void fail(const string& msg) { throw runtime_error(msg); }
string show(const vector<string>& v) {
    string s = "[";
    for (auto& x : v) s += "\n      \"" + x + "\"";
    return s + (v.empty() ? "]" : "\n    ]");
}

// ---------------- building inputs ----------------
struct Row { string date, host; double used, total, inode; };

string dt(int n) {                      // day n of September 2026
    char b[16]; snprintf(b, sizeof b, "2026-09-%02d", n); return b;
}
vector<string> days(int from, int to) {
    vector<string> v;
    for (int i = from; i <= to; i++) v.push_back(dt(i));
    return v;
}
string num(double x) { ostringstream o; o << x; return o.str(); }

vector<Row> rows(const string& host, const vector<string>& dates,
                 const vector<double>& used, double total = 1000,
                 vector<double> inode = {}) {
    if (inode.empty()) inode.assign(dates.size(), 1.0);
    vector<Row> r;
    for (size_t i = 0; i < dates.size(); i++)
        r.push_back({dates[i], host, used[i], total, inode[i]});
    return r;
}
vector<Row> join(vector<Row> a, const vector<Row>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}
string csvText(const vector<Row>& rs, const string& eol = "\n") {
    string s = HEADER;
    if (eol != "\n") s = "date,host,used_gb,total_gb,inode_pct" + eol;
    for (auto& r : rs)
        s += r.date + "," + r.host + "," + num(r.used) + "," + num(r.total) +
             "," + num(r.inode) + eol;
    return s;
}

// A rule is a JSON object written as text. A rules file is a JSON array.
string q(const string& s) { return "\"" + s + "\""; }
string util(const string& id, const string& host, double thr, double hyst = 3) {
    return "{\"id\":" + q(id) + ",\"host\":" + q(host) +
           ",\"type\":\"utilization_pct\",\"threshold_pct\":" + num(thr) +
           ",\"hysteresis_pct\":" + num(hyst) + "}";
}
string growth(const string& id, const string& host, double delta, int streak) {
    return "{\"id\":" + q(id) + ",\"host\":" + q(host) +
           ",\"type\":\"daily_growth_gb\",\"min_delta_gb\":" + num(delta) +
           ",\"streak_days\":" + to_string(streak) + "}";
}
string tofull(const string& id, const string& host, int lookback, double maxdays) {
    return "{\"id\":" + q(id) + ",\"host\":" + q(host) +
           ",\"type\":\"days_to_full\",\"lookback_days\":" + to_string(lookback) +
           ",\"max_days_left\":" + num(maxdays) + "}";
}
string inodeRule(const string& id, const string& host, double gap) {
    return "{\"id\":" + q(id) + ",\"host\":" + q(host) +
           ",\"type\":\"inode_divergence\",\"min_gap_pct\":" + num(gap) + "}";
}
string rules(const vector<string>& rs) {
    string s = "[";
    for (size_t i = 0; i < rs.size(); i++) s += (i ? "," : "") + rs[i];
    return s + "]";
}
string line(const string& date, const string& id, const string& host,
            const string& msg) {
    return date + "\t" + id + "\t" + host + "\t" + msg;
}

// ---------------- running the program ----------------
struct Result { int code; vector<string> lines; };

void setTZ(const string& tz) {
#ifdef _WIN32
    _putenv_s("TZ", tz.c_str());
#else
    if (tz.empty()) unsetenv("TZ"); else setenv("TZ", tz.c_str(), 1);
#endif
}

Result runArgs(const string& args, const string& tz = "") {
    fs::path out = TMP / "out.txt";
    string cmd = "\"" + EXE + "\" " + args + " > \"" + out.string() + "\" 2>&1";
#ifdef _WIN32
    cmd = "\"" + cmd + "\"";            // cmd.exe needs the extra outer quotes
#endif
    if (!tz.empty()) setTZ(tz);
    int status = system(cmd.c_str());
    if (!tz.empty()) setTZ("");
    int code = status;
#ifndef _WIN32
    code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
    vector<string> lines;
    ifstream f(out);
    string l;
    while (getline(f, l)) {
        while (!l.empty() && (l.back() == '\r')) l.pop_back();
        lines.push_back(l);
    }
    while (!lines.empty() && lines.back().empty()) lines.pop_back();
    return {code, lines};
}

Result run(const string& csv, const string& rulesJson, const string& tz = "") {
    fs::path c = TMP / "in.csv", r = TMP / "rules.json";
    { ofstream f(c, ios::binary); f << csv; }
    { ofstream f(r, ios::binary); f << rulesJson; }
    return runArgs("\"" + c.string() + "\" \"" + r.string() + "\"", tz);
}

void expectLines(const string& csv, const string& rulesJson,
                 const vector<string>& expected, const string& tz = "") {
    Result r = run(csv, rulesJson, tz);
    if (r.code != 0) fail("exit code " + to_string(r.code) + ", output " + show(r.lines));
    if (r.lines != expected)
        fail("\n    expected: " + show(expected) + "\n    got:      " + show(r.lines));
}
void expectLines(const vector<Row>& rs, const string& rulesJson,
                 const vector<string>& expected, const string& tz = "") {
    expectLines(csvText(rs), rulesJson, expected, tz);
}

void expectError(const string& csv, const string& rulesJson, const string& text) {
    Result r = run(csv, rulesJson);
    if (r.code != 1) fail("expected exit code 1, got " + to_string(r.code) + " " + show(r.lines));
    if (r.lines.empty() || r.lines[0].rfind("Error:", 0) != 0 ||
        r.lines[0].find(text) == string::npos)
        fail("expected an error containing \"" + text + "\", got " + show(r.lines));
}
void expectError(const vector<Row>& rs, const string& rulesJson, const string& text) {
    expectError(csvText(rs), rulesJson, text);
}

const string H = "h";
const string MSG85 = "utilization_pct >= 85%";
const string U85 = rules({util("1", H, 85)});

// =================== Rule 1: utilization_pct ===================
TEST(util_fires_exactly_at_threshold) {             // 850/1000 = 85.0%
    expectLines(rows(H, {dt(1)}, {850}), U85, {line(dt(1), "1", H, MSG85)});
}
TEST(util_quiet_just_below_threshold) {             // 849/1000 = 84.9%
    expectLines(rows(H, {dt(1)}, {849}), U85, {});
}
TEST(util_exact_threshold_not_lost_to_float_rounding) {
    // 29/100*100 is 28.999999999999996 in floating point; must still fire at 29%
    expectLines(rows(H, {dt(1)}, {29}, 100), rules({util("1", H, 29)}),
                {line(dt(1), "1", H, "utilization_pct >= 29%")});
}
TEST(util_hysteresis_stops_repeat_alerts) {         // 86,84,87,82,87 ; reset is below 82
    expectLines(rows(H, days(1, 5), {860, 840, 870, 820, 870}), U85,
                {line(dt(1), "1", H, MSG85)});
}
TEST(util_exactly_reset_level_does_not_rearm) {     // 82% is not STRICTLY below 82%
    expectLines(rows(H, days(1, 3), {860, 820, 860}), U85,
                {line(dt(1), "1", H, MSG85)});
}
TEST(util_rearms_after_dropping_below_reset_level) { // 81% < 82% so it fires again
    expectLines(rows(H, days(1, 3), {860, 810, 860}), U85,
                {line(dt(1), "1", H, MSG85), line(dt(3), "1", H, MSG85)});
}
TEST(util_uses_each_hosts_own_total) {              // 450/500 = 90%, 400/1000 = 40%
    auto rs = join(rows("big", {dt(1)}, {400}, 1000), rows("small", {dt(1)}, {450}, 500));
    expectLines(rs, rules({util("1", "big", 85), util("2", "small", 85)}),
                {line(dt(1), "2", "small", MSG85)});
}

// =================== Rule 2: daily_growth_gb ===================
const string G40 = rules({growth("2", H, 40, 2)});
const string GMSG = "daily_growth_gb >= 40GB (2d)";

TEST(growth_fires_on_second_qualifying_day_at_exact_minimum) {
    expectLines(rows(H, days(1, 3), {100, 140, 180}), G40, {line(dt(3), "2", H, GMSG)});
}
TEST(growth_just_below_minimum_is_quiet) {          // +39, +39
    expectLines(rows(H, days(1, 3), {100, 139, 178}), G40, {});
}
TEST(growth_fires_once_per_streak_not_every_day) {  // +50,+50,+50 gives one alert on day 3
    expectLines(rows(H, days(1, 4), {100, 150, 200, 250}), G40, {line(dt(3), "2", H, GMSG)});
}
TEST(growth_small_day_resets_the_streak) {          // +50,+10,+50,+50 gives day 5
    expectLines(rows(H, days(1, 5), {100, 150, 160, 210, 260}), G40, {line(dt(5), "2", H, GMSG)});
}
TEST(growth_missing_day_breaks_the_streak) {        // days 1,2,4,5: day 3 missing
    expectLines(rows(H, {dt(1), dt(2), dt(4), dt(5)}, {100, 150, 200, 250}), G40, {});
}
TEST(growth_streak_of_one_day) {
    expectLines(rows(H, days(1, 3), {100, 150, 200}), rules({growth("2", H, 40, 1)}),
                {line(dt(2), "2", H, "daily_growth_gb >= 40GB (1d)")});
}
TEST(growth_shrinking_disk_is_quiet) {
    expectLines(rows(H, days(1, 3), {200, 100, 50}), G40, {});
}
TEST(growth_rows_in_any_order) {                    // CSV rows shuffled
    expectLines(rows(H, {dt(3), dt(1), dt(2)}, {180, 100, 140}), G40, {line(dt(3), "2", H, GMSG)});
}
TEST(growth_consecutive_across_month_boundary) {    // 31 Aug, 1 Sep, 2 Sep
    expectLines(rows(H, {"2026-08-31", "2026-09-01", "2026-09-02"}, {100, 150, 200}), G40,
                {line("2026-09-02", "2", H, GMSG)});
}
TEST(growth_consecutive_across_leap_day) {          // 2028 is a leap year
    expectLines(rows(H, {"2028-02-28", "2028-02-29", "2028-03-01"}, {100, 150, 200}), G40,
                {line("2028-03-01", "2", H, GMSG)});
}
TEST(growth_28_feb_to_1_mar_in_normal_year_is_consecutive) {
    expectLines(rows(H, {"2027-02-28", "2027-03-01", "2027-03-02"}, {100, 150, 200}), G40,
                {line("2027-03-02", "2", H, GMSG)});
}
TEST(growth_consecutive_across_year_boundary) {
    expectLines(rows(H, {"2026-12-31", "2027-01-01", "2027-01-02"}, {100, 150, 200}), G40,
                {line("2027-01-02", "2", H, GMSG)});
}
TEST(growth_consecutive_across_daylight_saving_change) {
    auto rs = rows(H, {"2026-03-07", "2026-03-08", "2026-03-09"}, {100, 150, 200});
    for (string tz : {"UTC", "America/New_York", "Europe/London"})
        expectLines(rs, G40, {line("2026-03-09", "2", H, GMSG)}, tz);
}

// =================== Rule 3: days_to_full ===================
const string T = rules({tofull("3", H, 4, 5)});
const string TMSG = "days_to_full <= 5d (4d)";
const vector<double> STEADY = {700, 730, 760, 790, 820, 850, 880};   // +30 GB/day, 1000 GB disk

vector<double> firstN(const vector<double>& v, int n) { return vector<double>(v.begin(), v.begin() + n); }

TEST(days_to_full_fires_when_exactly_at_limit) {    // day 6: 150 GB left / 30 per day = 5.0
    expectLines(rows(H, days(1, 6), firstN(STEADY, 6)), T, {line(dt(6), "3", H, TMSG)});
}
TEST(days_to_full_not_yet_one_day_earlier) {        // day 5: 180 / 30 = 6.0 days
    expectLines(rows(H, days(1, 5), firstN(STEADY, 5)), T, {});
}
TEST(days_to_full_does_not_repeat_while_still_true) { // day 7: 120/30 = 4 days, no second alert
    expectLines(rows(H, days(1, 7), STEADY), T, {line(dt(6), "3", H, TMSG)});
}
TEST(days_to_full_needs_lookback_plus_one_snapshots) { // 4 rows = only 3 transitions
    expectLines(rows(H, days(1, 4), firstN(STEADY, 4)), T, {});
}
TEST(days_to_full_flat_usage_is_quiet_and_does_not_divide_by_zero) {
    expectLines(rows(H, days(1, 7), vector<double>(7, 900)), T, {});
}
TEST(days_to_full_shrinking_usage_is_quiet) {
    expectLines(rows(H, days(1, 6), {900, 890, 880, 870, 860, 850}), T, {});
}
TEST(days_to_full_uses_the_real_gap_between_dates) {
    // rows 2 days apart: +60 GB per row = 30 GB/day; day 9: 60 GB left / 30 = 2 days
    expectLines(rows(H, {"2026-09-01", "2026-09-03", "2026-09-05", "2026-09-07", "2026-09-09"},
                     {700, 760, 820, 880, 940}),
                T, {line("2026-09-09", "3", H, TMSG)});
}

// =================== Rule 4: inode_divergence ===================
const string I25 = rules({inodeRule("4", H, 25)});
const string IMSG = "inode_divergence >= 25%";

vector<Row> irows(const vector<string>& dates, const vector<double>& inodes) {
    return rows(H, dates, vector<double>(dates.size(), 100), 500, inodes);  // disk is exactly 20%
}
TEST(inode_fires_when_gap_reaches_minimum) {        // gaps 20, 25
    expectLines(irows({dt(1), dt(2)}, {40, 45}), I25, {line(dt(2), "4", H, IMSG)});
}
TEST(inode_quiet_when_gap_just_below_minimum) {     // gap 24
    expectLines(irows({dt(1), dt(2)}, {40, 44}), I25, {});
}
TEST(inode_no_repeat_while_diverged_then_rearms) {  // gaps 20,25,30,10,40
    expectLines(irows(days(1, 5), {40, 45, 50, 30, 60}), I25,
                {line(dt(2), "4", H, IMSG), line(dt(5), "4", H, IMSG)});
}
TEST(inode_already_diverged_on_first_record_fires) { // DESIGN DECISION, see README
    expectLines(irows({dt(1), dt(2)}, {80, 81}), I25, {line(dt(1), "4", H, IMSG)});
}

// =================== Output order, many rules, many hosts ===================
TEST(order_numeric_ids_sort_as_numbers) {           // "2" before "10"
    expectLines(rows(H, {dt(1)}, {900}), rules({util("10", H, 80), util("2", H, 85)}),
                {line(dt(1), "2", H, MSG85), line(dt(1), "10", H, "utilization_pct >= 80%")});
}
TEST(order_text_ids_do_not_crash) {
    expectLines(rows(H, {dt(1)}, {900}), rules({util("B2", H, 80), util("A1", H, 85)}),
                {line(dt(1), "A1", H, MSG85), line(dt(1), "B2", H, "utilization_pct >= 80%")});
}
TEST(order_mixed_ids_numbers_first_then_text) {
    Result r = run(csvText(rows(H, {dt(1)}, {900})),
                   rules({util("A1", H, 83), util("1a", H, 82), util("10", H, 81), util("2", H, 80)}));
    vector<string> ids;
    for (auto& l : r.lines) {
        size_t a = l.find('\t'), b = l.find('\t', a + 1);
        ids.push_back(l.substr(a + 1, b - a - 1));
    }
    if (ids != vector<string>{"2", "10", "1a", "A1"}) fail("got order " + show(ids));
}
TEST(order_by_date_before_rule_id) {                // rule 2 fires day 1, rule 1 fires day 3
    expectLines(rows(H, days(1, 3), {100, 100, 150}),
                rules({growth("1", H, 40, 1), util("2", H, 10, 3)}),
                {line(dt(1), "2", H, "utilization_pct >= 10%"),
                 line(dt(3), "1", H, "daily_growth_gb >= 40GB (1d)")});
}
TEST(hosts_are_judged_separately) {                 // other host at 99% must not trigger db rule
    expectLines(join(rows("db", {dt(1)}, {500}), rows("other", {dt(1)}, {990})),
                rules({util("1", "db", 85)}), {});
}
TEST(rule_for_host_with_no_data_is_quiet) {
    expectLines(rows(H, {dt(1)}, {990}), rules({util("1", "ghost", 85)}), {});
}
TEST(unknown_rule_type_is_ignored) {
    expectLines(rows(H, {dt(1)}, {990}), rules({"{\"id\":\"9\",\"host\":\"h\",\"type\":\"bogus\"}"}), {});
}
TEST(integration_all_four_rules_two_hosts) {
    // db-prod-01 (1000 GB): rule 1 fires day 3 (86.5%); rule 3 fires day 5:
    //   (875-740)/4 = 33.75 GB/day, 125 GB left = 3.7 days <= 5
    // app-node-02 (500 GB): rule 4 fires day 3 (inode 90 - disk 64 = 26);
    //   rule 2 fires day 5 (+45 GB on days 4 and 5)
    auto db = rows("db-prod-01", days(1, 7), {740, 790, 865, 870, 875, 880, 885}, 1000);
    auto app = rows("app-node-02", days(1, 7), {310, 315, 320, 365, 410, 412, 415}, 500,
                    {78.5, 85, 90, 90, 90, 90, 90});
    expectLines(join(db, app),
                rules({util("1", "db-prod-01", 85), growth("2", "app-node-02", 40, 2),
                       tofull("3", "db-prod-01", 4, 5), inodeRule("4", "app-node-02", 25)}),
                {line(dt(3), "1", "db-prod-01", "utilization_pct >= 85%"),
                 line(dt(3), "4", "app-node-02", "inode_divergence >= 25%"),
                 line(dt(5), "2", "app-node-02", "daily_growth_gb >= 40GB (2d)"),
                 line(dt(5), "3", "db-prod-01", "days_to_full <= 5d (4d)")});
}

// =================== Input handling: CSV ===================
TEST(csv_windows_line_endings_and_blank_lines) {
    expectLines(csvText(rows(H, {dt(1)}, {860}), "\r\n") + "\r\n\r\n", U85,
                {line(dt(1), "1", H, MSG85)});
}
TEST(csv_trailing_spaces_and_no_final_newline) {
    expectLines("date,host,used_gb,total_gb,inode_pct \n2026-09-01,h,860,1000,1.0 ", U85,
                {line(dt(1), "1", H, MSG85)});
}
TEST(csv_file_missing) {
    Result r = runArgs("no_such.csv no_such.json");
    if (r.code != 1 || r.lines.empty() || r.lines[0].find("Cannot open CSV file") == string::npos)
        fail("got " + show(r.lines));
}
TEST(rules_file_missing) {
    { ofstream f(TMP / "in.csv"); f << csvText(rows(H, {dt(1)}, {1})); }
    Result r = runArgs("\"" + (TMP / "in.csv").string() + "\" \"" + (TMP / "nope.json").string() + "\"");
    if (r.code != 1 || r.lines.empty() || r.lines[0].find("Cannot open JSON file") == string::npos)
        fail("got " + show(r.lines));
}
TEST(csv_empty_file) { expectError(string(""), U85, "CSV file is empty"); }
TEST(csv_header_only) { expectError(HEADER, U85, "no data records"); }
TEST(csv_row_with_missing_column) {
    expectError(HEADER + "2026-09-01,h,860,1000\n", U85, "Invalid CSV row at line 2");
}
TEST(csv_non_numeric_value) {
    expectError(HEADER + "2026-09-01,h,abc,1000,1\n", U85, "Invalid number at CSV line 2");
}
TEST(csv_number_with_trailing_junk) {
    expectError(HEADER + "2026-09-01,h,86x,1000,1\n", U85, "Invalid number at CSV line 2");
}
TEST(csv_zero_total_capacity) {
    expectError(HEADER + "2026-09-01,h,10,0,1\n", U85, "Invalid values at CSV line 2");
}
TEST(csv_negative_used_space) {
    expectError(HEADER + "2026-09-01,h,-5,1000,1\n", U85, "Invalid values at CSV line 2");
}
TEST(csv_inode_percent_above_100) {
    expectError(HEADER + "2026-09-01,h,10,1000,101\n", U85, "Invalid values at CSV line 2");
}
TEST(csv_wrong_date_shape) {
    expectError(HEADER + "2026/09/01,h,10,1000,1\n", U85, "Invalid date at CSV line 2");
}
TEST(csv_missing_host) {
    expectError(HEADER + "2026-09-01,,10,1000,1\n", U85, "Host is missing at CSV line 2");
}
TEST(csv_error_reports_the_right_line_number) {
    expectError(HEADER + "2026-09-01,h,10,1000,1\n2026-09-02,h,x,1000,1\n", U85, "line 3");
}

// =================== Input handling: JSON and arguments ===================
const vector<Row> ONE = rows(H, {dt(1)}, {1});

TEST(json_not_valid) { expectError(ONE, "[{oops", "Invalid JSON file"); }
TEST(json_not_an_array) { expectError(ONE, "{\"id\": \"1\"}", "must be a JSON array"); }
TEST(json_empty_array) { expectError(ONE, "[]", "No rules found"); }
TEST(rule_missing_a_field) {                        // no hysteresis_pct
    expectError(ONE, rules({"{\"id\":\"1\",\"host\":\"h\",\"type\":\"utilization_pct\",\"threshold_pct\":85}"}),
                "Missing or invalid rule value");
}
TEST(rule_with_text_where_number_expected) {
    expectError(ONE, rules({"{\"id\":\"1\",\"host\":\"h\",\"type\":\"utilization_pct\","
                            "\"threshold_pct\":\"high\",\"hysteresis_pct\":3}"}),
                "Missing or invalid rule value");
}
TEST(rule_with_impossible_values) {
    expectError(ONE, rules({util("1", H, 85, -1)}), "Invalid utilization rule");
    expectError(ONE, rules({growth("2", H, 40, 0)}), "Invalid daily growth rule");
    expectError(ONE, rules({tofull("3", H, 0, 5)}), "Invalid days to full rule");
    expectError(ONE, rules({inodeRule("4", H, -5)}), "Invalid inode divergence rule");
}
TEST(wrong_number_of_arguments_prints_usage) {
    Result r = runArgs("");
    if (r.code != 1 || r.lines.empty() || r.lines[0].find("Usage") == string::npos)
        fail("got " + show(r.lines));
}

// ---------------- main ----------------
int main(int argc, char* argv[]) {
#ifdef _WIN32
    EXE = argc > 1 ? argv[1] : "monitor.exe";
#else
    EXE = argc > 1 ? argv[1] : "./monitor";
#endif
    if (!fs::exists(EXE) && !fs::exists(EXE + ".exe")) {
        cout << "Cannot find " << EXE << ". Build it first:\n"
             << "  g++ -std=c++17 main.cpp csv_reader.cpp json_reader.cpp alert.cpp -o monitor\n";
        return 2;
    }
    TMP = fs::temp_directory_path() / "disk_monitor_tests";
    fs::create_directories(TMP);

    int passed = 0, failed = 0;
    for (auto& [name, fn] : TESTS) {
        try {
            fn();
            passed++;
            cout << "PASS  " << name << "\n";
        } catch (const exception& e) {
            failed++;
            cout << "FAIL  " << name << "\n      " << e.what() << "\n";
        }
    }
    cout << "\n" << passed << " passed, " << failed << " failed, "
         << TESTS.size() << " total\n";
    fs::remove_all(TMP);
    return failed ? 1 : 0;
}
