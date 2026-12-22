#include "cli/stream.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace rustaaja {
namespace {
bool path(const QJsonValue &value) {
    QString text = value.toString();
    if (text.isEmpty() || !text.isValidUtf16() || text.contains(QChar::Null) || text.contains('\\'))
        return false;
    for (const auto &part : text.split('/'))
        if (part.isEmpty() || part == "." || part == "..")
            return false;
    return true;
}
bool span(const QJsonValue &value) {
    auto o = value.toObject();
    auto begin = o["start_byte"].toInteger(-1), end = o["end_byte"].toInteger(-1);
    auto line = o["start_line"].toInteger(-1), last = o["end_line"].toInteger(-1);
    auto col = o["start_column"].toInteger(-1), finish = o["end_column"].toInteger(-1);
    return begin >= 0 && end >= begin && line > 0 && last >= line && col > 0 && finish > 0 &&
           (line != last || finish >= col);
}

bool diagnostic(const QJsonObject &o) {
    if (o["code"].toString().isEmpty() || !o["message"].isString() ||
        !(o["file"].isNull() || o["file"].isString()) || !(o["span"].isNull() || span(o["span"])))
        return false;
    if (o.contains("related") && !o["related"].isArray())
        return false;
    for (auto entry : o["related"].toArray()) {
        auto r = entry.toObject();
        if (!r["file"].isString() || !span(r["span"]) || !r["message"].isString())
            return false;
    }
    return true;
}

// The client checks the reported entry at completion. A later Save As must
// independently reopen and verify its source at copy time.
bool published(const QString &root, const QString &name) {
    int dir = ::open(QFile::encodeName(root + "/build").constData(),
                     O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC | O_RDONLY);
    if (dir < 0)
        return false;
    struct stat s {};
    bool ok = ::fstatat(dir, QFile::encodeName(name).constData(), &s, AT_SYMLINK_NOFOLLOW) == 0 &&
              S_ISREG(s.st_mode) && s.st_nlink == 1 && s.st_size > 0;
    ::close(dir);
    return ok;
}
} // namespace

Stream::Stream(Result &r) : result(r) {
    const auto &args = r.request.arguments;
    command = args.value(0);
    if (command == "build")
        target = args.value(1);
    strict = args.contains("--strict");
    for (int i = 1; i < args.size(); ++i) {
        auto flag = args[i].section('=', 0, 0);
        if (flag == "--export-profile")
            profile = args[i].contains('=') ? args[i].section('=', 1) : args.value(i + 1);
        if (flag == "--scene" || flag == "--chapter" || flag == "--part" || flag == "--chapters")
            partial = true;
    }
}

bool Stream::feed(QByteArrayView bytes) {
    if (!error.isEmpty())
        return false;
    received += bytes.size();
    if (received > 32 * 1024 * 1024) {
        error = "Compiler output exceeds the 32 MiB session limit.";
        return false;
    }
    while (!bytes.isEmpty()) {
        auto lf = bytes.indexOf('\n');
        auto n = lf < 0 ? bytes.size() : lf;
        if (pending.size() + n > maxLine) {
            error = "Compiler record exceeds the 1 MiB line limit.";
            return false;
        }
        pending.append(bytes.data(), n);
        if (lf < 0)
            break;
        bytes = bytes.sliced(n + 1);
        if (pending.endsWith('\r'))
            pending.chop(1);
        if (!pending.isValidUtf8() || pending.contains('\r') ||
            pending.startsWith("\xef\xbb\xbf")) {
            error = "Invalid UTF-8 or line ending in compiler output.";
            return false;
        }
        const auto doc = QJsonDocument::fromJson(pending);
        pending.clear();
        if (!doc.isObject() || !record(doc.object())) {
            error = QString("Invalid NDJSON v1 record %1. Check the rustaaja-cli version.")
                        .arg(sequence + 1);
            return false;
        }
        ++sequence;
    }
    return true;
}

bool Stream::record(const QJsonObject &o) {
    const auto event = o["event"].toString();
    if (terminal || sequence >= 100000 || o["v"] != 1 || o["seq"] != sequence + 1 ||
        o["command"] != command || event.isEmpty() ||
        ((sequence == 0) != (event == "operation_started")))
        return false;
    const auto name = o["phase"].toString();
    const auto kind = o["kind"].toString();
    if (event == "operation_started") {
        if (!o["project"].isString() ||
            (target.isEmpty() ? !o["target"].isNull() : o["target"] != target))
            return false;
        if (o["project"] != "." && o["project"] != result.request.root)
            return false;
    } else if (event == "phase_started") {
        if (!phase.isEmpty() || name.isEmpty())
            return false;
        phase = name;
        phases.append(name);
    } else if (event == "phase_finished") {
        if (phase.isEmpty() || name != phase || !o["success"].isBool())
            return false;
        failedPhase |= !o["success"].toBool();
        completed.insert(name);
        phase.clear();
    } else if (event == "diagnostic") {
        if (!diagnostic(o))
            return false;
        auto severity = o["severity"].toString();
        if (severity == "error")
            ++errors;
        else if (severity == "warning")
            ++warnings;
        else if (severity == "info")
            ++infos;
        else
            return false;
    } else if (event == "tree_node") {
        if (command != "tree" || !path(o["path"]) || !(o["parent"].isNull() || path(o["parent"])) ||
            !o["label"].isString() || !o["enabled"].isBool() || !o["effective_enabled"].isBool() ||
            (o["effective_enabled"].toBool() && !o["enabled"].toBool()) ||
            !(o["number"].isNull() || o["number"].toInteger() > 0) ||
            !QStringList{"part", "chapter", "scene", "backmatter"}.contains(kind))
            return false;
        part |= kind == "part";
    } else if (event == "stats_row") {
        if (command != "stats" || o["words"].toInteger(-1) < 0 ||
            !(o["path"].isNull() || path(o["path"])) ||
            !QStringList{"manuscript", "dedication", "backmatter", "total", "chapter", "scene"}
                 .contains(kind))
            return false;
        total |= kind == "total";
    } else if (event == "excluded") {
        if (!path(o["path"]) || !QStringList{"part", "chapter", "scene", "file"}.contains(kind))
            return false;
    } else if (event == "initialized") {
        if (command != "init" || initialized || o["project"] != result.request.root)
            return false;
        initialized = true;
    } else if (event == "removed") {
        if (command != "clean" || !path(o["path"]) || !o["path"].toString().startsWith("build/"))
            return false;
    } else if (event == "artifact") {
        // A later rename may fail. Keep these out of the public result until
        // the terminal event, normal process exit and filesystem checks agree.
        return artifact(o);
    } else if (event == "operation_finished") {
        if (!phase.isEmpty() || !o["success"].isBool() || o["errors"] != errors ||
            o["warnings"] != warnings || o["infos"] != infos)
            return false;
        reportedExit = o["exit_code"].toInt(-1);
        success = o["success"].toBool();
        if (reportedExit < 0 || reportedExit > 5 || success != (reportedExit == 0) ||
            (success && (failedPhase || errors || (strict && warnings))))
            return false;
        terminal = true;
    } else
        return true; // Compatible additions still consume sequence numbers.
    result.events.append(o);
    return true;
}

bool Stream::artifact(const QJsonObject &o) {
    auto format = o["target"].toString();
    const auto expected =
        profile.isEmpty() ? (format == "pdf" ? QString("paperback") : format) : profile;
    auto file = o["path"].toString();
    if (command != "build" || !completed.contains("publish") ||
        !QStringList{"epub", "odt", "pdf"}.contains(format) ||
        (target != "all" && format != target) || o["export_profile"] != expected ||
        o["partial"] != partial || !path(o["path"]) || !file.startsWith("build/") ||
        file.count('/') != 1 || !file.endsWith("." + format))
        return false;
    for (const auto &previous : std::as_const(candidates))
        if (previous["target"] == format)
            return false;
    candidates.append(o);
    return true;
}

bool Stream::completeBuild() const {
    if (candidates.size() != (target == "all" ? 3 : 1))
        return false;
    for (const auto &o : candidates) {
        if (!published(result.request.root, o["path"].toString().mid(6)))
            return false;
    }
    return true;
}

void Stream::finish(int code) {
    result.exitCode = code;
    if (error.isEmpty()) {
        if (!pending.isEmpty() || !terminal)
            error = "Incomplete compiler output.";
        else if (code != reportedExit)
            error = "Compiler exit code disagrees with its terminal event.";
        else if (success &&
                 ((command == "tree" && !part) || (command == "stats" && !total) ||
                  (command == "validate" &&
                   (!completed.contains("parse") || !completed.contains("validate"))) ||
                  (command == "init" && !initialized) || (command == "build" && !completeBuild())))
            error = "Missing result or unsafe build artifact.";
    }
    if (!error.isEmpty()) {
        result.outcome = Outcome::ProtocolError;
        result.message = error;
        result.events.clear();
    } else if (success) {
        result.outcome = Outcome::Success;
        result.artifacts = std::move(candidates);
    } else {
        result.outcome = Outcome::Rejected;
        result.message = "The compiler reported a failure.";
    }
}
} // namespace rustaaja
