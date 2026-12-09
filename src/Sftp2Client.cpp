#include "Sftp2Client.h"
#include "AppSettings.h"
#include "SpeedLimiter.h"

#include <QFileInfo>
#include <cstdio>

namespace {

QString formatUnixPermissions(unsigned long mode) {
    auto bit = [mode](unsigned long mask, char c) { return (mode & mask) ? c : '-'; };
    QString perms;
    perms += bit(0400, 'r');
    perms += bit(0200, 'w');
    perms += bit(0100, 'x');
    perms += bit(0040, 'r');
    perms += bit(0020, 'w');
    perms += bit(0010, 'x');
    perms += bit(0004, 'r');
    perms += bit(0002, 'w');
    perms += bit(0001, 'x');
    return perms;
}

} // namespace

Sftp2Client::Sftp2Client() {
    libssh2_init(0);
}

Sftp2Client::~Sftp2Client() {
    disconnectFrom();
}

QString Sftp2Client::lastSessionError() const {
    char *msg = nullptr;
    int len = 0;
    libssh2_session_last_error(m_session, &msg, &len, 0);
    return msg ? QString::fromUtf8(msg, len) : QStringLiteral("Unknown SSH error");
}

QString Sftp2Client::lastSftpError() const {
    unsigned long code = libssh2_sftp_last_error(m_sftp);
    return QStringLiteral("SFTP error code %1").arg(code);
}

bool Sftp2Client::connectTo(const ConnectParams &params, QString &error,
                             const CertificateTrustCallback &) {
    m_params = params;
    m_params.port = params.port > 0 ? params.port : 22;

    m_socket.connectToHost(params.host, (quint16)m_params.port);
    if (!m_socket.waitForConnected(15000)) {
        error = "Could not connect: " + m_socket.errorString();
        return false;
    }

    m_session = libssh2_session_init();
    if (!m_session) {
        error = "Could not initialize SSH session.";
        return false;
    }
    libssh2_session_set_blocking(m_session, 1);

    if (libssh2_session_handshake(m_session, (libssh2_socket_t)m_socket.socketDescriptor()) != 0) {
        error = "SSH handshake failed: " + lastSessionError();
        return false;
    }

    QByteArray userUtf8 = params.username.toUtf8();
    if (params.privateKeyPath.isEmpty()) {
        QByteArray passUtf8 = params.password.toUtf8();
        if (libssh2_userauth_password(m_session, userUtf8.constData(), passUtf8.constData()) != 0) {
            error = "Authentication failed: " + lastSessionError();
            return false;
        }
    } else {
        // `password` doubles as the key's passphrase in key-auth mode (empty if the key
        // isn't encrypted) - see ConnectParams's comment. The public-key half is optional
        // for libssh2 (passing nullptr lets it derive one from the private key for most
        // modern formats), but a sibling "<path>.pub" is used when present since some
        // older key formats/libssh2 builds need it explicitly.
        QByteArray privKeyUtf8 = params.privateKeyPath.toUtf8();
        QString pubKeyPath = params.privateKeyPath + ".pub";
        QByteArray pubKeyUtf8 = pubKeyPath.toUtf8();
        const char *pubKeyArg = QFileInfo::exists(pubKeyPath) ? pubKeyUtf8.constData() : nullptr;
        QByteArray passphraseUtf8 = params.password.toUtf8();

        if (libssh2_userauth_publickey_fromfile(m_session, userUtf8.constData(), pubKeyArg,
                                                 privKeyUtf8.constData(),
                                                 passphraseUtf8.constData()) != 0) {
            error = "Key authentication failed: " + lastSessionError();
            return false;
        }
    }

    m_sftp = libssh2_sftp_init(m_session);
    if (!m_sftp) {
        error = "Could not start SFTP subsystem: " + lastSessionError();
        return false;
    }

    return true;
}

void Sftp2Client::disconnectFrom() {
    if (m_sftp) {
        libssh2_sftp_shutdown(m_sftp);
        m_sftp = nullptr;
    }
    if (m_session) {
        libssh2_session_disconnect(m_session, "Done");
        libssh2_session_free(m_session);
        m_session = nullptr;
    }
    if (m_socket.state() != QAbstractSocket::UnconnectedState) {
        m_socket.disconnectFromHost();
    }
}

bool Sftp2Client::listDirectory(const QString &path, std::vector<RemoteEntry> &out,
                                 QString &error) {
    if (!m_sftp) {
        error = "Not connected.";
        return false;
    }

    QByteArray pathUtf8 = path.toUtf8();
    LIBSSH2_SFTP_HANDLE *handle = libssh2_sftp_opendir(m_sftp, pathUtf8.constData());
    if (!handle) {
        error = "Could not open directory: " + lastSftpError();
        return false;
    }

    out.clear();
    char nameBuf[1024];
    LIBSSH2_SFTP_ATTRIBUTES attrs;
    int rc;
    while ((rc = libssh2_sftp_readdir(handle, nameBuf, sizeof(nameBuf), &attrs)) > 0) {
        QString name = QString::fromUtf8(nameBuf, rc);
        if (name == "." || name == "..")
            continue;

        RemoteEntry entry;
        entry.name = name;
        entry.isDirectory = LIBSSH2_SFTP_S_ISDIR(attrs.permissions);
        entry.isSymlink = LIBSSH2_SFTP_S_ISLNK(attrs.permissions);
        if (entry.isSymlink) {
            // libssh2_sftp_readdir's attributes are always an lstat (never follows links),
            // so a symlinked directory would otherwise look like a plain file and be
            // impossible to navigate into - resolve it for real via a dereferencing stat,
            // rather than guessing the way the FTP side has to (no equivalent API there).
            QString fullPath = path.endsWith('/') ? path + name : path + '/' + name;
            QByteArray fullPathUtf8 = fullPath.toUtf8();
            LIBSSH2_SFTP_ATTRIBUTES resolved;
            if (libssh2_sftp_stat_ex(m_sftp, fullPathUtf8.constData(), (unsigned int)fullPathUtf8.size(),
                                      LIBSSH2_SFTP_STAT, &resolved) == 0)
                entry.isDirectory = LIBSSH2_SFTP_S_ISDIR(resolved.permissions);
            // else: leaves isDirectory false - the safe default for a dangling symlink
            // that can't be resolved at all.
        }
        entry.size = (attrs.flags & LIBSSH2_SFTP_ATTR_SIZE) ? (qint64)attrs.filesize : 0;
        if (attrs.flags & LIBSSH2_SFTP_ATTR_ACMODTIME)
            entry.modified = QDateTime::fromSecsSinceEpoch((qint64)attrs.mtime);
        if (attrs.flags & LIBSSH2_SFTP_ATTR_PERMISSIONS)
            entry.permissions = formatUnixPermissions(attrs.permissions);
        out.push_back(entry);
    }

    libssh2_sftp_closedir(handle);
    return true;
}

bool Sftp2Client::uploadFile(const QString &localPath, const QString &remoteDirectory,
                              const QString &remoteFileName,
                              const TransferProgressCallback &progress, QString &error) {
    if (!m_sftp) {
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
    QByteArray remotePathUtf8 = (dir + remoteFileName).toUtf8();

    LIBSSH2_SFTP_HANDLE *handle = libssh2_sftp_open(
        m_sftp, remotePathUtf8.constData(),
        LIBSSH2_FXF_WRITE | LIBSSH2_FXF_CREAT | LIBSSH2_FXF_TRUNC, 0644);
    if (!handle) {
        fclose(file);
        error = "Could not create remote file: " + lastSftpError();
        return false;
    }

    SpeedLimiter limiter(AppSettings::speedLimitEnabled() ? (qint64)AppSettings::uploadLimitKiBs() * 1024 : 0);

    char buffer[32768];
    size_t total = 0;
    size_t n;
    bool ok = true;
    while ((n = fread(buffer, 1, sizeof(buffer), file)) > 0) {
        char *p = buffer;
        size_t remaining = n;
        while (remaining > 0) {
            ssize_t written = libssh2_sftp_write(handle, p, remaining);
            if (written < 0) {
                error = "Write failed: " + lastSftpError();
                ok = false;
                break;
            }
            limiter.throttle(written);
            p += written;
            remaining -= (size_t)written;
        }
        if (!ok)
            break;
        total += n;
        if (progress)
            progress((qint64)total, (qint64)fileSize);
    }

    libssh2_sftp_close(handle);
    fclose(file);
    return ok;
}

bool Sftp2Client::downloadFile(const QString &remotePath, const QString &localPath,
                                const TransferProgressCallback &progress, QString &error) {
    if (!m_sftp) {
        error = "Not connected.";
        return false;
    }

    QByteArray remotePathUtf8 = remotePath.toUtf8();
    LIBSSH2_SFTP_ATTRIBUTES attrs{};
    libssh2_sftp_stat(m_sftp, remotePathUtf8.constData(), &attrs);
    qint64 totalSize = (attrs.flags & LIBSSH2_SFTP_ATTR_SIZE) ? (qint64)attrs.filesize : 0;

    LIBSSH2_SFTP_HANDLE *handle =
        libssh2_sftp_open(m_sftp, remotePathUtf8.constData(), LIBSSH2_FXF_READ, 0);
    if (!handle) {
        error = "Could not open remote file: " + lastSftpError();
        return false;
    }

    FILE *file = fopen(localPath.toUtf8().constData(), "wb");
    if (!file) {
        libssh2_sftp_close(handle);
        error = "Could not create local file: " + localPath;
        return false;
    }

    SpeedLimiter limiter(AppSettings::speedLimitEnabled() ? (qint64)AppSettings::downloadLimitKiBs() * 1024 : 0);

    char buffer[32768];
    ssize_t n;
    qint64 total = 0;
    bool ok = true;
    while ((n = libssh2_sftp_read(handle, buffer, sizeof(buffer))) > 0) {
        if (fwrite(buffer, 1, (size_t)n, file) != (size_t)n) {
            error = "Could not write local file.";
            ok = false;
            break;
        }
        limiter.throttle(n);
        total += n;
        if (progress)
            progress(total, totalSize);
    }
    if (n < 0) {
        error = "Read failed: " + lastSftpError();
        ok = false;
    }

    fclose(file);
    libssh2_sftp_close(handle);
    return ok;
}

bool Sftp2Client::deleteEntry(const QString &path, bool isDirectory, QString &error) {
    if (!m_sftp) {
        error = "Not connected.";
        return false;
    }
    QByteArray pathUtf8 = path.toUtf8();
    int rc = isDirectory ? libssh2_sftp_rmdir(m_sftp, pathUtf8.constData())
                          : libssh2_sftp_unlink(m_sftp, pathUtf8.constData());
    if (rc != 0) {
        error = "Delete failed: " + lastSftpError();
        return false;
    }
    return true;
}

bool Sftp2Client::renameEntry(const QString &path, const QString &newName, QString &error) {
    if (!m_sftp) {
        error = "Not connected.";
        return false;
    }
    int lastSlash = path.lastIndexOf('/');
    QString dir = lastSlash <= 0 ? QString() : path.left(lastSlash);
    QString newPath = dir + '/' + newName;

    QByteArray fromUtf8 = path.toUtf8();
    QByteArray toUtf8 = newPath.toUtf8();
    if (libssh2_sftp_rename(m_sftp, fromUtf8.constData(), toUtf8.constData()) != 0) {
        error = "Rename failed: " + lastSftpError();
        return false;
    }
    return true;
}

bool Sftp2Client::createDirectory(const QString &path, QString &error) {
    if (!m_sftp) {
        error = "Not connected.";
        return false;
    }
    QByteArray pathUtf8 = path.toUtf8();
    if (libssh2_sftp_mkdir(m_sftp, pathUtf8.constData(), 0755) != 0) {
        error = "Create folder failed: " + lastSftpError();
        return false;
    }
    return true;
}

std::unique_ptr<IRemoteClient> Sftp2Client::clone(QString &error) {
    auto other = std::make_unique<Sftp2Client>();
    if (!other->connectTo(m_params, error))
        return nullptr;
    return other;
}
