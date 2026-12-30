// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "cantaistorage.h"
#include <QCryptographicHash>
#ifdef Q_OS_WIN
#include <winsqlite/winsqlite3.h>
#ifdef _MSC_VER
#pragma comment(lib, "winsqlite3.lib")
#endif
#endif

namespace mu::playback::cantai::catalog {
inline QString databasePath(const QString& settings)
{
    return QFileInfo(settings).absoluteDir().filePath("cantai-inventory.sqlite3");
}

#ifdef Q_OS_WIN
// Connections and statements are confined to the thread doing the scan.
// Closing an unfinished transaction rolls it back.
class Database
{
public:
    Database() = default;
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;
    ~Database() { if (db) { sqlite3_close(db); } }

    bool open(const QString& path, bool write)
    {
        const QFileInfo f(path);
        if (f.isSymLink() || f.isJunction() || (f.exists() && (!f.isFile() || !directPath(f)))) {
            return false;
        }
        const int flags = write ? SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE : SQLITE_OPEN_READONLY;
        if (sqlite3_open_v2(path.toUtf8().constData(), &db, flags, nullptr) != SQLITE_OK) {
            return false;
        }
        sqlite3_busy_timeout(db, write ? 1500 : 0);
        return exec("PRAGMA trusted_schema=OFF");
    }

    bool exec(const char* sql)
    {
        return sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
    }

    sqlite3* db = nullptr;
};

class Statement
{
public:
    Statement(Database& db, const char* sql)
    {
        if (sqlite3_prepare_v2(db.db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            stmt = nullptr;
        }
    }

    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;
    ~Statement() { sqlite3_finalize(stmt); }

    bool bind(const QStringList& values)
    {
        if (!stmt || sqlite3_reset(stmt) != SQLITE_OK || sqlite3_bind_parameter_count(stmt) != values.size()) {
            return false;
        }
        int column = 0;
        for (const auto& value : values) {
            const auto bytes = value.toUtf8();
            if (sqlite3_bind_text(stmt, ++column, bytes.constData(), int(bytes.size()), SQLITE_TRANSIENT) != SQLITE_OK) {
                return false;
            }
        }
        return true;
    }

    int step() { return stmt ? sqlite3_step(stmt) : SQLITE_ERROR; }
    bool write(const QStringList& values) { return bind(values) && step() == SQLITE_DONE; }
    QString text(int i) const { return QString::fromUtf8(reinterpret_cast<const char*>(sqlite3_column_text(stmt, i))); }

private:
    sqlite3_stmt* stmt = nullptr;
};

inline bool initialize(Database& db)
{
    if (!db.exec("BEGIN IMMEDIATE")) {
        return false;
    }
    Statement version(db, "PRAGMA user_version");
    if (version.step() != SQLITE_ROW) {
        return false;
    }
    const auto value = version.text(0);
    if (version.step() != SQLITE_DONE) {
        return false;
    }
    if (value == "1") {
        return true;
    }
    if (value != "0") {
        return false;
    }
    Statement tables(db, "SELECT 1 FROM sqlite_master LIMIT 1");
    return tables.step() == SQLITE_DONE && db.exec(
        "CREATE TABLE scan(id INTEGER PRIMARY KEY CHECK(id=1),generation INTEGER,observed_ms INTEGER);"
        "INSERT INTO scan VALUES(1,0,0);"
        "CREATE TABLE documents(score TEXT,digest TEXT,last_seen INTEGER,PRIMARY KEY(score,digest));"
        "CREATE TABLE owners(take_id TEXT,score TEXT,fragment TEXT,stamp TEXT,last_seen INTEGER,"
        "PRIMARY KEY(take_id,score,fragment));"
        "CREATE TABLE takes(take_id TEXT PRIMARY KEY,retained INTEGER,last_seen INTEGER);"
        "CREATE TABLE files(take_id TEXT,filename TEXT,bytes INTEGER,mtime_ms INTEGER,last_seen INTEGER,"
        "PRIMARY KEY(take_id,filename));"
        "PRAGMA user_version=1;");
}

// Only a veto. The profile and file checks are still required even if there
// is no database yet. A former owner is not released by a missing INI key.
inline bool allowsSingle(const QString& settings, const QString& eid, const QString& document,
                         const QString& code, const QString& take)
{
    const auto path = databasePath(settings);
    if (!QFileInfo::exists(path)) {
        return true;
    }
    Database db;
    if (!db.open(path, false)) {
        return false;
    }
    Statement conflicts(db, "SELECT 1 FROM owners WHERE take_id=? AND (score<>? OR fragment<>?) "
                            "UNION ALL SELECT 1 FROM documents WHERE score=? AND digest<>? LIMIT 1");
    return conflicts.bind({take, eid, code, eid, document}) && conflicts.step() == SQLITE_DONE;
}

struct History {
    QMap<QString, QSet<QString>> documents;
    QMap<QString, QSet<QString>> owners;
    QSet<QString> sameFiles;
    QSet<QString> incomplete;
    QMap<QString, QString> origins;
    QSet<QString> held;
    QString generation;
};

inline bool save(Database& db, const StorageReport& report, const ReferenceIndex& index, History& history)
{
    // Additive extension to v1. Older installations can still read the index.
    if (!db.exec("CREATE TABLE IF NOT EXISTS origins(score TEXT,fragment TEXT,title TEXT,staff TEXT,voice TEXT,"
                 "span TEXT,PRIMARY KEY(score,fragment))")) {
        return false;
    }
    Statement origin(db, "INSERT OR REPLACE INTO origins VALUES(?,?,?,?,?,"
                         "COALESCE(NULLIF(?,''),(SELECT span FROM origins WHERE score=? AND fragment=?),''))");
    Statement advance(db, "UPDATE scan SET generation=generation+1,observed_ms=? WHERE id=1");
    Statement generation(db, "SELECT generation FROM scan WHERE id=1");
    if (!advance.write({QString::number(QDateTime::currentMSecsSinceEpoch())}) || generation.step() != SQLITE_ROW) {
        return false;
    }
    const auto gen = generation.text(0);
    if (generation.step() != SQLITE_DONE || gen.toLongLong() < 1) {
        return false;
    }
    history.generation = gen;
    Statement doc(db, "INSERT OR REPLACE INTO documents VALUES(?,?,?)");
    for (auto it = index.documents.cbegin(); it != index.documents.cend(); ++it) {
        for (const auto& digest : it.value()) {
            if (digest.isEmpty() || !doc.write({it.key(), digest, gen})) {
                return false;
            }
        }
    }
    Statement docs(db, "SELECT score,digest FROM documents");
    int rc;
    while ((rc = docs.step()) == SQLITE_ROW) {
        history.documents[docs.text(0)].insert(docs.text(1));
    }
    if (rc != SQLITE_DONE) {
        return false;
    }

    Statement previous(db, "SELECT take_id FROM takes WHERE retained=1");
    while ((rc = previous.step()) == SQLITE_ROW) {
        history.held.insert(previous.text(0));
    }
    if (rc != SQLITE_DONE) {
        return false;
    }
    Statement take(db, "INSERT OR REPLACE INTO takes VALUES(?,?,?)");
    Statement file(db, "INSERT OR REPLACE INTO files VALUES(?,?,?,?,?)");
    Statement owner(db, "INSERT OR REPLACE INTO owners VALUES(?,?,?,?,?)");
    QSet<QString> ids = index.retained;
    for (auto it = index.owners.cbegin(); it != index.owners.cend(); ++it) {
        ids.insert(it.key());
    }
    for (auto it = report.waveFiles.cbegin(); it != report.waveFiles.cend(); ++it) {
        ids.insert(it.key());
    }
    QMap<QString, QString> stamps;
    for (const auto& id : std::as_const(ids)) {
        if (!validTake(id)) {
            continue;
        }
        const bool held = index.retained.contains(id) || report.preferences.value("protected/" + id).toBool()
                          || (!index.owners.contains(id) && history.held.contains(id));
        if (!take.write({id, held ? "1" : "0", gen})) {
            return false;
        }
        const auto files = report.waveFiles.value(id);
        if (!files.isEmpty()) {
            const auto manifest = QJsonDocument(files).toJson(QJsonDocument::Compact);
            stamps[id] = QString::fromLatin1(QCryptographicHash::hash(manifest, QCryptographicHash::Sha256).toHex());
        }
        for (const auto& info : files) {
            const auto row = info.toArray();
            if (!file.write({id, row[0].toString(), QString::number(row[1].toInteger()), QString::number(row[2].toInteger()), gen})) {
                return false;
            }
        }
        for (const auto& ref : index.owners.value(id)) {
            const auto eid = ref.section('/', 0, 0);
            const auto code = ref.section('/', 1);
            const bool known = index.documents.value(eid).size() == 1
                               && report.preferences.value("takes/" + ref).toStringList().contains(id)
                               && report.preferences.value("ranges/" + ref).toStringList().size() == 5
                               && !report.preferences.value("content/" + id).toString().isEmpty();
            if (known) {
                const auto digest = *index.documents.value(eid).cbegin();
                const auto title = QFileInfo(report.preferences.value("documents/" + eid + "/" + digest).toString()).fileName();
                const auto range = report.preferences.value("ranges/" + ref).toStringList();
                if (!title.isEmpty() && !origin.write({eid, code, title, range[1], range[2], report.spans.value(ref), eid, code})) {
                    return false;
                }
            }
            if (!owner.write({id, eid, code, known ? stamps.value(id) : QString(), gen})) {
                return false;
            }
        }
    }
    Statement labels(db, "SELECT score,fragment,title,staff,voice,span FROM origins");
    while ((rc = labels.step()) == SQLITE_ROW) {
        const auto ref = labels.text(0) + "/" + labels.text(1);
        auto label = labels.text(2) + " · " + labels.text(1);
        if (!labels.text(5).isEmpty()) {
            label += " · " + labels.text(5);
        }
        label += " · " + QCoreApplication::translate("cantai", "Staff %1 · Voice %2")
                 .arg(labels.text(3).toInt() + 1).arg(labels.text(4).toInt() + 1);
        history.origins[ref] = label;
    }
    if (rc != SQLITE_DONE) {
        return false;
    }
    Statement refs(db, "SELECT take_id,score,fragment,stamp FROM owners");
    while ((rc = refs.step()) == SQLITE_ROW) {
        const auto id = refs.text(0);
        history.owners[id].insert(refs.text(1) + "/" + refs.text(2));
        if (!refs.text(3).isEmpty() && refs.text(3) == stamps.value(id)) {
            history.sameFiles.insert(id);
        } else {
            history.incomplete.insert(id);
        }
    }
    return rc == SQLITE_DONE;
}

// A document title, snapshot or old path digest alone cannot establish
// which file owned the take. Never infer ownership from a display name.
inline bool recordedLocation(const QStringList& data)
{
    static const QRegularExpression digest(QStringLiteral("^[0-9a-f]{64}$"));
    return data.size() == 3 && digest.match(data[0]).hasMatch() && digest.match(data[1]).hasMatch()
           && (data[2] == "original" || data[2] == "moved");
}

inline QSet<QString> reviewLocations(StorageReport& report, const ReferenceIndex& index,
                                     const History& history, const QString& eid)
{
    QMap<QString, int> snapshots;
    for (const auto& saved : index.snapshots) {
        ++snapshots[saved["score"].toString() + "/" + saved["document"].toString()];
    }
    QVariantList rows;
    QSet<QString> verified;
    auto scores = history.documents.keys();
    if (scores.removeOne(eid)) {
        scores.prepend(eid);
    }
    for (const auto& score : scores) {
        const auto docs = history.documents.value(score);
        const bool shared = docs.size() > 1;
        auto sorted = docs.values();
        sorted.sort();
        for (const auto& doc : sorted) {
            const auto key = score + "/" + doc;
            const auto title = report.preferences.value("documents/" + key).toString();
            const auto data = report.preferences.value("locations/" + key).toStringList();
            const bool registered = !title.isEmpty() && index.documents.value(score).contains(doc);
            const bool identified = registered && recordedLocation(data);
            const bool open = score == eid && doc == report.openDocument;
            if (identified && !shared && docs == index.documents.value(score)) {
                verified.insert(score);
            }
            QString state;
            if (!registered) {
                state = QCoreApplication::translate("cantai", "History only");
            } else if (!identified) {
                state = data.isEmpty() ? QCoreApplication::translate("cantai", "Legacy location")
                                       : QCoreApplication::translate("cantai", "Unverified");
            } else if (data[2] == "moved") {
                state = QCoreApplication::translate("cantai", "Moved or renamed");
            } else {
                state = QCoreApplication::translate("cantai", "File identified");
            }
            rows.append(QVariantMap{ { "name", title.isEmpty() ? score : title }, { "score", score },
                                     { "document", doc }, { "path", data.value(0, doc) }, { "status", state },
                                     { "snapshots", snapshots.value(key) }, { "current", open }, { "shared", shared },
                                     { "review", !identified || shared } });
        }
    }
    report.disk["locations"] = rows;
    return verified;
}

inline void classify(StorageReport& report, const ReferenceIndex& index, const History& history, const QString& eid,
                     const QString& chunks)
{
    const auto verifiedScores = reviewLocations(report, index, history, eid);
    AudioFootprint shared, lost, unknown, held;
    QVariantList details;
    QSet<QString> conflicts;
    const bool copy = history.documents.value(eid).size() > 1;
    if (copy) {
        report.unique = false;
    }
    for (auto it = report.waveFiles.cbegin(); it != report.waveFiles.cend(); ++it) {
        const auto id = it.key();
        const auto owners = index.owners.value(id);
        const auto past = history.owners.value(id);
        QSet<QString> scores;
        bool ambiguous = false;
        for (const auto& ref : past) {
            const auto score = ref.section('/', 0, 0);
            scores.insert(score);
            ambiguous |= history.documents.value(score).size() > 1;
        }
        const bool multiple = scores.size() > 1 || ambiguous;
        if (past != owners || multiple) {
            conflicts.insert(id);
        }
        if (!owners.isEmpty() && !multiple && past == owners) {
            continue;
        }
        AudioFootprint audio;
        audio.folders = 1;
        for (const auto& info : it.value()) {
            ++audio.files;
            audio.bytes += info.toArray()[1].toInteger();
        }
        QString kind;
        QVariantList layers;
        if (!owners.isEmpty()) {
            shared.add(audio);
            kind = "shared";
        } else if (index.retained.contains(id) || history.held.contains(id)
                   || report.preferences.value("protected/" + id).toBool()) {
            held.add(audio);
            kind = "held";
        } else {
            bool verified = false;
            if (history.sameFiles.contains(id)) {
                layers = storageFiles(id, chunks, verified);
            }
            if (verified) {
                lost.add(audio);
                kind = "lost";
            } else {
                unknown.add(audio);
                kind = "unknown";
            }
        }
        QStringList names;
        bool known = !past.isEmpty() && !history.incomplete.contains(id);
        bool locationBlocked = ambiguous;
        for (const auto& ref : past) {
            const auto score = ref.section('/', 0, 0);
            const auto docs = history.documents.value(score);
            locationBlocked |= !verifiedScores.contains(score);
            QStringList titles;
            if (docs.size() != 1 || docs != index.documents.value(score)) {
                known = false;
            }
            for (const auto& digest : docs) {
                const auto title = report.preferences.value("documents/" + score + "/" + digest).toString();
                if (title.isEmpty()) {
                    known = false;
                } else {
                    titles.append(title);
                }
            }
            titles.sort();
            const auto fallback = (titles.isEmpty() ? score.left(8) : titles.join(" / ")) + " · " + ref.section('/', 1);
            names.append(history.origins.value(ref, fallback));
        }
        names.sort();
        auto row = audio.values();
        row.insert("id", id);
        row.insert("kind", kind);
        row.insert("scores", names.join("\n"));
        if (kind == "lost") {
            // A multi-score take has its own scope, so a per-score selection
            // cannot silently include WAVs formerly shared with another score.
            const auto origin = scores.size() == 1 ? *scores.cbegin() : QString();
            row.insert("origin", origin);
            if (!origin.isEmpty()) {
                const auto docs = history.documents.value(origin);
                const auto digest = docs.size() == 1 ? *docs.cbegin() : QString();
                row.insert("title", report.preferences.value("documents/" + origin + "/" + digest).toString());
            }
            if (locationBlocked) {
                row.insert("reason", QCoreApplication::translate("cantai", "Review locations"));
            }
        }
        if (kind == "lost" && known && !locationBlocked && report.unique && !report.playing.contains(id)
            && !report.preferences.value("content/" + id).toString().isEmpty()) {
            row.insert("removable", true);
            auto proof = row;
            proof["layers"] = layers;
            auto refs = past.values();
            refs.sort();
            proof["owners"] = refs;
            report.orphans.insert(id, proof);
        }
        details.append(row);
    }
    for (auto& value : report.rows) {
        auto row = value.toMap();
        if (copy || conflicts.contains(row.value("take").toString())) {
            row["inactive"] = false;
            if (row.value("reason").toString().isEmpty()) {
                row["reason"] = QCoreApplication::translate("cantai", "Shared");
            }
            value = row;
        }
    }
    report.disk["generation"] = history.generation;
    report.disk["lost"] = lost.values();
    report.disk["shared"] = shared.values();
    report.disk["held"] = held.values();
    report.disk["unknown"] = unknown.values();
    report.disk["details"] = details;
}

// Only publish a generation if the same references and file metadata were
// visible on both sides of the transaction. No work on the audio thread.
inline bool update(StorageReport& report, const QString& settings, const QString& chunks, const QString& eid)
{
    if (!report.valid || report.disk.value("partial", true).toBool() || !QFileInfo(settings).isFile()
        || report.preferences.isEmpty()) {
        return false;
    }
    const auto index = references(report.preferences);
    Database db;
    History history;
    if (!index.valid || !db.open(databasePath(settings), true) || !initialize(db) || !save(db, report, index, history)) {
        return false;
    }
    StorageReport check;
    check.preferences = report.preferences;
    inspectCache(check, index, chunks);
    if (check.disk.value("partial").toBool() || check.waveFiles != report.waveFiles
        || !QFileInfo(settings).isFile() || storagePreferences(settings) != report.preferences || !db.exec("COMMIT")) {
        return false;
    }
    classify(report, index, history, eid, chunks);
    return true;
}
#else
inline bool allowsSingle(const QString&, const QString&, const QString&, const QString&, const QString&) { return true; }
#endif

// Hold a read transaction for one take, so a newer inventory cannot
// commit while the files are being checked and sent to the Recycle Bin.
class ScanGuard
{
public:
    bool acquire(const QString& path, const StorageReport& report)
    {
#ifdef Q_OS_WIN
        if (!db.open(databasePath(path), false) || !db.exec("BEGIN")) {
            return false;
        }
        Statement check(db, "SELECT generation FROM scan WHERE id=1");
        return check.step() == SQLITE_ROW && check.text(0) == report.disk.value("generation").toString();
#else
        return false;
#endif
    }

private:
#ifdef Q_OS_WIN
    Database db;
#endif
};

inline bool sameOrphans(const QStringList& ids, const StorageReport& preview, const StorageReport& current)
{
    if (ids.isEmpty() || !preview.valid || !current.valid || !preview.unique || !current.unique
        || preview.preferences != current.preferences || current.disk.value("partial", true).toBool()
        || preview.disk.value("partial", true).toBool()) {
        return false;
    }
    QSet<QString> seen;
    for (const auto& id : ids) {
        if (!validTake(id) || seen.contains(id) || !preview.orphans.contains(id)
            || preview.orphans.value(id) != current.orphans.value(id)
            || preview.waveFiles.value(id) != current.waveFiles.value(id)) {
            return false;
        }
        seen.insert(id);
    }
    return true;
}

inline void record(StorageReport& report, const QString& settings, const QString& chunks, const QString& eid)
{
#ifdef Q_OS_WIN
    if (update(report, settings, chunks, eid)) {
        return;
    }
    // A previous owner may exist even if the current profile lists only one.
    // Keep diagnostics readable but do not offer deletion on a failed scan.
    report.disk["unavailable"] = true;
    report.disk["partial"] = true;
    report.unique = false;
    for (auto& value : report.rows) {
        auto row = value.toMap();
        row["inactive"] = false;
        if (row.value("reason").toString().isEmpty()) {
            row["reason"] = QCoreApplication::translate("cantai", "Unverified");
        }
        value = row;
    }
#endif
}
} // namespace mu::playback::cantai::catalog
