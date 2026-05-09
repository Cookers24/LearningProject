#pragma once

#include <string>
#include <unordered_map>

namespace sim {

class Config {
public:
    bool load(const std::string& filepath);

    bool has(const std::string& key) const;

    std::string getString(const std::string& key, const std::string& default_val = "") const;
    double      getDouble(const std::string& key, double default_val = 0.0) const;
    int         getInt   (const std::string& key, int    default_val = 0)   const;

    std::size_t size() const { return data_.size(); }

private:
    std::unordered_map<std::string, std::string> data_;

    static std::string trim(const std::string& s);
};

} // namespace sim