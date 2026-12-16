#pragma once

#include "RemoteClient.h"

#include <curl/curl.h>

// FTP/FTPS client built on libcurl. FTPS is auto-negotiated (CURLUSESSL_TRY - use TLS if
// the server offers it, fall back to plain FTP otherwise) rather than a user-facing
// toggle, mirroring ExifBatchEditor's FluentFTP AutoConnect() behavior. Whether the server's
// certificate is actually trusted (vs. falling back to plain FTP) goes through
// CertificateTrustCallback/CertificateTrustStore - see connectTo(). Directory listing
// prefers MLSD (RFC 3659 - structured, machine-parsable) and falls back to parsing classic
// Unix "ls -l"-style LIST output for servers that don't support MLSD.
class CurlFtpClient : public IRemoteClient {
public:
    CurlFtpClient();
    ~CurlFtpClient() override;

    bool connectTo(const ConnectParams &params, QString &error,
                   const CertificateTrustCallback &trustCallback = {}) override;
    void disconnectFrom() override;
    bool isSecure() const override { return m_isSecure; }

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
    QString baseUrl(const QString &path) const;
    void applyCommonOptions();
    bool runQuoteCommands(const QStringList &commands, QString &error);
    bool tryListMlsd(const QString &path, std::vector<RemoteEntry> &out);
    bool listWithListCommand(const QString &path, std::vector<RemoteEntry> &out, QString &error);

    // Queries the remote file's current size via a bodyless request (FTP's SIZE command,
    // implicitly issued by libcurl for CURLOPT_NOBODY on an FTP URL) - the resume-offset
    // detection used by both uploadFile (does a partial remote file already exist?) and
    // downloadFile (how big is the whole thing, to tell "local copy already complete" from
    // "local copy is a genuine partial"). Returns 0 if the file doesn't exist or the size
    // couldn't be determined, never a negative number.
    curl_off_t remoteFileSize(const QString &remotePath);

    // Inspects the connection just established by applyCommonOptions()+a directory
    // listing - CURLUSESSL_TRY means plain FTP (no certificate at all) is a legitimate
    // outcome, not an error. Sets m_isSecure as a side effect. Returns true if the
    // CURRENT connection must be torn down and reconnected as plain FTP instead (the
    // certificate was untrusted and trustCallback denied it) - false means the existing
    // connection can be used as-is, whether that's because it's already trusted/just-
    // accepted, or because there was no certificate to evaluate in the first place.
    bool needsPlainReconnect(const CertificateTrustCallback &trustCallback, const QString &host);

    CURL *m_curl = nullptr;
    ConnectParams m_params;
    bool m_isSecure = false;
};
