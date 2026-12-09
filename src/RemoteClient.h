#pragma once

#include <QDateTime>
#include <QString>
#include <functional>
#include <memory>
#include <vector>

// One entry in a remote directory listing - mirrors the local filesystem's notion of a
// directory entry so RemoteEntryModel/LocalEntryModel can share column logic.
struct RemoteEntry {
    QString name;
    bool isDirectory = false;
    qint64 size = 0;
    QDateTime modified;
    QString permissions; // raw unix-style "rwxr-xr-x", or empty if the server/protocol
                          // doesn't report one (shown as "-" in the UI in that case).
};

// Reports cumulative bytes transferred for the ONE file currently being
// uploaded/downloaded (0..total size) - used to drive that file's own progress bar.
using TransferProgressCallback = std::function<void(qint64 transferred, qint64 total)>;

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

    virtual bool connectTo(const ConnectParams &params, QString &error) = 0;
    virtual void disconnectFrom() = 0;

    virtual bool listDirectory(const QString &path, std::vector<RemoteEntry> &out,
                                QString &error) = 0;

    virtual bool uploadFile(const QString &localPath, const QString &remoteDirectory,
                             const QString &remoteFileName,
                             const TransferProgressCallback &progress, QString &error) = 0;

    virtual bool downloadFile(const QString &remotePath, const QString &localPath,
                               const TransferProgressCallback &progress, QString &error) = 0;

    virtual bool deleteEntry(const QString &path, bool isDirectory, QString &error) = 0;
    virtual bool renameEntry(const QString &path, const QString &newName, QString &error) = 0;
    virtual bool createDirectory(const QString &path, QString &error) = 0;

    // Opens an ADDITIONAL, independently-connected client using the same credentials, so
    // multiple files can transfer over separate connections in parallel - neither curl
    // easy handles nor libssh2 sessions are safe to share across threads.
    virtual std::unique_ptr<IRemoteClient> clone(QString &error) = 0;
};

enum class RemoteProtocol { Ftp, Sftp };
