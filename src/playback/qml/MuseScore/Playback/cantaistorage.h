// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "cantaiwaves.h"
#include <QCoreApplication>
#include <QSet>

namespace mu::playback::cantai {
// Only score-owned isolated requests are eligible. Never infer ownership from
// filenames, durations or a match in the general MuseSampler cache.
struct StorageReport {
    QVariantList rows;
    QVariantList scores;
    QString openDocument;
    QVariantMap disk;
    QMap<QString, QJsonArray> waveFiles; // CM take -> [filename, bytes, mtime] rows
    QVariantList history;
    QMap<QString, QVariantMap> orphans;
    QSet<QString> playing;
    QMap<QString, QString> spans;
    QJsonObject links;
    bool unique = false;
    QVariantMap preferences;
    bool valid = false;
};

inline QVariantMap storagePreferences(const QString& path)
{
    QSettings prefs(path, QSettings::IniFormat);
    prefs.sync();
    QVariantMap snapshot;
    const auto keys = prefs.allKeys();
    for (const auto& key : keys) {
        snapshot.insert(key, prefs.value(key));
    }
    return prefs.status() == QSettings::NoError ? snapshot : QVariantMap{};
}

inline bool directPath(const QFileInfo& entry)
{
    return !entry.isSymLink() && !entry.isJunction()
           && !entry.canonicalFilePath().isEmpty()
           && entry.canonicalFilePath().compare(entry.absoluteFilePath(), Qt::CaseInsensitive) == 0;
}

// An EID is a cache namespace. Multiple saved paths in one namespace make
// ownership ambiguous, even if only one of the files is currently open.
struct ReferenceIndex {
    QMap<QString, QSet<QString>> documents;
    QMap<QString, QSet<QString>> owners;
    QMap<QString, QSet<QString>> takes;
    QMap<QString, QSet<QString>> codes;
    QSet<QString> retained;
    QMap<QString, QJsonObject> snapshots;
    bool valid = true;

    bool unique(const QString& eid, const QString& document) const
    {
        return valid && !document.isEmpty() && documents.value(eid) == QSet<QString>{ document };
    }

    bool exclusive(const QString& eid, const QString& code, const QString& take) const
    {
        return validTake(take) && !retained.contains(take)
               && owners.value(take) == QSet<QString>{ eid + "/" + code };
    }
};

inline ReferenceIndex references(const QVariantMap& prefs)
{
    ReferenceIndex index;
    auto record = [&](const QString& eid, const QString& code, const QString& take) {
        if (eid.isEmpty() || code.isEmpty() || !validTake(take)) {
            index.valid = false;
            return;
        }
        index.owners[take].insert(eid + "/" + code);
        index.takes[eid].insert(take);
        index.codes[eid].insert(code);
    };
    for (auto it = prefs.cbegin(); it != prefs.cend(); ++it) {
        const auto key = it.key();
        const auto eid = key.section('/', 1, 1);
        const auto code = key.section('/', 2, 2);
        if (key.startsWith("documents/")) {
            index.documents[eid].insert(code);
        } else if (key.startsWith("takes/")) {
            for (const auto& take : it.value().toStringList()) {
                record(eid, code, take);
            }
        } else if (key.startsWith("play/") && it.value().toString().startsWith("CM")) {
            const auto take = it.value().toString().section('-', 0, 0);
            record(eid, code, take);
            index.retained.insert(take);
        } else if (key.startsWith("snapshots/")) {
            const auto snapshot = QJsonDocument::fromJson(it.value().toByteArray()).object();
            const auto links = snapshot["links"].toObject();
            if (snapshot["version"].toInt() != 1 || snapshot["score"].toString() != eid || links.isEmpty()
                || snapshot["document"].toString().isEmpty() || snapshot["count"].toInt() != links.size()
                || key.count('/') != 2 || code.isEmpty()) {
                index.valid = false;
                continue;
            }
            index.documents[eid].insert(snapshot["document"].toString());
            index.snapshots.insert(key, snapshot);
            for (auto link = links.begin(); link != links.end(); ++link) {
                const auto take = link.value().toObject()["choice"].toString().section('-', 0, 0);
                record(eid, link.key(), take);
                index.retained.insert(take);
            }
        } else if (key.contains("/CM") && key.contains('-') && it.value().toBool()) {
            index.retained.insert(key.section('/', -1).section('-', 0, 0));
        }
    }
    return index;
}

// Snapshot only isolated links. Resolve every file through the current cache,
// never through a path supplied by a saved snapshot.
inline QJsonObject captureLinks(const QVariantMap& prefs, const QString& eid, const QString& chunks,
                                const QVariantMap& active)
{
    QJsonObject links;
    static const QRegularExpression numeric(QStringLiteral("^[0-9]{1,20}$"));
    for (auto it = active.cbegin(); it != active.cend(); ++it) {
        const auto row = it.value().toMap();
        const auto id = row["id"].toString();
        const auto take = id.section('-', 0, 0);
        if (!validTake(take)) {
            continue;
        }
        const auto key = eid + "/" + it.key();
        const auto content = prefs.value("content/" + take).toString();
        const auto range = prefs.value("ranges/" + key).toStringList();
        if (content.isEmpty() || range.size() != 5 || !prefs.value("takes/" + key).toStringList().contains(take)) {
            return {};
        }
        QString choice;
        QJsonArray files;
        auto parts = row["parts"].toStringList();
        if (parts.isEmpty()) {
            parts.append(id);
        }
        for (const auto& part : parts) {
            const auto number = part.mid(take.size() + 1);
            if (!part.startsWith(take + "-") || !numeric.match(number).hasMatch()) {
                return {};
            }
            const QFileInfo file(takePath(take, chunks) + "/" + number + ".wav");
            if (!file.isFile() || !directPath(file) || file.size() <= 44) {
                return {};
            }
            const auto stamp = QString::number(file.lastModified().toMSecsSinceEpoch());
            files.append(QJsonArray{ part, QString::number(file.size()), stamp });
            if (part == id) {
                choice = part + "/" + stamp;
            }
        }
        if (choice.isEmpty()) {
            return {};
        }
        links[it.key()] = QJsonObject{ { "choice", choice }, { "files", files }, { "content", content },
                                      { "range", QJsonArray::fromStringList(range) }, { "partial", row["partial"].toBool() } };
    }
    return links;
}

inline QJsonObject makeSnapshot(const QString& eid, const QString& document, const QJsonObject& links)
{
    return { { "version", 1 }, { "score", eid }, { "document", document },
             { "date", QDateTime::currentDateTime().toString("dd/MM/yyyy HH:mm:ss") },
             { "count", int(links.size()) }, { "links", links } };
}

// Read-only reverse lookup. Nothing in this inventory grants permission to
// remove a file. One cache directory contributes once, even across scores.
struct AudioFootprint {
    int folders = 0;
    int files = 0;
    qint64 bytes = 0;

    void add(const AudioFootprint& item)
    {
        folders += item.folders;
        files += item.files;
        bytes += item.bytes;
    }

    QVariantMap values() const
    {
        return { { "folders", folders }, { "files", files }, { "bytes", bytes } };
    }
};

inline QMap<QString, AudioFootprint> inspectCache(StorageReport& report, const ReferenceIndex& index, const QString& chunks)
{
    QMap<QString, AudioFootprint> byTake;
    report.waveFiles.clear();
    AudioFootprint registered, held, unknown, general, total;
    QVariantList unresolved;
    const auto root = QDir::cleanPath(chunks + "/../../..");
    const QFileInfo base(root);
    bool partial = !index.valid || !base.isDir() || !base.isReadable() || !directPath(base);
    if (!partial) {
        const auto dirs = QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const auto& dir : dirs) {
            if (!directPath(dir) || !dir.isReadable()) {
                partial = true;
                continue;
            }
            const QFileInfo cache(dir.absoluteFilePath() + "/render_cache");
            if (!cache.exists() && !cache.isSymLink() && !cache.isJunction()) {
                continue;
            }
            if (!directPath(cache) || !cache.isDir() || !cache.isReadable()) {
                partial = true;
                continue;
            }
            const QFileInfo folder(cache.absoluteFilePath() + "/chunks");
            if (!folder.exists() && !folder.isSymLink() && !folder.isJunction()) {
                continue;
            }
            if (!directPath(folder) || !folder.isDir() || !folder.isReadable()) {
                partial = true;
                continue;
            }
            const auto id = dir.fileName();
            AudioFootprint audio;
            const auto files = QDir(folder.absoluteFilePath()).entryInfoList({ "*.wav" }, QDir::Files | QDir::Hidden | QDir::System);
            for (const auto& file : files) {
                if (!file.isFile() || !file.isReadable() || file.isSymLink() || file.isJunction()) {
                    partial = true;
                    continue;
                }
                ++audio.files;
                audio.bytes += file.size();
                if (validTake(id)) {
                    report.waveFiles[id].append(QJsonArray{ file.fileName(), file.size(), file.lastModified().toMSecsSinceEpoch() });
                }
            }
            if (!audio.files) {
                continue;
            }
            audio.folders = 1;
            total.add(audio);
            if (!validTake(id)) {
                general.add(audio);
                continue;
            }
            byTake.insert(id, audio);
            const auto owners = index.owners.value(id);
            if (!owners.isEmpty()) {
                registered.add(audio);
                continue;
            }
            const bool retained = index.retained.contains(id) || report.preferences.value("protected/" + id).toBool();
            (retained ? held : unknown).add(audio);
            auto item = audio.values();
            item.insert("id", id);
            item.insert("retained", retained);
            unresolved.append(item);
        }
    }
    int missing = 0;
    for (auto it = index.owners.cbegin(); it != index.owners.cend(); ++it) {
        if (!byTake.contains(it.key())) {
            ++missing;
        }
    }
    report.disk = { { "partial", partial }, { "total", total.values() }, { "registered", registered.values() },
                    { "held", held.values() }, { "unknown", unknown.values() }, { "general", general.values() },
                    { "missing", missing }, { "details", unresolved } };
    return byTake;
}

inline void describeStorage(StorageReport& report, const ReferenceIndex& index, const QString& eid, const QString& document,
                            const QString& chunks)
{
    report.openDocument = document;
    report.unique = index.unique(eid, document);
    const auto byTake = inspectCache(report, index, chunks);
    auto scores = index.takes.keys();
    scores.removeAll(eid);
    scores.prepend(eid);
    for (const auto& score : scores) {
        QStringList names;
        QSet<QString> identities;
        bool moved = false;
        for (const auto& doc : index.documents.value(score)) {
            const auto name = report.preferences.value("documents/" + score + "/" + doc).toString();
            const auto location = report.preferences.value("locations/" + score + "/" + doc).toStringList();
            if (location.value(1).size() == 64) {
                identities.insert(location[1]);
            }
            moved |= location.value(2) == "moved";
            if (!name.isEmpty()) {
                names.append(name);
            }
        }
        names.sort();
        int shared = 0;
        AudioFootprint audio;
        QMap<QString, int> versions;
        for (const auto& take : index.takes.value(score)) {
            const auto item = byTake.value(take);
            audio.add(item);
            const auto owners = index.owners.value(take);
            if (item.files && owners.size() == 1) {
                ++versions[*owners.cbegin()];
            }
            if (owners.size() > 1 || index.documents.value(score).size() > 1) {
                ++shared;
            }
        }
        int multiple = 0;
        for (int count : versions) {
            if (count > 1) {
                ++multiple;
            }
        }
        const int paths = index.documents.value(score).size();
        QString locationStatus;
        if (paths > 1) {
            locationStatus = identities.size() == paths
                             ? QCoreApplication::translate("cantai", "Distinct files (%1) · shared ID").arg(paths)
                             : QCoreApplication::translate("cantai", "Unverified locations (%1)").arg(paths);
        } else if (moved) {
            locationStatus = QCoreApplication::translate("cantai", "Moved or renamed");
        }
        report.scores.append(QVariantMap{ { "name", names.join(" / ") }, { "eid", score }, { "current", score == eid },
                                          { "locationStatus", locationStatus },
                                          { "files", audio.files }, { "bytes", audio.bytes },
                                          { "withWav", audio.folders }, { "multiple", multiple },
                                          { "takes", index.takes.value(score).size() }, { "shared", shared },
                                          { "fragments", index.codes.value(score).size() } });
    }
    for (auto it = index.snapshots.cbegin(); it != index.snapshots.cend(); ++it) {
        const auto& snap = it.value();
        if (snap["score"].toString() == eid && snap["document"].toString() == document) {
            report.history.prepend(QVariantMap{ { "key", it.key() }, { "date", snap["date"].toString() },
                                                { "count", snap["count"].toInt() } });
        }
    }
}

inline QVariantList storageFiles(const QString& take, const QString& chunks, bool& verified)
{
    verified = false;
    const auto folder = takePath(take, chunks);
    if (folder.isEmpty() || !directPath(QFileInfo(folder))) {
        return {};
    }
    const QDir dir(folder);
    const auto files = dir.entryInfoList({ "*.wav" }, QDir::Files | QDir::Hidden | QDir::System, QDir::Name);
    QVariantList result;
    bool ok = !files.isEmpty();
    static const QRegularExpression numeric(QStringLiteral("^[0-9]{1,20}\\.wav$"));
    for (const auto& f : files) {
        if (!directPath(f) || !f.isFile() || !numeric.match(f.fileName()).hasMatch()) {
            ok = false;
            continue;
        }
        result.append(QVariantMap{ { "file", f.completeBaseName() }, { "bytes", f.size() },
                                   { "mtime", f.lastModified().toMSecsSinceEpoch() } });
    }
    if (ok) {
        const auto inv = readPrepared(dir.absoluteFilePath("../prepared"));
        const auto waves = isolatedWaves({ take }, chunks);
        if (!inv.skipped && !inv.phrases.empty() && waves.size() == size_t(files.size())) {
            verified = completeOutput(inv, waves);
        }
    }
    return result;
}

inline QStringList inactiveTakeIds(const StorageReport& report)
{
    QStringList result;
    if (!report.valid || !report.unique || report.disk.value("partial", true).toBool()) {
        return result;
    }
    for (const auto& value : report.rows) {
        const auto row = value.toMap();
        if (row.value("inactive").toBool()) {
            result.append(row.value("take").toString());
        }
    }
    return result;
}

inline StorageReport storageReport(const QString& settings, const QString& eid, const QString& chunks,
                                   const QVariantList& fragments, const QVariantMap& assignments,
                                   const QVariantMap& outdated, const QString& document)
{
    StorageReport report;
    if (eid.isEmpty() || chunks.isEmpty()) {
        return report;
    }
    report.preferences = storagePreferences(settings);
    const auto& prefs = report.preferences;
    if (prefs.isEmpty() && QFileInfo(settings).size() > 0) {
        return report;
    }
    const auto index = references(prefs);
    describeStorage(report, index, eid, document, chunks);
    if (report.unique) {
        report.links = captureLinks(prefs, eid, chunks, assignments);
    }
    const QString prefix = "takes/" + eid + "/";
    QMap<QString, QStringList> byCode;
    QSet<QString> kept, choices, stars;
    for (const auto& link : assignments) {
        kept.insert(link.toMap().value("id").toString().section('-', 0, 0));
        for (const auto& part : link.toMap().value("parts").toStringList()) {
            kept.insert(part.section('-', 0, 0));
        }
    }
    report.playing = kept;
    for (auto it = prefs.cbegin(); it != prefs.cend(); ++it) {
        const auto& key = it.key();
        if (key.startsWith("takes/")) {
            for (const auto& take : it.value().toStringList()) {
                if (!validTake(take)) {
                    continue;
                }
                if (key.startsWith(prefix)) {
                    byCode[key.mid(prefix.size())].append(take);
                }
            }
        } else if (key.startsWith("play/")) {
            choices.insert(it.value().toString().section('-', 0, 0));
        } else if (key.contains("/CM") && key.contains('-') && it.value().toBool()) {
            // Favourites include the original file stamp. Keep the entire take
            // even if a layer was restored with a different timestamp.
            stars.insert(key.section('/', -1).section('-', 0, 0));
        }
    }
    QMap<QString, QVariantMap> labels;
    QSet<QString> parts;
    QStringList codes;
    for (const auto& value : fragments) {
        const auto row = value.toMap();
        parts.insert(row.value("partId").toString());
        const auto code = row.value("code").toString();
        if (byCode.contains(code)) {
            labels[code] = row;
            report.spans[eid + "/" + code] = row.value("span").toString();
            codes.append(code);
        }
    }
    for (const auto& code : byCode.keys()) {
        if (!labels.contains(code)) {
            codes.append(code);
        }
    }
    QSet<QString> seen;
    for (const auto& code : codes) {
        const auto label = labels.value(code);
        const auto active = assignments.value(code).toMap().value("id").toString();
        const auto current = active.section('-', 0, 0);
        const auto takes = byCode.value(code);
        bool hasBackup = false;
        QVariantList rows;
        for (const auto& take : takes) {
            if (seen.contains(take)) {
                continue;
            }
            seen.insert(take);
            bool verified = false;
            const auto files = storageFiles(take, chunks, verified);
            if (files.isEmpty()) {
                continue;
            }
            qint64 bytes = 0, latest = 0;
            for (const auto& file : files) {
                const auto f = file.toMap();
                bytes += f.value("bytes").toLongLong();
                latest = std::max(latest, f.value("mtime").toLongLong());
                if (verified && active == take + "-" + f.value("file").toString()) {
                    hasBackup = true;
                }
            }
            QStringList reasons;
            if (kept.contains(take)) {
                reasons << QCoreApplication::translate("cantai", "Linked");
            } else if (choices.contains(take)) {
                reasons << QCoreApplication::translate("cantai", "Saved choice");
            }
            if (prefs.value("protected/" + take).toBool()) {
                reasons << QCoreApplication::translate("cantai", "Protected");
            }
            if (stars.contains(take)) {
                reasons << QCoreApplication::translate("cantai", "Favorite");
            }
            if (!report.unique || index.owners.value(take).size() != 1) {
                reasons << QCoreApplication::translate("cantai", "Shared");
            }
            if (reasons.isEmpty() && index.retained.contains(take)) {
                reasons << QCoreApplication::translate("cantai", "Snapshot");
            }
            // A previous range can disappear after editing. Only the explicit
            // whole-score action can release it, with positive ownership and
            // a known Cantai part. The per-fragment review still needs a backup.
            const auto range = prefs.value("ranges/" + eid + "/" + code).toStringList();
            const bool inactive = verified && reasons.isEmpty() && !assignments.isEmpty()
                                  && index.exclusive(eid, code, take) && range.size() == 5
                                  && !range.first().isEmpty() && parts.contains(range.first())
                                  && !prefs.value("content/" + take).toString().isEmpty();
            if (!verified || label.isEmpty()) {
                reasons << QCoreApplication::translate("cantai", "Unverified");
            }
            const auto title = label.isEmpty() ? QCoreApplication::translate("cantai", "Fragment not found")
                : label.value("name").toString().simplified() + " · V" + label.value("voice").toString() + " · " + label.value("span").toString();
            rows.append(QVariantMap{ { "inactive", inactive }, { "code", code }, { "take", take }, { "title", title }, { "files", files },
                                     { "bytes", bytes }, { "reason", reasons.join(" · ") },
                                     { "date", QDateTime::fromMSecsSinceEpoch(latest).toString("dd/MM/yy HH:mm") },
                                     { "stale", outdated.contains(take) }, { "noOoh", prefs.value("noOoh/" + take).toBool() } });
        }
        for (const auto& value : std::as_const(rows)) {
            auto row = value.toMap();
            if (row["reason"].toString().isEmpty() && (!hasBackup || !takes.contains(current))) {
                row["reason"] = QCoreApplication::translate("cantai", "No linked replacement");
            }
            row["replacement"] = hasBackup && takes.contains(current);
            report.rows.append(row);
        }
    }
    // A changed profile invalidates the ownership snapshot, even for closed scores.
    report.valid = storagePreferences(settings) == report.preferences;
    return report;
}
} // namespace mu::playback::cantai
