#include <bits/stdc++.h>
#include "json.hpp"
using namespace std;
using json = nlohmann::json;

json readJSON(string filename) {
    ifstream file(filename);
    if (!file.is_open())
        throw runtime_error("Cannot open JSON file: " + filename);

    json rules;
    try {
        file >> rules;
    }
    catch (...) {
        throw runtime_error("Invalid JSON file");
    }

    if (!rules.is_array())
        throw runtime_error("Rules must be a JSON array");

    if (rules.empty())
        throw runtime_error("No rules found in JSON file");

    return rules;
}
