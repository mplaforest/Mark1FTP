#include "ConnectionLogStore.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

namespace {
QString appDataDir() {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir;
}
} // namespace

QString ConnectionLogStore::logFilePath() {
    return appDataDir() + "/connectionlog.json";
}

QVector<ConnectionLogEntry> ConnectionLogStore::load() {
    QVector<ConnectionLogEntry> result;
    QFile file(logFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return result;

    QJsonArray array = QJsonDocument::fromJson(file.readAll()).array();
    for (const QJsonValue &value : array) {
        QJsonObject obj = value.toObject();
        ConnectionLogEntry entry;
        entry.timestamp = QDateTime::fromString(obj.value("timestamp").toString(), Qt::ISODate);
        entry.protocol = obj.value("protocol").toString() == "sftp" ? RemoteProtocol::Sftp : RemoteProtocol::Ftp;
        entry.host = obj.value("host").toString();
        entry.port = obj.value("port").toInt();
        entry.username = obj.value("username").toString();
        entry.success = obj.value("success").toBool();
        entry.message = obj.value("message").toString();
        result.push_back(entry);
    }
    return result;
}

void ConnectionLogStore::append(const ConnectionLogEntry &entry) {
    // Stored newest-first on disk too, so load() never needs to reverse anything.
    QVector<ConnectionLogEntry> entries = load();
    entries.prepend(entry);
    while (entries.size() > kMaxEntries)
        entries.removeLast();

    QJsonArray array;
    for (const ConnectionLogEntry &e : entries) {
        QJsonObject obj;
        obj["timestamp"] = e.timestamp.toString(Qt::ISODate);
        obj["protocol"] = e.protocol == RemoteProtocol::Sftp ? "sftp" : "ftp";
        obj["host"] = e.host;
        obj["port"] = e.port;
        obj["username"] = e.username;
        obj["success"] = e.success;
        obj["message"] = e.message;
        array.append(obj);
    }

    QFile file(logFilePath());
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        file.write(QJsonDocument(array).toJson());
}

void ConnectionLogStore::clear() {
    QFile::remove(logFilePath());
}
