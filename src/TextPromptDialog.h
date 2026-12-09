#pragma once

#include <QDialog>

class QLineEdit;

// Minimal modal "enter a name" prompt - used for both Rename and New Folder (same dialog,
// different title/label/prefilled text), mirroring ExifBatchEditor's RemoteRenameWindow.
class TextPromptDialog : public QDialog {
    Q_OBJECT
public:
    TextPromptDialog(const QString &title, const QString &label, const QString &initialText,
                      QWidget *parent = nullptr);

    QString value() const;

private:
    QLineEdit *m_edit;
};
