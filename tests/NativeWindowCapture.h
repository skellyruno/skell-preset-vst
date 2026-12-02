#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#if JUCE_WINDOWS
#include "../Source/host/WindowDpiScope.h"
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
#endif
// Bounded Windows test-loop pumping. stopDispatchLoop permanently shuts down
// JUCE's manager, so it must not be used between multiple audit captures.
inline bool pumpNativeAuditUntil(const std::function<bool()>& ready,int timeoutMs=5000){
   #if JUCE_WINDOWS
    const auto deadline=juce::Time::getMillisecondCounter()+static_cast<juce::uint32>(timeoutMs);
    do{
        MSG message{};while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){
            if(message.message==WM_QUIT)return false;TranslateMessage(&message);DispatchMessageW(&message);
        }
        if(ready())return true;juce::Thread::sleep(5);
    }while(static_cast<juce::int32>(deadline-juce::Time::getMillisecondCounter())>0);
   #endif
    return ready();
}
// Native child HWNDs are absent from JUCE component snapshots. For the local
// original-editor audit, capture the actual visible client pixels instead.
inline juce::Image captureVisibleNativeClient(juce::Component& component){
   #if JUCE_WINDOWS
    const auto* peer=component.getPeer();if(!peer)return {};
    const auto window=static_cast<HWND>(peer->getNativeHandle());skellpreset::host::WindowDpiScope dpi(nullptr);RECT rect{};
    if((GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_LAYERED)!=0){std::fprintf(stderr,"Native editor audit rejected a layered host window\n");return {};}
    RECT rootRect{};GetWindowRect(window,&rootRect);std::fprintf(stderr,"NATIVE root dpi=%u rect=%ld,%ld,%ld,%ld\n",GetDpiForWindow(window),rootRect.left,rootRect.top,rootRect.right,rootRect.bottom);
    EnumChildWindows(window,[](HWND child,LPARAM)->BOOL{RECT r{};GetWindowRect(child,&r);wchar_t name[96]{};GetClassNameW(child,name,96);std::fprintf(stderr,"NATIVE child class=%ls visible=%d dpi=%u rect=%ld,%ld,%ld,%ld\n",name,IsWindowVisible(child),GetDpiForWindow(child),r.left,r.top,r.right,r.bottom);return TRUE;},0);
    if(!GetClientRect(window,&rect)||rect.right<=0||rect.bottom<=0)return {};
    POINT origin{};ClientToScreen(window,&origin);
    BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=rect.right;
    info.bmiHeader.biHeight=-rect.bottom;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    const auto screen=GetDC(nullptr),memory=CreateCompatibleDC(screen);void* pixels=nullptr;
    const auto bitmap=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    juce::Image result;
    if(memory&&bitmap&&pixels){
        const auto previous=SelectObject(memory,bitmap);
        if(BitBlt(memory,0,0,rect.right,rect.bottom,screen,origin.x,origin.y,SRCCOPY|CAPTUREBLT)){
            result=juce::Image(juce::Image::ARGB,rect.right,rect.bottom,false);juce::Image::BitmapData target(result,juce::Image::BitmapData::writeOnly);
            for(int y=0;y<rect.bottom;++y){auto* line=target.getLinePointer(y);std::memcpy(line,static_cast<const unsigned char*>(pixels)+static_cast<size_t>(y)*static_cast<size_t>(rect.right)*4,static_cast<size_t>(rect.right)*4);for(int x=0;x<rect.right;++x)line[x*4+3]=255;}
        }
        SelectObject(memory,previous);
    }
    if(bitmap)DeleteObject(bitmap);if(memory)DeleteDC(memory);if(screen)ReleaseDC(nullptr,screen);return result;
   #else
    return component.createComponentSnapshot(component.getLocalBounds());
   #endif
}
