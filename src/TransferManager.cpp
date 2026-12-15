#include "TransferManager.h"
#include "AppSettings.h"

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
    {
        std::lock_guard<std::mutex> lock(m_uploadBatch.mutex);
        ++m_uploadBatch.pending;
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
    {
        std::lock_guard<std::mutex> lock(m_downloadBatch.mutex);
        ++m_downloadBatch.pending;
    }
    emit itemAdded(task.id, task.fileName, "Download");
    emit itemStatus(task.id, "Pending");
    ensureWorkersRunning();
}

bool TransferManager::recordBatchOutcome(BatchTracker &batch, bool ok, int &succeeded, int &failed) {
    std::lock_guard<std::mutex> lock(batch.mutex);
    if (ok)
        ++batch.succeeded;
    else
        ++batch.failed;
    if (--batch.pending == 0) {
        succeeded = batch.succeeded;
        failed = batch.failed;
        batch.succeeded = 0;
        batch.failed = 0;
        return true;
    }
    return false;
}

void TransferManager::ensureWorkersRunning() {
    size_t queueSize;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        queueSize = m_queue.size();
    }
    // Deliberately NOT "min(queueSize, kMaxWorkers)" - that looked right but caused
    // exactly the "uploads one at a time" bug: if a file is dropped while one worker is
    // already busy, queueSize at THAT instant is just 1, so wanted came out to 1 and no
    // second worker ever started - the new file just waited for the busy worker to loop
    // back around, serializing every upload that doesn't happen to land in the queue in
    // the same instant as an earlier one. Any pending work at all should try to bring the
    // full worker count online; a worker that starts and finds the queue already drained
    // by faster siblings just exits immediately - cheap and harmless.
    int wanted = queueSize > 0 ? AppSettings::concurrentTransfers() : 0;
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

        int succeeded = 0, failed = 0;
        if (task.isUpload) {
            if (recordBatchOutcome(m_uploadBatch, ok, succeeded, failed))
                emit allUploadsFinished(succeeded, failed);
        } else {
            if (recordBatchOutcome(m_downloadBatch, ok, succeeded, failed))
                emit allDownloadsFinished(succeeded, failed);
        }
    }

    --m_activeWorkers;
}
