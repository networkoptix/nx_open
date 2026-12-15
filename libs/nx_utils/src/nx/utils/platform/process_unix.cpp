// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "process.h"
#if !defined(QT_NO_PROCESS)

    #include <errno.h>
    #include <signal.h>
    #include <sys/types.h>

    #include <chrono>
    #include <thread>

    #include <QtCore/QFile>
    #include <QtCore/QProcess>
    #include <QtCore/QProcessEnvironment>

    #if defined(Q_OS_MACOS)
        #include <sys/event.h>
        #include <sys/time.h>
        #include <unistd.h>
    #endif

namespace {

std::unique_ptr<QProcess> createProcess(
    const QString& executablePath,
    const QStringList& arguments,
    const QString& workingDirectory)
{
    auto process = std::make_unique<QProcess>();
    process->setProgram(executablePath);
    process->setArguments(arguments);
    if (!workingDirectory.isNull())
        process->setWorkingDirectory(workingDirectory);
    process->setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
    return process;
}

} // anonymous namespace

namespace nx::utils {

SystemError::ErrorCode killProcessByPid(qint64 pid)
{
    return kill(pid, SIGKILL) == 0
        ? SystemError::noError
        : SystemError::getLastOSErrorCode();
}

bool startProcessDetached(
    const QString& executablePath,
    const QStringList& arguments,
    const QString& workingDirectory,
    qint64* pid)
{
    auto p = createProcess(executablePath, arguments, workingDirectory);
    return p->startDetached(pid);
}

bool checkProcessExists(qint64 pid)
{
    if (kill(pid, 0) == 0)
        return true;

    // EPERM is a process which is there but not ours to signal; only ESRCH means it is gone.
    return errno == EPERM;
}

    #if defined(Q_OS_MACOS)

bool waitForProcessExit(qint64 pid, std::chrono::milliseconds timeout)
{
    if (!checkProcessExists(pid))
        return true;

    const int queue = kqueue();
    if (queue == -1)
        return !checkProcessExists(pid);

    struct kevent change{};
    EV_SET(&change, (uintptr_t) pid, EVFILT_PROC, EV_ADD | EV_ENABLE, NOTE_EXIT, 0, nullptr);

    // Registration fails with ESRCH when the process is gone already, which is the answer.
    if (kevent(queue, &change, 1, nullptr, 0, nullptr) == -1)
    {
        close(queue);
        return !checkProcessExists(pid);
    }

    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(timeout);
    const struct timespec deadline{(time_t) seconds.count(),
        (long) std::chrono::duration_cast<std::chrono::nanoseconds>(timeout - seconds).count()};

    struct kevent event{};
    const int count = kevent(queue, nullptr, 0, &event, 1, &deadline);
    close(queue);

    if (count == -1)
        return !checkProcessExists(pid);

    return count > 0 && event.filter == EVFILT_PROC && (event.fflags & NOTE_EXIT);
}

    #else

bool waitForProcessExit(qint64 pid, std::chrono::milliseconds timeout)
{
    static constexpr auto kPollInterval = std::chrono::milliseconds(200);

    const auto deadline = std::chrono::steady_clock::now() + timeout;
    for (;;)
    {
        if (!checkProcessExists(pid))
            return true;

        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline)
            return false;

        std::this_thread::sleep_for(std::min(
            kPollInterval, std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now)));
    }
}

    #endif

std::unique_ptr<QProcess> startProcess(
    const QString& executablePath,
    const QStringList& arguments,
    const QString& workingDirectory)
{
    auto p = createProcess(executablePath, arguments, workingDirectory);
    p->start();
    return p;
}

std::unique_ptr<QProcess> startProcess(const QString& executablePath,
    const QStringList& arguments,
    const QString& workingDirectory,
    const std::map<std::string, std::string>& env,
    bool /*inheritHandles*/)
{
    auto p = createProcess(executablePath, arguments, workingDirectory);

    auto processEnvironment = QProcessEnvironment::systemEnvironment();
    for (const auto& [key, value]: env)
        processEnvironment.insert(QString::fromStdString(key), QString::fromStdString(value));
    p->setProcessEnvironment(processEnvironment);

    p->start();
    return p;
}

} // namespace nx::utils

#endif // !defined(QT_NO_PROCESS)
