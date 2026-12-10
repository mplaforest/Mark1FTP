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

    // User-assigned via the Book Marks dialog - not sensitive, not required. Empty unless
    // the user has actually given this connection a name.
    QString alias;

    // Set via File > Servers - the remote directory navigated to right after connecting,
    // instead of "/". Not sensitive, not required; empty means "just use the root".
    QString defaultPath;

    // What the Quick Connect dropdown shows - the alias if one has been assigned,
    // otherwise the same "[FTP] user@host" form as always.
    QString label() const;
    // Always the literal "[FTP] user@host[:port]" form regardless of any assigned alias -
    // what Book Marks shows next to the alias field being edited, so the user can always
    // see which real connection they're naming.
    QString fullIdentifier() const;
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
    // Updates just one entry's alias in place, without the most-recent-first reordering
    // saveOrUpdate does - Book Marks shouldn't shuffle the Quick Connect dropdown's order
    // just because the user renamed something in the list.
    static void updateAlias(RemoteProtocol protocol, const QString &host, int port,
                             const QString &username, const QString &alias);
    // Finds the saved entry for this (protocol, host, port, username) identity, if any -
    // used on connect to decide whether this is a brand-new site (auto-save) or an
    // already-saved one (compare field-for-field before deciding whether to re-save at
    // all, and to preserve its existing alias if an update is needed).
    static bool findMatching(RemoteProtocol protocol, const QString &host, int port,
                              const QString &username, SavedLogin &out);
    static void remove(RemoteProtocol protocol, const QString &host, int port, const QString &username);

private:
    static void writeAll(const QVector<SavedLogin> &logins);
    static QString credentialsFilePath();
    // The AES key's own file (distinct from SavedLogin::keyFilePath, which is an SSH
    // private key path - unfortunate name proximity, different things).
    static QString encryptionKeyFilePath();
    static QByteArray loadOrCreateKey();
    static QString encryptPassword(const QString &plaintext, const QByteArray &key);
    static QString decryptPassword(const QString &encryptedBase64, const QByteArray &key);
};
