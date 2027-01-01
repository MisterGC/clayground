// (c) Clayground Contributors - MIT License, see "LICENSE" file
#pragma once

// As long as the object lives, a crypt32 function that libdatachannel calls
// fails and names no reason: it returns 0 and GetLastError() is 0 (#860).
// Windows has no input that does this on demand, so the function's entry in
// the library's import table is exchanged; the library needs nothing for it.

class FailingWindowsCall
{
public:
    explicit FailingWindowsCall(const char *function);
    ~FailingWindowsCall();
    FailingWindowsCall(const FailingWindowsCall &) = delete;
    FailingWindowsCall &operator=(const FailingWindowsCall &) = delete;

    // Whether the library has the function in its import table
    bool installed() const { return entry_ != nullptr; }
    // How often the library has called it
    int calls() const;

private:
    void **entry_ = nullptr;
    void *original_ = nullptr;
};
