#pragma once
#include <JuceHeader.h>
#include "Theme.h"
#include "PerformerHands.h"
#include <cmath>
#include <array>
#include <functional>
#include <vector>
#include "SkellHologramResponse.h"
namespace skellpreset::stage {
// Original stencil-style performer. Geometry is in the existing 345 x 372 stage
// coordinate system. Pose, ink plates and interactive mic share that space.
class Performer {
    using P=juce::Point<float>; using Path=juce::Path; using C=juce::Colour;
    const C bone{0xffc6cfc5}, ink{0xff202e2b}, edge{0xff81988e};
    static Path poly(std::initializer_list<P> points){Path p;if(points.size()<3)return p;const auto* v=points.begin();const size_t count=points.size();auto before=[&](size_t i){return v[i]+(v[(i+count-1)%count]-v[i])*.23f;};auto after=[&](size_t i){return v[i]+(v[(i+1)%count]-v[i])*.23f;};p.startNewSubPath(before(0));for(size_t i=0;i<count;++i){p.lineTo(before(i));p.quadraticTo(v[i],after(i));}p.closeSubPath();return p;}
    static void stroke(juce::Graphics& g,const Path& p,float w,C colour){g.setColour(colour);g.strokePath(p,juce::PathStrokeType(w,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));}
    void fill(juce::Graphics& g,const Path& p,C colour)const{
        if(colour==bone){
            // Cold moonlight on the upper surface and a restrained emerald
            // footlight bounce from below; geometry and poses stay identical.
            const auto b=p.getBounds();
            juce::ColourGradient material(bone.brighter(.10f),b.getX(),b.getY(),
                edge.interpolatedWith(C(0xff74b994),.24f),b.getRight(),b.getBottom(),false);
            material.addColour(.38,bone);material.addColour(.72,bone.interpolatedWith(edge,.28f));
            g.setGradientFill(material);
        }
        else g.setColour(colour);
        g.fillPath(p);
    }
    void plate(juce::Graphics& g,const Path& p)const{
        fill(g,p,bone);
        stroke(g,p,.56f,ink.withAlpha(.62f));
        // Baked into the existing CPU pose cache: no new per-frame blur.
        stroke(g,p,.72f,C(0xff9dd4b3).withAlpha(.25f));
    }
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
        // Preserve the old stance and foot projection; use a defined heel,
        // arch and five compact toes with rounded distal ends.
        plate(g,poly({q(-5,1),q(0,-2),q(5,1),q(7,7),q(3,12),q(-5,11),q(-8,7)}));
        plate(g,poly({q(1,4),q(7,3),q(11,7),q(8,12),q(3,11)}));
        const P balls[5]{{19,8},{18,10.5f},{16.5f,12.5f},{14,14},{11.5f,14.5f}};
        const P tips[5]{{25,10},{24,13},{22,15.5f},{19,16.5f},{16,16.5f}};
        for(int i=0;i<5;++i){const float k=(float)i;const P start=q(6.f+k*.5f,5.f+k*1.7f),ball=q(balls[i].x,balls[i].y),tip=q(tips[i].x,tips[i].y);longBone(g,start,ball,2.f-k*.08f,1.7f-k*.07f);
            const auto mid=ball+(tip-ball)*.52f;longBone(g,ball,mid,1.55f-k*.05f,1.35f-k*.05f);longBone(g,mid,tip,1.3f-k*.04f,1.1f-k*.04f);}
        Path arch;arch.startNewSubPath(q(1,7));arch.quadraticTo(q(7,4),q(13,8));stroke(g,arch,.65f,edge);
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
    void armArt(juce::Graphics& g)const{
        // Open palm silhouette, splayed curved fingers and a nearly level upper arm.
        longBone(g,{145,68},{109,78},6.6f,6.2f,2);knuckle(g,{109,78},6.1f);
        longBone(g,{105,75},{66,60},5.6f,4.2f,0);longBone(g,{106,82},{64,65},2.8f,2.7f);
        knuckle(g,{145,68},7.4f);
        juce::Graphics::ScopedSaveState hand(g);g.addTransform(juce::AffineTransform::translation(-2,-36));
        PerformerHands{}.freeHand(g);
    }
    void skullArt(juce::Graphics& g)const{
        // Rounded cranial vault, asymmetric temporal fossa and cheek arch.
        Path cr;cr.startNewSubPath(170,43);cr.cubicTo(162,33,166,17,178,9);cr.cubicTo(187,2,200,1,211,6);cr.cubicTo(222,10,229,19,230,30);cr.quadraticTo(234,35,232,40);cr.lineTo(228,43);cr.quadraticTo(235,48,230,53);cr.lineTo(224,55);cr.lineTo(214,52);cr.lineTo(208,48);cr.cubicTo(202,46,198,53,191,54);cr.cubicTo(182,53,174,49,170,43);cr.closeSubPath();plate(g,cr);
        Path temple;temple.startNewSubPath(174,34);temple.cubicTo(175,27,181,23,185,26);temple.cubicTo(180,32,181,38,187,39);temple.cubicTo(193,36,195,31,197,27);temple.quadraticTo(201,32,196,39);temple.cubicTo(190,47,180,49,176,42);temple.quadraticTo(174,39,174,34);temple.closeSubPath();fill(g,temple,bone.darker(.20f));
        Path orbit;orbit.startNewSubPath(206,22);orbit.cubicTo(209,18,217,18,222,23);orbit.cubicTo(224,29,219,35,212,35);orbit.cubicTo(205,34,203,28,206,22);orbit.closeSubPath();fill(g,orbit,ink);
        Path nasal;nasal.startNewSubPath(228,30);nasal.quadraticTo(224,31,222,36);nasal.quadraticTo(219,42,224,44);nasal.lineTo(230,40);nasal.quadraticTo(229,35,228,30);nasal.closeSubPath();fill(g,nasal,ink);
        Path cheek;cheek.startNewSubPath(189,42);cheek.cubicTo(196,38,202,37,210,38);cheek.quadraticTo(213,41,209,43);cheek.cubicTo(204,44,199,44,196,49);cheek.quadraticTo(191,50,189,46);cheek.closeSubPath();fill(g,cheek,bone.darker(.28f));
        hole(g,{{214,45},{217,42},{220,47},{223,45},{229,50},{223,51},{217,49}});
        Path suture;suture.startNewSubPath(178,13);suture.quadraticTo(183,8,190,7);suture.lineTo(188,10);suture.quadraticTo(184,9,178,13);fill(g,suture,ink);
        hole(g,{{173,39},{177,37},{180,40},{177,43}});hole(g,{{182,46},{185,44},{187,47},{184,49}});
        for(int i=0;i<5;++i){const float x=209.f+i*4.f,y=48.f+(i%2)*.9f;plate(g,poly({{x,y},{x+3.5f,y+.8f},{x+3.f,y+5.7f},{x+.5f,y+5.1f}}));}
    }
    void jawArt(juce::Graphics& g)const{
        // Keep the original profile, with the lower teeth seated on the
        // alveolar edge and a relaxed bite instead of a hanging mandible.
        Path p;p.startNewSubPath(190,43);p.quadraticTo(195,43,197,48);p.cubicTo(195,53,198,57,204,59.3f);p.quadraticTo(213,59.8f,221,58.5f);p.lineTo(225,62);p.cubicTo(224,68,216,72,210,70);p.cubicTo(199,67,190,60,188,53);p.quadraticTo(188,47,190,43);p.closeSubPath();plate(g,p);
        Path ramus;ramus.startNewSubPath(191,48);ramus.quadraticTo(195,48,195,53);ramus.quadraticTo(194,56,199,60);ramus.quadraticTo(193,58,191,53);ramus.closeSubPath();fill(g,ramus,bone.darker(.28f));
        hole(g,{{211,65},{214,64},{215,66},{212,67}});
        for(int i=0;i<4;++i){const float x=207.f+i*3.5f,y=59.5f-(i>1?.3f:0.f);plate(g,poly({{x,y},{x+.6f,y-4.5f},{x+2.9f,y-4.1f},{x+3.f,y}}));}
    }
    void microphoneArt(juce::Graphics& g)const{
        const auto handle=poly({{236,57},{242,56},{246,86},{240,88}});g.setGradientFill(juce::ColourGradient(C(0xff83919a),236,57,C(0xff20282d),246,88,false));g.fillPath(handle);stroke(g,handle,.65f,ink);
        Path cap;cap.startNewSubPath(235,43);cap.cubicTo(231,45,230,49,232,53);cap.cubicTo(234,58,238,61,242,59);cap.cubicTo(247,57,248,53,245,49);cap.quadraticTo(241,42,235,43);cap.closeSubPath();g.setGradientFill(juce::ColourGradient(C(0xffd0d8dc),233,44,C(0xff46535c),246,60,false));g.fillPath(cap);stroke(g,cap,.75f,ink);
        {juce::Graphics::ScopedSaveState mesh(g);g.reduceClipRegion(cap);for(int i=0;i<7;++i){const float k=(float)i;g.setColour(C(0xff35424a).withAlpha(.75f));g.drawLine(229,42+k*2.8f,251,50+k*2.8f,.65f);g.setColour(C(0xffedf0ef).withAlpha(.40f));g.drawLine(231+k*2.7f,42,222+k*2.7f,63,.5f);}}
        g.setColour(C(0xffa4afb4));g.drawLine(238,60,241.8f,84,.65f);g.setColour(ink);g.fillEllipse(240.f,86.f,7.f,5.f);
    }
    void cableAndStand(juce::Graphics& g,float activity,float phase)const{
        const float sway=4.f*activity*std::sin(phase*.6f);Path cable;cable.startNewSubPath(244,90);cable.cubicTo(307,112,323+sway,154,294+sway,200);cable.cubicTo(275,228,245,247,220,261);cable.cubicTo(194,277,194,311,202,332);stroke(g,cable,3.2f,C(0xff2af4a0).withAlpha(.12f));stroke(g,cable,1.15f,C(0xff7be9b6).withAlpha(.53f));
        Path mount;mount.startNewSubPath(241,82);mount.lineTo(235,98);stroke(g,mount,4.f,C(0xff2af4a0).withAlpha(.14f));stroke(g,mount,1.8f,C(0xff8ff7cf).withAlpha(.60f));Path stand;stand.startNewSubPath(235,98);stand.lineTo(201,337);stroke(g,stand,4.f,C(0xff2af4a0).withAlpha(.13f));stroke(g,stand,1.6f,C(0xff8ff7cf).withAlpha(.55f));g.setColour(C(0xff36c591).withAlpha(.14f));g.fillEllipse(177,336,49,12);g.setColour(C(0xff8ff7cf).withAlpha(.45f));g.drawEllipse(177,336,49,12,1.15f);
    }
    static void cache(juce::Image& image,juce::Rectangle<int> area,const std::function<void(juce::Graphics&)>& paint){
        if(image.isValid())return;
        // Shared pose layers survive editor destruction. Retain CPU pixels so
        // DLL-exit destructors never tear down a GPU driver under loader lock.
        image=juce::Image(juce::Image::ARGB,area.getWidth()*2,area.getHeight()*2,true,juce::SoftwareImageType());
        {juce::Graphics art(image);art.addTransform(juce::AffineTransform::translation(-(float)area.getX(),-(float)area.getY()).scaled(2.f));paint(art);}
        // Fine deterministic grain, baked once into the pose layers, never
        // regenerated on the timer or audio thread. Preserve alpha/ink cuts.
        for(int y=0;y<image.getHeight();++y)for(int x=0;x<image.getWidth();++x){const auto c=image.getPixelAt(x,y);if(c.getAlpha()<240||c.getBrightness()<.35f)continue;const unsigned h=(unsigned)x*73856093u^(unsigned)y*19349663u;const float grain=((float)((h^(h>>13))&255u)/255.f-.5f)*.11f;image.setPixelAt(x,y,c.withMultipliedBrightness(1.f+grain));}
    }
    struct ProjectionLayer {juce::Image core,halo;std::array<juce::Image,4> composite;};
    static constexpr int glowPad=14; // in the existing 2x CPU cache
    static constexpr juce::uint32 projectionTint=0xff4bf5b0;
    // Transform the approved anatomical plates into translucent projected
    // light once. The original alpha, shading and negative-space cuts form
    // the luminous contours, not a replacement skeleton or a new pose.
    static ProjectionLayer project(const juce::Image& source){
        const int w=source.getWidth()+2*glowPad,h=source.getHeight()+2*glowPad;
        ProjectionLayer result{juce::Image(juce::Image::ARGB,w,h,true,juce::SoftwareImageType()),
                               juce::Image(juce::Image::ARGB,w,h,true,juce::SoftwareImageType()),{}};
        std::vector<float> mask((size_t)w*(size_t)h,0.f),horizontal(mask.size(),0.f),blurred(mask.size(),0.f);
        const auto index=[w](int x,int y){return (size_t)y*(size_t)w+(size_t)x;};
        for(int y=0;y<source.getHeight();++y)for(int x=0;x<source.getWidth();++x){
            const auto c=source.getPixelAt(x,y);
            const float l=juce::jlimit(0.f,1.f,(c.getBrightness()-.19f)/.68f);
            mask[index(x+glowPad,y+glowPad)]=l*c.getFloatAlpha();
        }
        // Small separable blur, precomputed once for each shared pose layer.
        // There is no runtime blur, allocation or per-pixel shader in paint().
        constexpr int radius=7;
        constexpr float norm=1.f/(2.f*radius+1.f);
        for(int y=0;y<h;++y){float sum=0.f;for(int k=0;k<=radius;++k)sum+=mask[index(k,y)];
            for(int x=0;x<w;++x){horizontal[index(x,y)]=sum*norm;
                if(x-radius>=0)sum-=mask[index(x-radius,y)];
                if(x+radius+1<w)sum+=mask[index(x+radius+1,y)];}}
        for(int x=0;x<w;++x){float sum=0.f;for(int k=0;k<=radius;++k)sum+=horizontal[index(x,k)];
            for(int y=0;y<h;++y){blurred[index(x,y)]=sum*norm;
                if(y-radius>=0)sum-=horizontal[index(x,y-radius)];
                if(y+radius+1<h)sum+=horizontal[index(x,y+radius+1)];}}
        {
        juce::Image::BitmapData core(result.core,juce::Image::BitmapData::writeOnly),halo(result.halo,juce::Image::BitmapData::writeOnly);
        const auto dark=C(0xff103d30),body=C(0xff4adf9d),edgeLight=C(0xffd9fff1);
        for(int y=1;y<h-1;++y)for(int x=1;x<w-1;++x){
            const float m=mask[index(x,y)],glow=juce::jlimit(0.f,1.f,blurred[index(x,y)]);
            if(glow>.001f)halo.setPixelColour(x,y,C(projectionTint).withAlpha(.48f*std::sqrt(glow)));
            if(m<.006f)continue;
            const float boundary=juce::jlimit(0.f,1.f,2.0f*(m-juce::jmin(juce::jmin(mask[index(x-1,y)],mask[index(x+1,y)]),juce::jmin(mask[index(x,y-1)],mask[index(x,y+1)]))));
            // Thin brighter contours, semi-transparent bone interiors and
            // a restrained projector scanline texture built into each layer.
            const int line=(y-glowPad+600)%7;
            const float stripe=(line==0?.77f:line==1?.93f:1.f)*(.96f+.04f*std::sin((float)y*.13f));
            // Directional light follows the original shaded anatomy; a
            // signed gradient gives the lit edge more weight than the far
            // edge without drawing a second silhouette or inventing bones.
            const float facing=juce::jlimit(0.f,1.f,.5f+1.7f*(mask[index(x+1,y)]-mask[index(x-1,y)])+.85f*(mask[index(x,y+1)]-mask[index(x,y-1)]));
            const auto tint=dark.interpolatedWith(body,m*.92f).interpolatedWith(edgeLight,boundary*(.61f+.35f*facing));
            const float alpha=juce::jlimit(0.f,1.f,(.27f+.43f*m+(.40f+.19f*facing)*boundary)*m*stripe);
            core.setPixelColour(x,y,tint.withAlpha(alpha));
        }
        }
        // Pre-composite four restrained halo ratios. Inter-frame lighting
        // still varies continuously via measured overall opacity. This
        // cuts the six articulated pose draws from 12 transforms to 6.
        for(size_t i=0;i<result.composite.size();++i){
            auto& image=result.composite[i];
            image=juce::Image(juce::Image::ARGB,w,h,true,juce::SoftwareImageType());
            juce::Graphics g(image);
            g.setOpacity(.48f+.17f*(float)i);g.drawImageAt(result.halo,0,0);
            g.setOpacity(1.f);g.drawImageAt(result.core,0,0);
        }
        return result;
    }
    static void blit(juce::Graphics& g,const ProjectionLayer& layer,float x,float y,float opacity,float haloStrength){
        const auto transform=juce::AffineTransform::scale(.5f).translated(x-glowPad*.5f,y-glowPad*.5f);
        if(opacity<=.001f)return;
        const float ratio=haloStrength/opacity;
        const auto index=(size_t)juce::jlimit(0,3,juce::roundToInt((ratio-.48f)/.17f));
        g.setOpacity(opacity);g.drawImageTransformed(layer.composite[index],transform);
        g.setOpacity(1.f);
    }
    static void scanBand(juce::Graphics& g,const ProjectionLayer& layer,float x,float y,float phase,float jitter){
        if(jitter<=.001f)return;
        // One bounded shifted band per body pose; no random shake of the
        // stage, crowd or moon and no full-frame offscreen surface.
        const float bandY=53.f+std::fmod(std::abs(phase)*22.f,292.f);
        const float shift=jitter*std::sin(phase*7.3f+bandY*.12f);
        juce::Graphics::ScopedSaveState clip(g);
        g.reduceClipRegion(juce::Rectangle<float>(x-8.f,bandY,layer.core.getWidth()*.5f+16.f,2.2f).getSmallestIntegerContainer());
        g.setOpacity(.45f);g.drawImageTransformed(layer.core,juce::AffineTransform::scale(.5f).translated(x-glowPad*.5f+shift,y-glowPad*.5f));
    }
public:
    static bool hasCpuOnlyCacheForTest(){
        const auto& a=sharedLayers();
        const auto software=juce::SoftwareImageType().getTypeID();
        for(const auto* layer:{&a.body,&a.arm,&a.head,&a.jaw,&a.mic,&a.grip})
            for(const auto* image:{&layer->core,&layer->halo,&layer->composite[0],&layer->composite[1],&layer->composite[2],&layer->composite[3]})
                if(!image->isValid()||image->getPixelData()->createType()->getTypeID()!=software)return false;
        return true;
    }
    static juce::AffineTransform bodyLean(float activity,float phase) noexcept {const float lean=(.012f*std::sin(phase*.41f)+.028f*std::sin(phase*.71f))*juce::jlimit(0.f,1.f,activity);return juce::AffineTransform::rotation(lean,151.f,365.f);}
    static juce::Rectangle<int> microphoneHitBounds(float x,float y,float scale,float activity,float phase) noexcept {return juce::Rectangle<float>(230,42,23,50).transformedBy(bodyLean(activity,phase).followedBy(juce::AffineTransform::scale(scale).translated(x,y))).expanded(5.f).toNearestInt();}
    void draw(juce::Graphics& g,float x,float y,float scale,float activity,float phase,float vocal=-1.f,
              float rmsLevel=0.f,float pulse=0.f,float grit=0.f,float visibility=1.f)const{
        const float react=HologramResponse::unit(activity),voice=HologramResponse::unit(vocal<0.f?react:vocal);
        const float measured=HologramResponse::unit(rmsLevel),flash=HologramResponse::unit(pulse);
        const float shimmer=.018f*std::sin(phase*3.1f);
        const float opacity=juce::jlimit(.40f,1.f,.66f+.23f*measured+.17f*flash+shimmer)*HologramResponse::unit(visibility);
        const float halo=juce::jlimit(.22f,1.f,.36f+.39f*measured+.24f*flash)*HologramResponse::unit(visibility);
        juce::Graphics::ScopedSaveState state(g);g.addTransform(juce::AffineTransform::scale(scale).translated(x,y));
        const auto& layers=sharedLayers();
        g.addTransform(bodyLean(react,phase));cableAndStand(g,react,phase);
        blit(g,layers.body,112,43,opacity,halo);scanBand(g,layers.body,112,43,phase,HologramResponse::jitter(grit)*visibility);
        {juce::Graphics::ScopedSaveState armPose(g);g.addTransform(juce::AffineTransform::rotation(.06f*react*std::sin(phase*.68f),145,68));blit(g,layers.arm,10,5,opacity,halo);}
        {juce::Graphics::ScopedSaveState skullPose(g);g.addTransform(juce::AffineTransform::rotation(-.02f+.04f*react*std::sin(phase*.73f),193,53));blit(g,layers.head,162,0,opacity,halo);g.addTransform(juce::AffineTransform::rotation(.22f*std::sqrt(voice),193,46));blit(g,layers.jaw,184,40,opacity,halo);}
        blit(g,layers.mic,229,41,opacity,halo);g.setColour(C(projectionTint).withAlpha((.2f+.65f*react)*visibility));g.fillEllipse(244.f,87.5f,1.8f,1.8f);blit(g,layers.grip,227,62,opacity,halo);
    }
private:
    struct Layers {ProjectionLayer body,arm,head,jaw,mic,grip;};
    static const Layers& sharedLayers(){
        static const Layers layers=[] {
            const Performer artist;Layers a;
            const auto make=[&](juce::Rectangle<int> bounds,const std::function<void(juce::Graphics&)>& paint){juce::Image source;cache(source,bounds,paint);return project(source);};
            a.body=make({112,43,170,329},[&](auto& g){artist.bodyArt(g);});
            a.arm=make({10,5,147,87},[&](auto& g){artist.armArt(g);});
            a.head=make({162,0,78,62},[&](auto& g){artist.skullArt(g);});
            a.jaw=make({184,40,48,42},[&](auto& g){artist.jawArt(g);});
            a.mic=make({229,41,25,53},[&](auto& g){artist.microphoneArt(g);});
            a.grip=make({227,62,26,34},[&](auto& g){PerformerHands{}.grip(g);});
            return a;
        }();
        return layers;
    }
};
} // namespace skellpreset::stage
