#pragma once
#include <JuceHeader.h>
#include "Theme.h"
#include <cmath>
#include <functional>
namespace skellpreset::stage {
// Original stencil-style performer. Geometry is in the existing 345 x 372 stage
// coordinate system. Pose, ink plates and interactive mic share that space.
class Performer {
    using P=juce::Point<float>; using Path=juce::Path; using C=juce::Colour;
    const C bone{0xffd3d1c8}, ink{0xff15191c}, edge{0xff8e969b};
    static Path poly(std::initializer_list<P> points){Path p;if(points.size()<3)return p;const auto* v=points.begin();const size_t count=points.size();auto before=[&](size_t i){return v[i]+(v[(i+count-1)%count]-v[i])*.23f;};auto after=[&](size_t i){return v[i]+(v[(i+1)%count]-v[i])*.23f;};p.startNewSubPath(before(0));for(size_t i=0;i<count;++i){p.lineTo(before(i));p.quadraticTo(v[i],after(i));}p.closeSubPath();return p;}
    static void stroke(juce::Graphics& g,const Path& p,float w,C colour){g.setColour(colour);g.strokePath(p,juce::PathStrokeType(w,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));}
    void fill(juce::Graphics& g,const Path& p,C colour)const{
        if(colour==bone){const auto b=p.getBounds();juce::ColourGradient material(bone.brighter(.16f),b.getX(),b.getY(),edge.darker(.29f),b.getRight(),b.getBottom(),false);material.addColour(.38,bone);g.setGradientFill(material);}
        else g.setColour(colour);
        g.fillPath(p);
    }
    void plate(juce::Graphics& g,const Path& p)const{fill(g,p,bone);stroke(g,p,.72f,ink);}
    void hole(juce::Graphics& g,std::initializer_list<P> points)const{fill(g,poly(points),ink);}
    // Broad, irregular bone silhouette with ink-cut marrow and flared ends.
    void longBone(juce::Graphics& g,P a,P b,float ra,float rb,float bow=0.f)const{
        const P delta=b-a;const float len=juce::jmax(1.f,delta.getDistanceFromOrigin());const P u=delta/len,n{-u.y,u.x};
        const P m=(a+b)*.5f+n*bow;const float w=(ra+rb)*.46f;
        Path p;p.startNewSubPath(a-u*ra*.52f+n*ra*.7f);p.lineTo(a+n*ra);p.quadraticTo(a+u*len*.2f+n*w,m+n*w*.86f);p.lineTo(b-u*len*.19f+n*w*.82f);p.quadraticTo(b-u*rb*.55f+n*rb,b+n*rb);p.lineTo(b+u*rb*.65f+n*rb*.55f);p.lineTo(b+u*rb*.58f-n*rb*.64f);p.quadraticTo(b-n*rb,b-u*len*.17f-n*w);p.quadraticTo(m-n*w*.7f,a+u*len*.15f-n*w);p.lineTo(a-n*ra*.92f);p.lineTo(a-u*ra*.68f-n*ra*.44f);p.closeSubPath();plate(g,p);
        // One tapered anatomical shadow rather than separate geometric surface marks.
        if(len>13.f&&ra>2.f){
            Path marrow;marrow.startNewSubPath(a+u*len*.10f-n*ra*.60f);
            marrow.cubicTo(a+u*len*.25f-n*w*.85f,m-n*w*.58f,b-u*len*.12f-n*rb*.56f);
            marrow.cubicTo(b-u*len*.26f-n*w*.02f,m+u*len*.14f+n*w*.22f,m-n*w*.16f);
            marrow.quadraticTo(a+u*len*.23f+n*w*.11f,a+u*len*.10f-n*ra*.60f);marrow.closeSubPath();fill(g,marrow,ink);
        }
    }
    void knuckle(juce::Graphics& g,P p,float r)const{plate(g,poly({p+P{-r,-r*.35f},p+P{-r*.75f,-r*.85f},p+P{-r*.1f,-r},p+P{r*.65f,-r*.8f},p+P{r,r*.1f},p+P{r*.4f,r*.85f},p+P{-r*.3f,r},p+P{-r*.8f,r*.55f}}));if(r>3.f)hole(g,{p+P{-r*.3f,-r*.3f},p+P{r*.5f,-r*.45f},p+P{r*.2f,r*.3f}});}
    void shoeBones(juce::Graphics& g,P ankle,float direction)const{
        const auto q=[&](float x,float y){return ankle+P{x*direction,y};};
        plate(g,poly({q(-5,-3),q(3,-5),q(7,1),q(13,6),q(20,8),q(23,13),q(17,16),q(8,13),q(2,9),q(-6,10),q(-8,4)}));
        hole(g,{q(-3,1),q(2,0),q(3,5),q(-2,7)});
        // Compact, blunt phalanges extend from a coherent forefoot rather than
        // splaying into long spikes at normal plugin scale.
        for(int i=0;i<4;++i){const float k=(float)i;const auto toeStart=q(12+k*2.8f,9+k*.65f),tip=q(19+k*2.1f,15+k*.5f);longBone(g,toeStart,tip,2.6f-.19f*k,2.0f-.14f*k);}
        longBone(g,q(3,8),q(13,17),3.1f,2.6f);
    }
    void bodyArt(juce::Graphics& g)const{
        // Far leg, then the foreground crossed leg. Knees and ankles are chunky.
        longBone(g,{188,203},{223,263},7.8f,7.1f,-1);knuckle(g,{223,263},7.f);
        longBone(g,{222,270},{226,325},6.6f,5.2f,2);longBone(g,{229,271},{232,325},2.8f,2.4f);shoeBones(g,{229,327},1);
        longBone(g,{139,205},{193,269},8.4f,7.5f,-8);knuckle(g,{193,269},7.5f);
        longBone(g,{189,276},{145,351},6.2f,5.0f,-4);longBone(g,{197,277},{153,351},3.4f,2.7f);shoeBones(g,{147,350},1);
        // The near iliac crest sweeps forward; the far wing is foreshortened.
        Path hip;hip.startNewSubPath(140,170);hip.cubicTo(132,162,120,167,123,181);hip.cubicTo(121,190,128,195,131,197);hip.cubicTo(123,203,130,216,141,221);hip.cubicTo(152,228,158,215,165,214);hip.cubicTo(177,216,190,222,195,208);hip.cubicTo(198,198,190,194,192,187);hip.cubicTo(201,176,192,163,183,166);hip.cubicTo(174,166,168,179,171,191);hip.cubicTo(165,200,157,194,153,188);hip.cubicTo(148,181,147,174,140,170);hip.closeSubPath();plate(g,hip);
        Path ilium;ilium.startNewSubPath(132,172);ilium.cubicTo(140,170,143,178,147,186);ilium.cubicTo(150,195,144,194,140,190);ilium.cubicTo(134,188,135,181,131,181);ilium.quadraticTo(127,177,132,172);ilium.closeSubPath();fill(g,ilium,ink);
        Path farIlium;farIlium.startNewSubPath(181,175);farIlium.cubicTo(186,168,193,172,192,181);farIlium.cubicTo(188,186,189,192,183,194);farIlium.cubicTo(178,192,177,180,181,175);farIlium.closeSubPath();fill(g,farIlium,ink);
        Path sockets;sockets.startNewSubPath(132,202);sockets.cubicTo(137,196,146,199,150,205);sockets.cubicTo(152,210,143,214,137,212);sockets.quadraticTo(131,209,132,202);sockets.closeSubPath();fill(g,sockets,ink);
        Path farSocket;farSocket.startNewSubPath(175,205);farSocket.cubicTo(178,199,185,198,190,201);farSocket.cubicTo(195,209,181,214,177,210);farSocket.closeSubPath();fill(g,farSocket,ink);
        hole(g,{{153,193},{161,200},{167,196},{172,202},{168,208},{161,211},{155,205}});
        // Connected vertebral column, with tightly interlocking facets.
        Path spine;spine.startNewSubPath(190,49);spine.cubicTo(184,74,167,120,157,192);stroke(g,spine,11.f,ink);
        for(int i=0;i<18;++i){const float t=i/17.f,y=51.f+140.f*t,x=190.f-33.f*t+3.f*std::sin(t*6.f),w=3.5f+2.5f*t;
            plate(g,poly({{x-w-1,y-3},{x-1,y-2.6f},{x+w,y-3.6f},{x+w+1,y+.5f},{x+w-1,y+3.1f},{x,y+4.2f},{x-w,y+2.5f},{x-w-1,y+.2f}}));
            if(i%4==0)hole(g,{{x-2,y-.8f},{x+2,y-1.5f},{x+1,y+1.2f}});
        }
        // Oblique thorax, tapering into an open costal arch.
        Path cage;cage.startNewSubPath(150,65);cage.cubicTo(133,61,124,80,124,99);cage.cubicTo(121,119,127,145,134,157);cage.quadraticTo(147,156,166,137);cage.lineTo(179,127);cage.cubicTo(186,136,183,150,190,154);cage.cubicTo(205,144,208,115,219,98);cage.quadraticTo(209,82,192,82);cage.cubicTo(175,72,164,67,150,65);cage.closeSubPath();fill(g,cage,ink);
        // Individually authored rib contours rather than evenly spaced bars.
        struct Rib {P root, outer, turn, tip;float thickness;};
        const Rib ribs[]={
            {{149,71},{135,76},{150,94},{183,95},3.1f},
            {{143,79},{129,88},{146,106},{182,104},3.9f},
            {{138,89},{124,100},{142,116},{178,115},4.4f},
            {{134,99},{123,113},{139,130},{174,125},4.0f},
            {{132,111},{124,126},{140,141},{166,135},4.4f},
            {{131,123},{129,138},{143,148},{157,145},3.5f},
            {{133,136},{133,149},{143,154},{151,149},3.0f}
        };
        for(const auto& rib:ribs){Path crescent;crescent.startNewSubPath(rib.root);crescent.cubicTo(rib.outer+P{-1,-1},rib.outer,rib.turn);crescent.quadraticTo(rib.turn+P{10,6},rib.tip);crescent.lineTo(rib.tip+P{-1,-rib.thickness});crescent.quadraticTo(rib.turn+P{8,6-rib.thickness},rib.turn+P{2,-rib.thickness});crescent.cubicTo(rib.outer+P{4,1},rib.outer+P{6,-2},rib.root+P{2,0});crescent.closeSubPath();fill(g,crescent,bone);}
        Path outer;outer.startNewSubPath(143,73);outer.cubicTo(126,76,123,101,128,124);outer.quadraticTo(129,138,136,149);stroke(g,outer,2.8f,bone);
        const float farRibs[6][4]={{192,88,214,97},{191,98,213,106},{188,107,209,117},{186,117,205,126},{183,126,200,137},{181,134,194,146}};
        for(const auto& r:farRibs){const float x=r[0],y=r[1],sideX=r[2],tipY=r[3];Path crescent;crescent.startNewSubPath(x,y);crescent.cubicTo(sideX,y-3,sideX+2,tipY-2,x-3,tipY+3);crescent.lineTo(x-4,tipY-.5f);crescent.cubicTo(sideX-4,tipY-4,sideX-5,y+1,x,y+2.5f);crescent.closeSubPath();fill(g,crescent,bone);}
        Path sternum;sternum.startNewSubPath(185,82);sternum.quadraticTo(195,83,193,91);sternum.cubicTo(189,103,184,116,183,129);sternum.quadraticTo(180,139,173,142);sternum.lineTo(171,134);sternum.cubicTo(179,120,177,103,180,93);sternum.closeSubPath();plate(g,sternum);hole(g,{{183,110},{186,108},{184,119}});
        Path costal;costal.startNewSubPath(136,149);costal.cubicTo(143,156,156,143,175,130);costal.quadraticTo(186,137,191,149);stroke(g,costal,4.7f,bone);
        longBone(g,{144,68},{184,85},5.6f,4.3f,3);longBone(g,{190,85},{216,91},4.2f,5.6f,-3);
        // Mic-side elbow and gripping hand, static relative to the microphone.
        longBone(g,{215,94},{262,135},7.f,5.8f,2);knuckle(g,{262,135},6.f);
        longBone(g,{260,131},{237,84},6.3f,4.3f,1);longBone(g,{267,130},{243,84},2.8f,2.4f);
    }
    void micGripArt(juce::Graphics& g)const{
        // Carpal/palm mass sits on the paired forearm bones. Four curled
        // fingers cross the handle, with an opposing two-segment thumb.
        plate(g,poly({{231,72},{237,70},{242,74},{243,80},{239,89},{234,91},{229,85},{228,78}}));
        hole(g,{{232,76},{236,74},{239,77},{236,81},{232,80}});
        knuckle(g,{233,86},2.6f);knuckle(g,{238,87},2.4f);
        for(int i=0;i<4;++i){const float y=74.f+4.5f*(float)i;
            longBone(g,{237,y},{244,y-.8f},2.2f,1.9f);
            longBone(g,{244,y-.8f},{249,y+1.f},1.9f,1.5f);
            longBone(g,{249,y+1.f},{244,y+2.8f},1.5f,1.15f);
        }
        longBone(g,{233,78},{240,71},2.9f,2.2f);knuckle(g,{240,71},2.2f);
        longBone(g,{240,71},{247,75},2.1f,1.6f);
    }
    void armArt(juce::Graphics& g)const{
        // Open palm silhouette, splayed curved fingers and a nearly level upper arm.
        longBone(g,{145,68},{109,78},6.6f,6.2f,2);knuckle(g,{109,78},6.1f);
        longBone(g,{105,75},{66,60},5.6f,4.2f,0);longBone(g,{106,82},{64,65},2.8f,2.7f);
        plate(g,poly({{64,54},{57,45},{47,45},{38,51},{39,61},{49,67},{60,66},{70,62}}));hole(g,{{43,51},{48,50},{53,53},{50,58},{44,56}});hole(g,{{55,58},{60,54},{63,59},{59,63}});hole(g,{{47,61},{51,60},{53,64},{49,65}});
        const P bases[4]{{43,54},{45,49},{50,46},{55,48}};const P mids[4]{{32,49},{32,43},{37,39},{46,38}};const P ends[4]{{21,41},{20,33},{29,31},{38,30}};
        for(int i=0;i<4;++i){longBone(g,bases[i],mids[i],3.4f,2.8f);knuckle(g,mids[i],2.65f);longBone(g,mids[i],ends[i],2.7f,2.0f);}
        longBone(g,{62,51},{59,31},3.9f,3.0f);knuckle(g,{59,31},2.9f);longBone(g,{59,31},{46,13},3.0f,2.0f);knuckle(g,{145,68},7.4f);
    }
    void skullArt(juce::Graphics& g)const{
        // Rounded cranial vault, asymmetric temporal fossa and cheek arch.
        Path cr;cr.startNewSubPath(170,43);cr.cubicTo(162,33,166,17,178,9);cr.cubicTo(187,2,200,1,211,6);cr.cubicTo(222,10,229,19,230,30);cr.quadraticTo(234,35,232,40);cr.lineTo(228,43);cr.quadraticTo(235,48,230,53);cr.lineTo(224,55);cr.lineTo(214,52);cr.lineTo(208,48);cr.cubicTo(202,46,198,53,191,54);cr.cubicTo(182,53,174,49,170,43);cr.closeSubPath();plate(g,cr);
        Path temple;temple.startNewSubPath(174,34);temple.cubicTo(175,27,181,23,185,26);temple.cubicTo(180,32,181,38,187,39);temple.cubicTo(193,36,195,31,197,27);temple.quadraticTo(201,32,196,39);temple.cubicTo(190,47,180,49,176,42);temple.quadraticTo(174,39,174,34);temple.closeSubPath();fill(g,temple,edge.darker(.50f));
        Path orbit;orbit.startNewSubPath(206,22);orbit.cubicTo(209,18,217,18,222,23);orbit.cubicTo(224,29,219,35,212,35);orbit.cubicTo(205,34,203,28,206,22);orbit.closeSubPath();fill(g,orbit,ink);
        Path nasal;nasal.startNewSubPath(228,30);nasal.quadraticTo(224,31,222,36);nasal.quadraticTo(219,42,224,44);nasal.lineTo(230,40);nasal.quadraticTo(229,35,228,30);nasal.closeSubPath();fill(g,nasal,ink);
        Path cheek;cheek.startNewSubPath(189,42);cheek.cubicTo(196,38,202,37,210,38);cheek.quadraticTo(213,41,209,43);cheek.cubicTo(204,44,199,44,196,49);cheek.quadraticTo(191,50,189,46);cheek.closeSubPath();fill(g,cheek,edge.darker(.35f));
        hole(g,{{214,45},{217,42},{220,47},{223,45},{229,50},{223,51},{217,49}});
        Path suture;suture.startNewSubPath(178,13);suture.quadraticTo(183,8,190,7);suture.lineTo(188,10);suture.quadraticTo(184,9,178,13);fill(g,suture,ink);
        hole(g,{{173,39},{177,37},{180,40},{177,43}});hole(g,{{182,46},{185,44},{187,47},{184,49}});
        for(int i=0;i<5;++i){const float x=209.f+i*4.f,y=48.f+(i%2)*.9f;plate(g,poly({{x,y},{x+3.5f,y+.8f},{x+3.f,y+5.7f},{x+.5f,y+5.1f}}));}
    }
    void jawArt(juce::Graphics& g)const{
        Path jawContour;jawContour.startNewSubPath(190,43);jawContour.quadraticTo(195,43,197,48);jawContour.cubicTo(195,53,198,58,204,61);jawContour.quadraticTo(213,68,221,61);jawContour.lineTo(225,63);jawContour.cubicTo(224,70,216,72,210,70);jawContour.cubicTo(199,67,190,60,188,53);jawContour.quadraticTo(188,47,190,43);jawContour.closeSubPath();plate(g,jawContour);
        Path ramus;ramus.startNewSubPath(191,48);ramus.quadraticTo(195,48,195,53);ramus.quadraticTo(194,56,199,60);ramus.quadraticTo(193,58,191,53);ramus.closeSubPath();fill(g,ramus,ink);
        hole(g,{{211,65},{214,64},{215,66},{212,67}});
        for(int i=0;i<4;++i){const float x=207.f+i*3.5f,y=62.f-(i>1?1.2f:0.f);plate(g,poly({{x,y},{x+.6f,y-4.5f},{x+2.9f,y-4.1f},{x+3.f,y}}));}
    }
    void microphoneArt(juce::Graphics& g)const{
        // A metal grille and handle, separate from the ivory bone material.
        Path handle=poly({{239,65},{245,63},{250,92},{244,94}});
        g.setGradientFill(juce::ColourGradient(C(0xff75848c),239,65,C(0xff20282d),250,94,false));g.fillPath(handle);stroke(g,handle,.8f,ink);
        Path capsule;capsule.startNewSubPath(236,49);capsule.cubicTo(233,50,231,54,232,58);capsule.cubicTo(233,62,237,67,241,67);capsule.quadraticTo(246,67,248,63);capsule.cubicTo(250,60,246,54,242,51);capsule.quadraticTo(239,48,236,49);capsule.closeSubPath();
        g.setGradientFill(juce::ColourGradient(C(0xffd0d8dc),235,50,C(0xff48535b),249,66,false));g.fillPath(capsule);stroke(g,capsule,.9f,ink);
        {juce::Graphics::ScopedSaveState mesh(g);g.reduceClipRegion(capsule);
            for(int i=0;i<7;++i){const float k=(float)i;g.setColour(C(0xff35424a).withAlpha(.76f));g.drawLine(230,48+k*2.8f,253,57+k*2.8f,.65f);g.setColour(C(0xffedf0ef).withAlpha(.45f));g.drawLine(233+k*2.7f,47,224+k*2.7f,70,.55f);}
        }
        g.setColour(C(0xffa4afb4));g.drawLine(241,67,245.5f,89,.75f);
        g.setColour(ink);g.fillEllipse(244,91,7,5);
    }
    void cableAndStand(juce::Graphics& g,float activity,float phase)const{
        const float sway=4.f*activity*std::sin(phase*.6f);Path cable;cable.startNewSubPath(248,96);cable.cubicTo(307,112,323+sway,164,294+sway,208);cable.cubicTo(275,228,245,247,220,261);cable.cubicTo(194,277,194,311,202,332);stroke(g,cable,3.2f,ink);stroke(g,cable,1.6f,edge);
        Path mount;mount.startNewSubPath(245,90);mount.lineTo(237,103);mount.lineTo(235,103);stroke(g,mount,4.f,ink);stroke(g,mount,2.f,edge);Path stand;stand.startNewSubPath(235,103);stand.lineTo(201,337);stroke(g,stand,4.f,ink);stroke(g,stand,2.2f,edge);g.setColour(ink);g.fillEllipse(177,336,49,12);g.setColour(edge);g.drawEllipse(177,336,49,12,1.4f);
    }
    static void cache(juce::Image& image,juce::Rectangle<int> area,const std::function<void(juce::Graphics&)>& paint){
        if(image.isValid())return;
        image=juce::Image(juce::Image::ARGB,area.getWidth()*2,area.getHeight()*2,true);
        {juce::Graphics art(image);art.addTransform(juce::AffineTransform::translation(-(float)area.getX(),-(float)area.getY()).scaled(2.f));paint(art);}
        // Fine deterministic grain, baked once into the pose layers, never
        // regenerated on the timer or audio thread. Preserve alpha/ink cuts.
        for(int y=0;y<image.getHeight();++y)for(int x=0;x<image.getWidth();++x){const auto c=image.getPixelAt(x,y);if(c.getAlpha()<240||c.getBrightness()<.35f)continue;const unsigned h=(unsigned)x*73856093u^(unsigned)y*19349663u;const float grain=((float)((h^(h>>13))&255u)/255.f-.5f)*.11f;image.setPixelAt(x,y,c.withMultipliedBrightness(1.f+grain));}
    }
    static void blit(juce::Graphics& g,const juce::Image& image,float x,float y){g.setOpacity(1.f);g.drawImageTransformed(image,juce::AffineTransform::scale(.5f).translated(x,y));}
public:
    static juce::AffineTransform bodyLean(float activity,float phase) noexcept {const float lean=(.012f*std::sin(phase*.41f)+.028f*std::sin(phase*.71f))*juce::jlimit(0.f,1.f,activity);return juce::AffineTransform::rotation(lean,151.f,365.f);}
    static juce::Rectangle<int> microphoneHitBounds(float x,float y,float scale,float activity,float phase) noexcept {return juce::Rectangle<float>(230,47,26,51).transformedBy(bodyLean(activity,phase).followedBy(juce::AffineTransform::scale(scale).translated(x,y))).expanded(5.f).toNearestInt();}
    void draw(juce::Graphics& g,float x,float y,float scale,float activity,float phase,float vocal=-1.f)const{
        const float react=juce::jlimit(0.f,1.f,activity),voice=juce::jlimit(0.f,1.f,vocal<0.f?react:vocal);juce::Graphics::ScopedSaveState state(g);g.addTransform(juce::AffineTransform::scale(scale).translated(x,y));
        g.setGradientFill(juce::ColourGradient(ink.withAlpha(.85f),151,365,ink.withAlpha(0.f),151,377,false));g.fillEllipse(128,359,146,15);
        g.setGradientFill(juce::ColourGradient(ink.withAlpha(.70f),246,342,ink.withAlpha(0.f),246,351,false));g.fillEllipse(224,338,46,10);
        const auto& layers=sharedLayers();const auto& body=layers.body;const auto& arm=layers.arm;const auto& head=layers.head;const auto& jaw=layers.jaw;
        g.addTransform(bodyLean(react,phase));cableAndStand(g,react,phase);blit(g,body,112,43);
        {juce::Graphics::ScopedSaveState armPose(g);g.addTransform(juce::AffineTransform::rotation(.06f*react*std::sin(phase*.68f),145,68));blit(g,arm,10,5);}
        {juce::Graphics::ScopedSaveState skullPose(g);g.addTransform(juce::AffineTransform::rotation(-.02f+.04f*react*std::sin(phase*.73f),193,53));blit(g,head,162,0);
            const auto opening=juce::AffineTransform::rotation(.015f+.25f*std::sqrt(voice),193,46);
            const auto lowerLeft=P{207,59}.transformedBy(opening),lowerRight=P{221,58}.transformedBy(opening);
            fill(g,poly({{209,54},{229,55},lowerRight,lowerLeft}),ink);
            g.addTransform(opening);blit(g,jaw,184,40);
        }
        blit(g,layers.mic,230,46);
        g.setColour(Theme::green.withAlpha(.45f+.45f*react));g.fillEllipse(248.f,93.f,1.8f,1.8f);
        blit(g,layers.grip,223,66); // Finger bones occlude the handle, not vice versa.
    }
private:
    struct Layers {juce::Image body,arm,head,jaw,mic,grip;};
    static const Layers& sharedLayers(){
        static const Layers layers=[] {
            const Performer artist;Layers a;
            cache(a.body,{112,43,170,329},[&](auto& g){artist.bodyArt(g);});
            cache(a.arm,{10,5,147,87},[&](auto& g){artist.armArt(g);});
            cache(a.head,{162,0,78,62},[&](auto& g){artist.skullArt(g);});
            cache(a.jaw,{184,40,48,42},[&](auto& g){artist.jawArt(g);});
            cache(a.mic,{230,46,26,52},[&](auto& g){artist.microphoneArt(g);});
            cache(a.grip,{223,66,34,31},[&](auto& g){artist.micGripArt(g);});
            return a;
        }();
        return layers;
    }
};
} // namespace skellpreset::stage
