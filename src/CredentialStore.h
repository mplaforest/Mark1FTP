#pragma once

#include <QString>
#include <QVector>

#include "RemoteClient.h"

enum class AuthMethod { Password, PublicKey };

struct SavedLogin {
    RemoteProtocol protocol;
    QString host;
    int port = 21;
    QString username;
    QString password; // plaintext in memory only - encrypted at rest (see CredentialStore)

    // Key-based auth is SFTP-only (see ConnectParams's comment in RemoteClient.h) - when
    // authMethod is PublicKey, `password` above is reinterpreted as the key's passphrase.
    AuthMethod authMethod = AuthMethod::Password;
    QString keyFilePath; // not sensitive - a filesystem path, stored plaintext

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
    // The AES key's own file (distinct from SavedLogin::keyFilePath, which is an SSH
    // private key path - unfortunate name proximity, different things).
    static QString encryptionKeyFilePath();
    static QByteArray loadOrCreateKey();
    static QString encryptPassword(const QString &plaintext, const QByteArray &key);
    static QString decryptPassword(const QString &encryptedBase64, const QByteArray &key);
};
