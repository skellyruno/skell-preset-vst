#pragma once
#include <JuceHeader.h>
#include "Theme.h"
#include <cmath>
#include <functional>
namespace skellpreset::stage {
// Original three-quarter vocalist, in the existing 345 x 372 stage space.
// Anatomy references: OpenStax A&P 2e 7.2, 7.4, 8.2 and 8.4. All contours
// are original code; no textbook illustration or generated bitmap is used.
class Performer {
    using P=juce::Point<float>;using Path=juce::Path;using C=juce::Colour;
    const C ivory{0xffd7d3c8},shade{0xff78858d},ink{0xff182026};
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
    void joint(juce::Graphics& g,P c,float r,float depth=0.f)const{
        Path p;p.startNewSubPath(c+P{-r*.9f,-r*.25f});p.cubicTo(c+P{-r,-r*.8f},c+P{-r*.25f,-r},c+P{r*.4f,-r*.75f});p.cubicTo(c+P{r,-r*.6f},c+P{r,r*.25f},c+P{r*.55f,r*.7f});p.quadraticTo(c+P{-r*.15f,r},c+P{-r*.7f,r*.45f});p.closeSubPath();bone(g,p,depth);
        if(r>3.f){Path crease;crease.startNewSubPath(c+P{-r*.55f,-r*.1f});crease.quadraticTo(c+P{0,r*.25f},c+P{r*.5f,-r*.3f});line(g,crease,.65f,shade.darker(.2f));}
    }
    void foot(juce::Graphics& g,P ankle,float angle,float scale,float depth)const{
        juce::Graphics::ScopedSaveState pose(g);g.addTransform(juce::AffineTransform::rotation(angle).scaled(scale).translated(ankle.x,ankle.y));
        // Heel, talus and the visible midfoot tarsals form an arch, not a shoe.
        bone(g,contour({{-5,5},{-9,9},{-7,14},{-1,16},{4,12},{2,7}}),depth);
        bone(g,contour({{-3,0},{3,-1},{7,4},{4,9},{-2,9},{-5,5}}),depth);
        const P tarsals[5]{{7,6},{4,11},{10,7},{9,10},{8,13}};
        for(const auto c:tarsals)bone(g,contour({c+P{-2,-1.5f},c+P{1.5f,-2},c+P{2.5f,1},c+P{0,2.5f},c+P{-2,1.5f}}),depth);
        const P balls[5]{{17,13},{14,16},{10,16},{7,15},{4,14}};
        const P first[5]{{22,15},{18,19},{14,19},{10,18},{7,16}};
        const P middle[5]{{24,16},{20,20},{16,20},{12,19},{8,17}};
        const P tips[5]{{26,16},{22,21},{17,21},{13,20},{9,18}};
        for(int i=0;i<5;++i){const float k=(float)i;shaft(g,{8.f-k,8.f+k*1.2f},balls[i],1.8f-k*.12f,1.4f-k*.08f,0,depth);shaft(g,balls[i],first[i],1.35f,1.1f,0,depth);
            if(i==0)shaft(g,first[i],tips[i],1.05f,.8f,0,depth);else{shaft(g,first[i],middle[i],1.05f,.85f,0,depth);shaft(g,middle[i],tips[i],.85f,.65f,0,depth);}}
    }
    void vertebra(juce::Graphics& g,P c,float w,float depth)const{
        bone(g,contour({c+P{-w*.55f,-1.5f},c+P{w*.15f,-2},c+P{w*.55f,-.7f},c+P{w*.48f,1.5f},c+P{-w*.35f,2.1f},c+P{-w*.62f,.3f}}),depth);
    }
    void pelvis(juce::Graphics& g)const{
        Path p;p.startNewSubPath(146,163);p.cubicTo(136,160,133,169,138,178);p.quadraticTo(141,185,147,188);p.lineTo(147,196);p.quadraticTo(144,202,150,207);p.quadraticTo(157,211,163,204);p.lineTo(168,199);p.lineTo(174,202);p.quadraticTo(181,212,190,205);p.cubicTo(196,200,190,193,189,188);p.quadraticTo(200,175,194,166);p.cubicTo(186,158,179,166,176,176);p.quadraticTo(171,181,165,177);p.cubicTo(159,173,155,165,146,163);p.closeSubPath();
        // Actual openings use even-odd winding so the scene shows through.
        Path near;near.startNewSubPath(150,193);near.cubicTo(145,196,147,203,153,204);near.cubicTo(158,204,161,198,157,194);near.closeSubPath();
        Path far;far.startNewSubPath(177,194);far.cubicTo(171,195,172,202,179,203);far.cubicTo(185,202,184,196,181,194);far.closeSubPath();p.addPath(near);p.addPath(far);p.setUsingNonZeroWinding(false);bone(g,p,.12f);
        bone(g,contour({{141,168},{148,169},{158,181},{157,187},{149,181},{141,177}}),.45f);
        bone(g,contour({{186,167},{192,170},{188,183},{181,188},{181,179}}),.68f);
        bone(g,contour({{164,173},{172,174},{177,188},{168,197},{160,186}}),.47f);
        for(int i=0;i<3;++i){const float y=180.f+4.f*(float)i;g.setColour(ink.withAlpha(.65f));g.fillEllipse(163.f,y,1.4f,1.8f);g.fillEllipse(169.f,y+.2f,1.2f,1.6f);}
    }
    void bodyArt(juce::Graphics& g)const{
        // Far leg is opaque and cooler; neither leg crosses through the other.
        shaft(g,{184,194},{202,272},7.2f,5.4f,-.8f,.60f);joint(g,{203,276},5.3f,.60f);
        shaft(g,{203,282},{214,338},4.9f,3.8f,1.f,.60f);shaft(g,{209,281},{220,338},2.1f,1.6f,0,.65f);foot(g,{216,339},-.16f,.90f,.58f);
        shaft(g,{151,194},{145,273},7.8f,5.8f,1.f);joint(g,{145,278},5.6f);
        shaft(g,{143,283},{133,343},5.3f,4.2f,-1.f);shaft(g,{149,283},{140,342},2.2f,1.7f);foot(g,{134,344},.04f,1.f,.08f);
        bone(g,contour({{142,274},{148,274},{149,278},{146,282},{142,279}}),.12f);
        for(int i=0;i<6;++i)vertebra(g,{193.f-2.2f*(float)i,55.f+4.4f*(float)i},6.f+.35f*(float)i,.22f);
        for(int i=0;i<11;++i)vertebra(g,{176.f-.7f*(float)i,84.f+5.4f*(float)i},6.4f,.58f);
        for(int i=0;i<5;++i)vertebra(g,{166.f+.4f*(float)i,143.f+5.4f*(float)i},8.3f,.22f);
        pelvis(g);
        // Mic-side humerus and paired forearm end at the same wrist as the grip.
        shaft(g,{205,84},{228,133},6.0f,4.7f,1.f,.43f);joint(g,{230,137},4.8f,.43f);
        shaft(g,{228,132},{235,87},4.0f,2.8f,1.f,.35f);shaft(g,{234,134},{241,87},2.0f,1.6f,0,.45f);
        joint(g,{205,84},5.2f,.42f);
    }
    void chestArt(juce::Graphics& g)const{
        // Foreshortened far ribs first; the sternum and near ribs occlude them.
        for(int i=0;i<10;++i){const float k=(float)i,y=87.f+k*5.f,x=184.f-k*.2f;Path p;p.startNewSubPath(x,y);p.cubicTo(204,y-2,211,y+4,204,y+11);p.quadraticTo(191,y+17,172+k*.1f,100+k*4.5f);p.lineTo(173+k*.1f,98+k*4.5f);p.quadraticTo(191,y+13,202,y+8);p.cubicTo(206,y+3,201,y+1,x,y+2);p.closeSubPath();bone(g,p,.68f);}
        for(int i=0;i<10;++i){const float k=(float)i,x=169.f-k*.8f,y=87.f+k*5.2f,ex=186.f-k*.5f,ey=96.f+k*4.7f;Path p;p.startNewSubPath(x,y);p.cubicTo(146-k*.5f,y-5,140-k*.3f,y+7,x-10,y+13);p.cubicTo(x-1,y+19,ex-6,ey+8,ex,ey);p.lineTo(ex-1.4f,ey-1.7f);p.cubicTo(ex-8,ey+5,x-2,y+15,x-9,y+10);p.cubicTo(146-k*.3f,y+5,150-k*.3f,y-1,x,y+2);p.closeSubPath();bone(g,p,.08f+k*.012f);}
        for(int i=0;i<2;++i){const float y=145.f+5.f*(float)i;Path p;p.startNewSubPath(164,y);p.cubicTo(156,y-1,150,y+3,149,y+6);p.lineTo(151,y+7);p.cubicTo(154,y+3,157,y+1,164,y+2);p.closeSubPath();bone(g,p,.25f);}
        bone(g,contour({{181,84},{178,84},{176,89},{180,96},{178,119},{176,134},{180,139},{184,126},{187,96},{188,88},{184,84}}),.12f);
        shaft(g,{148,82},{181,87},3.8f,2.7f,-3.f);shaft(g,{205,84},{187,87},3.2f,2.6f,1.f,.50f);
    }
    void freeArmArt(juce::Graphics& g)const{
        shaft(g,{148,82},{113,114},6.0f,4.8f,1.f);joint(g,{111,116},4.8f);
        shaft(g,{109,112},{71,96},4.0f,2.6f,-.5f);shaft(g,{111,118},{70,102},2.1f,1.65f);joint(g,{148,82},5.1f);
        const P carpals[5]{{68,98},{64,98},{64,94},{60,95},{61,91}};
        for(const auto c:carpals)bone(g,contour({c+P{-2,-1.5f},c+P{1,-2},c+P{2,1},c+P{0,2},c+P{-2,1}}),.1f);
        const P base[4]{{56,85},{53,88},{52,92},{53,96}};
        const P one[4]{{49,81},{44,84},{43,89},{46,95}};
        const P two[4]{{44,78},{38,82},{38,88},{42,94}};
        const P tip[4]{{40,77},{34,82},{34,88},{39,93}};
        for(int i=0;i<4;++i){shaft(g,{65.f,94.f+(float)i*.8f},base[i],2.1f,1.7f);shaft(g,base[i],one[i],1.8f,1.45f);shaft(g,one[i],two[i],1.4f,1.15f);shaft(g,two[i],tip[i],1.1f,.85f);}
        shaft(g,{66,96},{64,90},2.0f,1.7f);shaft(g,{64,90},{65,82},1.8f,1.4f);shaft(g,{65,82},{59,78},1.4f,1.0f);
    }
    void skullArt(juce::Graphics& g)const{
        Path p;p.startNewSubPath(181,40);p.cubicTo(173,31,176,15,188,9);p.cubicTo(199,2,213,6,219,18);p.quadraticTo(223,25,220,31);p.lineTo(224,33);p.quadraticTo(229,35,227,39);p.lineTo(224,40);p.quadraticTo(227,43,224,46);p.lineTo(219,47);p.lineTo(213,44);p.quadraticTo(205,47,196,48);p.quadraticTo(184,48,181,40);p.closeSubPath();bone(g,p);
        Path fossa;fossa.startNewSubPath(183,24);fossa.cubicTo(187,20,193,21,197,27);fossa.quadraticTo(195,33,187,37);fossa.quadraticTo(181,33,183,24);fossa.closeSubPath();bone(g,fossa,.58f);
        Path orbit;orbit.startNewSubPath(205,23);orbit.cubicTo(209,19,216,22,216,27);orbit.cubicTo(216,34,211,37,206,33);orbit.cubicTo(203,30,202,27,205,23);orbit.closeSubPath();
        g.setGradientFill(juce::ColourGradient(ink.darker(.4f),207,23,shade.darker(.6f),214,35,false));g.fillPath(orbit);
        Path far;far.startNewSubPath(220,25);far.quadraticTo(223,23,224,28);far.quadraticTo(224,32,220,33);far.quadraticTo(218,29,220,25);far.closeSubPath();g.setColour(ink);g.fillPath(far);
        bone(g,contour({{194,35},{200,33},{206,36},{205,39},{200,38},{197,42},{193,42},{192,38}}),.16f);
        g.setColour(ink);g.fillPath(contour({{219,33},{222,35},{223,41},{219,43},{216,38}}));
        bone(g,contour({{205,42},{214,42},{224,44},{225,47},{220,49},{211,50},{206,47}}),.10f);
        for(int i=0;i<5;++i){const float x=211.f+2.65f*(float)i,y=48.f+.1f*(float)i;bone(g,contour({{x,y},{x+2.2f,y},{x+2.f,y+3.5f},{x+.2f,y+3.3f}}));}
        Path suture;suture.startNewSubPath(187,12);suture.lineTo(192,11);suture.lineTo(194,15);suture.lineTo(198,13);suture.lineTo(202,15);line(g,suture,.5f,shade.darker(.1f).withAlpha(.65f));
        g.setColour(ink.withAlpha(.75f));g.fillEllipse(194.f,40.f,2.2f,2.8f);
    }
    void jawArt(juce::Graphics& g)const{
        Path p;p.startNewSubPath(193,41);p.quadraticTo(197,40,198,46);p.lineTo(198,50);p.cubicTo(201,54,204,55,208,55);p.quadraticTo(216,56,222,53);p.lineTo(225,55);p.quadraticTo(222,61,216,63);p.cubicTo(207,64,198,59,194,54);p.quadraticTo(191,48,193,41);p.closeSubPath();bone(g,p,.08f);
        Path ramus;ramus.startNewSubPath(195,45);ramus.quadraticTo(196,52,202,57);line(g,ramus,1.2f,shade.withAlpha(.75f));
        for(int i=0;i<5;++i){const float x=211.f+2.45f*(float)i;bone(g,contour({{x,55.9f},{x+.15f,52.4f},{x+1.95f,52.3f},{x+2.1f,55.8f}}));}
        g.setColour(ink.withAlpha(.60f));g.fillEllipse(215.f,59.f,1.4f,1.f);
    }
    void microphoneArt(juce::Graphics& g)const{
        const auto handle=contour({{236,57},{242,56},{246,86},{240,88}});g.setGradientFill(juce::ColourGradient(C(0xff83919a),236,57,C(0xff20282d),246,88,false));g.fillPath(handle);line(g,handle,.65f,ink);
        Path cap;cap.startNewSubPath(235,43);cap.cubicTo(231,45,230,49,232,53);cap.cubicTo(234,58,238,61,242,59);cap.cubicTo(247,57,248,53,245,49);cap.quadraticTo(241,42,235,43);cap.closeSubPath();g.setGradientFill(juce::ColourGradient(C(0xffd0d8dc),233,44,C(0xff46535c),246,60,false));g.fillPath(cap);line(g,cap,.75f,ink);
        {juce::Graphics::ScopedSaveState mesh(g);g.reduceClipRegion(cap);for(int i=0;i<7;++i){const float k=(float)i;g.setColour(C(0xff35424a).withAlpha(.75f));g.drawLine(229,42+k*2.8f,251,50+k*2.8f,.65f);g.setColour(C(0xffedf0ef).withAlpha(.40f));g.drawLine(231+k*2.7f,42,222+k*2.7f,63,.5f);}}
        g.setColour(C(0xffa4afb4));g.drawLine(238,60,241.8f,84,.65f);g.setColour(ink);g.fillEllipse(240.f,86.f,7.f,5.f);
    }
    void gripArt(juce::Graphics& g)const{
        bone(g,contour({{233,88},{229,83},{230,76},{233,70},{237,67},{240,71},{239,79},{240,85}}),.12f);
        // Four finger silhouettes wrap the handle; seams describe the joints
        // without stacking disconnected beads across the palm.
        for(int i=0;i<4;++i){const float y=66.f+5.f*(float)i;Path p;p.startNewSubPath(235,y);p.cubicTo(239,y-1,244,y-1,247,y+1);p.quadraticTo(249,y+3,245,y+4);p.lineTo(241,y+3);p.lineTo(240,y+1.4f);p.quadraticTo(243,y+2,245,y+1.3f);p.quadraticTo(240,y+.5f,235,y+2);p.closeSubPath();bone(g,p);
            Path seam;seam.startNewSubPath(241,y-.1f);seam.lineTo(241.5f,y+1.4f);line(g,seam,.5f,shade.darker(.2f));}
        shaft(g,{233,78},{236,69},2.2f,1.7f);shaft(g,{236,69},{242,68},1.7f,1.2f);
    }
    void cableAndStand(juce::Graphics& g,float activity,float phase)const{
        const float sway=3.f*activity*std::sin(phase*.6f);Path cable;cable.startNewSubPath(244,90);cable.cubicTo(294,112,307+sway,169,280+sway,213);cable.cubicTo(257,247,220,255,215,294);cable.quadraticTo(211,320,214,341);line(g,cable,2.7f,ink);line(g,cable,1.1f,shade);
        Path stand;stand.startNewSubPath(241,82);stand.lineTo(235,98);stand.lineTo(207,346);line(g,stand,3.4f,ink);line(g,stand,1.65f,shade);g.setColour(ink);g.fillEllipse(186,343,43,10);g.setColour(shade);g.drawEllipse(186,343,43,10,1.f);
    }
    static void cache(juce::Image& image,juce::Rectangle<int> area,const std::function<void(juce::Graphics&)>& paint){
        image=juce::Image(juce::Image::ARGB,area.getWidth()*2,area.getHeight()*2,true);{juce::Graphics art(image);art.addTransform(juce::AffineTransform::translation(-(float)area.getX(),-(float)area.getY()).scaled(2.f));paint(art);}
        for(int y=0;y<image.getHeight();++y)for(int x=0;x<image.getWidth();++x){const auto c=image.getPixelAt(x,y);if(c.getAlpha()<240||c.getBrightness()<.35f)continue;const unsigned h=(unsigned)x*73856093u^(unsigned)y*19349663u;const float grain=((float)((h^(h>>13))&255u)/255.f-.5f)*.06f;image.setPixelAt(x,y,c.withMultipliedBrightness(1.f+grain));}
    }
    static void blit(juce::Graphics& g,const juce::Image& image,float x,float y){g.setOpacity(1.f);g.drawImageTransformed(image,juce::AffineTransform::scale(.5f).translated(x,y));}
    struct Layers{juce::Image body,chest,arm,head,jaw,mic,grip;};
    static const Layers& layers(){static const Layers art=[]{const Performer p;Layers a;
        cache(a.body,{119,48,139,323},[&](auto& g){p.bodyArt(g);});cache(a.chest,{134,77,82,84},[&](auto& g){p.chestArt(g);});cache(a.arm,{26,68,133,67},[&](auto& g){p.freeArmArt(g);});
        cache(a.head,{172,4,62,52},[&](auto& g){p.skullArt(g);});cache(a.jaw,{189,39,39,29},[&](auto& g){p.jawArt(g);});cache(a.mic,{229,41,25,53},[&](auto& g){p.microphoneArt(g);});cache(a.grip,{227,62,26,34},[&](auto& g){p.gripArt(g);});return a;}();return art;}
public:
    static juce::AffineTransform bodyLean(float activity,float phase)noexcept{const float a=juce::jlimit(0.f,1.f,activity);return juce::AffineTransform::rotation((.008f*std::sin(phase*.41f)+.010f*std::sin(phase*.71f))*a,174.f,363.f);}
    static juce::Rectangle<int> microphoneHitBounds(float x,float y,float scale,float activity,float phase)noexcept{return juce::Rectangle<float>(230,42,23,50).transformedBy(bodyLean(activity,phase).followedBy(juce::AffineTransform::scale(scale).translated(x,y))).expanded(5.f).toNearestInt();}
    void draw(juce::Graphics& g,float x,float y,float scale,float activity,float phase,float vocal=-1.f)const{
        const float a=juce::jlimit(0.f,1.f,std::isfinite(activity)?activity:0.f),v=juce::jlimit(0.f,1.f,std::isfinite(vocal)?(vocal<0?a:vocal):0.f);juce::Graphics::ScopedSaveState pose(g);g.addTransform(juce::AffineTransform::scale(scale).translated(x,y));
        g.setGradientFill(juce::ColourGradient(ink.withAlpha(.8f),144,362,ink.withAlpha(0.f),144,372,false));g.fillEllipse(121,357,47,13);g.setGradientFill(juce::ColourGradient(ink.withAlpha(.65f),230,352,ink.withAlpha(0.f),230,360,false));g.fillEllipse(207,348,43,11);
        const auto& art=layers();g.addTransform(bodyLean(a,phase));cableAndStand(g,a,phase);blit(g,art.body,119,48);
        {juce::Graphics::ScopedSaveState breathing(g);const float breath=.009f*a*(.5f+.5f*std::sin(phase*.6f));g.addTransform(juce::AffineTransform::translation(-174,-118).scaled(1.f+breath,1.f+breath*.30f).translated(174,118));blit(g,art.chest,134,77);}
        {juce::Graphics::ScopedSaveState gesture(g);g.addTransform(juce::AffineTransform::rotation(.025f*a*std::sin(phase*.68f),148,82));blit(g,art.arm,26,68);}
        {juce::Graphics::ScopedSaveState head(g);g.addTransform(juce::AffineTransform::rotation(-.012f+.025f*a*std::sin(phase*.73f),195,54));g.addTransform(juce::AffineTransform::translation(-199,-48).scaled(.90f).translated(199,48));blit(g,art.head,172,4);
            const auto jaw=juce::AffineTransform::rotation(.23f*std::sqrt(v),194,43);const auto l=P{211,52.5f}.transformedBy(jaw),r=P{224,52.5f}.transformedBy(jaw);g.setColour(ink);g.fillPath(contour({{211,51.5f},{225,51.2f},r,l}));g.addTransform(jaw);blit(g,art.jaw,189,39);}
        blit(g,art.mic,229,41);g.setColour(Theme::green.withAlpha(.2f+.65f*a));g.fillEllipse(244.f,87.5f,1.8f,1.8f);blit(g,art.grip,227,62);
    }
};
}
