#pragma once

#include <QDateTime>
#include <QString>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

// One entry in a remote directory listing - mirrors the local filesystem's notion of a
// directory entry so RemoteEntryModel/LocalEntryModel can share column logic.
struct RemoteEntry {
    QString name;
    // For a symlink, this is the TARGET's type where that could actually be determined
    // (SFTP resolves it via a real stat call; FTP's classic LIST text has no equivalent, so
    // a symlink there is simply assumed navigable - see CurlFtpClient's parsers) - not the
    // symlink entry's own (always file-like) type. Navigation/icon logic should keep using
    // this; code that needs the raw "is this literally a symlink" fact (e.g. choosing the
    // right delete command) should check isSymlink instead.
    bool isDirectory = false;
    bool isSymlink = false;
    qint64 size = 0;
    QDateTime modified;
    QString permissions; // raw unix-style "rwxr-xr-x", or empty if the server/protocol
                          // doesn't report one (shown as "-" in the UI in that case).
};

// Reports cumulative bytes transferred for the ONE file currently being
// uploaded/downloaded (0..total size) - used to drive that file's own progress bar.
using TransferProgressCallback = std::function<void(qint64 transferred, qint64 total)>;

// The server's TLS certificate, as shown in the accept/deny prompt the first time an
// FTPS site is connected to. `fingerprint` is the trust key (SHA-256 over the cert's
// identifying fields) checked against CertificateTrustStore on every later connection -
// once accepted for a host, the prompt does not reappear unless the certificate changes.
struct CertificateInfo {
    QString subject;
    QString issuer;
    QString validFrom;
    QString validTo;
    QString fingerprint;
};

// Returns true to trust the certificate and proceed over FTPS, false to deny it (the
// connection then falls back to plain, unencrypted FTP instead of failing outright).
// Only ever invoked for a certificate connectTo() hasn't already seen trusted in
// CertificateTrustStore - a host already accepted once never re-prompts. The real
// implementation (MainWindow) shows a modal dialog and is only ever supplied for a
// connectTo() call running on the GUI thread; clone()'s internal reconnect doesn't pass
// one; it only matters if the server's cert changed since the main connection accepted
// it, which conservatively will not be invoked (defaults to deny before ever asked to
// handle this from the wrong thread).
using CertificateTrustCallback = std::function<bool(const CertificateInfo &)>;

// Everything needed to (re)establish one connection - a plain struct rather than more
// connectTo() parameters because clone() needs to replay the exact same credentials on a
// second connection, and because key-based auth needs two extra fields that plain FTP/FTPS
// never uses at all.
struct ConnectParams {
    QString host;
    int port = 21;
    QString username;

    // Password auth: just `password`, privateKeyPath left empty.
    // Key auth (SFTP only): privateKeyPath set; `password` is then reinterpreted as the
    // key's passphrase (empty if the key isn't encrypted) - FTP/FTPS has no concept of key
    // auth at all, so CurlFtpClient::connectTo rejects a non-empty privateKeyPath outright
    // rather than silently ignoring it.
    QString password;
    QString privateKeyPath;
};

// Common interface over FTP/FTPS (CurlFtpClient, via libcurl) and SFTP (Sftp2Client, via
// libssh2) - mirrors ExifBatchEditor's IRemoteFileClient (C#) so the rest of the app
// doesn't need to know which protocol it's talking to.
class IRemoteClient {
public:
    virtual ~IRemoteClient() = default;

    virtual bool connectTo(const ConnectParams &params, QString &error,
                            const CertificateTrustCallback &trustCallback = {}) = 0;
    virtual void disconnectFrom() = 0;

    // True once connected if the connection is actually encrypted - FTPS when the
    // certificate was trusted (see CertificateTrustCallback), always true for SFTP (SSH
    // is inherently encrypted), false for a plain unencrypted FTP connection.
    virtual bool isSecure() const = 0;

    virtual bool listDirectory(const QString &path, std::vector<RemoteEntry> &out,
                                QString &error) = 0;

    // cancelFlag, when non-null, is polled during the transfer; the implementation aborts
    // and returns false as soon as it turns true (TransferManager is the only caller that
    // ever passes one - it uses the SAME flag for both Pause and Stop, telling the two
    // apart afterwards from its own pause/stop state rather than from anything returned
    // here). Resume is automatic and needs no separate parameter: every call - fresh,
    // retried, or resumed after a pause - checks the remote file's own current size first
    // and continues from there, so the remote side is always the single source of truth
    // for how far a prior attempt got.
    virtual bool uploadFile(const QString &localPath, const QString &remoteDirectory,
                             const QString &remoteFileName,
                             const TransferProgressCallback &progress, QString &error,
                             const std::atomic<bool> *cancelFlag = nullptr) = 0;

    virtual bool downloadFile(const QString &remotePath, const QString &localPath,
                               const TransferProgressCallback &progress, QString &error,
                               const std::atomic<bool> *cancelFlag = nullptr) = 0;

    virtual bool deleteEntry(const QString &path, bool isDirectory, QString &error) = 0;
    virtual bool renameEntry(const QString &path, const QString &newName, QString &error) = 0;
    virtual bool createDirectory(const QString &path, QString &error) = 0;

    // Opens an ADDITIONAL, independently-connected client using the same credentials, so
    // multiple files can transfer over separate connections in parallel - neither curl
    // easy handles nor libssh2 sessions are safe to share across threads.
    virtual std::unique_ptr<IRemoteClient> clone(QString &error) = 0;
};

enum class RemoteProtocol { Ftp, Sftp };
