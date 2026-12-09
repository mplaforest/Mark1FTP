#pragma once

#include <QFont>
#include <QString>

// Look-and-feel preferences (theme + application font, File > Settings) and transfer
// preferences (File > Transfer: transfer type / concurrent transfers / speed limits).
// Persisted through QSettings (registry on Windows, an .ini file on Mac/Linux - uses the
// Mark LaForest/Mark 1 FTP organization/application name set in main.cpp) rather than a
// new JSON store of its own, since nothing here is sensitive the way CredentialStore's or
// CertificateTrustStore's data is.
namespace AppSettings {

enum class Theme { Light, Dark };

Theme theme();
void setTheme(Theme theme);

QFont font();
void setFont(const QFont &font);

// Applies the currently saved theme+font to the running QApplication - called once at
// startup (main.cpp) and again whenever Settings saves a change, so a change takes effect
// immediately without restarting the app.
void applyToApplication();

// FTP-specific (see CurlFtpClient) - SFTP is always a raw byte stream, there is no
// ASCII/Binary distinction to make there. Auto decides per file by extension, same
// convention other FTP clients use (a short built-in list of recognized text extensions).
enum class TransferType { Auto, Ascii, Binary };

TransferType transferType();
void setTransferType(TransferType type);
// Resolves Auto by extension - true means "transfer as ASCII/text" for this specific file.
bool shouldTransferAsAscii(const QString &fileName);

// How many files TransferManager pulls off its queue at once, 1-5.
int concurrentTransfers();
void setConcurrentTransfers(int count);

bool speedLimitEnabled();
void setSpeedLimitEnabled(bool enabled);
// 0 = no cap. Only meaningful when speedLimitEnabled() is true - callers should treat a
// disabled limit as unlimited regardless of whatever number is stored here.
int downloadLimitKiBs();
void setDownloadLimitKiBs(int kibs);
int uploadLimitKiBs();
void setUploadLimitKiBs(int kibs);

} // namespace AppSettings
