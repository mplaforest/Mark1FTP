#pragma once

#include <QString>

// Remembers which TLS certificate (by fingerprint) was last accepted for each FTPS host,
// so CertificateTrustCallback's accept/deny prompt only appears the first time - exactly
// like a browser's per-site certificate exception, or SSH's known_hosts. Not sensitive
// data (no encryption, unlike CredentialStore) - these are public certificate fingerprints,
// not secrets.
class CertificateTrustStore {
public:
    static bool isTrusted(const QString &host, const QString &fingerprint);
    static void trust(const QString &host, const QString &fingerprint);

private:
    static QString filePath();
};
