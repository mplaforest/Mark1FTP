#pragma once

#include <QDateTime>
#include <QString>
#include <QVector>

#include "RemoteClient.h"

struct ConnectionLogEntry {
    QDateTime timestamp;
    RemoteProtocol protocol;
    QString host;
    int port = 0;
    QString username;
    bool success = false;
    QString message; // "Connected." on success, or the error text on failure
};

// Append-only record of every connect ATTEMPT (not just successful ones) - File > Transfer
// > Logs shows these so a failed login isn't just a status-bar message that scrolled away.
// Same JSON-under-AppData pattern as CredentialStore, but nothing here is sensitive enough
// to encrypt (no passwords are recorded).
class ConnectionLogStore {
public:
    static void append(const ConnectionLogEntry &entry);
    // Newest first.
    static QVector<ConnectionLogEntry> load();
    static void clear();

private:
    static QString logFilePath();
    // Oldest entries are dropped past this count so the file can't grow forever.
    static constexpr int kMaxEntries = 200;
};
