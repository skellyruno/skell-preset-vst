#include <JuceHeader.h>
#include "../Source/host/HostedNativeFL.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
static DWORD ownedWorkerPid(){
    const auto snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snapshot==INVALID_HANDLE_VALUE)return 0;
    PROCESSENTRY32W entry{};entry.dwSize=sizeof(entry);DWORD result=0;
    if(Process32FirstW(snapshot,&entry))do{if(entry.th32ParentProcessID==GetCurrentProcessId()&&std::wstring(entry.szExeFile)==L"skell-preset-native-worker.exe"){result=entry.th32ProcessID;break;}}while(Process32NextW(snapshot,&entry));
    CloseHandle(snapshot);return result;
}
struct EditorSearch{DWORD pid=0;HWND window=nullptr;};
static BOOL CALLBACK findOriginalWindow(HWND window,LPARAM context){
    auto& search=*reinterpret_cast<EditorSearch*>(context);DWORD pid=0;GetWindowThreadProcessId(window,&pid);
    if(pid==search.pid&&IsWindowVisible(window)){search.window=window;return FALSE;}return TRUE;
}
static BOOL CALLBACK countOriginalChildren(HWND,LPARAM context){++*reinterpret_cast<unsigned*>(context);return TRUE;}
#endif
using namespace skellpreset;
static bool waitOnline(host::HostedNativeFL& rack){
    for(int i=0;i<320;++i){rack.poll();const int event=rack.consumeLoadEvent(0);if(event)return event>0;juce::Thread::sleep(50);}
    return false;
}
int main(int argc,char** argv){
    juce::ScopedJuceInitialiser_GUI gui;
    const auto unicode=juce::String::fromUTF8(u8"C:\\FL テスト\\Voix é\\声 😀\\");
    if(nativecatalog::displayPath(nativecatalog::pathOf(unicode))!=unicode)return 1;
    if(host::HostedNativeFL::valid({"../bad",{},"1.AA"})||host::HostedNativeFL::decodePayload("99999999.AAAA"))return 2;
    auto found=nativecatalog::installedEffects();
    const juce::String wanted=argc>1?juce::String::fromUTF8(argv[1]):juce::String("Fruity Limiter");
    const nativecatalog::Effect* selected=nullptr;
    for(const auto& e:found)if(nativecatalog::displayPath(e.name)==wanted)selected=&e;
    if(!selected){std::fprintf(stderr,"MISSING %s\n",wanted.toRawUTF8());return 3;}
    host::HostedNativeFL rack;
    for(int arg=2;arg<argc;++arg)if(juce::String(argv[arg])=="--low-latency")rack.setBlockSize(128);
    auto result=rack.load(0,*selected,48000.);
    if(result.failed()||!waitOnline(rack)){std::fprintf(stderr,"LOAD FAILED %s: %s / %s\n",wanted.toRawUTF8(),result.getErrorMessage().toRawUTF8(),rack.status(0).toRawUTF8());return 4;}
    double energy=0.;int finite=0;
    for(int block=0;block<180;++block){std::array<float,256> l{},r{};
        for(int n=0;n<256;++n){l[(size_t)n]=.05f*std::sin(float(block*256+n)*.071f);r[(size_t)n]=l[(size_t)n]*.8f;}
        {host::HostedNativeFL::ReadScope audio(rack);audio.process(0,l.data(),r.data(),256,120.,true,false);}
        for(float sample:l){if(!std::isfinite(sample))return 5;energy+=sample*sample;++finite;}
        rack.poll();juce::Thread::sleep(6);
    }
    for(int i=0;i<40&&rack.saved(0).payload.isEmpty();++i){rack.poll();juce::Thread::sleep(25);}
    const auto saved=rack.saved(0);
    std::printf("ORIGINAL name=%s frames=%d energy=%.9g latency=%d state_chars=%d wet_packets=%u missed=%u status=%s\n",wanted.toRawUTF8(),finite,energy,rack.latency(0),saved.payload.length(),rack.receivedForTest(0),rack.missedForTest(0),rack.status(0).toRawUTF8());
    if(energy<=0.||saved.payload.isEmpty()||rack.receivedForTest(0)<10)return 6;
    std::array<host::OriginalFLState,16> wantedState{},fresh{};wantedState[0]=saved;
    host::HostedNativeFL::CaptureTicket ticket;
    if(rack.beginStateCapture(wantedState,ticket).failed()||!ticket.generation[0]||!ticket.revision[0])return 19;
    bool ready=true;
    if(rack.pollStateCapture(ticket,fresh,ready).failed()||ready)return 20; // cached response is never fresh
    for(int i=0;i<500&&!ready;++i){rack.poll();if(rack.pollStateCapture(ticket,fresh,ready).failed())return 21;juce::Thread::sleep(10);}
    if(!ready||!host::HostedNativeFL::valid(fresh[0])||fresh[0].payload.isEmpty()||fresh[0].identity!=saved.identity)return 22;
    std::puts("FRESH_STATE post_request_capture=PASS cached_response_rejected=PASS");
    if(argc>2&&(juce::String(argv[2])=="--editor"||juce::String(argv[2])=="--embed")){
       #if JUCE_WINDOWS
        EditorSearch search{ownedWorkerPid(),nullptr};if(search.pid==0)return 8;
        rack.openEditor(0);
        for(int i=0;i<100&&!search.window;++i){EnumWindows(findOriginalWindow,reinterpret_cast<LPARAM>(&search));rack.poll();juce::Thread::sleep(25);}
        if(!search.window)return 9;
        RECT rect{};GetWindowRect(search.window,&rect);unsigned children=0;EnumChildWindows(search.window,countOriginalChildren,reinterpret_cast<LPARAM>(&children));
        if(children==0||rect.right-rect.left<100||rect.bottom-rect.top<100)return 10;
        PostMessageW(search.window,WM_CLOSE,0,0);juce::Thread::sleep(200);
        if(IsWindowVisible(search.window))return 11;
        rack.openEditor(0);for(int i=0;i<40&&!IsWindowVisible(search.window);++i){rack.poll();juce::Thread::sleep(25);}
        if(!IsWindowVisible(search.window))return 12;
        std::printf("EDITOR vendor_children=%u width=%ld height=%ld dpi=%u close_reopen=PASS\n",children,rect.right-rect.left,rect.bottom-rect.top,GetDpiForWindow(search.window));
        if(juce::String(argv[2])=="--embed"){
            auto view=rack.createEditorView(0);if(!view)return 13;
            view->setOpaque(true);view->setBounds(30,30,480,260);view->addToDesktop(juce::ComponentPeer::windowIsTemporary);view->setVisible(true);
            struct Wait final:juce::Timer{int ticks=0;juce::Component& view;explicit Wait(juce::Component& v):view(v){}void timerCallback()override{if(++ticks>=100||view.getProperties().getWithDefault("originalEditorAttached",false)){stopTimer();juce::MessageManager::getInstance()->stopDispatchLoop();}}} wait(*view);
            wait.startTimer(50);juce::MessageManager::getInstance()->runDispatchLoop();
            if(!view->getProperties().getWithDefault("originalEditorAttached",false))return 14;
            DWORD owner=0;GetWindowThreadProcessId(GetParent(search.window),&owner);if(owner!=GetCurrentProcessId())return 15;
            if(GetAncestor(search.window,GA_ROOT)!=view->getPeer()->getNativeHandle()||!IsWindowVisible(search.window))return 18;
            RECT clip{};if(!GetClientRect(GetParent(search.window),&clip)||clip.right<460||clip.bottom<240)return 32;
            std::printf("FIRST_ATTACH viewport=%ldx%ld full_content_pane=PASS\n",clip.right,clip.bottom);
            view->setSize(360,180);
            view.reset();
            if(GetParent(search.window)!=nullptr||IsWindowVisible(search.window))return 16;
            rack.openEditor(0);for(int i=0;i<40&&!IsWindowVisible(search.window);++i){rack.poll();juce::Thread::sleep(25);}
            if(!IsWindowVisible(search.window))return 17;
            std::puts("EMBED parent_process=PASS automatic_attach=PASS resize=PASS detach_reopen=PASS");
        }
       #endif
    }
    // Transactional state replacement; a held lease remains valid while the
    // replacement starts and the original saved blob is restored unpublished.
    {
        if(rack.beginStateCapture(wantedState,ticket).failed())return 23;
        host::HostedNativeFL::ReadScope held(rack);
        if(rack.load(0,*selected,48000.,saved.payload).failed()||!waitOnline(rack))return 7;
        if(rack.pollStateCapture(ticket,fresh,ready).wasOk())return 24;
        std::array<float,32> l{},r{};held.process(0,l.data(),r.data(),32,120.,false,false);
    }
    rack.poll();
    if(rack.beginStateCapture(wantedState,ticket).failed())return 25;
    rack.detach(0);
    if(rack.pollStateCapture(ticket,fresh,ready).wasOk())return 26;
    std::puts("FRESH_STATE replaced_or_removed_worker_rejected=PASS");
    std::puts("PASS original installed DSP render, bounded state capture/restore and deferred replacement");
    return 0;
}
