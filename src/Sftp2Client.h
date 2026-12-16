#pragma once

#include "RemoteClient.h"

#include <QTcpSocket>
#include <libssh2.h>
#include <libssh2_sftp.h>

// SFTP client built on libssh2 - structured directory-entry attributes (size/mtime/perm)
// straight from the protocol, no text-listing parsing needed (unlike the FTP side's
// LIST-command fallback). A QTcpSocket does the actual TCP connect (so we don't need to
// hand-roll cross-platform raw socket setup) and hands its native descriptor to libssh2
// once connected.
class Sftp2Client : public IRemoteClient {
public:
    Sftp2Client();
    ~Sftp2Client() override;

    bool connectTo(const ConnectParams &params, QString &error,
                   const CertificateTrustCallback &trustCallback = {}) override;
    void disconnectFrom() override;
    // SSH is inherently encrypted - there's no "plain SFTP" to fall back to, so this is
    // unconditionally true once connected (trustCallback is accepted but ignored; FTPS-
    // style certificate trust doesn't apply here - SSH host-key verification is a
    // related but separate concern, not yet implemented).
    bool isSecure() const override { return true; }

    bool listDirectory(const QString &path, std::vector<RemoteEntry> &out,
                        QString &error) override;

    bool uploadFile(const QString &localPath, const QString &remoteDirectory,
                     const QString &remoteFileName, const TransferProgressCallback &progress,
                     QString &error, const std::atomic<bool> *cancelFlag = nullptr) override;

    bool downloadFile(const QString &remotePath, const QString &localPath,
                       const TransferProgressCallback &progress, QString &error,
                       const std::atomic<bool> *cancelFlag = nullptr) override;

    bool deleteEntry(const QString &path, bool isDirectory, QString &error) override;
    bool renameEntry(const QString &path, const QString &newName, QString &error) override;
    bool createDirectory(const QString &path, QString &error) override;

    std::unique_ptr<IRemoteClient> clone(QString &error) override;

private:
    QString lastSftpError() const;
    QString lastSessionError() const;

    QTcpSocket m_socket;
    LIBSSH2_SESSION *m_session = nullptr;
    LIBSSH2_SFTP *m_sftp = nullptr;
    ConnectParams m_params;
};
