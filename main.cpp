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

vector<ServerData> readCSV(string filename);
json readJSON(string filename);

void checkUtilization(vector<ServerData> records, json rules);
void checkDailyGrowth(vector<ServerData> records, json rules);
void checkDaysToFull(vector<ServerData> records, json rules);
void checkInodeDivergence(vector<ServerData> records, json rules);
void displayAlerts();

int main(int argc, char* argv[]) {
    try {
        if (argc != 3) {
            cout << "Usage: monitor.exe disk_usage.csv rules.json\n";
            return 1;
        }

        vector<ServerData> records = readCSV(argv[1]);
        json rules = readJSON(argv[2]);

        sort(records.begin(), records.end(),
            [](const ServerData& a, const ServerData& b) {
                if (a.host != b.host) return a.host < b.host;
                return a.date < b.date;
            });

        checkUtilization(records, rules);
        checkDailyGrowth(records, rules);
        checkDaysToFull(records, rules);
        checkInodeDivergence(records, rules);
        displayAlerts();
    }
    catch (const exception& e) {
        cout << "Error: " << e.what() << endl;
        return 1;
    }
    return 0;
}
