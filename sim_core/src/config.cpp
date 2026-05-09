#include "sim_core/config.hpp"

#include <fstream>
#include <stdexcept>

namespace sim {

bool Config::load(const std::string& filepath) {
    std::ifstream f(filepath);
    if (!f.is_open()) {
        return false;
    }

    std::string line;
    while (std::getline(f, line)) {
        const std::string trimmed = trim(line);
        if (trimmed.empty())                          continue;
        if (trimmed[0] == '#' || trimmed[0] == ';')   continue;

        const auto eq = trimmed.find('=');
        if (eq == std::string::npos) continue;

        const std::string key = trim(trimmed.substr(0, eq));
        const std::string val = trim(trimmed.substr(eq + 1));
        if (key.empty()) continue;

        data_[key] = val;
    }
    return true;
}

bool Config::has(const std::string& key) const {
    return data_.find(key) != data_.end();
}

std::string Config::getString(const std::string& key, const std::string& default_val) const {
    const auto it = data_.find(key);
    return it != data_.end() ? it->second : default_val;
}

double Config::getDouble(const std::string& key, double default_val) const {
    const auto it = data_.find(key);
    if (it == data_.end()) return default_val;
    try {
        return std::stod(it->second);
    } catch (const std::exception&) {
        return default_val;
    }
}

int Config::getInt(const std::string& key, int default_val) const {
    const auto it = data_.find(key);
    if (it == data_.end()) return default_val;
    try {
        return std::stoi(it->second);
    } catch (const std::exception&) {
        return default_val;
    }
}

std::string Config::trim(const std::string& s) {
    const auto start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    const auto end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

} // namespace sim