#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

struct LogStats {
    std::uint64_t total = 0, errors5xx = 0, totalTimeMs = 0, checksum = 0, badLines = 0;
    std::unordered_map<std::string, std::uint64_t> ips, urls;

    void merge(const LogStats& o) {
        total += o.total;
        errors5xx += o.errors5xx;
        totalTimeMs += o.totalTimeMs;
        checksum += o.checksum;
        badLines += o.badLines;
        for (const auto& [k, v] : o.ips) ips[k] += v;
        for (const auto& [k, v] : o.urls) urls[k] += v;
    }

    bool operator==(const LogStats& o) const {
        return total == o.total && errors5xx == o.errors5xx &&
               totalTimeMs == o.totalTimeMs && checksum == o.checksum &&
               badLines == o.badLines && ips == o.ips && urls == o.urls;
    }
};

inline std::uint64_t heavyHash(const std::string& line) {
    std::uint64_t h = 1469598103934665603ULL;
    for (int i = 0; i < 300; ++i)
        for (unsigned char c : line) {
            h ^= c;
            h *= 1099511628211ULL;
        }
    return h;
}

inline void processLine(const std::string& line, LogStats& s) {
    const auto ipEnd = line.find(' ');
    const auto q1 = line.find('"');
    const auto q2 = line.rfind('"');
    if (ipEnd == std::string::npos || q1 == std::string::npos || q2 <= q1) {
        ++s.badLines;
        return;
    }
    const auto urlStart = line.find(' ', q1 + 1) + 1;
    const auto urlEnd = line.find(' ', urlStart);
    const int code = std::stoi(line.substr(q2 + 2, 3));
    const int timeMs = std::stoi(line.substr(q2 + 6));

    ++s.total;
    if (code >= 500 && code < 600) ++s.errors5xx;
    s.totalTimeMs += timeMs;
    ++s.ips[line.substr(0, ipEnd)];
    ++s.urls[line.substr(urlStart, urlEnd - urlStart)];
    s.checksum += heavyHash(line);
}

inline LogStats mapBatch(const std::vector<std::string>& lines) {
    LogStats s;
    for (const auto& l : lines) processLine(l, s);
    return s;
}
