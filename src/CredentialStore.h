#pragma once

#include <QString>
#include <QVector>

#include "RemoteClient.h"

struct SavedLogin {
    RemoteProtocol protocol;
    QString host;
    int port = 21;
    QString username;
    QString password; // plaintext in memory only - encrypted at rest (see CredentialStore)

    QString label() const;
};

// Cross-platform equivalent of ExifBatchEditor's RemoteCredentialStore. DPAPI (Windows-
// only) is replaced with AES-256-CBC via OpenSSL (already a transitive dependency of
// curl/libssh2, so no extra library was needed) using a random key generated once and
// stored in a local keyfile - same practical threat model as DPAPI: protects against
// casual snooping of the credentials file, not a determined local attacker who can also
// read the keyfile. Both files live under QStandardPaths::AppDataLocation, gitignored.
class CredentialStore {
public:
    static QVector<SavedLogin> load();
    static void saveOrUpdate(const SavedLogin &login);

private:
    static QString credentialsFilePath();
    static QString keyFilePath();
    static QByteArray loadOrCreateKey();
    static QString encryptPassword(const QString &plaintext, const QByteArray &key);
    static QString decryptPassword(const QString &encryptedBase64, const QByteArray &key);
};
