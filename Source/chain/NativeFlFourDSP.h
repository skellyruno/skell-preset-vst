#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace skellpreset::nativeFl {
enum class Kind { limiter, maximus, soundgoodizer, reeverb2 };
struct State {
    Kind kind=Kind::limiter;
    std::vector<std::uint8_t> original;
    // Soundgoodizer's selected A-D bank, read from the owner's installation.
    // Never bundle factory bank data in the plugin or the repository.
    std::vector<std::uint8_t> bank;
    bool recording=false; // explicit zero-lookahead monitoring; source bytes retained
};
class Engine {
public:
    virtual ~Engine()=default;
    virtual int latency() const noexcept=0;
    virtual void reset() noexcept=0;
    virtual void process(float* left,float* right,int frames,double bpm,
                         const float* sideLeft=nullptr,const float* sideRight=nullptr) noexcept=0;
};
// Control-thread construction only; an unsuccessful preparation never changes
// an existing rack instance. The caller owns publication and retirement.
bool validate(const State&,std::string& error);
struct Control {std::string name,text;int minimum=0,maximum=1,value=0,formatterIndex=-1;};
std::string controlText(Kind,int index,int value);
std::vector<Control> controls(const State&);
// Edits a copy and validates it before replacing the supplied state. Unknown
// bytes and Maximus envelopes are retained. Bank changes require local data.
bool editControl(State&,int index,int value,const std::vector<std::uint8_t>& bank,std::string& error);
std::unique_ptr<Engine> prepare(const State&,double sampleRate,int maxBlock,std::string& error);
}
