#pragma once

#include "DirectoryBrowserWidget.h"
#include "LocalEntryModel.h"

// Local filesystem browser pane - drag source for uploads. '/' is used as the separator
// throughout (Qt's QDir/QFileInfo accept '/' on Windows too), so path-math inherited from
// DirectoryBrowserWidget works, but root detection and actual rename/move/delete go
// through QDir/QFile/QFileInfo for correctness on all three OSes.
class LocalBrowserWidget : public DirectoryBrowserWidget {
    Q_OBJECT
public:
    explicit LocalBrowserWidget(QWidget *parent = nullptr);

protected:
    bool doListEntries(const QString &path, QString &error) override;
    bool doCreateFolder(const QString &path, QString &error) override;
    bool doRename(const QString &path, const QString &newName, QString &error) override;
    bool doDelete(const QString &path, bool isDirectory, QString &error) override;
    QString combinePath(const QString &base, const QString &name) const override;
    QString parentPath(const QString &path) const override;
    bool isAtRoot(const QString &path) const override;
    QString initialPath() const override;

private:
    LocalEntryModel *m_model;
};
