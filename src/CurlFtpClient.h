#pragma once

#include "RemoteClient.h"

#include <curl/curl.h>

// FTP/FTPS client built on libcurl. FTPS is auto-negotiated (CURLUSESSL_TRY - use TLS if
// the server offers it, fall back to plain FTP otherwise) rather than a user-facing
// toggle, mirroring ExifBatchEditor's FluentFTP AutoConnect() behavior. Directory listing
// prefers MLSD (RFC 3659 - structured, machine-parsable) and falls back to parsing classic
// Unix "ls -l"-style LIST output for servers that don't support MLSD.
class CurlFtpClient : public IRemoteClient {
public:
    CurlFtpClient();
    ~CurlFtpClient() override;

    bool connectTo(const QString &host, int port, const QString &username,
                   const QString &password, QString &error) override;
    void disconnectFrom() override;

    bool listDirectory(const QString &path, std::vector<RemoteEntry> &out,
                        QString &error) override;

    bool uploadFile(const QString &localPath, const QString &remoteDirectory,
                     const QString &remoteFileName, const TransferProgressCallback &progress,
                     QString &error) override;

    bool downloadFile(const QString &remotePath, const QString &localPath,
                       const TransferProgressCallback &progress, QString &error) override;

    bool deleteEntry(const QString &path, bool isDirectory, QString &error) override;
    bool renameEntry(const QString &path, const QString &newName, QString &error) override;
    bool createDirectory(const QString &path, QString &error) override;

    std::unique_ptr<IRemoteClient> clone(QString &error) override;

private:
    QString baseUrl(const QString &path) const;
    void applyCommonOptions();
    bool runQuoteCommands(const QStringList &commands, QString &error);
    bool tryListMlsd(const QString &path, std::vector<RemoteEntry> &out);
    bool listWithListCommand(const QString &path, std::vector<RemoteEntry> &out, QString &error);

    CURL *m_curl = nullptr;
    QString m_host;
    int m_port = 21;
    QString m_username;
    QString m_password;
};
