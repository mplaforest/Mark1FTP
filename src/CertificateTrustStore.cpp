#include "CertificateTrustStore.h"

#include <QDir>
#include <QFile>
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

QString CertificateTrustStore::filePath() {
    return appDataDir() + "/trusted_certs.json";
}

bool CertificateTrustStore::isTrusted(const QString &host, const QString &fingerprint) {
    QFile file(filePath());
    if (!file.open(QIODevice::ReadOnly))
        return false;
    QJsonObject obj = QJsonDocument::fromJson(file.readAll()).object();
    return obj.value(host).toString() == fingerprint;
}

void CertificateTrustStore::trust(const QString &host, const QString &fingerprint) {
    QJsonObject obj;
    QFile in(filePath());
    if (in.open(QIODevice::ReadOnly))
        obj = QJsonDocument::fromJson(in.readAll()).object();

    obj[host] = fingerprint;

    QFile out(filePath());
    if (out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        out.write(QJsonDocument(obj).toJson());
}
