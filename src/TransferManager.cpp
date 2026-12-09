#include "TransferManager.h"

#include <QFileInfo>

TransferManager::TransferManager(QObject *parent) : QObject(parent) {}

TransferManager::~TransferManager() {
    for (std::thread &worker : m_workers) {
        if (worker.joinable())
            worker.join();
    }
}

void TransferManager::enqueueUpload(const QString &localPath, const QString &remoteDir) {
    Task task;
    task.id = m_nextId++;
    task.isUpload = true;
    task.localPath = localPath;
    task.remoteDir = remoteDir;
    task.remoteFileName = QFileInfo(localPath).fileName();
    task.fileName = task.remoteFileName;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_queue.push_back(task);
    }
    emit itemAdded(task.id, task.fileName, "Upload");
    emit itemStatus(task.id, "Pending");
    ensureWorkersRunning();
}

void TransferManager::enqueueDownload(const QString &remotePath, const QString &localPath) {
    Task task;
    task.id = m_nextId++;
    task.isUpload = false;
    task.remotePath = remotePath;
    task.localPath = localPath;
    task.fileName = QFileInfo(localPath).fileName();

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_queue.push_back(task);
    }
    emit itemAdded(task.id, task.fileName, "Download");
    emit itemStatus(task.id, "Pending");
    ensureWorkersRunning();
}

void TransferManager::ensureWorkersRunning() {
    size_t queueSize;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        queueSize = m_queue.size();
    }
    int wanted = (int)std::min<size_t>(queueSize, kMaxWorkers);
    while (m_activeWorkers < wanted) {
        m_activeWorkers++;
        m_workers.emplace_back(&TransferManager::workerThreadMain, this);
    }
}

void TransferManager::workerThreadMain() {
    QString cloneError;
    std::unique_ptr<IRemoteClient> client = m_client ? m_client->clone(cloneError) : nullptr;
    if (!client) {
        --m_activeWorkers;
        return;
    }

    while (true) {
        Task task;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_queue.empty())
                break;
            task = m_queue.front();
            m_queue.pop_front();
        }

        emit itemStatus(task.id, task.isUpload ? "Uploading" : "Downloading");

        auto progress = [this, id = task.id](qint64 transferred, qint64 total) {
            emit itemProgress(id, transferred, total);
        };

        QString error;
        bool ok = task.isUpload
                      ? client->uploadFile(task.localPath, task.remoteDir, task.remoteFileName,
                                           progress, error)
                      : client->downloadFile(task.remotePath, task.localPath, progress, error);

        emit itemStatus(task.id, ok ? "Done" : ("Error: " + error));
        emit transferFinished();
    }

    --m_activeWorkers;
}
