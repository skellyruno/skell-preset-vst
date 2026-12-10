#pragma once
#include <JuceHeader.h>
#include "Theme.h"
#include <cmath>
#include <array>

// Shared machined dial face for the drawer and native rotary effect controls.
// Optional family metal tint is used only by effect controls. All attachments stay unchanged.
class SkellDrawerDial final : public juce::LookAndFeel_V4 {
public:
    static constexpr const char* neutralProperty="skellDrawerNeutral";
    static constexpr const char* metalProperty="skellEffectMetal";
    static constexpr const char* profileProperty="skellEffectGrip";
    SkellDrawerDial(){
        setColour(juce::BubbleComponent::backgroundColourId,juce::Colour(0xff171d1b));
        setColour(juce::BubbleComponent::outlineColourId,juce::Colour(0xff4d6057));
    }
    juce::Font getSliderPopupFont(juce::Slider&) override {return Theme::font(12.f,true);}
    void drawRotarySlider(juce::Graphics& g,int x,int y,int w,int h,float position,
                          float start,float end,juce::Slider& slider) override {
        if(w<8||h<8)return;
        position=std::isfinite(position)?juce::jlimit(0.f,1.f,position):0.f;
        const auto b=juce::Rectangle<float>((float)x,(float)y,(float)w,(float)h);
        const float cx=b.getCentreX(),cy=b.getCentreY(),r=juce::jmin(b.getWidth(),b.getHeight())*.5f-5.f;
        const int family=juce::jlimit(0,6,(int)slider.getProperties().getWithDefault(metalProperty,0));
        const int profile=family==0?0:juce::jlimit(0,5,(int)slider.getProperties().getWithDefault(profileProperty,0));
        const float ring=r*.94f,body=r*(family==5?.89f:.86f),cap=r*(profile==0?(family==2?.67f:family==6?.76f:.72f):family==6?.69f:.64f);
        const bool neutral=static_cast<bool>(slider.getProperties().getWithDefault(neutralProperty,false));
        const bool engaged=slider.isEnabled()&&(slider.isMouseOverOrDragging()||slider.hasKeyboardFocus(true));
        const float detail=slider.isEnabled()?1.f:.44f;
        const auto accent=slider.findColour(juce::Slider::rotarySliderFillColourId);
        const auto disc=[&](float radius){return juce::Rectangle<float>(cx-radius,cy-radius,2.f*radius,2.f*radius);};
        const auto paintHousing=[&](float radius,float offset,bool fill,float thickness){
            if(profile==0){const auto shape=disc(radius).translated(0.f,offset);if(fill)g.fillEllipse(shape);else g.drawEllipse(shape,thickness);return;}
            const auto t=juce::AffineTransform::scale(radius).translated(cx,cy+offset);
            const auto& shape=gripPath(profile);
            if(fill)g.fillPath(shape,t);else g.strokePath(shape,juce::PathStrokeType(thickness,juce::PathStrokeType::curved,juce::PathStrokeType::rounded),t);
        };
        g.setColour(juce::Colour(0xff050607).withAlpha(.83f));paintHousing(body+3.f,2.5f,true,0.f);
        auto bezel=juce::ColourGradient(juce::Colour(neutral?0xff3a3b3b:0xff79817d),cx-body*.7f,cy-body,
                                      juce::Colour(0xff090b0b),cx+body*.4f,cy+body,false);
        bezel.addColour(.37,juce::Colour(neutral?0xff292b2b:0xff39423e));
        g.setGradientFill(bezel);paintHousing(body,0.f,true,0.f);
        g.setColour(juce::Colour(0xff060808));paintHousing(body,0.f,false,1.1f);
        g.setColour(juce::Colour(0xff929e99).withAlpha(neutral?.12f:.32f));paintHousing(body-1.25f,0.f,false,.85f);
        g.setColour(juce::Colour(0xff070909).withAlpha(.85f));paintHousing(body-3.1f,0.f,false,1.4f);
        g.setColour(juce::Colour(0xff080a0a));g.fillEllipse(disc(cap+1.8f));
        // Actual machined ribs on the outer housing, distinct to each family.
        // Draw a single bounded path, with no per-frame images or textures.
        if(family!=0 && family!=4 && profile==0){
            juce::Path grooves;const int count=family==1?16:family==2?28:family==3?12:family==5?20:24;
            const float innerRadius=body-(family==5?4.7f:3.2f),outerRadius=body-.7f;
            for(int n=0;n<count;++n){const float theta=juce::MathConstants<float>::twoPi*(float)n/count;
                const float sx=std::sin(theta),sy=std::cos(theta);
                grooves.startNewSubPath(cx+sx*innerRadius,cy+sy*innerRadius);grooves.lineTo(cx+sx*outerRadius,cy+sy*outerRadius);}
            g.setColour(juce::Colour(0xff070b09).withAlpha(.68f*detail));g.strokePath(grooves,juce::PathStrokeType(family==5?1.2f:.8f));
        }
        const auto& face=metalCap(neutral,family);
        g.setOpacity(detail);g.drawImageTransformed(face,juce::AffineTransform::scale(2.f*cap/(float)face.getWidth()).translated(cx-cap,cy-cap));
        g.setOpacity(1.f);
        g.setColour(juce::Colour(0xffa1aaa5).withAlpha((neutral?.15f:.38f)*detail));g.drawEllipse(disc(cap-.5f),.75f);
        // The shallow chamfer catches light on the top half, not an extra
        // full neon ring. Scale-dependent radius keeps large effect dials
        // from reading as flat, oversized versions of the compact knobs.
        juce::Path chamfer;chamfer.addCentredArc(cx,cy,cap-1.8f,cap-1.8f,0.f,-1.28f,.95f,true);
        g.setColour(juce::Colour(0xffb3c0b9).withAlpha((neutral?.07f:.22f)*detail));
        g.strokePath(chamfer,juce::PathStrokeType(juce::jlimit(.65f,1.25f,r*.018f)));
        // Separate narrow machined track: one arc, no extra tick halo.
        juce::Path track,active;
        track.addCentredArc(cx,cy,ring,ring,0.f,start,end,true);
        const auto roundStroke=[](float t){return juce::PathStrokeType(t,juce::PathStrokeType::curved,juce::PathStrokeType::rounded);};
        g.setColour(juce::Colour(0xff080a0a).withAlpha(.9f));g.strokePath(track,roundStroke(4.1f));
        g.setColour(juce::Colour(0xff626967).withAlpha((neutral?.25f:.38f)*detail));g.strokePath(track,roundStroke(2.f));
        const float angle=start+(end-start)*position;
        // A bipolar control is neutral at its actual zero, not at the
        // minimum. Keep the existing position mapping and host values.
        const bool bipolar=slider.getMinimum()<0. && slider.getMaximum()>0.;
        const float zero=bipolar?(float)slider.valueToProportionOfLength(0.):0.f;
        const float origin=start+(end-start)*zero;
        if(std::abs(position-zero)>.0001f){
            active.addCentredArc(cx,cy,ring,ring,0.f,juce::jmin(angle,origin),juce::jmax(angle,origin),true);
            if(!neutral){
                g.setColour(accent.withAlpha((engaged?.19f:.11f)*detail));g.strokePath(active,roundStroke(5.2f));
                g.setColour(accent.withAlpha((engaged?.92f:.76f)*detail));g.strokePath(active,roundStroke(2.15f));
                g.setColour(accent.interpolatedWith(juce::Colours::white,.34f).withAlpha(.58f*detail));g.strokePath(active,roundStroke(.65f));
            }else{
                g.setColour(juce::Colour(0xff626565).withAlpha(.28f*detail));g.strokePath(active,roundStroke(2.f));
            }
        }
        // Fine engraved index marks, with a longer center detent on the
        // bipolar controls. Keep these outside the luminous value track.
        const int intervals=family==2?12:family==6?8:4;
        for(int i=0;i<=intervals;++i){
            const float tick=start+(end-start)*(float)i/intervals;
            const float sx=std::sin(tick),sy=-std::cos(tick);
            const bool centre=bipolar&&i==intervals/2;
            const float from=ring+2.5f,to=ring+(centre?5.f:3.9f);
            g.setColour(juce::Colour(0xffb0bab5).withAlpha((centre?.48f:.19f)*detail));
            g.drawLine(cx+sx*from,cy+sy*from,cx+sx*to,cy+sy*to,centre?1.f:.65f);
        }
        // Input/output remain visibly powered at the center without
        // implying a nonzero gain. Neutral macro arcs stay desaturated.
        if(bipolar&&!neutral&&std::abs(position-zero)<=.0001f){
            const float sx=std::sin(origin),sy=-std::cos(origin);
            g.setColour(accent.withAlpha(.43f*detail));
            g.fillEllipse(cx+sx*ring-1.05f,cy+sy*ring-1.05f,2.1f,2.1f);
        }
        const float sn=std::sin(angle),cs=-std::cos(angle);
        const auto inner=juce::Point<float>(cx+sn*cap*.43f,cy+cs*cap*.43f);
        const auto outer=juce::Point<float>(cx+sn*cap*.87f,cy+cs*cap*.87f);
        g.setColour(juce::Colour(0xff050606).withAlpha(.85f));g.drawLine(inner.x+.6f,inner.y+.7f,outer.x+.6f,outer.y+.7f,2.1f);
        g.setColour(juce::Colour(0xffe2ebe5).withAlpha((neutral?.48f:.93f)*detail));g.drawLine(inner.x,inner.y,outer.x,outer.y,1.45f);
    }
    void drawLinearSlider(juce::Graphics& g,int x,int y,int width,int height,
                          float sliderPos,float minSliderPos,float maxSliderPos,
                          juce::Slider::SliderStyle style,juce::Slider& slider) override {
        if(style!=juce::Slider::LinearHorizontal || width<16 || height<8){
            juce::LookAndFeel_V4::drawLinearSlider(g,x,y,width,height,sliderPos,minSliderPos,maxSliderPos,style,slider);return;
        }
        const auto ink=slider.findColour(juce::Slider::rotarySliderFillColourId);
        const float cy=y+height*.5f;
        const float x0=(float)x+2.f,x1=(float)(x+width)-2.f;
        const float pos=juce::jlimit(x0,x1,sliderPos);
        const float opacity=slider.isEnabled()?1.f:.45f;
        const auto rail=juce::Rectangle<float>(x0,cy-3.5f,x1-x0,7.f);
        g.setColour(juce::Colour(0xff040606));g.fillRoundedRectangle(rail.expanded(1.5f,1.f),3.f);
        g.setColour(Theme::stroke.withAlpha(.65f));g.drawRoundedRectangle(rail,3.f,.8f);
        const float origin=slider.getMinimum()<0.&&slider.getMaximum()>0.
            ?x0+(x1-x0)*(float)slider.valueToProportionOfLength(0.):x0;
        g.setColour(ink.withAlpha(.55f*opacity));g.fillRoundedRectangle({std::min(pos,origin),cy-1.4f,std::abs(pos-origin),2.8f},1.f);
        for(int n=0;n<=4;++n){const float xx=x0+(x1-x0)*n/4.f;g.setColour(Theme::muted.withAlpha((n==2?.39f:.18f)*opacity));g.drawLine(xx,cy+5.f,xx,cy+7.5f,.65f);}
        const float capH=std::min(17.f,(float)height-3.f),capW=13.f;
        const auto cap=juce::Rectangle<float>(pos-capW*.5f,cy-capH*.5f,capW,capH);
        g.setColour(Theme::bg.withAlpha(.85f));g.fillRoundedRectangle(cap.translated(.8f,1.2f),2.f);
        juce::ColourGradient metal(juce::Colour(0xff88928c).withAlpha(opacity),cap.getTopLeft(),juce::Colour(0xff151a18).withAlpha(opacity),cap.getBottomLeft(),false);
        metal.addColour(.45,juce::Colour(0xff414a46).withAlpha(opacity));metal.addColour(.55,juce::Colour(0xff242a27).withAlpha(opacity));
        g.setGradientFill(metal);g.fillRoundedRectangle(cap,2.f);
        g.setColour(ink.withAlpha(.9f*opacity));g.drawLine(pos,cy-4.f,pos,cy+4.f,1.15f);
    }
private:
    // Five original machined profiles, built once. The radial bounds remain
    // inside the existing dial footprint; neither hit targets nor values move.
    static const juce::Path& gripPath(int profile){
        static const auto shapes=[] {
            std::array<juce::Path,6> result;
            for(int p=1;p<=5;++p){
                auto& path=result[(size_t)p];
                const int lobes=p==1?8:p==2?12:p==3?16:p==4?6:10;
                const float depth=p==1?.045f:p==2?.035f:p==3?.075f:p==4?.08f:.055f;
                constexpr int points=120;
                for(int n=0;n<points;++n){
                    const float a=juce::MathConstants<float>::twoPi*n/points;
                    const float lobe=.5f+.5f*std::cos(a*lobes);
                    const float r=1.f-depth*(1.f-lobe);
                    const juce::Point<float> point{r*std::sin(a),-r*std::cos(a)};
                    if(n==0)path.startNewSubPath(point);else path.lineTo(point);
                }
                path.closeSubPath();
            }
            return result;
        }();
        return shapes[(size_t)profile];
    }
    // Machined radial finish baked once into CPU pixels, shared by all seven
    // dials. No new textures or per-pixel work during an audio-driven repaint.
    static const juce::Image& metalCap(bool neutral,int finish){
        static const auto faces=[] {
            std::array<juce::Image,14> images;
            constexpr int size=144;
            for(int m=0;m<14;++m){
                const bool isNeutral=(m&1)!=0;const int family=m/2;
                auto& image=images[(size_t)m];
                image=juce::Image(juce::Image::ARGB,size,size,true,juce::SoftwareImageType());
                juce::Image::BitmapData pixels(image,juce::Image::BitmapData::writeOnly);
                for(int y=0;y<size;++y)for(int x=0;x<size;++x){
                    const float dx=(x+.5f-size*.5f)/(size*.5f),dy=(y+.5f-size*.5f)/(size*.5f);
                    const float radius=std::sqrt(dx*dx+dy*dy);if(radius>=1.005f)continue;
                    const float a=std::atan2(dy,dx);
                    // Two broad anisotropic reflections, a narrow opposing
                    // machined glint, and fine concentric tool marks.
                    const float fan=.5f+.5f*std::cos(2.f*(a+.81f));
                    const float reflection=std::pow(fan,2.8f)*(.45f+.55f*radius);
                    const float grain=std::sin(radius*590.f+std::sin(a*29.f)*.28f)*1.3f;
                    const float edge=std::exp(-std::pow((radius-.95f)*38.f,2.f));
                    const float polish=family==2?1.26f:family==6?1.32f:family==5?.68f:family==4?.85f:1.f;
                    const float lit=20.f+47.f*reflection*polish+15.f*(1.f-radius)+9.f*(-dy)+18.f*edge+grain;
                    const int v=juce::jlimit(0,255,juce::roundToInt(lit*(isNeutral?.70f:family==3?.91f:1.f)));
                    const auto alpha=(juce::uint8)juce::jlimit(0,255,juce::roundToInt((1.005f-radius)*size*255.f));
                    const int red=isNeutral?0:family==1?10:family==5?5:family==3?2:0;
                    const int green=isNeutral?0:family==1?4:family==2?8:family==4?5:family==6?6:3;
                    const int blue=isNeutral?0:family==6?12:family==4?10:family==3?6:2;
                    pixels.setPixelColour(x,y,juce::Colour::fromRGBA((juce::uint8)juce::jmin(255,v+red),(juce::uint8)juce::jmin(255,v+green),(juce::uint8)juce::jmin(255,v+blue),alpha));
                }
            }
            return images;
        }();
        return faces[(size_t)(finish*2+(neutral?1:0))];
    }
};
