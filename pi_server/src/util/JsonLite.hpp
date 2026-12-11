#pragma once
// ============================================================
//  JsonLite — minimal single-key JSON value extractors
//
//  Regex-based, no dependency. Shared by the core command
//  dispatcher (main.cpp, commands/) and by modules through the
//  RoverModule::jStr/jFloat/jInt/jBool wrappers.
// ============================================================
#include <string>
#include <regex>

inline std::string jsonStr(const std::string& json, const std::string& key) {
    std::regex re("\"" + key + "\"\\s*:\\s*\"([^\"]+)\"");
    std::smatch m;
    return std::regex_search(json, m, re) ? m[1].str() : "";
}
inline float jsonFloat(const std::string& json, const std::string& key) {
    std::regex re("\"" + key + "\"\\s*:\\s*([\\-0-9.]+)");
    std::smatch m;
    return std::regex_search(json, m, re) ? std::stof(m[1].str()) : 0.f;
}
inline bool jsonBool(const std::string& json, const std::string& key) {
    std::regex re("\"" + key + "\"\\s*:\\s*(true|false)");
    std::smatch m;
    if (!std::regex_search(json, m, re)) return false;
    return m[1].str() == "true";
}
inline int jsonInt(const std::string& json, const std::string& key) {
    std::regex re("\"" + key + "\"\\s*:\\s*([\\-0-9]+)");
    std::smatch m;
    return std::regex_search(json, m, re) ? std::stoi(m[1].str()) : 0;
}
