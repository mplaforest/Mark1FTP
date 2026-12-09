#include "LocalBrowserWidget.h"

#include <QAbstractItemView>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTableView>

LocalBrowserWidget::LocalBrowserWidget(QWidget *parent) : DirectoryBrowserWidget('/', parent) {
    m_model = new LocalEntryModel(this);
    setModel(m_model);

    tableView()->setDragEnabled(true);
    tableView()->setDragDropMode(QAbstractItemView::DragOnly);

    navigateTo(initialPath());
}

QString LocalBrowserWidget::initialPath() const {
    return QDir::homePath();
}

bool LocalBrowserWidget::doListEntries(const QString &path, QString &error) {
    QDir dir(path);
    if (!dir.exists()) {
        error = "Directory does not exist.";
        return false;
    }
    QFileInfoList entries = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot,
                                               QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);
    m_model->setEntries(entries, !QFileInfo(path).isRoot());
    return true;
}

bool LocalBrowserWidget::doCreateFolder(const QString &path, QString &error) {
    if (!QDir().mkdir(path)) {
        error = "The folder could not be created.";
        return false;
    }
    return true;
}

bool LocalBrowserWidget::doRename(const QString &path, const QString &newName, QString &error) {
    QString parent = QFileInfo(path).absolutePath();
    if (!QDir().rename(path, parent + '/' + newName)) {
        error = "The item could not be renamed.";
        return false;
    }
    return true;
}

bool LocalBrowserWidget::doDelete(const QString &path, bool isDirectory, QString &error) {
    bool ok = isDirectory ? QDir(path).removeRecursively() : QFile::remove(path);
    if (!ok) {
        error = "The item could not be deleted.";
        return false;
    }
    return true;
}

QString LocalBrowserWidget::combinePath(const QString &base, const QString &name) const {
    return QDir(base).absoluteFilePath(name);
}

QString LocalBrowserWidget::parentPath(const QString &path) const {
    QDir dir(path);
    if (!dir.cdUp())
        return path;
    return dir.absolutePath();
}

bool LocalBrowserWidget::isAtRoot(const QString &path) const {
    return QFileInfo(path).isRoot();
}
