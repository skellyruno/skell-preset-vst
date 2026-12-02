#pragma once
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifdef small
#undef small
#endif
#ifdef near
#undef near
#endif
#ifdef far
#undef far
#endif
namespace skellpreset::host {
// Match the actual parent HWND's awareness when creating a local native child.
// A thread's default can differ from JUCE's peer; SetParent rejects that
// in-process mismatch on current Windows. Restore the caller's context always.
class WindowDpiScope {
    using Setter=HANDLE (WINAPI*)(HANDLE);
    using Getter=HANDLE (WINAPI*)(HWND);
    Setter setter=nullptr;HANDLE previous=nullptr;
public:
    explicit WindowDpiScope(HWND reference){
        const auto user=GetModuleHandleW(L"user32.dll");
        setter=reinterpret_cast<Setter>(GetProcAddress(user,"SetThreadDpiAwarenessContext"));
        const auto getter=reinterpret_cast<Getter>(GetProcAddress(user,"GetWindowDpiAwarenessContext"));
        if(setter&&getter&&reference)previous=setter(getter(reference));
    }
    ~WindowDpiScope(){if(setter&&previous)setter(previous);}
    WindowDpiScope(const WindowDpiScope&)=delete;
    WindowDpiScope& operator=(const WindowDpiScope&)=delete;
};
}
#endif
