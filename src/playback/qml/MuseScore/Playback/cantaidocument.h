// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace mu::playback::cantai {
inline QString locationDigest(const QByteArray& value)
{
    return QString::fromLatin1(QCryptographicHash::hash(value, QCryptographicHash::Sha256).toHex());
}

// Only trust the identity of a single-link file on a fixed local NTFS volume.
// Copies can have identical contents, titles, modification times and score IDs.
inline QString physicalDocument(const QString& path)
{
#ifdef Q_OS_WIN
    const auto native = QDir::toNativeSeparators(path);
    if (native.size() < 3 || native.at(1) != ':' || GetDriveTypeW(qUtf16Printable(native.left(3))) != DRIVE_FIXED) {
        return {};
    }
    const auto file = CreateFileW(qUtf16Printable(native), FILE_READ_ATTRIBUTES,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                  OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return {};
    }
    BY_HANDLE_FILE_INFORMATION info {};
    wchar_t system[32] {};
    const bool ok = GetFileInformationByHandle(file, &info)
                    && GetVolumeInformationByHandleW(file, nullptr, 0, nullptr, nullptr, nullptr, system, 32);
    CloseHandle(file);
    if (!ok || QString::fromWCharArray(system) != "NTFS" || !info.dwVolumeSerialNumber || info.nNumberOfLinks != 1
        || (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
        || !(info.nFileIndexLow || info.nFileIndexHigh)
        || !(info.ftCreationTime.dwLowDateTime || info.ftCreationTime.dwHighDateTime)) {
        return {};
    }
    const auto number = [](DWORD value) { return QByteArray::number(quint64(value), 16); };
    return locationDigest(number(info.dwVolumeSerialNumber) + '/' + number(info.nFileIndexHigh) + '/' + number(info.nFileIndexLow)
                          + '/' + number(info.ftCreationTime.dwHighDateTime) + '/' + number(info.ftCreationTime.dwLowDateTime));
#else
    Q_UNUSED(path);
    return {};
#endif
}

// The original document key also identifies snapshots and SQLite history.
// Move the location, never those references. Do not merge existing documents.
inline QString identifyDocument(QSettings& prefs, const QString& eid, const QString& path, const QString& name, bool remember)
{
    if (path.isEmpty() || eid.isEmpty() || prefs.status() != QSettings::NoError) {
        return {};
    }
    const auto here = locationDigest(path.toCaseFolded().toUtf8());
    const auto file = physicalDocument(path);
    const auto docs = "documents/" + eid + "/";
    const auto locations = "locations/" + eid + "/";
    prefs.beginGroup("documents/" + eid);
    const auto keys = prefs.childKeys();
    prefs.endGroup();
    QString atPath;
    QStringList matches;
    for (const auto& key : keys) {
        const auto data = prefs.value(locations + key).toStringList();
        if (prefs.contains(locations + key) && (data.size() != 3 || data[0].size() != 64)) {
            return {};
        }
        if (data.value(0, key) == here) {
            if (!atPath.isEmpty()) {
                return {};
            }
            atPath = key;
        }
        if (!file.isEmpty() && data.value(1) == file) {
            matches.append(key);
        }
    }
    // A normal save may replace the file atomically at the same path.
    auto id = atPath;
    if (id.isEmpty()) {
        if (matches.size() == 1) {
            id = matches.front();
        } else {
            // The original path of a moved document may now hold a copy.
            id = here;
            while (keys.contains(id)) {
                id = locationDigest(("new/" + id).toUtf8());
            }
        }
    }
    if (remember) {
        const auto old = prefs.value(locations + id).toStringList();
        const bool moved = old.value(2) == "moved" || (!old.isEmpty() && old.front() != here);
        const QStringList data { here, file, moved ? "moved" : "original" };
        if (old != data || !prefs.contains(docs + id) || prefs.value(docs + id).toString() != name) {
            prefs.setValue(docs + id, name);
            prefs.setValue(locations + id, data);
            prefs.sync();
        }
    }
    return prefs.status() == QSettings::NoError ? id : QString{};
}
}
