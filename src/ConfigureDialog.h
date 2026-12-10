#pragma once

#include "CredentialStore.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QRadioButton;
class QWidget;
class SessionWidget;

// File > Configure - create a brand-new saved site, or edit an existing one's connection
// details and SSH key settings. A dropdown picks "New..." or any existing saved login;
// picking "New..." blanks every field for the user to fill in from scratch, picking an
// existing one loads its Host/Port/Username/Password (+ SSH key settings, if any).
class ConfigureDialog : public QDialog {
    Q_OBJECT
public:
    // activeSession (may be null) is whichever tab was focused when this dialog was
    // opened - if it's currently connected to the same site being edited, Default Path
    // pre-fills with wherever that session is actually browsing right now, instead of
    // whatever was previously saved.
    explicit ConfigureDialog(SessionWidget *activeSession, QWidget *parent = nullptr);

private slots:
    void onHostSelected(int index);
    void onShowPasswordToggled(bool checked);
    void onShowPassphraseToggled(bool checked);
    void onBrowseKeyFile();
    void onSave();

private:
    void populateHostSelector();
    void loadLogin(const SavedLogin &login);
    void clearFields();
    void updateSshSectionVisibility();
    void updateKeyModeVisibility();
    void showPathError(const QString &message);

    QComboBox *m_hostSelector;

    QLineEdit *m_hostEdit;
    QLineEdit *m_portEdit;
    QLineEdit *m_usernameEdit;
    QLineEdit *m_passwordEdit;
    QPushButton *m_passwordEyeButton;
    QLineEdit *m_defaultPathEdit;
    QLabel *m_pathErrorLabel;

    QCheckBox *m_sshCheckBox;
    QWidget *m_sshSection;
    QRadioButton *m_keyFileRadio;
    QRadioButton *m_pasteKeyRadio;
    QLineEdit *m_keyFilePathEdit;
    QPushButton *m_browseKeyButton;
    QPlainTextEdit *m_pasteKeyEdit;
    QLineEdit *m_passphraseEdit;
    QPushButton *m_passphraseEyeButton;

    QVector<SavedLogin> m_savedLogins;
    // Alias has no field of its own in this dialog (it's edited in Book Marks instead) -
    // carried forward from whatever was loaded so saving other changes here doesn't
    // silently wipe it back to empty.
    QString m_currentAlias;
    SessionWidget *m_activeSession;
};
