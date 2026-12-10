#include "../Source/PluginEditor.h"
#include "../Source/PluginProcessor.h"
#include "NativeWindowCapture.h"
#include <cstdio>
// Explicit local installed-effect probe. No scan/load of arbitrary saved paths,
// no screenshots, and no Open UI button action: the main slot must show it.
int main(int argc,char** argv){
    if(argc!=2){std::fprintf(stderr,"Expected an installed VST3 effect bundle\n");return 2;}
    juce::ScopedJuceInitialiser_GUI gui;
    auto processor=std::make_unique<SkellPresetAudioProcessor>();processor->prepareToPlay(48000.,512);processor->clearRackToEmpty();
    const juce::File path(juce::String::fromUTF8(argv[1]));
    using Host=skellpreset::host::HostedVST3;std::vector<Host::EffectChoice> choices;
    if(Host::inspectEffects(path,choices).failed()||choices.empty())return 3;
    const auto result=processor->loadHostedVST3(0,path,choices.front().identifier,&choices.front().description);
    if(result.failed()){std::fprintf(stderr,"LOAD FAILED %s\n",result.getErrorMessage().toRawUTF8());return 4;}
    auto* plugin=processor->hostedVST3InstanceForUI(0);if(!plugin||!plugin->hasEditor())return 5;
    const int latency=processor->getLatencySamples();
    for(int cycle=0;cycle<2;++cycle){
        auto editor=std::make_unique<SkellPresetAudioProcessorEditor>(*processor);editor->dismissGuidedTourForScreenshot();
        editor->configureForScreenshot(0,1,false);editor->selectRackSlotForScreenshot(0,0);
        editor->addToDesktop(juce::ComponentPeer::windowIsTemporary);editor->setAlwaysOnTop(true);editor->setVisible(true);
        for(int width:{818,1168,1460}){
            editor->setSize(width,width==818?482:width==1168?688:860);
            const bool automatic=pumpNativeAuditUntil([&]{auto* view=plugin->getActiveEditor();if(!view||!view->isShowing())return false;
               #if JUCE_WINDOWS
                if(!view->getPeer()||!editor->getPeer())return false;
                const auto root=static_cast<HWND>(editor->getPeer()->getNativeHandle()),child=static_cast<HWND>(view->getPeer()->getNativeHandle());
                return IsChild(root,child)&&IsWindowVisible(child);
               #else
                return editor->isParentOf(view);
               #endif
            });
            if(!automatic){auto* view=plugin->getActiveEditor();std::fprintf(stderr,"INLINE FAILED cycle=%d width=%d editor=%p size=%dx%d visible=%d\n",cycle,width,static_cast<void*>(view),view?view->getWidth():0,view?view->getHeight():0,view?view->isShowing():0);return 6;}
           #if JUCE_WINDOWS
            const auto window=static_cast<HWND>(editor->getPeer()->getNativeHandle());
            if((GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_LAYERED)!=0)return 7;
           #endif
            // VST3 content scaling may acknowledge resize asynchronously.
            // Inspect settled geometry rather than the previous frame's size.
            const auto findSurface=[](auto&& self,juce::Component& c)->juce::Component*{if(c.getProperties().getWithDefault("hostedEditorAttached",false))return &c;for(auto* child:c.getChildren())if(auto* found=self(self,*child))return found;return nullptr;};
            const auto resizedAt=juce::Time::getMillisecondCounter();
            if(!pumpNativeAuditUntil([&]{return juce::Time::getMillisecondCounter()-resizedAt>=150;},3000))return 15;
            if(!pumpNativeAuditUntil([&]{auto* surface=findSurface(findSurface,*editor);return surface&&(bool)surface->getProperties().getWithDefault("hostedEditorFitSettled",false);},3000))return 15;
            if(processor->getLatencySamples()!=latency)return 8;
            auto* view=plugin->getActiveEditor();std::printf("INLINE cycle=%d host_width=%d editor=%dx%d automatic=PASS\n",cycle,width,view->getWidth(),view->getHeight());
            if(width==1168){
                auto button=[&](const juce::String& text){juce::Button* found=nullptr;
                    auto visit=[&](auto&& self,juce::Component& c)->void{if(auto* b=dynamic_cast<juce::Button*>(&c))if(b->isShowing()&&b->getButtonText()==text)found=b;for(auto* child:c.getChildren())self(self,*child);};visit(visit,*editor);return found;};
                auto* detach=button("DETACH UI");if(!detach)return 12;detach->onClick();
                // A floating editor remains reattachable after rack navigation.
                editor->selectRackSlotForScreenshot(1,0);editor->selectRackSlotForScreenshot(0,0);
                if(!pumpNativeAuditUntil([&]{return button("REATTACH UI")!=nullptr;}))return 13;
                button("REATTACH UI")->onClick();
                if(!pumpNativeAuditUntil([&]{return plugin->getActiveEditor()!=nullptr&&plugin->getActiveEditor()->isShowing()&&button("DETACH UI")!=nullptr;}))return 14;
                view=plugin->getActiveEditor();std::puts("DETACH / REATTACH actual VST3 editor=PASS");
            }
            if(width==818){
                const auto find=[](auto&& self,juce::Component& c)->juce::Component*{if(c.getProperties().getWithDefault("hostedEditorAttached",false))return &c;for(auto* child:c.getChildren())if(auto* found=self(self,*child))return found;return nullptr;};
                auto* surface=find(find,*editor);if(!surface)return 10;int expectedX=0,expectedY=0,moved=0;
                std::printf("FIT scale=%.2f accepted=%d\n",(double)surface->getProperties().getWithDefault("hostedEditorFitScale",1.),(bool)surface->getProperties().getWithDefault("hostedEditorFitApplied",false));
                for(auto* child:surface->getChildren())if(auto* bar=dynamic_cast<juce::ScrollBar*>(child)){
                    const double end=bar->getMaximumRangeLimit()-bar->getCurrentRangeSize();
                    if(end>0.){bar->setCurrentRangeStart(end,juce::sendNotificationSync);++moved;}
                    const int offset=-juce::roundToInt(bar->getCurrentRangeStart());if(bar->isVertical())expectedY=offset;else expectedX=offset;
                }
                if(!pumpNativeAuditUntil([&]{return view->getX()==expectedX&&view->getY()==expectedY;}))return 11;
                std::printf("SCROLL axes=%d position=%d,%d reachable=PASS\n",moved,expectedX,expectedY);
                for(auto* child:surface->getChildren())if(auto* bar=dynamic_cast<juce::ScrollBar*>(child))bar->setCurrentRangeStart(0.,juce::sendNotificationSync);
            }
        }
        editor.reset();if(plugin->getActiveEditor()!=nullptr)return 9;
    }
    std::puts("PASS actual main editor automatically embeds installed VST3, resizes, closes and reopens without Open UI");return 0;
}
