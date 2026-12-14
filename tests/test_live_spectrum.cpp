#include "../Source/chain/LiveSpectrum.h"
#include "../Source/chain/SlotVisualCapture.h"
#include <array>
#include <limits>
#define SKELL_REQUIRE(x) do { if(!(x)){std::fprintf(stderr,"FAIL %s:%d %s\n",__FILE__,__LINE__,#x);return 1;} } while(false)
#include <cmath>
#include <cstdio>
using namespace skellpreset::visual;
constexpr double twoPi=6.28318530717958647;
namespace {
// Keep the pre-optimization algorithms in the test only, as independent
// scalar references for the vectorizable bands and early pitch search.
class ScalarSpectrumReference final {
public:
    static constexpr int bands=36;
    ScalarSpectrumReference() noexcept {
        double sum=0.;
        for(int i=0;i<LiveSpectrumCapture::capacity;++i) {
            const double x=(double)i/(LiveSpectrumCapture::capacity-1);
            window[(size_t)i]=(float)(.5-.5*std::cos(twoPi*x));
            sum+=window[(size_t)i];
        }
        normalization=(float)(2./sum);
    }
    static float frequency(int band) noexcept {
        const float fraction=std::clamp((float)band/(bands-1),0.f,1.f);
        return 80.f*std::pow(112.5f,fraction); // 80Hz...9kHz
    }
    std::array<float,bands> analyze(
         const std::array<float,LiveSpectrumCapture::capacity>& samples,
         double sampleRate) const noexcept {
        std::array<float,bands> result{};
        const double sr=std::clamp(std::isfinite(sampleRate)?sampleRate:48000.,
                                   8000.,192000.);
        std::array<double,LiveSpectrumCapture::capacity> weighted{};
        bool hasEnergy=false;
        for(std::size_t i=0;i<weighted.size();++i){
            const float sample=std::isfinite(samples[i])?std::clamp(samples[i],-8.f,8.f):0.f;
            weighted[i]=static_cast<double>(sample)*window[i];
            hasEnergy=hasEnergy||weighted[i]!=0.;
        }
        if(!hasEnergy)return result;
        for(int band=0;band<bands;++band) {
            const float f=frequency(band);
            // Frequencies outside the actual band limit are unavailable,
            // not multiple copies of the same near-Nyquist value.
            if(f>sr*.45)continue;
            const double omega=twoPi*(double)f/sr;
            const double coeff=2.*std::cos(omega);
            double q1=0.,q2=0.;
            for(int i=0;i<LiveSpectrumCapture::capacity;++i) {
                const double q=weighted[(size_t)i]+coeff*q1-q2;
                q2=q1;q1=q;
            }
            const double energy=std::max(0.,q1*q1+q2*q2-coeff*q1*q2);
            result[(size_t)band]=(float)std::clamp(
                std::sqrt(energy)*normalization,0.,8.);
        }
        return result;
    }
private:
    static constexpr double twoPi=6.283185307179586476925286766559;
    std::array<float,LiveSpectrumCapture::capacity> window{};
    float normalization=0.f;
};
inline PitchReading estimatePitchReference(const PitchHistory::Samples& x,float sr) noexcept {
    if(!std::isfinite(sr) || sr<4000.f || sr>16000.f)return {};
    constexpr int window=1024;
    const int minLag=std::max(2,(int)(sr/1100.f));
    const int maxLag=std::min(511,(int)(sr/65.f));
    if(minLag>=maxLag)return {};
    double mean=0.,energy=0.;
    for(int j=0;j<window;++j){const float a=x[(size_t)(j+512)];if(!std::isfinite(a))return {};mean+=a;energy+=a*a;}
    if(energy/window-(mean/window)*(mean/window)<1.e-7)return {};
    std::array<double,513> diff{};double cumulative=0.;
    const int start=PitchHistory::capacity-window-maxLag-1;
    for(int lag=1;lag<=maxLag+1;++lag){
        double d=0.;
        for(int j=0;j<window;++j){
            const double a=x[(size_t)(start+j)],b=x[(size_t)(start+j+lag)];
            if(!std::isfinite(a)||!std::isfinite(b))return {};
            const double delta=a-b;d+=delta*delta;
        }
        cumulative+=d;diff[(size_t)lag]=cumulative>1.e-20?d*lag/cumulative:1.;
    }
    for(int lag=minLag;lag<=maxLag;++lag){
        if(diff[(size_t)lag]>.16 || diff[(size_t)lag]>diff[(size_t)lag+1])continue;
        const double a=diff[(size_t)lag-1],b=diff[(size_t)lag],c=diff[(size_t)lag+1];
        const double den=a-2.*b+c;
        const double offset=std::abs(den)>1.e-12?std::clamp(.5*(a-c)/den,-.5,.5):0.;
        const float hz=(float)(sr/(lag+offset));
        if(hz<65.f || hz>1100.f)return {};
        return {hz,(float)std::clamp(1.-b,0.,1.),69.f+12.f*std::log2(hz/440.f)};
    }
    return {};
}
bool verifyVisualParity() {
    LiveSpectrumAnalyzer optimized;
    ScalarSpectrumReference reference;
    std::array<float,LiveSpectrumCapture::capacity> signal{};
    PitchHistory::Samples pitch{};
    unsigned seed=998u;
    auto random=[&](){seed=1664525u*seed+1013904223u;return (float)(seed>>8)/8388608.f-1.f;};
    for(double sr:{8000.,11025.,16000.,44100.,48000.,88200.,96000.,192000.,
                   std::numeric_limits<double>::quiet_NaN()}) {
        for(int kind=0;kind<16;++kind){
            for(size_t j=0;j<signal.size();++j)signal[j]=random();
            if(kind==0)signal.fill(0.f);
            if(kind==1)signal.fill(std::numeric_limits<float>::quiet_NaN());
            if(kind==2)signal[12]=std::numeric_limits<float>::infinity();
            if(kind==3)signal.fill(99.f);
            const auto actual=optimized.analyze(signal,sr),expected=reference.analyze(signal,sr);
            for(size_t j=0;j<actual.size();++j)
                if(!std::isfinite(actual[j])||std::abs(actual[j]-expected[j])>2.e-6f)return false;
        }
    }
    for(float sr:{4000.f,8000.f,11025.f,12000.f,16000.f}) {
        for(int kind=0;kind<64;++kind){
            for(size_t j=0;j<pitch.size();++j){
                const double t=(double)j/sr,f=65.+kind*16.;
                pitch[j]=(float)(.25*std::sin(twoPi*f*t)+.08*std::sin(twoPi*2*f*t)+.01*random());
            }
            if(kind==0)pitch.fill(0.f);
            if(kind==1)for(auto& x:pitch)x=random();
            if(kind==2)pitch.back()=std::numeric_limits<float>::quiet_NaN();
            if(kind==3)pitch[800]=std::numeric_limits<float>::infinity();
            const auto actual=estimatePitch(pitch,sr),expected=estimatePitchReference(pitch,sr);
            if(!std::isfinite(actual.hz)||!std::isfinite(actual.confidence)||!std::isfinite(actual.midi)||
               std::abs(actual.hz-expected.hz)>1.e-4f||std::abs(actual.confidence-expected.confidence)>1.e-6f||
               std::abs(actual.midi-expected.midi)>1.e-5f)return false;
        }
    }
    return true;
}
} // namespace
int main() {
    SKELL_REQUIRE(verifyVisualParity());
    std::puts("PASS: scalar spectrum and full-search pitch visual parity");
    LiveSpectrumCapture in,out;
    std::array<float,LiveSpectrumCapture::capacity> input{},output{};
    in.snapshot(input);
    for(float v:input)SKELL_REQUIRE(v==0.f);
    for(int n=0;n<5000;++n){
        const float sample=.42f*std::sin((float)(twoPi*1000.*n/48000.));
        in.push(sample,sample);
        out.push(sample*.5f,sample*.5f);
    }
    in.snapshot(input);out.snapshot(output);
    LiveSpectrumAnalyzer analyzer;
    const auto a=analyzer.analyze(input,48000.);
    const auto b=analyzer.analyze(output,48000.);
    int peak=0;
    for(int i=1;i<LiveSpectrumAnalyzer::bands;++i)
        if(a[(size_t)i]>a[(size_t)peak])peak=i;
    SKELL_REQUIRE(analyzer.frequency(peak)>830.f&&analyzer.frequency(peak)<1200.f);
    SKELL_REQUIRE(a[(size_t)peak]>.2f&&b[(size_t)peak]>.09f);
    SKELL_REQUIRE(b[(size_t)peak]<a[(size_t)peak]*.55f);
    SKELL_REQUIRE(b[(size_t)peak]>a[(size_t)peak]*.45f);
    in.push(NAN,NAN);out.push(INFINITY,INFINITY);
    in.snapshot(input);out.snapshot(output);
    for(float v:input)SKELL_REQUIRE(std::isfinite(v));
    for(float v:output)SKELL_REQUIRE(std::isfinite(v));
    in.reset();in.snapshot(input);
    for(float v:input)SKELL_REQUIRE(v==0.f);
    const auto silent=analyzer.analyze(input,48000.);
    for(float v:silent)SKELL_REQUIRE(v==0.f);
    input.fill(std::numeric_limits<float>::quiet_NaN());
    for(float v:analyzer.analyze(input,48000.))SKELL_REQUIRE(v==0.f);
    input.fill(std::numeric_limits<float>::max());
    for(float v:analyzer.analyze(input,48000.))SKELL_REQUIRE(std::isfinite(v)&&v>=0.f&&v<=8.f);
    for(int n=0;n<LiveSpectrumCapture::capacity;++n)
        input[(size_t)n]=.4f*std::sin((float)(twoPi*1000.*n/8000.));
    const auto lowRate=analyzer.analyze(input,8000.);
    for(int band=0;band<LiveSpectrumAnalyzer::bands;++band)
        if(analyzer.frequency(band)>3600.f)SKELL_REQUIRE(lowRate[(size_t)band]==0.f);
    for(double sr:{8000.,16000.,44100.,48000.,96000.,192000.}){
        for(int n=0;n<LiveSpectrumCapture::capacity;++n)
            input[(size_t)n]=.4f*std::sin((float)(twoPi*1000.*n/sr));
        const auto bins=analyzer.analyze(input,sr);
        for(float v:bins)SKELL_REQUIRE(std::isfinite(v)&&v>=0.f&&v<=8.f);
    }
    in.push(std::numeric_limits<float>::max(),-std::numeric_limits<float>::max());
    in.snapshot(input);SKELL_REQUIRE(input.back()==0.f);
    // Selected-slot capture must never display another effect's data.
    SlotVisualCapture selected;
    SlotVisualCapture::Frame frame;
    std::array<float,1024> l{},r{};
    l.fill(.25f);r.fill(-.25f);
    selected.request(2);
    if(selected.beginBlock()!=2 || selected.read(2,frame))return 30;
    selected.captureInput(l.data(),r.data(),1024);
    if(selected.read(2,frame))return 35; // do not expose an incomplete pair
    std::array<float,1024> reduction{};reduction.fill(3.f);
    skellcore::telemetry::SideInfo measured;measured.grDbPerSample=reduction.data();
    selected.captureOutput(l.data(),r.data(),1024,measured);
    if(!selected.read(2,frame) || std::abs(frame.outputRms-.25f)>1.e-6f ||
       std::abs(frame.sideRms-.25f)>1.e-6f || frame.output[1023]!=0.f ||
       std::abs(frame.correlation+1.f)>1.e-6f || frame.mid[0]!=0.f || frame.side[0]!=.25f ||
       frame.leftRms!=.25f || frame.rightRms!=.25f || !frame.sharedValid ||
       frame.sharedOutput.grDbMax!=3.f || frame.sharedOutput.endSample()!=1024 ||
       frame.slowCount!=1 || frame.slow[0].grDbMax!=3.f)return 31;
    const auto firstRevision=frame.revision;
    SKELL_REQUIRE(selected.read(2,frame) && frame.revision==firstRevision);
    selected.request(4);
    if(selected.read(2,frame) || selected.read(4,frame) || selected.beginBlock()!=4)return 32;
    r.fill(.25f);selected.captureInput(l.data(),r.data(),1024);selected.captureOutput(l.data(),r.data(),1024);
    if(!selected.read(4,frame) || frame.sideRms!=0.f || frame.output[1023]!=.25f ||
       frame.correlation!=1.f || frame.mid[0]!=.25f || frame.side[0]!=0.f ||
       !frame.sharedValid || (frame.sharedOutput.flags&skellcore::telemetry::kFlagGrValid) ||
       frame.sharedOutput.endSample()!=1024)return 33;
    SKELL_REQUIRE(frame.serial==1024 && frame.revision!=firstRevision);
    l.fill(0.f);r.fill(0.f);selected.captureInput(l.data(),r.data(),1024);selected.captureOutput(l.data(),r.data(),1024);
    if(!selected.read(4,frame) || frame.correlation!=0.f || frame.outputRms!=0.f)return 36;
    selected.request(-1);
    if(selected.read(4,frame) || selected.beginBlock()!=-1)return 34;
    std::puts("PASS: real spectrum, attenuation, silence, invalid samples, extreme values, six rates, Nyquist limits, selected slot capture and stereo RMS");
    float a30=0.f,a60=0.f;
    for(int i=0;i<30;++i)a30=followVisual(a30,.8f,1.f/30.f);
    for(int i=0;i<60;++i)a60=followVisual(a60,.8f,1.f/60.f);
    SKELL_REQUIRE(std::abs(a30-a60)<1.e-5f);
    for(int i=0;i<30;++i)a30=followVisual(a30,0.f,1.f/30.f);
    for(int i=0;i<60;++i)a60=followVisual(a60,0.f,1.f/60.f);
    SKELL_REQUIRE(std::abs(a30-a60)<1.e-5f && a30<.001f);
    SKELL_REQUIRE(std::abs(spectralDeltaDb(.5f,.25f)+6.0206f)<.001f);
    SKELL_REQUIRE(spectralDeltaDb(0.f,0.f)==0.f && spectralDeltaDb(NAN,1.f)==0.f);
    SKELL_REQUIRE(spectralDeltaDb(.01f,1.f)==24.f);
    PitchHistory history;history.reset();
    PitchHistory::Samples pitch{};
    for(double rate:{44100.,48000.,96000.,192000.}){
        history.reset();
        for(int block=0;block<160;++block){
            for(int n=0;n<1024;++n){const double time=(block*1024+n)/rate;l[(size_t)n]=(float)(.25*std::sin(twoPi*110.*time)+.08*std::sin(twoPi*220.*time));}
            history.push(l.data(),l.data(),1024,rate);
        }
        float sr=0.f;if(!history.snapshot(pitch,sr))return 40;
        const auto reading=estimatePitch(pitch,sr);
        if(std::abs(reading.hz-110.f)>1.f || reading.confidence<.8f || std::abs(reading.midi-45.f)>.15f)return 41;
    }
    pitch.fill(0.f);if(estimatePitch(pitch,12000.f).hz!=0.f)return 42;
    history.reset();history.push(l.data(),l.data(),1024,std::numeric_limits<double>::quiet_NaN());
    float rejectedRate=0.f;if(history.snapshot(pitch,rejectedRate))return 45;
    unsigned rng=12345u;for(auto& value:pitch){rng=1664525u*rng+1013904223u;value=(float)(rng>>8)/8388608.f-1.f;}
    if(estimatePitch(pitch,12000.f).hz!=0.f)return 46;
    if(saturatorCore(0.f,2.f,1.f,1.2f)!=0.f || std::abs(saturatorCore(.5f,2.f,1.f,1.2f)-std::tanh(1.f)/1.2f)>1.e-6f)return 43;
    TailReading tail;tail.update(.1f,.2f,.02f);tail.update(0.f,.1f,.02f);tail.update(0.f,.01f,.1f);
    if(!tail.active || std::abs(tail.dropDb+20.f)>.01f || std::abs(tail.elapsed-.12f)>.001f)return 44;
    tail.update(0.f,0.f,.1f);const float finishedAt=tail.elapsed;
    tail.update(0.f,0.f,.1f);if(!tail.finished || tail.elapsed!=finishedAt)return 47;
    tail.update(.1f,.1f,.02f);if(tail.active || tail.finished)return 48;
    std::puts("PASS: pitch history at four rates, silence/noise rejection, exact drive core and observed tail drop");
    return 0;
}
