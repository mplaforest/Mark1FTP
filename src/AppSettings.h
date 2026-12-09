#pragma once

#include <QFont>

// Look-and-feel preferences (theme + application font) set via File > Settings.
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

} // namespace AppSettings
