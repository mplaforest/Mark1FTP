#include "CredentialStore.h"

#include <algorithm>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QStandardPaths>

#include <openssl/evp.h>
#include <openssl/rand.h>

QString SavedLogin::fullIdentifier() const {
    QString proto = protocol == RemoteProtocol::Sftp ? "SFTP" : "FTP";
    return QString("[%1] %2@%3").arg(proto, username, host);
}

QString SavedLogin::label() const {
    return alias.isEmpty() ? fullIdentifier() : alias;
}

namespace {
constexpr int kKeyBytes = 32; // AES-256
constexpr int kIvBytes = 16;

QString appDataDir() {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir;
}
} // namespace

QString CredentialStore::credentialsFilePath() {
    return appDataDir() + "/credentials.json";
}

QString CredentialStore::encryptionKeyFilePath() {
    return appDataDir() + "/mark1ftp.key";
}

QByteArray CredentialStore::loadOrCreateKey() {
    QFile file(encryptionKeyFilePath());
    if (file.open(QIODevice::ReadOnly)) {
        QByteArray key = file.readAll();
        if (key.size() == kKeyBytes)
            return key;
    }

    QByteArray key(kKeyBytes, Qt::Uninitialized);
    RAND_bytes(reinterpret_cast<unsigned char *>(key.data()), kKeyBytes);

    QFile out(encryptionKeyFilePath());
    if (out.open(QIODevice::WriteOnly))
        out.write(key);
    return key;
}

QString CredentialStore::encryptPassword(const QString &plaintext, const QByteArray &key) {
    QByteArray iv(kIvBytes, Qt::Uninitialized);
    RAND_bytes(reinterpret_cast<unsigned char *>(iv.data()), kIvBytes);

    QByteArray input = plaintext.toUtf8();
    QByteArray output(input.size() + EVP_MAX_BLOCK_LENGTH, Qt::Uninitialized);
    int outLen = 0, finalLen = 0;

    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    EVP_EncryptInit_ex(ctx, EVP_aes_256_cbc(), nullptr,
                        reinterpret_cast<const unsigned char *>(key.constData()),
                        reinterpret_cast<const unsigned char *>(iv.constData()));
    EVP_EncryptUpdate(ctx, reinterpret_cast<unsigned char *>(output.data()), &outLen,
                       reinterpret_cast<const unsigned char *>(input.constData()), input.size());
    EVP_EncryptFinal_ex(ctx, reinterpret_cast<unsigned char *>(output.data()) + outLen, &finalLen);
    EVP_CIPHER_CTX_free(ctx);

    output.resize(outLen + finalLen);
    return (iv + output).toBase64();
}

QString CredentialStore::decryptPassword(const QString &encryptedBase64, const QByteArray &key) {
    QByteArray combined = QByteArray::fromBase64(encryptedBase64.toUtf8());
    if (combined.size() <= kIvBytes)
        return {};

    QByteArray iv = combined.left(kIvBytes);
    QByteArray cipherText = combined.mid(kIvBytes);
    QByteArray output(cipherText.size() + EVP_MAX_BLOCK_LENGTH, Qt::Uninitialized);
    int outLen = 0, finalLen = 0;

    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    EVP_DecryptInit_ex(ctx, EVP_aes_256_cbc(), nullptr,
                        reinterpret_cast<const unsigned char *>(key.constData()),
                        reinterpret_cast<const unsigned char *>(iv.constData()));
    EVP_DecryptUpdate(ctx, reinterpret_cast<unsigned char *>(output.data()), &outLen,
                       reinterpret_cast<const unsigned char *>(cipherText.constData()),
                       cipherText.size());
    bool ok = EVP_DecryptFinal_ex(ctx, reinterpret_cast<unsigned char *>(output.data()) + outLen,
                                   &finalLen) == 1;
    EVP_CIPHER_CTX_free(ctx);
    if (!ok)
        return {};

    output.resize(outLen + finalLen);
    return QString::fromUtf8(output);
}

QVector<SavedLogin> CredentialStore::load() {
    QVector<SavedLogin> result;
    QFile file(credentialsFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return result;

    QJsonArray array = QJsonDocument::fromJson(file.readAll()).array();
    QByteArray key = loadOrCreateKey();
    for (const QJsonValue &value : array) {
        QJsonObject obj = value.toObject();
        SavedLogin login;
        login.protocol = obj.value("protocol").toString() == "sftp" ? RemoteProtocol::Sftp : RemoteProtocol::Ftp;
        login.host = obj.value("host").toString();
        login.port = obj.value("port").toInt();
        login.username = obj.value("username").toString();
        login.password = decryptPassword(obj.value("encryptedPassword").toString(), key);
        login.authMethod = obj.value("authMethod").toString() == "publickey" ? AuthMethod::PublicKey
                                                                              : AuthMethod::Password;
        login.keyFilePath = obj.value("keyFilePath").toString();
        login.alias = obj.value("alias").toString();
        login.defaultPath = obj.value("defaultPath").toString();
        result.push_back(login);
    }
    return result;
}

void CredentialStore::writeAll(const QVector<SavedLogin> &logins) {
    QByteArray key = loadOrCreateKey();
    QJsonArray array;
    for (const SavedLogin &l : logins) {
        QJsonObject obj;
        obj["protocol"] = l.protocol == RemoteProtocol::Sftp ? "sftp" : "ftp";
        obj["host"] = l.host;
        obj["port"] = l.port;
        obj["username"] = l.username;
        obj["encryptedPassword"] = encryptPassword(l.password, key);
        obj["authMethod"] = l.authMethod == AuthMethod::PublicKey ? "publickey" : "password";
        obj["keyFilePath"] = l.keyFilePath;
        obj["alias"] = l.alias;
        obj["defaultPath"] = l.defaultPath;
        array.append(obj);
    }

    QFile file(credentialsFilePath());
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        file.write(QJsonDocument(array).toJson());
}

void CredentialStore::saveOrUpdate(const SavedLogin &login) {
    QVector<SavedLogin> logins = load();

    // Matches by (protocol, host, port, username) to update-in-place rather than
    // duplicate, moving the touched entry to the front (most-recently-used-first).
    logins.erase(std::remove_if(logins.begin(), logins.end(),
                                 [&](const SavedLogin &l) {
                                     return l.protocol == login.protocol && l.host == login.host &&
                                            l.port == login.port && l.username == login.username;
                                 }),
                 logins.end());
    logins.prepend(login);
    writeAll(logins);
}

namespace {
bool sameIdentity(const SavedLogin &l, RemoteProtocol protocol, const QString &host, int port,
                   const QString &username) {
    return l.protocol == protocol && l.host == host && l.port == port && l.username == username;
}
} // namespace

bool CredentialStore::findMatching(RemoteProtocol protocol, const QString &host, int port,
                                    const QString &username, SavedLogin &out) {
    for (const SavedLogin &l : load()) {
        if (sameIdentity(l, protocol, host, port, username)) {
            out = l;
            return true;
        }
    }
    return false;
}

void CredentialStore::remove(RemoteProtocol protocol, const QString &host, int port,
                              const QString &username) {
    QVector<SavedLogin> logins = load();
    logins.erase(std::remove_if(logins.begin(), logins.end(),
                                 [&](const SavedLogin &l) {
                                     return sameIdentity(l, protocol, host, port, username);
                                 }),
                 logins.end());
    writeAll(logins);
}

void CredentialStore::updateAlias(RemoteProtocol protocol, const QString &host, int port,
                                   const QString &username, const QString &alias) {
    QVector<SavedLogin> logins = load();
    for (SavedLogin &l : logins) {
        if (l.protocol == protocol && l.host == host && l.port == port && l.username == username) {
            l.alias = alias;
            break;
        }
    }
    writeAll(logins);
}
