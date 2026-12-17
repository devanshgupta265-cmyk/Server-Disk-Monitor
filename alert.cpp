#include <bits/stdc++.h>
#include "json.hpp"
using namespace std;
using json = nlohmann::json;

struct ServerData {
    string date;
    string host;
    double used_gb;
    double total_gb;
    double inode_pct;
};

struct Alert {
    string date, id, host, message;
};

vector<Alert> alerts;

// Tiny tolerance so values that are mathematically equal (for example
// exactly 85%) are not missed because of floating-point rounding.
const double EPS = 1e-9;
bool atLeast(double a, double b) { return a >= b - EPS; }
bool atMost(double a, double b)  { return a <= b + EPS; }
bool below(double a, double b)   { return a < b - EPS; }
bool above(double a, double b)   { return a > b + EPS; }

// Disk usage in percent. Multiply first, then divide: 29 * 100 / 100 is
// exactly 29, but 29 / 100 * 100 gives 28.999999999999996.
double diskPercent(const ServerData& r) {
    return r.used_gb * 100.0 / r.total_gb;
}

int dateNumber(string date) {
    int year, month, day;
    if (sscanf(date.c_str(), "%d-%d-%d", &year, &month, &day) != 3)
        throw runtime_error("Invalid date: " + date);

    tm t = {};
    t.tm_year = year - 1900;
    t.tm_mon = month - 1;
    t.tm_mday = day;
    time_t result = mktime(&t);
    return static_cast<int>(result / 86400);
}

vector<ServerData> getHostRecords(
    vector<ServerData> records, string host) {
    vector<ServerData> result;
    for (auto r : records)
        if (r.host == host) result.push_back(r);

    sort(result.begin(), result.end(),
        [](const ServerData& a, const ServerData& b) {
            return a.date < b.date;
        });
    return result;
}

double getNumber(json rule, string key) {
    if (!rule.contains(key) || !rule[key].is_number())
        throw runtime_error("Missing or invalid rule value: " + key);

    double value = rule[key].get<double>();
    if (!isfinite(value))
        throw runtime_error("Invalid rule value: " + key);
    return value;
}

string getText(json rule, string key) {
    if (!rule.contains(key) || !rule[key].is_string())
        throw runtime_error("Missing or invalid rule value: " + key);

    string value = rule[key].get<string>();
    if (value.empty())
        throw runtime_error("Empty rule value: " + key);
    return value;
}

void addAlert(string date, string id, string host, string message) {
    alerts.push_back({date, id, host, message});
}

void checkUtilization(vector<ServerData> records, json rules) {
    for (auto rule : rules) {
        if (getText(rule, "type") != "utilization_pct") continue;

        string id = getText(rule, "id");
        string host = getText(rule, "host");
        double threshold = getNumber(rule, "threshold_pct");
        double hysteresis = getNumber(rule, "hysteresis_pct");

        if (threshold < 0 || threshold > 100 ||
            hysteresis < 0 || hysteresis > 100)
            throw runtime_error("Invalid utilization rule");

        bool active = false;
        vector<ServerData> data = getHostRecords(records, host);

        for (auto r : data) {
            double usage = diskPercent(r);

            if (atLeast(usage, threshold) && !active) {
                addAlert(r.date, id, host,
                    "utilization_pct >= " +
                    to_string((int)threshold) + "%");
                active = true;
            }
            if (below(usage, threshold - hysteresis))
                active = false;
        }
    }
}

void checkDailyGrowth(vector<ServerData> records, json rules) {
    for (auto rule : rules) {
        if (getText(rule, "type") != "daily_growth_gb") continue;

        string id = getText(rule, "id");
        string host = getText(rule, "host");
        double minimum = getNumber(rule, "min_delta_gb");
        int streakDays = (int)getNumber(rule, "streak_days");

        if (minimum < 0 || streakDays < 1)
            throw runtime_error("Invalid daily growth rule");

        vector<ServerData> data = getHostRecords(records, host);
        int streak = 0;

        for (int i = 1; i < (int)data.size(); i++) {
            int gap = dateNumber(data[i].date) -
                      dateNumber(data[i - 1].date);
            double growth = data[i].used_gb - data[i - 1].used_gb;

            if (gap == 1 && atLeast(growth, minimum)) {
                streak++;
                if (streak == streakDays) {
                    addAlert(data[i].date, id, host,
                        "daily_growth_gb >= " +
                        to_string((int)minimum) + "GB (" +
                        to_string(streakDays) + "d)");
                }
            } else {
                streak = 0;
            }
        }
    }
}

void checkDaysToFull(vector<ServerData> records, json rules) {
    for (auto rule : rules) {
        if (getText(rule, "type") != "days_to_full") continue;

        string id = getText(rule, "id");
        string host = getText(rule, "host");
        int lookback = (int)getNumber(rule, "lookback_days");
        double maximum = getNumber(rule, "max_days_left");

        if (lookback < 1 || maximum < 0)
            throw runtime_error("Invalid days to full rule");

        vector<ServerData> data = getHostRecords(records, host);
        bool active = false;

        for (int i = lookback; i < (int)data.size(); i++) {
            double growth = data[i].used_gb -
                            data[i - lookback].used_gb;
            int days = dateNumber(data[i].date) -
                       dateNumber(data[i - lookback].date);

            if (days <= 0) continue;

            double averageGrowth = growth / days;
            if (averageGrowth <= 0) {
                active = false;
                continue;
            }

            double remaining = data[i].total_gb - data[i].used_gb;
            double daysLeft = remaining / averageGrowth;

            if (atMost(daysLeft, maximum) && !active) {
                addAlert(data[i].date, id, host,
                    "days_to_full <= " +
                    to_string((int)maximum) + "d (" +
                    to_string(lookback) + "d)");
                active = true;
            }
            if (above(daysLeft, maximum)) active = false;
        }
    }
}

void checkInodeDivergence(vector<ServerData> records, json rules) {
    for (auto rule : rules) {
        if (getText(rule, "type") != "inode_divergence") continue;

        string id = getText(rule, "id");
        string host = getText(rule, "host");
        double minimumGap = getNumber(rule, "min_gap_pct");

        if (minimumGap < 0)
            throw runtime_error("Invalid inode divergence rule");

        vector<ServerData> data = getHostRecords(records, host);
        bool active = false;

        for (auto r : data) {
            double diskUsage = diskPercent(r);
            double gap = r.inode_pct - diskUsage;

            if (atLeast(gap, minimumGap) && !active) {
                addAlert(r.date, id, host,
                    "inode_divergence >= " +
                    to_string((int)minimumGap) + "%");
                active = true;
            }
            if (below(gap, minimumGap)) active = false;
        }
    }
}

// Rule ids are strings. Numeric ids ("2", "10") sort as numbers, so 2 comes
// before 10. Any other id ("A1") sorts as text and comes after the numeric
// ones. This is a consistent order and never throws, unlike stoi("A1").
bool isNumber(const string& s) {
    return !s.empty() &&
           all_of(s.begin(), s.end(),
                  [](unsigned char c) { return isdigit(c); });
}

bool idLess(const string& a, const string& b) {
    bool aNum = isNumber(a), bNum = isNumber(b);
    if (aNum != bNum) return aNum;          // numbers first
    if (!aNum) return a < b;                // both text
    // Both numbers: drop leading zeros, shorter number is smaller,
    // same length compares digit by digit (avoids overflow on long ids).
    string x = a.substr(min(a.find_first_not_of('0'), a.size() - 1));
    string y = b.substr(min(b.find_first_not_of('0'), b.size() - 1));
    if (x.size() != y.size()) return x.size() < y.size();
    return x < y;
}

void displayAlerts() {
    sort(alerts.begin(), alerts.end(),
        [](const Alert& a, const Alert& b) {
            if (a.date != b.date) return a.date < b.date;
            if (a.id != b.id) return idLess(a.id, b.id);
            if (a.host != b.host) return a.host < b.host;
            return a.message < b.message;
        });

    for (auto a : alerts) {
        cout << a.date << "\t" << a.id << "\t"
             << a.host << "\t" << a.message << endl;
    }
}
