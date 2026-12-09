#pragma once

#include "RemoteClient.h"

#include <QDialog>

// Shown the first time an FTPS site's certificate hasn't been accepted before (see
// CertificateTrustStore) - Accept continues over the encrypted connection and remembers
// the certificate; Deny falls back to plain, unencrypted FTP for this connection.
class CertificateTrustDialog : public QDialog {
    Q_OBJECT
public:
    CertificateTrustDialog(const QString &host, const CertificateInfo &cert,
                            QWidget *parent = nullptr);
};
