#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <cmath>

namespace skellpreset::stage {
// Cache a compact native-size single-channel mask. Dynamic color and gain
// use a direct blit, not a transformed 32-bit image on every frame.
class ProjectionLight {
public:
    enum Shape { haze, column };
    void draw(juce::Graphics& g,juce::Rectangle<float> area,juce::Colour tint,float opacity,Shape shape=haze) {
        if(area.isEmpty()||opacity<=0.f)return;
        const auto pixels=area.getSmallestIntegerContainer();
        const int w=pixels.getWidth(),h=pixels.getHeight();
        if(w<=0||h<=0||w>2048||h>2048)return;
        prepare(w,h,shape);
        juce::Graphics::ScopedSaveState state(g);
        g.setColour(tint.withAlpha(juce::jlimit(0.f,1.f,opacity)));
        g.drawImageAt(mask,pixels.getX(),pixels.getY(),true);
    }
    // Smooth, compact support: alpha and first derivative vanish at the edge.
    static float feather(float x,float y) noexcept {
        const float t=std::max(0.f,1.f-x*x-y*y);return t*t*t;
    }
    // Projection is broad at the top, focused near the emitter, tapered at
    // both ends. No rectangular/trapezoid boundary or unbounded full-stage fill.
    static float columnAlpha(float x,float y) noexcept {
        const float width=.30f+.62f*(1.f-y);
        const float across=std::max(0.f,1.f-(x/width)*(x/width));
        const float vertical=std::clamp(y*(1.f-y)*4.f,0.f,1.f);
        return across*across*vertical*vertical*(.35f+.65f*y);
    }
    static bool testSharedMasks() {
        ProjectionLight light;
        light.prepare(100,52,haze);
        const auto* original=light.mask.getPixelData().get();
        light.prepare(100,52,haze);
        const bool reused=light.builds==1 && light.mask.getPixelData().get()==original;
        const bool valid=light.mask.getFormat()==juce::Image::SingleChannel &&
            light.mask.getPixelAt(50,26).getAlpha()>245 && light.mask.getPixelAt(0,0).getAlpha()==0;
        light.prepare(100,52,column);
        return reused&&valid&&light.builds==2&&light.mask.getPixelAt(50,0).getAlpha()==0;
    }
private:
    void prepare(int w,int h,Shape shape){
        if(mask.isValid()&&mask.getWidth()==w&&mask.getHeight()==h&&shape==lastShape)return;
        lastShape=shape;
        mask=juce::Image(juce::Image::SingleChannel,w,h,true,juce::SoftwareImageType());
        juce::Image::BitmapData data(mask,juce::Image::BitmapData::writeOnly);
        for(int y=0;y<h;++y){
            auto* row=data.getLinePointer(y);
            const float t=(y+.5f)/(float)h;
            for(int x=0;x<w;++x){
                const float nx=2.f*(x+.5f)/(float)w-1.f;
                const float alpha=shape==column?columnAlpha(nx,t):feather(nx,2.f*t-1.f);
                row[x]=(juce::uint8)juce::roundToInt(255.f*alpha);
            }
        }
        ++builds;
    }
    juce::Image mask;
    Shape lastShape=haze;
    unsigned builds=0;
};
}
