#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <future>
#include <iostream>
#include <iterator>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "LogStats.hpp"
#include "ThreadPool.hpp"

int RECORDS = 500000;  
constexpr std::size_t BATCH = 5000;
const char* const FILE_NAME = "server_logs.txt";

void generateLogs() {
    std::ofstream out(FILE_NAME);
    if (!out) throw std::runtime_error("Не вдалося створити файл логів");
    const std::vector<std::string> ips = {
        "192.168.1.14", "192.168.1.99", "10.0.0.85", "10.0.0.103", "172.16.4.12",
        "185.23.14.9", "91.204.12.3", "45.67.89.11", "77.88.55.60", "203.0.113.7"};
    const std::vector<std::string> methods = {"GET", "POST", "PUT", "DELETE"};
    const std::vector<std::string> urls = {
        "/api/v1/products", "/api/v1/login", "/api/v1/orders", "/api/v1/cart",
        "/api/v1/search?q=laptop", "/api/v1/profile", "/api/v1/payments",
        "/api/v1/recommendations"};
    const int codes[] = {200, 200, 200, 201, 401, 404, 500, 502, 503, 200, 200};
    std::mt19937 rng(42);  
    for (int i = 0; i < RECORDS; ++i) {
        const int sec = i / 100;
        char ts[32];
        std::snprintf(ts, sizeof ts, "2026-11-19T%02d:%02d:%02d",
                      10 + sec / 3600, sec / 60 % 60, sec % 60);
        out << ips[rng() % ips.size()] << " [" << ts << "] \""
            << methods[rng() % methods.size()] << ' ' << urls[rng() % urls.size()]
            << " HTTP/1.1\" " << codes[rng() % std::size(codes)] << ' '
            << 10 + rng() % 491 << "ms\n";
    }
}

std::ifstream openLogs() {
    std::ifstream in(FILE_NAME);
    if (!in) throw std::runtime_error("Не вдалося відкрити файл логів");
    return in;
}

LogStats runSingle() {
    auto in = openLogs();
    LogStats s;
    std::string line;
    while (std::getline(in, line)) processLine(line, s);
    return s;
}

LogStats runParallel(unsigned threads) {
    auto in = openLogs();
    ThreadPool pool(threads);
    std::vector<std::future<LogStats>> futures;
    std::vector<std::string> batch;
    std::string line;

    auto send = [&] {
        futures.push_back(pool.submit(mapBatch, std::move(batch)));
        batch.clear();
    };
    while (std::getline(in, line)) {
        batch.push_back(std::move(line));
        if (batch.size() == BATCH) send();
    }
    if (!batch.empty()) send();

    LogStats result;
    for (auto& f : futures) result.merge(f.get());
    return result;
}

template <typename F>
std::pair<LogStats, double> measure(F f) {
    const auto start = std::chrono::steady_clock::now();
    LogStats s = f();
    const std::chrono::duration<double, std::milli> ms =
        std::chrono::steady_clock::now() - start;
    return {std::move(s), ms.count()};
}

int main(int argc, char** argv) {
    try {
        if (argc > 1) RECORDS = std::stoi(argv[1]);
        if (RECORDS <= 0) throw std::invalid_argument("кількість записів має бути додатною");
        std::cout << "Генерація " << RECORDS << " записів логів..." << std::endl;
        generateLogs();

        std::cout << "Запуск однопотокового аналізу (Baseline)..." << std::endl;
        const auto [base, t1] = measure(runSingle);

        struct Row { unsigned threads; double ms; bool same; };
        std::vector<Row> rows{{1, t1, true}};
        for (unsigned n : {2u, 4u, 12u}) {
            std::cout << "Запуск MapReduce на " << n << " потоках..." << std::endl;
            const auto [stats, ms] = measure([n] { return runParallel(n); });
            rows.push_back({n, ms, stats == base});
        }

        std::vector<std::pair<std::string, std::uint64_t>> top(base.ips.begin(), base.ips.end());
        std::sort(top.begin(), top.end(), [](const auto& a, const auto& b) {
            return a.second != b.second ? a.second > b.second : a.first < b.first;
        });

        std::printf("\n=== Зведена аналітика серверних логів ===\n");
        std::printf("Усього оброблено запитів: %llu\n", (unsigned long long)base.total);
        std::printf("Помилки сервера (5xx):    %llu (%.2f%%)\n",
                    (unsigned long long)base.errors5xx, 100.0 * base.errors5xx / base.total);
        std::printf("Середній час відповіді:   %.2f мс\n", (double)base.totalTimeMs / base.total);
        std::printf("Контрольна сума безпеки:  %llu\n", (unsigned long long)base.checksum);
        std::printf("Топ-3 найактивніші IP-адреси:\n");
        for (std::size_t i = 0; i < 3 && i < top.size(); ++i)
            std::printf("  %zu. %-15s - %llu запитів\n", i + 1, top[i].first.c_str(),
                        (unsigned long long)top[i].second);

        std::printf("\n=== Порівняння продуктивності ===\n");
        std::printf("Threads |  Time, ms | Speedup | Check\n");
        std::printf("--------+-----------+---------+------\n");
        for (const auto& r : rows)
            std::printf("%7u | %9.1f | %6.2fx | %s\n", r.threads, r.ms, t1 / r.ms,
                        r.same ? "OK" : "FAIL");
    } catch (const std::exception& e) {
        std::cerr << "Помилка: " << e.what() << '\n';
        return 1;
    }
}
