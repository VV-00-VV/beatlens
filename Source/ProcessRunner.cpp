#include "ProcessRunner.h"
#include <vector>
#include <string>

#if JUCE_WINDOWS
 #include <windows.h>
#else
 #include <unistd.h>
 #include <sys/wait.h>
 #include <sys/types.h>
 #include <signal.h>
 #include <fcntl.h>
 #include <poll.h>
 #include <cerrno>
 #include <cstring>
#endif

namespace beatlens
{
#if JUCE_WINDOWS
static juce::String quoteWinArg (const juce::String& arg)
{
    // CommandLineToArgvW rules: backslashes before a quote are doubled.
    juce::String out = "\"";
    int backslashes = 0;
    for (auto c : arg)
    {
        if (c == '\\') { ++backslashes; continue; }
        if (c == '"') { out += juce::String::repeatedString ("\\", backslashes * 2 + 1); out += '"'; backslashes = 0; continue; }
        if (backslashes > 0) { out += juce::String::repeatedString ("\\", backslashes); backslashes = 0; }
        out += juce::String::charToString (c);
    }
    out += juce::String::repeatedString ("\\", backslashes * 2);
    out += "\"";
    return out;
}

int ProcessRunner::run (const juce::StringArray& args, int timeoutMs,
                        const OutputCallback& onOutput,
                        const std::function<bool()>& shouldCancel)
{
    if (args.isEmpty()) return -1;
    SECURITY_ATTRIBUTES sa {};
    sa.nLength = sizeof (sa);
    sa.bInheritHandle = TRUE;
    HANDLE readPipe = nullptr, writePipe = nullptr;
    if (! CreatePipe (&readPipe, &writePipe, &sa, 0)) return -1;
    SetHandleInformation (readPipe, HANDLE_FLAG_INHERIT, 0);

    juce::String cmd;
    for (int i = 0; i < args.size(); ++i)
    {
        if (i > 0) cmd += " ";
        cmd += quoteWinArg (args[i]);
    }
    std::wstring wcmd (cmd.toWideCharPointer());
    std::vector<wchar_t> mutableCmd (wcmd.begin(), wcmd.end());
    mutableCmd.push_back (L'\0');

    STARTUPINFOW si {};
    si.cb = sizeof (si);
    si.hStdOutput = writePipe;
    si.hStdError = writePipe;
    si.hStdInput = GetStdHandle (STD_INPUT_HANDLE);
    si.dwFlags = STARTF_USESTDHANDLES;
    PROCESS_INFORMATION pi {};
    BOOL created = CreateProcessW (nullptr, mutableCmd.data(), nullptr, nullptr, TRUE,
                                   CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT,
                                   nullptr, nullptr, &si, &pi);
    CloseHandle (writePipe);
    if (! created) { CloseHandle (readPipe); return -1; }

    auto startTime = juce::Time::getMillisecondCounter();
    juce::MemoryOutputStream acc;
    char buf[4096];
    bool killed = false;
    for (;;)
    {
        if (shouldCancel && shouldCancel()) { TerminateProcess (pi.hProcess, 1); killed = true; }
        DWORD available = 0;
        if (PeekNamedPipe (readPipe, nullptr, 0, nullptr, &available, nullptr) && available > 0)
        {
            DWORD got = 0;
            if (ReadFile (readPipe, buf, (DWORD) juce::jmin ((int) sizeof (buf), (int) available), &got, nullptr) && got > 0)
            {
                acc.write (buf, got);
                auto s = acc.toString();
                int lastNl = s.lastIndexOfChar ('\n');
                if (lastNl >= 0)
                {
                    if (onOutput) onOutput (s.substring (0, lastNl));
                    auto rest = s.substring (lastNl + 1);
                    acc.reset();
                    acc.write (rest.toRawUTF8(), rest.getNumBytesAsUTF8());
                }
            }
        }
        DWORD wait = WaitForSingleObject (pi.hProcess, 20);
        if (wait == WAIT_OBJECT_0)
        {
            // Drain remaining bytes.
            for (;;)
            {
                DWORD available2 = 0, got = 0;
                if (! PeekNamedPipe (readPipe, nullptr, 0, nullptr, &available2, nullptr) || available2 == 0) break;
                if (! ReadFile (readPipe, buf, (DWORD) juce::jmin ((int) sizeof (buf), (int) available2), &got, nullptr) || got == 0) break;
                acc.write (buf, got);
            }
            break;
        }
        if (timeoutMs > 0 && (int) (juce::Time::getMillisecondCounter() - startTime) > timeoutMs)
        {
            TerminateProcess (pi.hProcess, 1);
            killed = true;
            WaitForSingleObject (pi.hProcess, 2000);
            break;
        }
    }
    auto tail = acc.toString();
    if (tail.isNotEmpty() && onOutput) onOutput (tail);
    DWORD code = 1;
    GetExitCodeProcess (pi.hProcess, &code);
    CloseHandle (pi.hThread);
    CloseHandle (pi.hProcess);
    CloseHandle (readPipe);
    return killed ? -1 : (int) code;
}

#else
int ProcessRunner::run (const juce::StringArray& args, int timeoutMs,
                        const OutputCallback& onOutput,
                        const std::function<bool()>& shouldCancel)
{
    if (args.isEmpty()) return -1;
    int fds[2];
    if (pipe (fds) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) { close (fds[0]); close (fds[1]); return -1; }
    if (pid == 0)
    {
        close (fds[0]);
        dup2 (fds[1], STDOUT_FILENO);
        dup2 (fds[1], STDERR_FILENO);
        close (fds[1]);
        std::vector<std::string> storage;
        std::vector<char*> argv;
        storage.reserve ((size_t) args.size());
        argv.reserve ((size_t) args.size() + 1);
        for (auto& a : args) { storage.push_back (a.toStdString()); argv.push_back (storage.back().data()); }
        argv.push_back (nullptr);
        execvp (argv[0], argv.data());
        _exit (127);
    }
    close (fds[1]);
    fcntl (fds[0], F_SETFL, O_NONBLOCK);
    auto startTime = juce::Time::getMillisecondCounter();
    std::string pending;
    char buf[4096];
    bool killed = false;
    for (;;)
    {
        if (shouldCancel && shouldCancel()) { kill (pid, SIGKILL); killed = true; }
        pollfd p { fds[0], POLLIN, 0 };
        poll (&p, 1, 20);
        ssize_t n;
        while ((n = read (fds[0], buf, sizeof (buf))) > 0)
        {
            pending.append (buf, (size_t) n);
            size_t pos;
            while ((pos = pending.find ('\n')) != std::string::npos)
            {
                if (onOutput) onOutput (juce::String (pending.substr (0, pos)));
                pending.erase (0, pos + 1);
            }
        }
        int status = 0;
        pid_t w = waitpid (pid, &status, WNOHANG);
        if (w == pid)
        {
            while ((n = read (fds[0], buf, sizeof (buf))) > 0) pending.append (buf, (size_t) n);
            close (fds[0]);
            if (! pending.empty() && onOutput) onOutput (juce::String (pending));
            if (killed) return -1;
            if (WIFEXITED (status)) return WEXITSTATUS (status);
            return -1;
        }
        if (timeoutMs > 0 && (int) (juce::Time::getMillisecondCounter() - startTime) > timeoutMs)
        {
            kill (pid, SIGKILL);
            waitpid (pid, nullptr, 0);
            close (fds[0]);
            return -1;
        }
    }
}
#endif
}
