#include "NativeHostedEditorView.h"
#if JUCE_WINDOWS
#include "WindowDpiScope.h"
namespace skellpreset::host {namespace {
// A real child peer gives the VST3 wrapper its own coordinate system. Its
// fixed-size native canvas is clipped by the pane and moved by scrollbars;
// it cannot paint over Skell's header, rack, footer or transient menus.
class NativeHostedEditorView final:public juce::Component,private juce::Timer,private juce::ScrollBar::Listener {
    juce::AudioProcessorEditor& editor;
    juce::HWNDComponent pane;
    juce::ScrollBar horizontal{false},vertical{true};
    juce::Rectangle<int> lastArea;double lastScale=0.;int lastWidth=0,lastHeight=0;
    void scrollBarMoved(juce::ScrollBar*,double)override{positionEditor();}
    void positionEditor(){
        if(editor.isOnDesktop())editor.setTopLeftPosition(-juce::roundToInt(horizontal.getCurrentRangeStart()),-juce::roundToInt(vertical.getCurrentRangeStart()));
    }
    void timerCallback()override{
        if(!isShowing()||!getPeer()){editor.setVisible(false);return;}
        const auto parent=static_cast<HWND>(getPeer()->getNativeHandle());WindowDpiScope dpi(parent);
        if(!pane.getHWND()){
            WNDCLASSW clipping{};clipping.lpfnWndProc=DefWindowProcW;clipping.hInstance=GetModuleHandleW(nullptr);
            clipping.lpszClassName=L"SkellNativeEditorClipper";clipping.hbrBackground=reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));RegisterClassW(&clipping);
            pane.setHWND(CreateWindowExW(0,clipping.lpszClassName,L"",WS_POPUP|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,0,0,1,1,nullptr,nullptr,clipping.hInstance,nullptr));
            if(!pane.getHWND())return;pane.setVisible(true);
        }
        const auto area=getPeer()->getAreaCoveredBy(pane);const auto scale=getPeer()->getPlatformScaleFactor();
        if(area!=lastArea||scale!=lastScale){lastArea=area;lastScale=scale;pane.updateHWNDBounds();resized();}
        if(!editor.isOnDesktop()){editor.addToDesktop(0,pane.getHWND());positionEditor();}
        if(!editor.isVisible())editor.setVisible(true);
        if(editor.getWidth()!=lastWidth||editor.getHeight()!=lastHeight){lastWidth=editor.getWidth();lastHeight=editor.getHeight();resized();}
        const auto child=editor.getPeer()?static_cast<HWND>(editor.getPeer()->getNativeHandle()):nullptr;
        getProperties().set("hostedEditorAttached",child&&IsChild(parent,child)&&IsWindowVisible(child));
    }
public:
    explicit NativeHostedEditorView(juce::AudioProcessorEditor& e):editor(e){
        addChildComponent(pane);addAndMakeVisible(horizontal);addAndMakeVisible(vertical);
        for(auto* bar:{&horizontal,&vertical}){bar->setColour(juce::ScrollBar::thumbColourId,juce::Colour(0xff5a6262));bar->addListener(this);}startTimerHz(20);
    }
    ~NativeHostedEditorView()override{stopTimer();editor.setVisible(false);editor.removeFromDesktop();}
    void resized()override{
        auto area=getLocalBounds();horizontal.setBounds(area.removeFromBottom(14).withTrimmedRight(14));vertical.setBounds(area.removeFromRight(14));pane.setBounds(area);
        if(!pane.getHWND())return;WindowDpiScope dpi(static_cast<HWND>(pane.getHWND()));RECT client{};GetClientRect(static_cast<HWND>(pane.getHWND()),&client);
        const int width=juce::jmax(1,static_cast<int>(client.right)),height=juce::jmax(1,static_cast<int>(client.bottom));
        horizontal.setRangeLimits(0.,static_cast<double>(juce::jmax(width,editor.getWidth())));vertical.setRangeLimits(0.,static_cast<double>(juce::jmax(height,editor.getHeight())));
        horizontal.setCurrentRange(horizontal.getCurrentRangeStart(),static_cast<double>(width));vertical.setCurrentRange(vertical.getCurrentRangeStart(),static_cast<double>(height));positionEditor();
    }
};
}
std::unique_ptr<juce::Component> createNativeHostedEditorView(juce::AudioProcessorEditor& editor){return std::make_unique<NativeHostedEditorView>(editor);}
}
#else
namespace skellpreset::host {std::unique_ptr<juce::Component> createNativeHostedEditorView(juce::AudioProcessorEditor&){return {};}}
#endif
