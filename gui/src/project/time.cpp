#include "project/documents.h"
#include <algorithm>
#include <limits>
#include <toml++/toml.hpp>
namespace rustaaja {
namespace {
const QString statsPath = ".rustaaja-gui/stats.toml";
}
ProjectTime::ProjectTime(const ProjectFiles &f, std::function<qint64()> clock)
    : files(f), now(std::move(clock)) {
    timer.start();
    if (!now)
        now = [this] { return timer.elapsed(); };
    start = now();
    disk = files.read(statsPath, 65536);
    if (disk.missing)
        return;
    if (!disk.error.isEmpty()) {
        problem = disk.error;
        return;
    }
    problem = "Invalid project statistics file. Repair stats.toml and reopen the project.";
    if (!disk.bytes.isValidUtf8())
        return;
    try {
        auto table = toml::parse(disk.bytes.toStdString());
        if ((table.size() != 2 && table.size() != 5) || !table["version"].is_integer() ||
            table["version"].value_or(0) != 1 || !table["total_open_ms"].is_integer())
            return;
        auto value = table["total_open_ms"].as_integer()->get();
        if (value < 0)
            return;
        if (table.size() == 5) {
            auto date = table["word_date"].as_string();
            auto net = table["net_words"].as_integer();
            auto approximate = table["approximate"].as_boolean();
            if (!date || !net || !approximate)
                return;
            auto day = QDate::fromString(QString::fromStdString(date->get()), Qt::ISODate);
            if (!day.isValid() || net->get() < std::numeric_limits<int>::min() ||
                net->get() > std::numeric_limits<int>::max())
                return;
            savedWords = {day, net->get(), approximate->get()};
        }
        base = value;
        problem.clear();
    } catch (const toml::parse_error &) {
    }
}
qint64 ProjectTime::total() const {
    auto delta = std::max<qint64>(0, now() - start);
    return base + std::min(delta, std::numeric_limits<qint64>::max() - base);
}
QString ProjectTime::checkpoint(DailyWords words) {
    if (!problem.isEmpty())
        return problem;
    auto error = files.ensureStatsDirectory();
    if (!error.isEmpty())
        return error;
    auto tick = now();
    if (tick < start || tick - start > std::numeric_limits<qint64>::max() - base)
        return "Project time is out of range.";
    auto value = base + (tick - start);
    QByteArray data = "version = 1\ntotal_open_ms = " + QByteArray::number(value) + "\n";
    if (words.date.isValid()) {
        data += "word_date = \"" + words.date.toString(Qt::ISODate).toUtf8() + "\"\n";
        data += "net_words = " + QByteArray::number(words.net) + "\n";
        data += words.approximate ? "approximate = true\n" : "approximate = false\n";
    }
    error = files.write(statsPath, data, disk);
    if (error.isEmpty()) {
        savedWords = words;
        base = value;
        start = tick;
    }
    return error;
}
} // namespace rustaaja
