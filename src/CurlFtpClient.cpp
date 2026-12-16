#include "CurlFtpClient.h"
#include "AppSettings.h"
#include "CertificateTrustStore.h"

#include <QDate>
#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>
#include <QUrl>
#include <cstdio>

#include <openssl/evp.h>

namespace {

size_t writeToString(char *ptr, size_t size, size_t nmemb, void *userdata) {
    auto *out = static_cast<std::string *>(userdata);
    out->append(ptr, size * nmemb);
    return size * nmemb;
}

size_t writeToFile(char *ptr, size_t size, size_t nmemb, void *userdata) {
    auto *file = static_cast<FILE *>(userdata);
    return fwrite(ptr, size, nmemb, file);
}

size_t readFromFile(char *ptr, size_t size, size_t nmemb, void *userdata) {
    auto *file = static_cast<FILE *>(userdata);
    return fread(ptr, size, nmemb, file);
}

struct ProgressContext {
    const TransferProgressCallback *callback;
    const std::atomic<bool> *cancelFlag = nullptr;
    // Bytes already accounted for by a prior attempt (resume offset) - ulnow/dlnow only
    // count bytes moved by THIS attempt, so this is added back in to report the transfer's
    // true cumulative progress rather than resetting the bar to 0 on every resumed file.
    curl_off_t baseOffset = 0;
};

int progressCallback(void *clientp, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal,
                      curl_off_t ulnow) {
    auto *ctx = static_cast<ProgressContext *>(clientp);
    // A non-zero return aborts the transfer with CURLE_ABORTED_BY_CALLBACK - this is the
    // only way to interrupt a libcurl transfer already in flight, used by TransferManager
    // for both Pause and Stop (it tells the two apart afterwards from its own state, not
    // from anything returned here).
    if (ctx->cancelFlag && ctx->cancelFlag->load())
        return 1;
    // ctx->callback is a pointer to the uploadFile/downloadFile parameter, which is
    // always non-null - but the std::function IT POINTS TO can still be empty (a default-
    // constructed/nullptr TransferProgressCallback, as callers that don't care about
    // progress pass). Checking the pointer alone (as an earlier version of this code did)
    // meant an empty std::function's operator() got invoked anyway, throwing
    // std::bad_function_call - an exception escaping a C callback invoked by libcurl's
    // internal (non-C++-aware) event loop, which is undefined behavior and crashed
    // (STATUS_STACK_BUFFER_OVERRUN) rather than propagating cleanly. *ctx->callback checks
    // whether the function object itself actually holds a callable target.
    if (ctx->callback && *ctx->callback) {
        if (ultotal > 0)
            (*ctx->callback)(ctx->baseOffset + ulnow, ctx->baseOffset + ultotal);
        else if (dltotal > 0)
            (*ctx->callback)(ctx->baseOffset + dlnow, ctx->baseOffset + dltotal);
    }
    return 0;
}

// Parses one line of classic Unix "ls -l"-style LIST/SFTP output, e.g.
// "drwxr-xr-x 2 user group 4096 Jan 01 12:34 dirname" (recent - time instead of year) or
// "-rw-r--r-- 1 user group 1234 Jan 01  2023 filename.txt" (older - year instead of time).
// Returns false if the line doesn't look like a directory listing entry at all (blank
// lines, a leading "total N" line some servers emit, etc.) rather than throwing - callers
// should just skip lines this returns false for.
bool parseUnixListLine(const QString &line, RemoteEntry &entry) {
    static const QRegularExpression re(
        R"(^([\-dl])([rwxst\-]{9})\S*\s+\d+\s+\S+\s+\S+\s+(\d+)\s+(\w{3}\s+\d{1,2}\s+(?:\d{4}|\d{1,2}:\d{2}))\s+(.+)$)");
    auto match = re.match(line);
    if (!match.hasMatch())
        return false;

    // Classic LIST text has no clean way to ask "what does this symlink point to" without
    // an extra round trip per entry (no equivalent to SFTP's stat_ex) - so a symlink is
    // simply assumed navigable as a directory, which is what every real-world report of
    // "can't open this symlinked folder" actually wants. isSymlink is tracked separately so
    // deletion can still choose the right command regardless of this guess (see
    // RemoteBrowserWidget::doDelete).
    entry.isSymlink = match.captured(1) == "l";
    entry.isDirectory = match.captured(1) == "d" || entry.isSymlink;
    entry.permissions = match.captured(2);
    entry.size = match.captured(3).toLongLong();
    entry.name = match.captured(5);

    if (entry.name == "." || entry.name == "..")
        return false;
    // Symlinks appear as "name -> target" - keep just the name.
    int arrow = entry.name.indexOf(" -> ");
    if (arrow >= 0)
        entry.name = entry.name.left(arrow);

    QString dateStr = match.captured(4);
    QDateTime parsed = QDateTime::fromString(dateStr, "MMM d yyyy");
    if (!parsed.isValid()) {
        // "Mon D HH:MM" form omits the year - assume this year, then nudge back a year
        // if that would place it implausibly in the future (classic ls -l ambiguity).
        parsed = QDateTime::fromString(dateStr + ' ' + QString::number(QDate::currentDate().year()),
                                        "MMM d HH:mm yyyy");
        if (parsed.isValid() && parsed > QDateTime::currentDateTime().addDays(1))
            parsed = parsed.addYears(-1);
    }
    entry.modified = parsed;
    return true;
}

// Parses one MLSD (RFC 3659) entry line, e.g.
// "type=file;size=1234;modify=20231201120530;perm=adfr; filename.txt" - structured
// key=value facts separated by ';', the final segment (after the last ';') is the name.
bool parseMlsdLine(const QString &line, RemoteEntry &entry) {
    int sep = line.lastIndexOf(';');
    if (sep < 0)
        return false;

    QString facts = line.left(sep);
    QString name = line.mid(sep + 1).trimmed();
    if (name.isEmpty() || name == "." || name == "..")
        return false;

    entry.name = name;
    for (const QString &fact : facts.split(';', Qt::SkipEmptyParts)) {
        int eq = fact.indexOf('=');
        if (eq < 0)
            continue;
        QString key = fact.left(eq).trimmed().toLower();
        QString value = fact.mid(eq + 1).trimmed();
        if (key == "type") {
            QString typeValue = value.toLower();
            entry.isDirectory = (typeValue == "dir" || typeValue == "cdir" || typeValue == "pdir");
            // Most MLSD servers already resolve symlinks and just report "dir"/"file"
            // directly, but RFC 3659 also allows an unresolved "OS.unix=slink:<target>"
            // fact - handled the same way as the classic-LIST case above (assumed
            // navigable, since there's nothing here to resolve it against either).
            if (typeValue.startsWith("os.unix=slink")) {
                entry.isSymlink = true;
                entry.isDirectory = true;
            }
        } else if (key == "size")
            entry.size = value.toLongLong();
        else if (key == "modify")
            entry.modified = QDateTime::fromString(value, "yyyyMMddHHmmss");
        else if (key == "perm")
            entry.permissions = value;
    }
    return true;
}

} // namespace

CurlFtpClient::CurlFtpClient() = default;

CurlFtpClient::~CurlFtpClient() {
    disconnectFrom();
}

QString CurlFtpClient::baseUrl(const QString &path) const {
    QString p = path;
    if (!p.startsWith('/'))
        p = '/' + p;
    return QStringLiteral("ftp://%1:%2%3").arg(m_params.host).arg(m_params.port).arg(QUrl::toPercentEncoding(p, "/"));
}

void CurlFtpClient::applyCommonOptions() {
    curl_easy_setopt(m_curl, CURLOPT_USERNAME, m_params.username.toUtf8().constData());
    curl_easy_setopt(m_curl, CURLOPT_PASSWORD, m_params.password.toUtf8().constData());
    // Auto-negotiate FTPS: try TLS if the server offers it, continue in plain FTP if not -
    // "smart enough to recognize when FTPS is available" rather than a user-facing toggle.
    curl_easy_setopt(m_curl, CURLOPT_USE_SSL, (long)CURLUSESSL_TRY);
    // Verification is handled by our own accept/deny prompt + CertificateTrustStore
    // instead (see needsPlainReconnect) rather than libcurl's own CA-chain validation -
    // shared-hosting FTPS endpoints commonly present a certificate that's valid but
    // doesn't perfectly chain/match a single customer's domain by strict CA rules.
    curl_easy_setopt(m_curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(m_curl, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(m_curl, CURLOPT_CERTINFO, 1L);
    curl_easy_setopt(m_curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(m_curl, CURLOPT_FTP_USE_EPSV, 1L);
    curl_easy_setopt(m_curl, CURLOPT_NOSIGNAL, 1L);
}

bool CurlFtpClient::connectTo(const ConnectParams &params, QString &error,
                               const CertificateTrustCallback &trustCallback) {
    // FTP/FTPS has no concept of key-based auth at all (unlike SFTP) - reject rather than
    // silently falling back to password auth, so a misconfigured saved site fails loudly
    // instead of quietly authenticating with whatever happened to be in the password
    // field.
    if (!params.privateKeyPath.isEmpty()) {
        error = "SSH keys are only supported for SFTP connections, not FTP/FTPS.";
        return false;
    }

    m_params = params;
    m_params.port = params.port > 0 ? params.port : 21;
    m_isSecure = false;

    m_curl = curl_easy_init();
    if (!m_curl) {
        error = "Could not initialize libcurl.";
        return false;
    }
    applyCommonOptions();

    // Use a directory listing of the root as the connect/auth test, same idea as
    // ExifBatchEditor's RemoteNavigateAsync("/") right after a successful connect.
    std::vector<RemoteEntry> entries;
    if (!listDirectory("/", entries, error)) {
        curl_easy_cleanup(m_curl);
        m_curl = nullptr;
        return false;
    }

    // If the server offered a certificate that isn't trusted yet, trustCallback decides
    // whether to accept it (continue encrypted) or deny it (restart the connection as
    // plain FTP - an already-negotiated TLS control connection can't be downgraded in
    // place, so this means a full reconnect).
    if (needsPlainReconnect(trustCallback, params.host)) {
        curl_easy_cleanup(m_curl);
        m_curl = curl_easy_init();
        if (!m_curl) {
            error = "Could not initialize libcurl.";
            return false;
        }
        applyCommonOptions();
        curl_easy_setopt(m_curl, CURLOPT_USE_SSL, (long)CURLUSESSL_NONE);

        std::vector<RemoteEntry> plainEntries;
        if (!listDirectory("/", plainEntries, error)) {
            curl_easy_cleanup(m_curl);
            m_curl = nullptr;
            return false;
        }
    }

    return true;
}

bool CurlFtpClient::needsPlainReconnect(const CertificateTrustCallback &trustCallback,
                                         const QString &host) {
    struct curl_certinfo *certInfo = nullptr;
    curl_easy_getinfo(m_curl, CURLINFO_CERTINFO, &certInfo);

    if (!certInfo || certInfo->num_of_certs == 0) {
        // CURLUSESSL_TRY fell back to plain FTP because the server never offered TLS at
        // all - nothing to trust or deny.
        m_isSecure = false;
        return false;
    }

    // Index 0 is the leaf (server) certificate - the one whose identity actually matters
    // here, not any intermediate/root CA certs that might follow it in the chain.
    QMap<QString, QString> fields;
    for (struct curl_slist *entry = certInfo->certinfo[0]; entry; entry = entry->next) {
        QString line = QString::fromUtf8(entry->data);
        int colon = line.indexOf(':');
        if (colon > 0)
            fields[line.left(colon)] = line.mid(colon + 1);
    }

    CertificateInfo info;
    info.subject = fields.value("Subject");
    info.issuer = fields.value("Issuer");
    info.validFrom = fields.value("Start Date");
    info.validTo = fields.value("Expire Date");

    // Fingerprint: hash the full PEM text ("Cert", when the OpenSSL backend provides it)
    // for a true certificate fingerprint; fall back to hashing the identifying fields
    // together if that is not available - still changes if the certificate is ever
    // replaced, which is what actually matters for deciding whether to re-prompt.
    QByteArray fingerprintInput =
        fields.contains("Cert")
            ? fields.value("Cert").toUtf8()
            : (info.subject + '|' + info.issuer + '|' + info.validFrom + '|' + info.validTo)
                  .toUtf8();

    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned int hashLen = 0;
    EVP_Digest(fingerprintInput.constData(), (size_t)fingerprintInput.size(), hash, &hashLen,
               EVP_sha256(), nullptr);
    info.fingerprint =
        QString::fromLatin1(QByteArray(reinterpret_cast<char *>(hash), (int)hashLen).toHex(':').toUpper());

    if (CertificateTrustStore::isTrusted(host, info.fingerprint)) {
        m_isSecure = true;
        return false;
    }

    if (trustCallback && trustCallback(info)) {
        CertificateTrustStore::trust(host, info.fingerprint);
        m_isSecure = true;
        return false;
    }

    m_isSecure = false;
    return true;
}

void CurlFtpClient::disconnectFrom() {
    if (m_curl) {
        curl_easy_cleanup(m_curl);
        m_curl = nullptr;
    }
    m_isSecure = false;
}

bool CurlFtpClient::tryListMlsd(const QString &path, std::vector<RemoteEntry> &out) {
    std::string response;
    curl_easy_setopt(m_curl, CURLOPT_URL, baseUrl(path).toUtf8().constData());
    curl_easy_setopt(m_curl, CURLOPT_CUSTOMREQUEST, "MLSD");
    curl_easy_setopt(m_curl, CURLOPT_WRITEFUNCTION, writeToString);
    curl_easy_setopt(m_curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(m_curl, CURLOPT_UPLOAD, 0L);

    CURLcode res = curl_easy_perform(m_curl);
    curl_easy_setopt(m_curl, CURLOPT_CUSTOMREQUEST, nullptr);
    if (res != CURLE_OK)
        return false;

    out.clear();
    QString text = QString::fromUtf8(response.c_str(), (int)response.size());
    for (const QString &line : text.split(QRegularExpression("\r\n|\n"), Qt::SkipEmptyParts)) {
        RemoteEntry entry;
        if (parseMlsdLine(line, entry))
            out.push_back(entry);
    }
    return true;
}

bool CurlFtpClient::listWithListCommand(const QString &path, std::vector<RemoteEntry> &out,
                                         QString &error) {
    std::string response;
    QString url = baseUrl(path);
    if (!url.endsWith('/'))
        url += '/';
    curl_easy_setopt(m_curl, CURLOPT_URL, url.toUtf8().constData());
    curl_easy_setopt(m_curl, CURLOPT_CUSTOMREQUEST, nullptr);
    curl_easy_setopt(m_curl, CURLOPT_DIRLISTONLY, 0L);
    curl_easy_setopt(m_curl, CURLOPT_WRITEFUNCTION, writeToString);
    curl_easy_setopt(m_curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(m_curl, CURLOPT_UPLOAD, 0L);

    CURLcode res = curl_easy_perform(m_curl);
    if (res != CURLE_OK) {
        error = curl_easy_strerror(res);
        return false;
    }

    out.clear();
    QString text = QString::fromUtf8(response.c_str(), (int)response.size());
    for (const QString &line : text.split(QRegularExpression("\r\n|\n"), Qt::SkipEmptyParts)) {
        RemoteEntry entry;
        if (parseUnixListLine(line, entry))
            out.push_back(entry);
    }
    return true;
}

bool CurlFtpClient::listDirectory(const QString &path, std::vector<RemoteEntry> &out,
                                   QString &error) {
    if (!m_curl) {
        error = "Not connected.";
        return false;
    }
    // MLSD first (structured, reliable) - most modern FTP servers (vsftpd, Pure-FTPd,
    // ProFTPD) support it. Falls back to classic LIST + ls-l-style text parsing for
    // servers that don't.
    if (tryListMlsd(path, out))
        return true;
    return listWithListCommand(path, out, error);
}

curl_off_t CurlFtpClient::remoteFileSize(const QString &remotePath) {
    // A direct CURLOPT_NOBODY request against the file's own URL (libcurl's usual FTP
    // "HEAD" equivalent, via an implicit SIZE command) turned out to hang indefinitely
    // against the real test server for a file that doesn't exist yet - exactly the common
    // case here, since this runs before every fresh (non-resuming) upload too. Listing the
    // containing directory instead reuses the MLSD/LIST machinery already proven reliable
    // elsewhere in this file (listDirectory), at the cost of one slightly heavier call.
    int lastSlash = remotePath.lastIndexOf('/');
    QString dir = lastSlash <= 0 ? QString("/") : remotePath.left(lastSlash);
    QString name = remotePath.mid(lastSlash + 1);

    std::vector<RemoteEntry> entries;
    QString error;
    if (!listDirectory(dir, entries, error))
        return 0;
    for (const RemoteEntry &entry : entries) {
        if (!entry.isDirectory && entry.name == name)
            return (curl_off_t)entry.size;
    }
    return 0;
}

bool CurlFtpClient::uploadFile(const QString &localPath, const QString &remoteDirectory,
                                const QString &remoteFileName,
                                const TransferProgressCallback &progress, QString &error,
                                const std::atomic<bool> *cancelFlag) {
    if (!m_curl) {
        error = "Not connected.";
        return false;
    }

    FILE *file = fopen(localPath.toUtf8().constData(), "rb");
    if (!file) {
        error = "Could not open local file: " + localPath;
        return false;
    }

    fseek(file, 0, SEEK_END);
    long fileSize = ftell(file);
    fseek(file, 0, SEEK_SET);

    QString dir = remoteDirectory;
    if (!dir.endsWith('/'))
        dir += '/';
    QString remotePath = dir + remoteFileName;

    // Resume support: if a prior attempt already wrote part of this file, continue from
    // there instead of restarting at byte 0 - the remote file's own current size is the
    // only source of truth for how far that attempt got, so no local bookkeeping is kept
    // between attempts.
    curl_off_t resumeOffset = remoteFileSize(remotePath);
    if (resumeOffset > (curl_off_t)fileSize)
        resumeOffset = 0; // remote is somehow bigger than local - can't trust it, start over
    if (resumeOffset == (curl_off_t)fileSize) {
        fclose(file);
        if (progress)
            progress(fileSize, fileSize);
        return true;
    }
    fseek(file, (long)resumeOffset, SEEK_SET);

    ProgressContext ctx{&progress, cancelFlag, resumeOffset};

    bool ascii = AppSettings::shouldTransferAsAscii(remoteFileName);
    curl_off_t uploadLimit = AppSettings::speedLimitEnabled()
                                  ? (curl_off_t)AppSettings::uploadLimitKiBs() * 1024
                                  : 0;

    curl_easy_setopt(m_curl, CURLOPT_URL, baseUrl(remotePath).toUtf8().constData());
    curl_easy_setopt(m_curl, CURLOPT_CUSTOMREQUEST, nullptr);
    curl_easy_setopt(m_curl, CURLOPT_UPLOAD, 1L);
    // APPE instead of STOR when resuming - the data we send starts at resumeOffset (the
    // local read position was just seeked to match), so the server simply needs to tack it
    // onto what it already has rather than overwriting from byte 0.
    curl_easy_setopt(m_curl, CURLOPT_APPEND, resumeOffset > 0 ? 1L : 0L);
    curl_easy_setopt(m_curl, CURLOPT_TRANSFERTEXT, ascii ? 1L : 0L);
    curl_easy_setopt(m_curl, CURLOPT_MAX_SEND_SPEED_LARGE, uploadLimit);
    curl_easy_setopt(m_curl, CURLOPT_FTP_CREATE_MISSING_DIRS, (long)CURLFTP_CREATE_DIR);
    curl_easy_setopt(m_curl, CURLOPT_READFUNCTION, readFromFile);
    curl_easy_setopt(m_curl, CURLOPT_READDATA, file);
    curl_easy_setopt(m_curl, CURLOPT_INFILESIZE_LARGE, (curl_off_t)fileSize - resumeOffset);
    curl_easy_setopt(m_curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(m_curl, CURLOPT_XFERINFOFUNCTION, progressCallback);
    curl_easy_setopt(m_curl, CURLOPT_XFERINFODATA, &ctx);

    CURLcode res = curl_easy_perform(m_curl);
    fclose(file);

    curl_easy_setopt(m_curl, CURLOPT_UPLOAD, 0L);
    curl_easy_setopt(m_curl, CURLOPT_APPEND, 0L);
    curl_easy_setopt(m_curl, CURLOPT_NOPROGRESS, 1L);
    curl_easy_setopt(m_curl, CURLOPT_FTP_CREATE_MISSING_DIRS, (long)CURLFTP_CREATE_DIR_NONE);
    curl_easy_setopt(m_curl, CURLOPT_TRANSFERTEXT, 0L);
    curl_easy_setopt(m_curl, CURLOPT_MAX_SEND_SPEED_LARGE, (curl_off_t)0);

    if (res != CURLE_OK) {
        error = curl_easy_strerror(res);
        return false;
    }
    return true;
}

bool CurlFtpClient::downloadFile(const QString &remotePath, const QString &localPath,
                                  const TransferProgressCallback &progress, QString &error,
                                  const std::atomic<bool> *cancelFlag) {
    if (!m_curl) {
        error = "Not connected.";
        return false;
    }

    // Resume support: a partial local file from a prior attempt is continued from its own
    // current size rather than re-downloaded from scratch - mirrors uploadFile's use of the
    // REMOTE size as the source of truth, just on the other end of the transfer.
    curl_off_t remoteSize = remoteFileSize(remotePath);
    curl_off_t resumeOffset = 0;
    QFileInfo existingInfo(localPath);
    if (existingInfo.exists()) {
        curl_off_t localSize = (curl_off_t)existingInfo.size();
        if (remoteSize > 0 && localSize >= remoteSize) {
            if (progress)
                progress(remoteSize, remoteSize);
            return true;
        }
        resumeOffset = localSize;
    }

    FILE *file = fopen(localPath.toUtf8().constData(), resumeOffset > 0 ? "ab" : "wb");
    if (!file) {
        error = "Could not create local file: " + localPath;
        return false;
    }

    ProgressContext ctx{&progress, cancelFlag, resumeOffset};

    bool ascii = AppSettings::shouldTransferAsAscii(QFileInfo(remotePath).fileName());
    curl_off_t downloadLimit = AppSettings::speedLimitEnabled()
                                    ? (curl_off_t)AppSettings::downloadLimitKiBs() * 1024
                                    : 0;

    curl_easy_setopt(m_curl, CURLOPT_URL, baseUrl(remotePath).toUtf8().constData());
    curl_easy_setopt(m_curl, CURLOPT_CUSTOMREQUEST, nullptr);
    curl_easy_setopt(m_curl, CURLOPT_UPLOAD, 0L);
    curl_easy_setopt(m_curl, CURLOPT_RESUME_FROM_LARGE, resumeOffset);
    curl_easy_setopt(m_curl, CURLOPT_TRANSFERTEXT, ascii ? 1L : 0L);
    curl_easy_setopt(m_curl, CURLOPT_MAX_RECV_SPEED_LARGE, downloadLimit);
    curl_easy_setopt(m_curl, CURLOPT_WRITEFUNCTION, writeToFile);
    curl_easy_setopt(m_curl, CURLOPT_WRITEDATA, file);
    curl_easy_setopt(m_curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(m_curl, CURLOPT_XFERINFOFUNCTION, progressCallback);
    curl_easy_setopt(m_curl, CURLOPT_XFERINFODATA, &ctx);

    CURLcode res = curl_easy_perform(m_curl);
    fclose(file);
    curl_easy_setopt(m_curl, CURLOPT_RESUME_FROM_LARGE, (curl_off_t)0);
    curl_easy_setopt(m_curl, CURLOPT_NOPROGRESS, 1L);
    curl_easy_setopt(m_curl, CURLOPT_TRANSFERTEXT, 0L);
    curl_easy_setopt(m_curl, CURLOPT_MAX_RECV_SPEED_LARGE, (curl_off_t)0);

    if (res != CURLE_OK) {
        error = curl_easy_strerror(res);
        return false;
    }
    return true;
}

bool CurlFtpClient::runQuoteCommands(const QStringList &commands, QString &error) {
    struct curl_slist *list = nullptr;
    for (const QString &cmd : commands)
        list = curl_slist_append(list, cmd.toUtf8().constData());

    std::string response;
    curl_easy_setopt(m_curl, CURLOPT_URL, baseUrl("/").toUtf8().constData());
    curl_easy_setopt(m_curl, CURLOPT_CUSTOMREQUEST, nullptr);
    curl_easy_setopt(m_curl, CURLOPT_UPLOAD, 0L);
    curl_easy_setopt(m_curl, CURLOPT_NOBODY, 1L);
    curl_easy_setopt(m_curl, CURLOPT_QUOTE, list);
    curl_easy_setopt(m_curl, CURLOPT_WRITEFUNCTION, writeToString);
    curl_easy_setopt(m_curl, CURLOPT_WRITEDATA, &response);

    CURLcode res = curl_easy_perform(m_curl);

    curl_easy_setopt(m_curl, CURLOPT_QUOTE, nullptr);
    curl_easy_setopt(m_curl, CURLOPT_NOBODY, 0L);
    curl_slist_free_all(list);

    if (res != CURLE_OK) {
        error = curl_easy_strerror(res);
        return false;
    }
    return true;
}

bool CurlFtpClient::deleteEntry(const QString &path, bool isDirectory, QString &error) {
    if (!m_curl) {
        error = "Not connected.";
        return false;
    }
    QString cmd = (isDirectory ? "RMD " : "DELE ") + path;
    return runQuoteCommands({cmd}, error);
}

bool CurlFtpClient::renameEntry(const QString &path, const QString &newName, QString &error) {
    if (!m_curl) {
        error = "Not connected.";
        return false;
    }
    int lastSlash = path.lastIndexOf('/');
    QString dir = lastSlash <= 0 ? QString() : path.left(lastSlash);
    QString newPath = dir + '/' + newName;
    return runQuoteCommands({"RNFR " + path, "RNTO " + newPath}, error);
}

bool CurlFtpClient::createDirectory(const QString &path, QString &error) {
    if (!m_curl) {
        error = "Not connected.";
        return false;
    }
    return runQuoteCommands({"MKD " + path}, error);
}

std::unique_ptr<IRemoteClient> CurlFtpClient::clone(QString &error) {
    auto other = std::make_unique<CurlFtpClient>();
    if (!other->connectTo(m_params, error))
        return nullptr;
    return other;
}
