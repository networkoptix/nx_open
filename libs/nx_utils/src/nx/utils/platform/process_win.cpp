// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "process.h"

#include <algorithm>
#include <memory>
#include <vector>

#include <windows.h>

#include <QtCore/QProcess>
#include <QtCore/QProcessEnvironment>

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
    return process;
}

/**
 * Makes the started process inherit only the pipes of its standard channels, which QProcess puts
 * into the startup info.
 */
void inheritStandardChannelsOnly(QProcess* process)
{
    struct Inheritance
    {
        STARTUPINFOEXW startupInfo{};
        std::vector<char> attributeList;
        std::vector<HANDLE> handles;

        ~Inheritance() { reset(); }

        void reset()
        {
            if (startupInfo.lpAttributeList)
                DeleteProcThreadAttributeList(startupInfo.lpAttributeList);
            startupInfo.lpAttributeList = nullptr;
            handles.clear();
        }
    };

    auto inheritance = std::make_shared<Inheritance>();
    process->setCreateProcessArgumentsModifier(
        [inheritance](QProcess::CreateProcessArguments* args)
        {
            inheritance->reset();

            const auto inheritNothing = [args]()
            {
                args->startupInfo->dwFlags &= ~DWORD(STARTF_USESTDHANDLES);
                args->inheritHandles = false;
            };

            auto& handles = inheritance->handles;
            if (args->startupInfo->dwFlags & STARTF_USESTDHANDLES)
            {
                const auto& info = *args->startupInfo;
                for (const HANDLE handle: {info.hStdInput, info.hStdOutput, info.hStdError})
                {
                    // A handle in the list which is not inheritable fails CreateProcess().
                    DWORD flags = 0;
                    if (handle && handle != INVALID_HANDLE_VALUE
                        && GetHandleInformation(handle, &flags) && (flags & HANDLE_FLAG_INHERIT)
                        && std::find(handles.begin(), handles.end(), handle) == handles.end())
                    {
                        handles.push_back(handle);
                    }
                }
            }
            if (handles.empty())
                return inheritNothing();

            SIZE_T size = 0;
            InitializeProcThreadAttributeList(nullptr, /*attributeCount*/ 1, 0, &size);
            inheritance->attributeList.resize(size);
            const auto list = (LPPROC_THREAD_ATTRIBUTE_LIST) inheritance->attributeList.data();
            if (!InitializeProcThreadAttributeList(list, /*attributeCount*/ 1, 0, &size))
                return inheritNothing();

            auto& startupInfo = inheritance->startupInfo;
            startupInfo.lpAttributeList = list;
            if (!UpdateProcThreadAttribute(list,
                    0,
                    PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                    handles.data(),
                    handles.size() * sizeof(HANDLE),
                    /*previousValue*/ nullptr,
                    /*returnSize*/ nullptr))
            {
                inheritance->reset();
                return inheritNothing();
            }

            // The startup info is read by CreateProcess(), which QProcess calls right after this.
            startupInfo.StartupInfo = *args->startupInfo;
            startupInfo.StartupInfo.cb = sizeof(startupInfo);
            args->startupInfo = &startupInfo.StartupInfo;
            args->flags |= EXTENDED_STARTUPINFO_PRESENT;
            args->inheritHandles = true;
        });
}

} // anonymous namespace

namespace nx::utils {

SystemError::ErrorCode killProcessByPid(qint64 pid)
{
    auto processHandle = OpenProcess(PROCESS_TERMINATE, /*inheritHandle*/ FALSE, pid);
    if (!processHandle)
        return SystemError::getLastOSErrorCode();
    const auto result = TerminateProcess(processHandle, /*exitCode*/ 1)
        ? SystemError::noError
        : SystemError::getLastOSErrorCode();
    CloseHandle(processHandle);
    return result;
}

bool startProcessDetached(
    const QString& executablePath,
    const QStringList& arguments,
    const QString& workingDirectory,
    qint64* pid)
{
    auto p = createProcess(executablePath, arguments, workingDirectory);
    p->setCreateProcessArgumentsModifier(
        [](QProcess::CreateProcessArguments* args)
        {
            args->startupInfo->dwFlags &= ~DWORD(STARTF_USESTDHANDLES);
            args->flags |= CREATE_NEW_CONSOLE;
            args->inheritHandles = false;
        });

    return p->startDetached(pid);
}

bool checkProcessExists(qint64 pid)
{
    bool exists = false;

    auto handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, /*inheritHandle*/ FALSE, pid);
    if (handle)
    {
        DWORD exitCode = 9999;
        if (GetExitCodeProcess(handle, &exitCode))
            exists = exitCode == STILL_ACTIVE;
        CloseHandle(handle);
    }

    return exists;
}

bool waitForProcessExit(qint64 pid, std::chrono::milliseconds timeout)
{
    auto handle = OpenProcess(SYNCHRONIZE, /*inheritHandle*/ FALSE, (DWORD) pid);
    if (!handle)
        return !checkProcessExists(pid); //< Most likely gone; let the query tell for sure.

    const DWORD result = WaitForSingleObject(handle, (DWORD) timeout.count());
    CloseHandle(handle);

    return result == WAIT_OBJECT_0;
}

std::unique_ptr<QProcess> startProcess(
    const QString& executablePath,
    const QStringList& arguments,
    const QString& workingDirectory)
{
    auto p = createProcess(executablePath, arguments, workingDirectory);
    p->setCreateProcessArgumentsModifier(
        [](QProcess::CreateProcessArguments* args)
        {
            args->inheritHandles = false;
        });
    p->start();
    return p;
}

std::unique_ptr<QProcess> startProcess(const QString& executablePath,
    const QStringList& arguments,
    const QString& workingDirectory,
    const std::map<std::string, std::string>& env,
    bool inheritHandles)
{
    auto p = createProcess(executablePath, arguments, workingDirectory);
    if (!inheritHandles)
        inheritStandardChannelsOnly(p.get());

    auto processEnvironment = QProcessEnvironment::systemEnvironment();
    for (const auto& [key, value]: env)
        processEnvironment.insert(QString::fromStdString(key), QString::fromStdString(value));
    p->setProcessEnvironment(processEnvironment);

    p->start();
    return p;
}

} // namespace nx::utils
