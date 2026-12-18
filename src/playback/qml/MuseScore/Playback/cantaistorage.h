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
        if (!inv.skipped && inv.phrases.size() == 1 && waves.size() == size_t(files.size())) {
            const auto& p = inv.phrases.front();
            verified = p.layers == files.size() && std::all_of(waves.begin(), waves.end(), [&](const Wave& w) {
                return p.frameCounts.contains(w.frames) && p.preRollMs.contains(w.leadMs);
            });
        }
    }
    return result;
}

inline StorageReport storageReport(const QString& settings, const QString& eid, const QString& chunks,
                                   const QVariantList& fragments, const QVariantMap& assignments,
                                   const QVariantMap& outdated)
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
    const QString prefix = "takes/" + eid + "/";
    QMap<QString, QStringList> byCode;
    QMap<QString, int> owners;
    QSet<QString> kept, choices, stars;
    for (const auto& link : assignments) {
        kept.insert(link.toMap().value("id").toString().section('-', 0, 0));
    }
    for (auto it = prefs.cbegin(); it != prefs.cend(); ++it) {
        const auto& key = it.key();
        if (key.startsWith("takes/")) {
            for (const auto& take : it.value().toStringList()) {
                if (!validTake(take)) {
                    continue;
                }
                ++owners[take];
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
    QStringList codes;
    for (const auto& value : fragments) {
        const auto row = value.toMap();
        const auto code = row.value("code").toString();
        if (byCode.contains(code)) {
            labels[code] = row;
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
            if (owners.value(take) != 1) {
                reasons << QCoreApplication::translate("cantai", "Shared");
            }
            if (!verified || label.isEmpty()) {
                reasons << QCoreApplication::translate("cantai", "Unverified");
            }
            const auto title = label.isEmpty() ? QCoreApplication::translate("cantai", "Fragment not found")
                : label.value("name").toString().simplified() + " · V" + label.value("voice").toString() + " · " + label.value("span").toString();
            rows.append(QVariantMap{ { "code", code }, { "take", take }, { "title", title }, { "files", files },
                                     { "bytes", bytes }, { "reason", reasons.join(" · ") },
                                     { "date", QDateTime::fromMSecsSinceEpoch(latest).toString("dd/MM/yy HH:mm") },
                                     { "stale", outdated.contains(take) }, { "noOoh", prefs.value("noOoh/" + take).toBool() } });
        }
        for (const auto& value : std::as_const(rows)) {
            auto row = value.toMap();
            if (row["reason"].toString().isEmpty() && (!hasBackup || !takes.contains(current))) {
                row["reason"] = QCoreApplication::translate("cantai", "No linked replacement");
            }
            report.rows.append(row);
        }
    }
    report.valid = true;
    return report;
}
} // namespace mu::playback::cantai
