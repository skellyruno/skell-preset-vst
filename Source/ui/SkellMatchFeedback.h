#pragma once
#include <JuceHeader.h>
#include "MatchFeedbackState.h"
#include <array>
#include <cmath>
#include <functional>
// A short, UI-only handoff from the Match orb to the rows actually changed.
// No parameters, audio state, persistent settings or native windows are owned.
class SkellMatchFeedback final:public juce::Component,private juce::Timer {
    using P=juce::Point<float>;using Rect=juce::Rectangle<float>;
    struct Dust {P spread,jitter;float delay=0,travel=0,radius=1;int target=0;};
    std::array<Dust,72> dust{};std::array<int,16> targets{};std::array<float,16> arrival{};
    int targetCount=0,particleCount=0;P origin;juce::Colour accent;double started=0,forcedElapsed=-1;float duration=0;Rect dirty;
    std::function<Rect(int)> resolve;
    double elapsed()const{return forcedElapsed>=0?forcedElapsed:juce::Time::getMillisecondCounterHiRes()-started;}
    static P curve(P a,P b,P c,P d,float t){const float q=1.f-t;return a*(q*q*q)+b*(3.f*q*q*t)+c*(3.f*q*t*t)+d*(t*t*t);}
    P destination(const Dust& p,Rect box)const{const float side=origin.x<box.getCentreX()?.22f:.78f;return {box.getX()+box.getWidth()*side+p.jitter.x*box.getWidth()*.10f,box.getCentreY()+p.jitter.y*box.getHeight()*.17f};}
    P position(const Dust& p,Rect box,float t)const{const auto end=destination(p,box);const float sign=end.x>=origin.x?1.f:-1.f;const float u=t*t*(3.f-2.f*t);return curve(origin+p.spread,origin+P{sign*90.f,p.spread.y*.75f},end-P{sign*90.f,p.spread.y*.18f},end,u);}
    void timerCallback()override{
        if(!isShowing()||elapsed()>=duration){cancel();return;}
        Rect next;bool any=false;
        if(resolve)for(int i=0;i<targetCount;++i){const auto r=resolve(targets[static_cast<size_t>(i)]);if(!r.isEmpty()){next=next.getUnion(r);any=true;}}
        if(!any){cancel();return;}
        next=next.getUnion(Rect(origin.x-90,origin.y-90,180,180)).expanded(12);
        const auto damage=dirty.getUnion(next).getSmallestIntegerContainer();dirty=next;repaint(damage);
    }
public:
    SkellMatchFeedback(){setInterceptsMouseClicks(false,false);setWantsKeyboardFocus(false);setVisible(false);}
    ~SkellMatchFeedback()override{stopTimer();}
    void setTargetResolver(std::function<Rect(int)> callback){resolve=std::move(callback);}
    bool active()const noexcept{return isVisible()&&particleCount>0;}
    void cancel(){stopTimer();particleCount=targetCount=0;forcedElapsed=-1;setVisible(false);}
    void launch(P from,const skellpreset::matchFeedback::SlotMask& changed,juce::Colour colour,float spread=75.f){
        cancel();if(!resolve)return;origin=from;accent=colour;arrival.fill(1.e9f);
        for(size_t s=0;s<changed.size();++s)if(changed[s]&&!resolve(static_cast<int>(s)).isEmpty())targets[static_cast<size_t>(targetCount++)]=static_cast<int>(s);
        // A global-level-only change lands in the rack header, never in a
        // row whose effect/settings did not change.
        if(targetCount==0){if(resolve(-1).isEmpty())return;targets[0]=-1;targetCount=1;}
        juce::Random random(0x534b454c4cull);particleCount=juce::jmin(static_cast<int>(dust.size()),juce::jmax(56,targetCount*7));duration=0;
        for(int i=0;i<particleCount;++i){auto& p=dust[static_cast<size_t>(i)];p.target=i%targetCount;const float angle=random.nextFloat()*juce::MathConstants<float>::twoPi,radius=spread*(.30f+.65f*std::sqrt(random.nextFloat()));
            p.spread={std::cos(angle)*radius,std::sin(angle)*radius*.8f};p.jitter={random.nextFloat()*2.f-1.f,random.nextFloat()*2.f-1.f};p.delay=random.nextFloat()*210.f;p.travel=800.f+random.nextFloat()*260.f;p.radius=.70f+random.nextFloat()*1.05f;
            arrival[static_cast<size_t>(p.target)]=juce::jmin(arrival[static_cast<size_t>(p.target)],p.delay+p.travel);duration=juce::jmax(duration,p.delay+p.travel+650.f);
        }
        started=juce::Time::getMillisecondCounterHiRes();forcedElapsed=-1;dirty={};setVisible(true);toFront(false);startTimerHz(45);timerCallback();
    }
    bool advanceForScreenshot(float seconds){if(!active())return false;forcedElapsed=juce::jlimit(0.,static_cast<double>(duration),static_cast<double>(seconds)*1000.);timerCallback();return active();}
    void paint(juce::Graphics& g)override{
        if(!resolve)return;const float time=static_cast<float>(elapsed());
        for(int i=0;i<particleCount;++i){const auto& p=dust[static_cast<size_t>(i)];const auto box=resolve(targets[static_cast<size_t>(p.target)]);if(box.isEmpty())continue;const float t=(time-p.delay)/p.travel;if(t<=0.f||t>=1.f)continue;
            const float alpha=juce::jmin(1.f,t*7.f)*juce::jmin(1.f,(1.f-t)*9.f);const auto centre=position(p,box,t),tail=position(p,box,juce::jmax(0.f,t-.035f));const float r=p.radius*(1.f-.25f*t);
            g.setColour(accent.withAlpha(alpha*.20f));g.drawLine({tail,centre},.65f);g.fillEllipse(centre.x-r*2.4f,centre.y-r*2.4f,r*4.8f,r*4.8f);
            g.setColour(juce::Colours::white.interpolatedWith(accent,.22f).withAlpha(alpha*.90f));g.fillEllipse(centre.x-r,centre.y-r,r*2.f,r*2.f);
        }
        for(int i=0;i<targetCount;++i){const float age=time-arrival[static_cast<size_t>(i)];if(age<0.f||age>650.f)continue;const auto box=resolve(targets[static_cast<size_t>(i)]);if(box.isEmpty())continue;
            const float strength=std::exp(-age/230.f);g.setColour(accent.withAlpha(.14f*strength));g.fillRoundedRectangle(box,6.f);g.setColour(accent.withAlpha(.85f*strength));g.drawRoundedRectangle(box.reduced(.6f),6.f,1.3f);
        }
    }
};
