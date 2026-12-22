// (c) Clayground Contributors - MIT License, see "LICENSE" file
#include "keepawake.h"

#ifdef Q_OS_MACOS
// Called through the Objective-C runtime's C interface: an .mm file would need
// the OBJCXX language enabled in every project that adds clayground as a
// subdirectory, for these two calls.
#include <CoreFoundation/CoreFoundation.h>
#include <cstdint>
#include <objc/message.h>
#include <objc/runtime.h>

namespace {
// NSActivityUserInitiated | NSActivityLatencyCritical (NSProcessInfo.h),
// without the bit that keeps the Mac itself from sleeping when idle.
constexpr uint64_t kAtWork = (0x00FFFFFFULL & ~(1ULL << 20)) | 0xFF00000000ULL;

id processInfo()
{
    using Get = id (*)(Class, SEL);
    return reinterpret_cast<Get>(objc_msgSend)(objc_getClass("NSProcessInfo"),
                                               sel_registerName("processInfo"));
}
} // namespace
#endif

KeepAwake::KeepAwake(QObject *parent) : QObject(parent) {}

KeepAwake::~KeepAwake()
{
    end();
}

void KeepAwake::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    if (active)
        begin();
    else
        end();
    emit activeChanged();
}

void KeepAwake::begin()
{
#ifdef Q_OS_MACOS
    using Begin = id (*)(id, SEL, uint64_t, CFStringRef);
    id activity = reinterpret_cast<Begin>(objc_msgSend)(
        processInfo(), sel_registerName("beginActivityWithOptions:reason:"), kAtWork,
        CFSTR("renders for a VR headset"));
    using Retain = id (*)(id, SEL);
    m_activity = reinterpret_cast<Retain>(objc_msgSend)(activity, sel_registerName("retain"));
#endif
}

void KeepAwake::end()
{
#ifdef Q_OS_MACOS
    if (!m_activity)
        return;
    id activity = static_cast<id>(m_activity);
    using End = void (*)(id, SEL, id);
    reinterpret_cast<End>(objc_msgSend)(processInfo(), sel_registerName("endActivity:"), activity);
    using Release = void (*)(id, SEL);
    reinterpret_cast<Release>(objc_msgSend)(activity, sel_registerName("release"));
    m_activity = nullptr;
#endif
}
