#include <atomic>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include "ThreadPool.hpp"

void testExceptions() {
    std::cout << "=== Тест 1: Перевірка винятків та std::future ===\n";
    ThreadPool pool;
    auto f1 = pool.submit([](int a, int b) { return a * b; }, 6, 7);
    auto f2 = pool.submit([] { return std::string("Успішне обчислення"); });
    auto bad = pool.submit([]() -> int {
        throw std::logic_error("Помилка обчислення всередині робочого потоку!");
    });

    std::cout << "Результат f1: " << f1.get() << '\n';
    std::cout << "Результат f2: " << f2.get() << '\n';
    std::cout << "Очікуємо результат аварійної задачі...\n";
    try {
        bad.get();
        std::cout << "[FAIL] Виняток не отримано\n";
    } catch (const std::exception& e) {
        std::cout << "[OK] Виняток успішно перехоплено у main: " << e.what() << '\n';
    }

    pool.shutdown();
    try {
        pool.submit([] {});
        std::cout << "[FAIL] Задачу прийнято після зупинки\n";
    } catch (const std::runtime_error& e) {
        std::cout << "[OK] Заблоковано submit після зупинки: " << e.what() << '\n';
    }
}

void testStress() {
    std::cout << "\n=== Тест 2: Багатопотоковий стрес-тест (10 000 задач) ===\n";
    constexpr int producersCount = 4, tasksPerProducer = 2500;
    std::atomic<int> counter{0};
    ThreadPool pool;

    std::vector<std::thread> producers;
    for (int p = 0; p < producersCount; ++p)
        producers.emplace_back([&pool, &counter] {
            for (int i = 0; i < tasksPerProducer; ++i)
                pool.submit([&counter] { counter.fetch_add(1); });
        });
    for (auto& t : producers) t.join();
    pool.shutdown();

    const int expected = producersCount * tasksPerProducer;
    std::cout << "Очікувано виконаних задач: " << expected << '\n';
    std::cout << "Фактично виконано задач:   " << counter.load() << '\n';
    if (counter.load() == expected)
        std::cout << "[OK] Стрес-тест пройдено без втрат і взаємних блокувань!\n";
    else
        std::cout << "[FAIL] Частину задач втрачено\n";
}

int main() {
    testExceptions();
    testStress();
}
