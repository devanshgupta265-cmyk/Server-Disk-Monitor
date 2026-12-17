#include <bits/stdc++.h>
using namespace std;

struct ServerData
{
    string date;
    string host;
    double used_gb;
    double total_gb;
    double inode_pct;
};

vector<ServerData> readCSV(string filename)
{
    ifstream file(filename);
    if (!file.is_open())
        throw runtime_error("Cannot open CSV file: " + filename);

    vector<ServerData> records;
    string line;

    if (!getline(file, line))
        throw runtime_error("CSV file is empty");

    int lineNumber = 1;

    while (getline(file, line))
    {
        lineNumber++;
        // Skip blank lines, including ones that only hold "\r" (Windows files)
        if (line.find_first_not_of(" \t\r") == string::npos)
            continue;

        stringstream ss(line);
        ServerData data;
        string used, total, inode;

        if (!getline(ss, data.date, ',') ||
            !getline(ss, data.host, ',') ||
            !getline(ss, used, ',') ||
            !getline(ss, total, ',') ||
            !getline(ss, inode))
        {
            throw runtime_error("Invalid CSV row at line " +
                                to_string(lineNumber));
        }

        auto trim = [](string &s)
        {
            size_t start = s.find_first_not_of(" \t\r");
            size_t end = s.find_last_not_of(" \t\r");
            if (start == string::npos)
                s = "";
            else
                s = s.substr(start, end - start + 1);
        };

        trim(data.date);
        trim(data.host);
        trim(used);
        trim(total);
        trim(inode);

        if (data.date.size() != 10 ||
            data.date[4] != '-' || data.date[7] != '-')
            throw runtime_error("Invalid date at CSV line " +
                                to_string(lineNumber));

        if (data.host.empty())
            throw runtime_error("Host is missing at CSV line " +
                                to_string(lineNumber));

        try
        {
            size_t a, b, c;
            data.used_gb = stod(used, &a);
            data.total_gb = stod(total, &b);
            data.inode_pct = stod(inode, &c);

            if (a != used.size() || b != total.size() ||
                c != inode.size())
                throw runtime_error("Invalid number");
        }
        catch (...)
        {
            throw runtime_error("Invalid number at CSV line " +
                                to_string(lineNumber));
        }

        if (!isfinite(data.used_gb) || !isfinite(data.total_gb) ||
            !isfinite(data.inode_pct) || data.used_gb < 0 ||
            data.total_gb <= 0 || data.inode_pct < 0 ||
            data.inode_pct > 100)
            throw runtime_error("Invalid values at CSV line " +
                                to_string(lineNumber));

        records.push_back(data);
    }

    if (records.empty())
        throw runtime_error("CSV contains no data records");

    return records;
}
