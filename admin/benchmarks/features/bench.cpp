// SPDX-License-Identifier: LGPL-2.1-or-later
// Standalone benchmark of the production Features implementation.
#include "xmpp_features.h"
#include <QCoreApplication>
#include <QFile>
#include <QXmlStreamReader>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <malloc.h>
#include <thread>
#include <unistd.h>
#include <vector>

using XMPP::Features;
using Clock = std::chrono::steady_clock;
using Ns = std::chrono::nanoseconds;

static void check(bool ok, const char *message)
{
    if (!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}
static long long rss()
{
    FILE *f = std::fopen("/proc/self/statm", "r");
    unsigned long total = 0, resident = 0;
    check(f && std::fscanf(f, "%lu %lu", &total, &resident) == 2, "Cannot read RSS");
    std::fclose(f);
    return static_cast<long long>(resident) * sysconf(_SC_PAGESIZE);
}
static long long heap()
{
    const auto m = mallinfo2();
    return static_cast<long long>(m.uordblks) + static_cast<long long>(m.hblkhd);
}
static long long ns(Clock::time_point from)
{
    return std::chrono::duration_cast<Ns>(Clock::now() - from).count();
}
struct Loaded {
    std::vector<Features> sets;
    long long buildNs = 0;
    long long count = 0;
};

static Loaded load(const QString &path)
{
    QFile file(path);
    check(file.open(QIODevice::ReadOnly), "Cannot open fixture");
    QXmlStreamReader xml(&file);
    Loaded loaded;
    QStringList names;
    bool inRecord = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement() && xml.name() == QLatin1String("info")) {
            check(!inRecord, "Nested records");
            inRecord = true;
        } else if (inRecord && xml.isStartElement() && xml.name() == QLatin1String("feature")) {
            names.append(xml.attributes().value(QStringLiteral("var")).toString());
        } else if (inRecord && xml.isEndElement() && xml.name() == QLatin1String("info")) {
            const auto start = Clock::now();
            loaded.sets.emplace_back(names);
            loaded.buildNs += ns(start);
            loaded.count += names.size();
            names.clear();
            inRecord = false;
        }
    }
    check(!xml.hasError() && !loaded.sets.empty(), "Invalid XML or empty fixture");
    return loaded;
}
struct Probe {
    QString hit, knownMiss;
    QStringList multi;
};
static QString fresh(const QString &s) { return QString(s.constData(), s.size()); }

template<typename F>
static double measure(int repeats, std::size_t count, F run, long long expectedPerPass, int threads = 1)
{
    std::array<double, 5> results {};
    for (double &result : results) {
        std::array<long long, 4> sums {};
        auto start = Clock::now();
        if (threads == 1) {
            for (int r = 0; r < repeats; ++r)
                for (std::size_t i = 0; i < count; ++i)
                    sums[0] += run(i);
        } else {
            std::vector<std::thread> workers;
            for (int t = 0; t < threads; ++t) {
                workers.emplace_back([&, t] {
                    long long local = 0;
                    for (int r = 0; r < repeats; ++r)
                        for (std::size_t i = t; i < count; i += threads)
                            local += run(i);
                    sums[t] = local;
                });
            }
            for (auto &worker : workers)
                worker.join();
        }
        result = double(ns(start)) / (double(repeats) * count);
        long long sum = 0;
        for (auto value : sums)
            sum += value;
        check(sum == expectedPerPass * repeats, "Unexpected lookup or export result");
    }
    std::sort(results.begin(), results.end());
    return results[2];
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    check(argc == 2, "Usage: feature-bench caps.xml");
    // Warm up Qt and container internals before recording the process baseline.
    {
        QXmlStreamReader xml(QStringLiteral("<x/>"));
        while (!xml.atEnd())
            xml.readNext();
        Features warm(QStringList { QStringLiteral("warmup:a"), QStringLiteral("warmup:b") });
        check(warm.test(QStringLiteral("warmup:a")), "Warmup failed");
    }
    malloc_trim(0);
    const auto heapBefore = heap();
    const auto rssBefore = rss();
    const auto start = Clock::now();
    const auto loaded = load(QString::fromLocal8Bit(argv[1]));
    const auto loadNs = ns(start);
    malloc_trim(0);
    const auto heapDelta = heap() - heapBefore;
    const auto rssDelta = rss() - rssBefore;

    // Only now materialize lookup probes; their memory is excluded above.
    QSet<QString> allSet;
    for (const auto &set : loaded.sets) {
        for (const auto &name : set.list())
            allSet.insert(name);
    }
    QStringList all(allSet.values());
    std::sort(all.begin(), all.end());
    std::vector<Probe> probes;
    std::size_t count = loaded.sets.size();
    probes.reserve(count);
    long long exportCount = 0;
    for (std::size_t i = 0; i < count; ++i) {
        auto list = loaded.sets[i].list();
        std::sort(list.begin(), list.end());
        check(!list.isEmpty() && list.size() < all.size(), "Fixture must contain nonempty proper subsets");
        exportCount += list.size();
        const QString hit = fresh(list.at(i % list.size()));
        QString miss;
        for (int j = 0; j < all.size(); ++j) {
            const auto &candidate = all.at((i + j) % all.size());
            if (!std::binary_search(list.cbegin(), list.cend(), candidate)) {
                miss = fresh(candidate);
                break;
            }
        }
        check(!miss.isEmpty(), "No known-namespace miss");
        probes.push_back({ hit, miss, QStringList { hit, fresh(list.at((i + 1) % list.size())) } });
    }
    check(exportCount == loaded.count, "Unexpected duplicate feature in the fixture");
    const QString unknown = QStringLiteral("urn:iris:benchmark:never-registered");
    check(!allSet.contains(unknown), "Unknown probe exists in fixture");
    const auto hit = [&](std::size_t i) { return loaded.sets[i].test(probes[i].hit); };
    const auto miss = [&](std::size_t i) { return loaded.sets[i].test(probes[i].knownMiss); };
    const auto absent = [&](std::size_t i) { return loaded.sets[i].test(unknown); };
    const auto multi = [&](std::size_t i) { return loaded.sets[i].test(probes[i].multi); };
    const auto exportList = [&](std::size_t i) { return loaded.sets[i].list().size(); };
    const auto hitNs = measure(500, count, hit, count);
    const auto missNs = measure(500, count, miss, 0);
    const auto unknownNs = measure(500, count, absent, 0);
    const auto multiNs = measure(500, count, multi, count);
    const auto exportNs = measure(50, count, exportList, exportCount);
    const auto parallelHitNs = measure(500, count, hit, count, 4);
    std::cout << "{\"qt\":\"" << qVersion() << "\",\"records\":" << count
              << ",\"occurrences\":" << loaded.count << ",\"unique\":" << all.size()
              << ",\"heap_bytes\":" << heapDelta << ",\"rss_bytes\":" << rssDelta
              << ",\"load_ms\":" << loadNs / 1e6 << ",\"build_ms\":" << loaded.buildNs / 1e6
              << ",\"hit_ns\":" << hitNs << ",\"miss_ns\":" << missNs
              << ",\"unknown_ns\":" << unknownNs << ",\"multi_ns\":" << multiNs
              << ",\"export_ns\":" << exportNs << ",\"parallel_hit_ns\":" << parallelHitNs << "}\n";
}
