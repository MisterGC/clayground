// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "failingwindowscall.h"

#include <windows.h>

#include <atomic>
#include <cstring>

namespace {

std::atomic<int> callCount{0};

// Stands in for any of the functions: on 64 bit the caller cleans up the
// arguments, and 0 is FALSE and no handle
ULONG_PTR WINAPI failWithoutReason()
{
    ++callCount;
    SetLastError(ERROR_SUCCESS);
    return 0;
}

void **importEntry(HMODULE module, const char *dll, const char *function)
{
    auto *base = reinterpret_cast<BYTE *>(module);
    const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>(base + dos->e_lfanew);
    const auto &dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress)
        return nullptr;
    const auto *import =
        reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR *>(base + dir.VirtualAddress);
    for (; import->Name; ++import) {
        if (_stricmp(reinterpret_cast<const char *>(base + import->Name), dll) != 0
            || !import->OriginalFirstThunk)
            continue;
        const auto *name =
            reinterpret_cast<const IMAGE_THUNK_DATA *>(base + import->OriginalFirstThunk);
        auto *address = reinterpret_cast<IMAGE_THUNK_DATA *>(base + import->FirstThunk);
        for (; name->u1.AddressOfData; ++name, ++address) {
            if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal))
                continue;
            const auto *byName =
                reinterpret_cast<const IMAGE_IMPORT_BY_NAME *>(base + name->u1.AddressOfData);
            if (std::strcmp(reinterpret_cast<const char *>(byName->Name), function) == 0)
                return reinterpret_cast<void **>(&address->u1.Function);
        }
    }
    return nullptr;
}

// The table is read-only once the library is loaded
bool write(void **entry, void *value)
{
    DWORD before = 0;
    if (!VirtualProtect(entry, sizeof(*entry), PAGE_READWRITE, &before))
        return false;
    InterlockedExchangePointer(entry, value);
    VirtualProtect(entry, sizeof(*entry), before, &before);
    return true;
}

} // namespace

FailingWindowsCall::FailingWindowsCall(const char *function)
{
    callCount = 0;
    HMODULE library = GetModuleHandleA(CLAY_DATACHANNEL_DLL);
    void **entry = library ? importEntry(library, "crypt32.dll", function) : nullptr;
    if (!entry)
        return;
    original_ = *entry;
    if (write(entry, reinterpret_cast<void *>(&failWithoutReason)))
        entry_ = entry;
}

FailingWindowsCall::~FailingWindowsCall()
{
    if (entry_)
        write(entry_, original_);
}

int FailingWindowsCall::calls() const
{
    return callCount;
}
