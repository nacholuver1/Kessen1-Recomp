// Windows process helpers for the opt-in build steps (HD Movies; the HD Pictures generator carries the same code in its own
// file and can switch to this header): a handle owned by scope, a child started suspended that inherits ONLY the handles listed,
// a kill-on-close job, and a tool run hidden at low priority with a time limit and a stop flag.
// Header only (inline), Windows only.
#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define NOGDI  // raylib's Rectangle
#define NOUSER // raylib's CloseWindow, ShowCursor, LoadImage
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

namespace kessen2::winproc
{
    struct Handle
    {
        HANDLE h = nullptr;
        Handle() = default;
        explicit Handle(HANDLE x) : h(x) {}
        Handle(const Handle &) = delete;
        Handle &operator=(const Handle &) = delete;
        ~Handle() { reset(); }
        bool ok() const { return h && h != INVALID_HANDLE_VALUE; }
        void reset(HANDLE x = nullptr)
        {
            if (ok())
                CloseHandle(h);
            h = x;
        }
        operator HANDLE() const { return h; }
    };

    // CreateProcessW, suspended, where the child inherits ONLY the handles listed (STARTUPINFOEX handle list): never the
    // launcher's progress pipe or any other inheritable handle of this process. Listed handles must be inheritable.
    inline bool spawnSuspended(std::wstring cmd, const std::filesystem::path &cwd, DWORD flags, HANDLE in, HANDLE out, HANDLE err,
                               PROCESS_INFORMATION &pi)
    {
        HANDLE list[3];
        DWORD n = 0;
        for (HANDLE h : {in, out, err})
            if (h && std::find(list, list + n, h) == list + n)
                list[n++] = h;
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
        std::vector<char> storage(bytes);
        auto *attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if (!bytes || !InitializeProcThreadAttributeList(attrs, 1, 0, &bytes))
            return false;
        bool ok = n && UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, list, n * sizeof(HANDLE), nullptr, nullptr);
        if (ok)
        {
            STARTUPINFOEXW si{};
            si.StartupInfo.cb = sizeof si;
            si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
            si.StartupInfo.hStdInput = in;
            si.StartupInfo.hStdOutput = out;
            si.StartupInfo.hStdError = err;
            si.lpAttributeList = attrs;
            ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, flags | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT,
                                nullptr, cwd.c_str(), &si.StartupInfo, &pi) != FALSE;
        }
        DeleteProcThreadAttributeList(attrs);
        return ok;
    }

    // A job that kills everything in it when closed or terminated; the process is in it before it runs.
    inline bool jobOwn(Handle &job, HANDLE process)
    {
        job.reset(CreateJobObjectW(nullptr, nullptr));
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        return job.ok() && SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li) &&
               AssignProcessToJobObject(job, process);
    }

    inline bool isReparsePoint(const std::filesystem::path &p)
    {
        const DWORD a = GetFileAttributesW(p.c_str());
        return a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
    }

    enum class Run { Ok, Failed, TimedOut, Stopped };

    // A program run hidden, low priority, in its own job, with a time limit. Its output goes to `outFile` (stdout and stderr, created
    // new) when given, else is thrown away. `stop` is polled every 100 ms: the job is terminated when it turns true or the time is up.
    inline Run runTool(const std::filesystem::path &exe, const std::wstring &args, const std::filesystem::path &cwd, unsigned timeoutMs,
                       const std::atomic<bool> &stop, const std::filesystem::path *outFile = nullptr)
    {
        std::wstring cmd = L"\"" + exe.wstring() + L"\" " + args;
        SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
        Handle sink;
        if (outFile)
            sink.reset(CreateFileW(outFile->c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        else
            sink.reset(CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr));
        if (!sink.ok())
            return Run::Failed;
        PROCESS_INFORMATION pi{};
        if (!spawnSuspended(cmd, cwd, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, sink, sink, sink, pi))
            return Run::Failed;
        Handle process(pi.hProcess), thread(pi.hThread), job;
        if (stop.load() || !jobOwn(job, process))
        {
            TerminateProcess(process, 1); // still suspended: it never runs
            return stop.load() ? Run::Stopped : Run::Failed;
        }
        if (ResumeThread(thread) == DWORD(-1))
            return Run::Failed; // the job's close kills it
        const ULONGLONG deadline = GetTickCount64() + timeoutMs;
        for (;;)
        {
            if (WaitForSingleObject(process, 100) == WAIT_OBJECT_0)
                break;
            const bool stopped = stop.load(), late = GetTickCount64() >= deadline;
            if (stopped || late)
            {
                TerminateJobObject(job, 1);
                WaitForSingleObject(process, 5000);
                return stopped ? Run::Stopped : Run::TimedOut;
            }
        }
        DWORD code = 1;
        GetExitCodeProcess(process, &code);
        return code == 0 ? Run::Ok : Run::Failed;
    }
}
