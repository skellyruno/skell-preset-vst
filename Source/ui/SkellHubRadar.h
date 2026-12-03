#pragma once
#include <JuceHeader.h>
#include "Theme.h"
#if defined(SKELL_MATCH_HUB_ART)
#include <SkellHubMatchArtData.h>
#endif

class SkellHubRadar {
public:
    SkellHubRadar(){
        const auto& assets=shared->assets;skull=assets.skull;ring=assets.ring;centre=assets.centre;
    }
private:
    struct Assets {juce::Image ring,centre,skull;};
    static Assets makeAssets(){
        Assets a;auto& skull=a.skull;auto& ring=a.ring;auto& centre=a.centre;
#if defined(SKELL_MATCH_HUB_ART)
        const auto logo=juce::ImageFileFormat::loadFrom(SkellHubMatchArtData::skellyskull_png,SkellHubMatchArtData::skellyskull_pngSize);
        if(logo.isValid()){
            // Retain CPU pixels only. Native images may hold a Direct3D device;
            // driver teardown must never be deferred until DLL unload.
            skull=juce::Image(juce::Image::ARGB,logo.getWidth(),logo.getHeight(),true,juce::SoftwareImageType());
            for(int y=0;y<logo.getHeight();++y)for(int x=0;x<logo.getWidth();++x){const auto c=logo.getPixelAt(x,y);const float light=std::max({c.getFloatRed(),c.getFloatGreen(),c.getFloatBlue()});skull.setPixelAt(x,y,juce::Colours::white.withAlpha(light*c.getFloatAlpha()));}
        }
        const auto original=juce::ImageFileFormat::loadFrom(SkellHubMatchArtData::skellyradar_png,SkellHubMatchArtData::skellyradar_pngSize);
        if(original.isValid()){
            // Same source artwork and split as SkellyMotion: original rings
            // rotate, central skull stays upright. Cache both masked layers.
            const int w=original.getWidth(),h=original.getHeight();
            ring=juce::Image(juce::Image::ARGB,w,h,true,juce::SoftwareImageType());
            centre=juce::Image(juce::Image::ARGB,w,h,true,juce::SoftwareImageType());
            const float cx=w*.4897f,cy=h*.495f,rr=std::min(cx,cy);
            for(int y=0;y<h;++y)for(int x=0;x<w;++x){
                const auto c=original.getPixelAt(x,y);
                const float radius=std::hypot(x-cx,y-cy)/rr;
                const float middle=juce::jlimit(0.f,1.f,(.31f-radius)/.02f);
                const float edge=juce::jlimit(0.f,1.f,(1.f-radius)/.08f);
                // Convert the original dark plate into an alpha layer for
                // screen-like composition, preserving the hue/luminance.
                const float light=std::max({c.getFloatRed(),c.getFloatGreen(),c.getFloatBlue()});
                if(light<.001f)continue;
                const auto lit=juce::Colour::fromFloatRGBA(c.getFloatRed()/light,c.getFloatGreen()/light,c.getFloatBlue()/light,light);
                ring.setPixelAt(x,y,lit.withMultipliedAlpha((1.f-middle)*edge));
                centre.setPixelAt(x,y,lit.withMultipliedAlpha(middle));
            }
        }
#endif
        return a;
    }
    struct SharedAssets {Assets assets=makeAssets();};
    // Share preparation across concurrent editors, releasing it with the last
    // editor rather than through a function-static DLL-exit destructor.
    juce::SharedResourcePointer<SharedAssets> shared;
public:
    bool usesOriginalArt() const noexcept {return ring.isValid()&&centre.isValid()&&skull.isValid();}
    bool hasCpuOnlyCacheForTest() const {
        const auto software=juce::SoftwareImageType().getTypeID();
        for(const auto* image:{&ring,&centre,&skull})
            if(image->isValid()&&image->getPixelData()->createType()->getTypeID()!=software)return false;
        return true;
    }
    void drawBrand(juce::Graphics& g,juce::Rectangle<int> b)const{
        if(skull.isValid()){g.setColour(Theme::green);g.drawImageWithin(skull,b.getX(),b.getY(),b.getWidth(),b.getHeight(),juce::RectanglePlacement::centred,true);}
    }
    void draw(juce::Graphics& g,juce::Rectangle<float> b,float angle,bool active)const{
        const auto tint=Theme::green;
        const auto c=b.getCentre();const float r=b.getWidth()*.5f;
        g.setGradientFill(juce::ColourGradient(tint.withAlpha(active?.11f:.05f),c.x,c.y,tint.withAlpha(0.f),c.x+r,c.y,true));
        g.fillEllipse(b);
        if(usesOriginalArt()){
            const float scale=std::min(b.getWidth()/ring.getWidth(),b.getHeight()/ring.getHeight());
            const float x=c.x-ring.getWidth()*.4897f*scale,y=c.y-ring.getHeight()*.495f*scale;
            const auto t=juce::AffineTransform::scale(scale).translated(x,y);
            g.setColour(tint);g.drawImageTransformed(ring,t.followedBy(juce::AffineTransform::rotation(angle,c.x,c.y)),true);
            g.drawImageTransformed(centre,t,true);
            return;
        }
        // Clean-build fallback: visibly a native ring indicator, not a
        // purported copy of the licensed/source Hub artwork.
        g.setColour(tint.withAlpha(.28f));g.drawEllipse(b.reduced(3.f),1.f);g.drawEllipse(b.reduced(r*.43f),.8f);
        for(int k=0;k<3;++k){
            const float q=r*(.80f-k*.19f);juce::Path p;p.addCentredArc(c.x,c.y,q,q,0.f,angle+k*.85f,angle+k*.85f+3.9f,true);
            g.setColour(tint.withAlpha(.70f-k*.14f));g.strokePath(p,juce::PathStrokeType(k==0?1.6f:1.f));
        }
        g.setColour(tint);g.setFont(Theme::font(13.f,true));g.drawText("S",b.toNearestInt(),juce::Justification::centred);
    }
private:
    juce::Image ring,centre,skull;
};
