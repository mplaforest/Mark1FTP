#pragma once

#include <QElapsedTimer>

// Simple bandwidth cap for Sftp2Client's upload/download loops - libssh2 has no native
// speed-limit option the way libcurl does (CURLOPT_MAX_SEND_SPEED_LARGE/
// CURLOPT_MAX_RECV_SPEED_LARGE, used directly for CurlFtpClient instead of this class).
// After each chunk transferred, compares how much time SHOULD have elapsed to move that
// many bytes at the target rate against how much actually has, and sleeps the difference.
class SpeedLimiter {
public:
    // bytesPerSecond <= 0 means unlimited - throttle() becomes a no-op.
    explicit SpeedLimiter(qint64 bytesPerSecond);

    void throttle(qint64 bytesJustTransferred);

private:
    qint64 m_bytesPerSecond;
    qint64 m_totalBytes = 0;
    QElapsedTimer m_timer;
};
