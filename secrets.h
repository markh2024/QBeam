// Passwords are kept in KWallet, GNOME Keyring or Windows Credential Manager
#pragma once
#include <QString>
#ifdef HAVE_KEYCHAIN
#include <QEventLoop>
#include <qt6keychain/keychain.h>

inline void runJob(QKeychain::Job &job)
{
    job.setAutoDelete(false);
    QEventLoop loop;
    QObject::connect(&job, &QKeychain::Job::finished, &loop, &QEventLoop::quit);
    job.start();
    loop.exec();
}
inline QString loadSecret(const QString &key)
{
    QKeychain::ReadPasswordJob job("QBeam");
    job.setKey(key);
    runJob(job);
    return job.error() ? QString() : job.textData();
}
inline bool saveSecret(const QString &key, const QString &value)
{
    QKeychain::WritePasswordJob job("QBeam");
    job.setKey(key);
    job.setTextData(value);
    runJob(job);
    return !job.error();
}
inline void forgetSecret(const QString &key)
{
    QKeychain::DeletePasswordJob job("QBeam");
    job.setKey(key);
    runJob(job);
}
#else
inline QString loadSecret(const QString &) { return {}; }
inline bool saveSecret(const QString &, const QString &) { return false; }
inline void forgetSecret(const QString &) {}
#endif
