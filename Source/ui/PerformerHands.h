#pragma once
#include <JuceHeader.h>
namespace skellpreset::stage {
// Retained improved hand contours, independent of the restored performer pose.
class PerformerHands {
    using P=juce::Point<float>;using Path=juce::Path;using C=juce::Colour;
    const C ivory{0xffc6cfc5},shade{0xff81988e},ink{0xff202e2b};
    static Path contour(std::initializer_list<P> points){
        Path p;if(points.size()<3)return p;const auto* v=points.begin();const auto n=points.size();
        const auto before=[&](size_t i){return v[i]+(v[(i+n-1)%n]-v[i])*.18f;};
        const auto after=[&](size_t i){return v[i]+(v[(i+1)%n]-v[i])*.18f;};
        p.startNewSubPath(before(0));for(size_t i=0;i<n;++i){p.lineTo(before(i));p.quadraticTo(v[i],after(i));}p.closeSubPath();return p;
    }
    static void line(juce::Graphics& g,const Path& p,float width,C c){g.setColour(c);g.strokePath(p,juce::PathStrokeType(width,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));}
    void bone(juce::Graphics& g,const Path& p,float depth=0.f)const{
        const auto b=p.getBounds();const auto base=ivory.interpolatedWith(shade,depth*.48f);
        juce::ColourGradient light(base.brighter(.13f),b.getX(),b.getY(),shade.darker(.12f),b.getRight(),b.getBottom(),false);
        light.addColour(.34,base);light.addColour(.63,base.darker(.06f));g.setGradientFill(light);g.fillPath(p);line(g,p,.55f,ink.withAlpha(.65f));
    }
    void shaft(juce::Graphics& g,P a,P b,float ra,float rb,float bow=0.f,float depth=0.f)const{
        const auto d=b-a;const float len=juce::jmax(1.f,d.getDistanceFromOrigin());const auto u=d/len;const P n{-u.y,u.x};const auto m=(a+b)*.5f+n*bow;const float w=(ra+rb)*.38f;
        Path p;p.startNewSubPath(a-u*ra*.35f+n*ra*.68f);p.quadraticTo(a+n*ra*1.08f,a+u*ra+n*w);
        p.cubicTo(m+n*w,b-u*rb*1.6f+n*w,b-u*rb*.35f+n*rb*.85f);p.quadraticTo(b+u*rb*.68f+n*rb*.6f,b+u*rb*.55f-n*rb*.55f);
        p.quadraticTo(b-n*rb,b-u*rb*1.4f-n*w);p.cubicTo(m-n*w*.9f,a+u*ra*1.3f-n*w,a-n*ra*.87f);p.quadraticTo(a-u*ra*.55f-n*ra*.55f,a-u*ra*.35f+n*ra*.68f);p.closeSubPath();bone(g,p,depth);
        // A solid shaft with a shallow surface ridge, never a hollow black cutout.
        if(len>15.f&&ra>2.4f){Path ridge;ridge.startNewSubPath(a+u*len*.17f-n*w*.2f);ridge.quadraticTo(m-n*w*.38f,b-u*len*.15f-n*w*.15f);line(g,ridge,.7f,ivory.brighter(.1f).withAlpha(.45f));}
    }
public:
    void freeHand(juce::Graphics& g)const{
const P carpals[5]{{68,98},{64,98},{64,94},{60,95},{61,91}};
        for(const auto c:carpals)bone(g,contour({c+P{-2,-1.5f},c+P{1,-2},c+P{2,1},c+P{0,2},c+P{-2,1}}),.1f);
        const P base[4]{{56,85},{53,88},{52,92},{53,96}};
        const P one[4]{{49,81},{44,84},{43,89},{46,95}};
        const P two[4]{{44,78},{38,82},{38,88},{42,94}};
        const P tip[4]{{40,77},{34,82},{34,88},{39,93}};
        for(int i=0;i<4;++i){shaft(g,{65.f,94.f+(float)i*.8f},base[i],2.1f,1.7f);shaft(g,base[i],one[i],1.8f,1.45f);shaft(g,one[i],two[i],1.4f,1.15f);shaft(g,two[i],tip[i],1.1f,.85f);}
        shaft(g,{66,96},{64,90},2.0f,1.7f);shaft(g,{64,90},{65,82},1.8f,1.4f);shaft(g,{65,82},{59,78},1.4f,1.0f);
    }
    void grip(juce::Graphics& g)const{
        bone(g,contour({{233,88},{229,83},{230,76},{233,70},{237,67},{240,71},{239,79},{240,85}}),.12f);
        // Four finger silhouettes wrap the handle; seams describe the joints
        // without stacking disconnected beads across the palm.
        for(int i=0;i<4;++i){const float y=66.f+5.f*(float)i;Path p;p.startNewSubPath(235,y);p.cubicTo(239,y-1,244,y-1,247,y+1);p.quadraticTo(249,y+3,245,y+4);p.lineTo(241,y+3);p.lineTo(240,y+1.4f);p.quadraticTo(243,y+2,245,y+1.3f);p.quadraticTo(240,y+.5f,235,y+2);p.closeSubPath();bone(g,p);
            Path seam;seam.startNewSubPath(241,y-.1f);seam.lineTo(241.5f,y+1.4f);line(g,seam,.5f,shade.darker(.2f));}
        shaft(g,{233,78},{236,69},2.2f,1.7f);shaft(g,{236,69},{242,68},1.7f,1.2f);
    }
};
}
