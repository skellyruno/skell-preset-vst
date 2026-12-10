#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <mutex>
#include <vector>
#include "../chain/HostedPresetSerialization.h"

// In-process VST3 hosting proof of integration, Windows only.
// All scanning, creation, state IO, UI and destruction run off the audio thread.
// Published instances are retired only on the message thread, after every
// audio reader has left and the native editor has been destroyed. A bounded
// backlog protects against plugins whose editor or callback never releases.
namespace skellpreset::host {
// Normalize common product-name spellings before loading any third-party code.
// Blocking recursive hosting avoids accidentally nesting this same VST3.
inline bool isSkellPresetProductName(juce::String name) {
    return name.removeCharacters(" -_\t").containsIgnoreCase("skellpreset");
}

// A known FL-native bridge froze the parent FL Studio when hosted in-process.
// This is a conservative name-based preflight, not a binary sandbox. Do not
// scan or instantiate the recognized bundle, including during project recall.
inline juce::Result nestedHostSafety(juce::String name) {
    if(isSkellPresetProductName(name))
        return juce::Result::fail("Recursive hosting of Skell-Preset is disabled");
    if(name.removeCharacters(" -_.\t").containsIgnoreCase("floophole"))
        return juce::Result::fail("FloopHole is blocked in the in-process rack (FL Studio hang risk)");
    return juce::Result::ok();
}

// A read-only transport snapshot for third-party effects. Only the audio thread
// updates/reads this object while the nested plugin processes its block.
// Never keep the DAW's ephemeral AudioPlayHead pointer beyond its callback.
class HostedTransport final : public juce::AudioPlayHead {
public:
    void update(juce::Optional<PositionInfo> hostPosition,int chunkOffset,double sampleRate) {
        position=std::move(hostPosition);
        if(!position || chunkOffset<=0 || !std::isfinite(sampleRate) || sampleRate<=0.)return;
        const double elapsed=(double)chunkOffset/sampleRate;
        if(const auto time=position->getTimeInSamples())
            position->setTimeInSamples(*time+chunkOffset);
        if(const auto time=position->getTimeInSeconds())
            position->setTimeInSeconds(*time+elapsed);
        if(const auto bpm=position->getBpm())
            if(std::isfinite(*bpm) && *bpm>0.)
                if(const auto ppq=position->getPpqPosition())
                    position->setPpqPosition(*ppq+elapsed*(*bpm)/60.);
    }
    juce::Optional<PositionInfo> getPosition() const override {return position;}
private:
    juce::Optional<PositionInfo> position;
};

class HostedVST3 final {
    struct Entry {
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        std::atomic<int> latency{0};
        std::atomic<bool> audioEnabled{true};
        bool prepared=false; // non-realtime lifecycle only
        void release() {
            if(prepared){plugin->releaseResources();prepared=false;}
        }
        ~Entry(){release();}
    };
public:
    static constexpr int slotCount=16;
    static constexpr int maxTotalLatency=65536;
    // One lock-free reader lease per outer audio callback. Sequentially
    // consistent publication, reader entry and retirement checks prevent a
    // reader from observing an old entry after it has been reclaimed.
    class AudioReadScope final {
    public:
        explicit AudioReadScope(HostedVST3& owner) noexcept:host(owner) {
            host.readers.fetch_add(1,std::memory_order_seq_cst);
            for(int i=0;i<slotCount;++i) {
                entries[(size_t)i]=host.active[(size_t)i].load(std::memory_order_seq_cst);
                if(auto* entry=entries[(size_t)i]){
                    if(entry->audioEnabled.load(std::memory_order_acquire))latency[(size_t)i]=entry->latency.load(std::memory_order_acquire);
                    else entries[(size_t)i]=nullptr;
                }
            }
        }
        ~AudioReadScope(){host.readers.fetch_sub(1,std::memory_order_seq_cst);}
        AudioReadScope(const AudioReadScope&)=delete;
        AudioReadScope& operator=(const AudioReadScope&)=delete;
        juce::AudioPluginInstance* get(int slot) const noexcept {
            auto* entry=valid(slot)?entries[(size_t)slot]:nullptr;
            return entry?entry->plugin.get():nullptr;
        }
        int getLatency(int slot) const noexcept {return valid(slot)?latency[(size_t)slot]:0;}
    private:
        HostedVST3& host;
        std::array<Entry*,slotCount> entries{};
        std::array<int,slotCount> latency{};
    };
    HostedVST3() {
       #if JUCE_WINDOWS && JUCE_PLUGINHOST_VST3
        // JUCE 8 removed AudioPluginFormatManager::addDefaultFormats().
        // Register only VST3 to avoid accidentally loading unsupported formats.
        formats.addFormat(std::make_unique<juce::VST3PluginFormat>());
       #endif
    }

    struct EffectChoice {juce::String identifier,name,vendor;juce::PluginDescription description;};
    static juce::String classKey(const juce::PluginDescription& description) {
        return description.createIdentifierString();
    }
    static juce::String portableClassKey(const juce::PluginDescription& d){
        return "vst3-class:"+juce::String::toHexString(d.uniqueId!=0?d.uniqueId:d.deprecatedUid)+":"+d.name;
    }
    static bool matchesClass(const juce::PluginDescription& description,const juce::String& identifier){
        if(const auto hash=hostedPreset::classHash(identifier))return static_cast<std::uint32_t>(description.uniqueId)==*hash;
        return classKey(description)==identifier||portableClassKey(description)==identifier;
    }
    // Exact class matching, never a name-only guess. Empty key retains the
    // legacy path-only project behavior and single-effect API.
    static const juce::PluginDescription* chooseEffect(
        const juce::OwnedArray<juce::PluginDescription>& descriptions,
        const juce::String& identifier) {
        const juce::PluginDescription* match=nullptr;
        for(auto* description:descriptions){
            if(description->isInstrument)continue;
            if(identifier.isEmpty())return description;
            if(matchesClass(*description,identifier)){
                if(match)return nullptr; // ambiguous class identity
                match=description;
            }
        }
        return match;
    }
    static juce::Result inspectEffects(const juce::File& path,std::vector<EffectChoice>& choices) {
        choices.clear();
        const auto safety=nestedHostSafety(path.getFileNameWithoutExtension());
        if(safety.failed())return safety;
       #if JUCE_WINDOWS && JUCE_PLUGINHOST_VST3
        if(!path.exists() || !path.hasFileExtension("vst3"))
            return juce::Result::fail("Choose an installed .vst3 bundle");
        juce::OwnedArray<juce::PluginDescription> descriptions;
        juce::VST3PluginFormat scanner;
        scanner.findAllTypesForFile(descriptions,path.getFullPathName());
        for(auto* d:descriptions){
            if(d->isInstrument || nestedHostSafety(d->name).failed() ||
               nestedHostSafety(d->descriptiveName).failed())continue;
            const auto key=classKey(*d);
            if(key.isEmpty() || chooseEffect(descriptions,key)!=d)continue;
            choices.push_back({key,d->name.isNotEmpty()?d->name:d->descriptiveName,d->manufacturerName,*d});
        }
        if(choices.empty())return juce::Result::fail("No supported audio effect classes found; check the bridge and licensed FL Studio installation.");
        return juce::Result::ok();
       #else
        (void)path;
        return juce::Result::fail("External VST3 hosting is available only in Windows builds");
       #endif
    }
    // JUCE requires the layout to have one entry for *every* bus, including
    // disabled sidechains. A one-input/one-output BusesLayout wrongly rejects
    // ordinary stereo effects with optional auxiliary buses.
    // Always keep the externally visible chain stereo, and never route
    // unconnected sidechain audio to an uninitialised bus.
    static juce::Result configureMainStereoBuses(juce::AudioProcessor& instance) {
        auto layout=instance.getBusesLayout();
        if(layout.inputBuses.isEmpty() || layout.outputBuses.isEmpty())
            return juce::Result::fail("Hosted effects require main input and output buses");
        layout.inputBuses.set(0,juce::AudioChannelSet::stereo());
        layout.outputBuses.set(0,juce::AudioChannelSet::stereo());
        for(int bus=1;bus<layout.inputBuses.size();++bus)
            layout.inputBuses.set(bus,juce::AudioChannelSet::disabled());
        for(int bus=1;bus<layout.outputBuses.size();++bus)
            layout.outputBuses.set(bus,juce::AudioChannelSet::disabled());
        if(!instance.setBusesLayout(layout))
            return juce::Result::fail(
                "Hosted VST3 rejected stereo main buses with auxiliary buses disabled");
        if(instance.getTotalNumInputChannels()!=2 || instance.getTotalNumOutputChannels()!=2)
            return juce::Result::fail("Hosted VST3 main stereo routing is unavailable");
        return juce::Result::ok();
    }
    juce::Result load(int slot,const juce::File& path,double sr,int block,
                      const juce::String& identifier={},const juce::PluginDescription* scanned=nullptr,
                      const juce::MemoryBlock* vstPreset=nullptr,
                      const juce::MemoryBlock* projectState=nullptr,int latencyBudget=maxTotalLatency) {
        if(!valid(slot)||latencyBudget<0||latencyBudget>maxTotalLatency)return juce::Result::fail("Invalid rack slot or latency budget");
        if((vstPreset&&projectState)||(projectState&&projectState->getSize()>=2*1024*1024))
            return juce::Result::fail("Invalid hosted state request");
        if(identifier.startsWith("vst3-class:")&&(!vstPreset||!hostedPreset::validBytes(*vstPreset)))
            return juce::Result::fail("Portable class recall requires a validated full-FUID VST3 preset");
        if(identifier.startsWith("vst3-class:fuid:")&&hostedPreset::fullClassKey(*vstPreset)!=identifier)return juce::Result::fail("Preset and requested full VST3 class differ.");
        const auto safety=nestedHostSafety(path.getFileNameWithoutExtension());
        if(safety.failed())return safety;
        std::lock_guard<std::mutex> lock(lifecycle);
        reclaimRetiredLocked();
       #if JUCE_WINDOWS && JUCE_PLUGINHOST_VST3
        if(!path.exists() || !path.hasFileExtension(".vst3"))
            return juce::Result::fail("Choose an installed .vst3 bundle");
        if(owned[(size_t)slot].size()>=8)
            return juce::Result::fail("Hosted insert is still in use. Close its old editor or retry after playback stops.");
        juce::OwnedArray<juce::PluginDescription> descriptions;
        // Some VST3 bundles publish more than one processor, so always scan.
        juce::VST3PluginFormat fallback;
        const bool cached=scanned && !scanned->isInstrument &&
            scanned->fileOrIdentifier.isNotEmpty() &&
            juce::File::isAbsolutePath(scanned->fileOrIdentifier) &&
            juce::File(scanned->fileOrIdentifier)==path && classKey(*scanned)==identifier;
        if(!cached)fallback.findAllTypesForFile(descriptions,path.getFullPathName());
        const auto* chosen=cached?scanned:chooseEffect(descriptions,identifier);
        // JUCE VST3 scans may report zero channels until the plug-in has been
        // instantiated; VST3 buses can also be dynamic. Do not reject a
        // valid audio effect using its uninitialized scanner channel counts.
        // Instead validate the real instance's stereo bus layout below.
        if(!chosen)return juce::Result::fail(identifier.isNotEmpty()?
            "Saved effect class unavailable or ambiguous; no substitute was loaded.":
            "An audio VST3 effect is required (not an instrument)");
        const auto productSafety=nestedHostSafety(chosen->name);
        if(productSafety.failed())return productSafety;
        const auto descriptionSafety=nestedHostSafety(chosen->descriptiveName);
        if(descriptionSafety.failed())return descriptionSafety;
        juce::String error;
        auto instance=formats.createPluginInstance(*chosen,std::max(sr,8000.),
                                                   std::max(block,64),error);
        if(!instance)return juce::Result::fail("Instantiate "+chosen->name+" / "+chosen->manufacturerName+": "+
            (error.isNotEmpty()?error:juce::String("Could not instantiate VST3")));
        const auto instanceSafety=nestedHostSafety(instance->getName());
        if(instanceSafety.failed())return instanceSafety;
        const auto buses=configureMainStereoBuses(*instance);
        if(buses.failed())return juce::Result::fail("Bus negotiation for "+chosen->name+": "+buses.getErrorMessage());
        instance->setPlayHead(&transport); // stable, owned copy of DAW timing
        instance->prepareToPlay(std::max(sr,8000.),std::max(block,64));
        // Host-project recall must not mutate an instance currently rendering
        // on the audio thread. Apply the saved JUCE state before publication,
        // then validate its restored latency using the same replacement path.
        if(projectState)
            instance->setStateInformation(projectState->getData(),static_cast<int>(projectState->getSize()));
        // Restore into the unpublished replacement only. JUCE's VST3 SDK
        // preset loader compares the complete class FUID and propagates state
        // errors. The active effect remains untouched if anything fails.
        if(vstPreset) {
            struct PresetRestoreVisitor final : juce::ExtensionsVisitor {
                explicit PresetRestoreVisitor(const juce::MemoryBlock& data):preset(data) {}
                void visitVST3Client(const VST3Client& client) override {
                    restored=client.setPreset(preset);
                }
                const juce::MemoryBlock& preset;
                bool restored=false;
            } visitor(*vstPreset);
            instance->getExtensions(visitor);
            if(!visitor.restored) {
                instance->releaseResources();
                return juce::Result::fail("FL VST3 state was rejected or belongs to a different effect class. Original slot retained.");
            }
        }
        const int latency=instance->getLatencySamples();
        if(latency<0 || latency>maxTotalLatency) {
            instance->releaseResources();
            return juce::Result::fail("Hosted plugin latency exceeds the 65,536-sample safety budget");
        }
        int total=latency;
        for(int i=0;i<slotCount;++i)
            if(i!=slot)total+=getLatency(i);
        if(total>latencyBudget) {
            instance->releaseResources();
            return juce::Result::fail("Combined hosted latency exceeds the safe PDC budget");
        }
        auto entry=std::make_unique<Entry>();
        entry->plugin=std::move(instance);
        entry->prepared=true;
        entry->latency.store(latency,std::memory_order_relaxed);
        auto* pointer=entry.get();
        owned[(size_t)slot].push_back(std::move(entry));
        // Prefer the actual plugin product name. Some VST3s (including
        // third-party air/exciter effects) report an empty descriptiveName;
        // never show the generic VST3 INSERT label when loaded successfully.
        const auto display=chosen->descriptiveName.trim();
        names[(size_t)slot]=display.isNotEmpty()?display:
                            (chosen->name.isNotEmpty()?chosen->name:
                             path.getFileNameWithoutExtension());
        locations[(size_t)slot]=path;
        identifiers[(size_t)slot]=classKey(*chosen);
        portableIdentifiers[(size_t)slot]=vstPreset?hostedPreset::fullClassKey(*vstPreset):portableClassKey(*chosen);
        latencies[(size_t)slot].store(latency,std::memory_order_release);
        active[(size_t)slot].store(pointer,std::memory_order_seq_cst);
        reclaimRetiredLocked();
        return juce::Result::ok();
       #else
        (void)path;(void)sr;(void)block;(void)identifier;(void)scanned;(void)vstPreset;(void)projectState;
        return juce::Result::fail("External VST3 hosting is available only in Windows builds");
       #endif
    }
    juce::AudioPluginInstance* get(int slot) const noexcept {
        auto* entry=valid(slot)?active[(size_t)slot].load(std::memory_order_seq_cst):nullptr;
        return entry?entry->plugin.get():nullptr;
    }
    int getLatency(int slot) const noexcept {
        return valid(slot)?latencies[(size_t)slot].load(std::memory_order_acquire):0;
    }
    // Called on the audio thread before every internally chunked block.
    void updateTransport(juce::Optional<juce::AudioPlayHead::PositionInfo> position,
                         int chunkOffset,double sampleRate) {
        transport.update(std::move(position),chunkOffset,sampleRate);
    }
    void pollLatencies(int latencyBudget=maxTotalLatency) {
        std::lock_guard<std::mutex> lock(lifecycle);
        reclaimRetiredLocked();
        // Enforce the combined budget, including native imported stages.
        // An unsupported dynamic change falls back to dry on the next reader
        // lease and can recover when the plugin returns to a supported mode.
        int remaining=juce::jlimit(0,maxTotalLatency,latencyBudget);
        for(int slot=0;slot<slotCount;++slot)
            if(auto* entry=active[(size_t)slot].load(std::memory_order_seq_cst)) {
                const int value=entry->plugin->getLatencySamples();
                const bool supported=value>=0&&value<=remaining;
                if(supported){entry->latency.store(value,std::memory_order_release);remaining-=value;}
                entry->audioEnabled.store(supported,std::memory_order_release);
                latencies[(size_t)slot].store(supported?value:0,std::memory_order_release);
            }
    }
    bool latencySupported(int slot) const noexcept {
        auto* e=valid(slot)?active[(size_t)slot].load(std::memory_order_seq_cst):nullptr;
        return !e||e->audioEnabled.load(std::memory_order_acquire);
    }
    int latencyTotal() const noexcept {int total=0;for(int s=0;s<slotCount;++s)total+=getLatency(s);return total;}
    size_t retainedCountForTest(int slot) {
        std::lock_guard<std::mutex> lock(lifecycle);
        return valid(slot)?owned[(size_t)slot].size():0;
    }
    juce::String getName(int slot) const {
        return valid(slot)?names[(size_t)slot]:juce::String{};
    }
    juce::String getIdentifier(int slot) const {
        return valid(slot)?identifiers[(size_t)slot]:juce::String{};
    }
    juce::String getPortableIdentifier(int slot) const {return valid(slot)?portableIdentifiers[(size_t)slot]:juce::String{};}
    juce::MemoryBlock getPreset(int slot) const {
        std::lock_guard<std::mutex> lock(lifecycle);
        struct Visitor final:juce::ExtensionsVisitor{
            juce::MemoryBlock bytes;
            void visitVST3Client(const VST3Client& client)override{bytes=client.getPreset();}
        } visitor;
        if(auto* plugin=get(slot))plugin->getExtensions(visitor);
        return std::move(visitor.bytes);
    }
    // Message thread only; reader/editor lifetime protection still applies.
    void detach(int slot) {
        if(!valid(slot))return;
        std::lock_guard<std::mutex> lock(lifecycle);
        active[(size_t)slot].store(nullptr,std::memory_order_seq_cst);
        latencies[(size_t)slot].store(0,std::memory_order_release);
        names[(size_t)slot].clear();identifiers[(size_t)slot].clear();portableIdentifiers[(size_t)slot].clear();locations[(size_t)slot]=juce::File{};
        reclaimRetiredLocked();
    }
    juce::File getFile(int slot) const {
        return valid(slot)?locations[(size_t)slot]:juce::File{};
    }
    void prepare(double sr,int block) {
        std::lock_guard<std::mutex> lock(lifecycle);
        for(int i=0;i<slotCount;++i) {
            if(auto* entry=active[(size_t)i].load(std::memory_order_seq_cst)) {
                entry->release();
                entry->plugin->prepareToPlay(std::max(sr,8000.),std::max(block,64));
                entry->prepared=true;
                const int latency=juce::jlimit(0,maxTotalLatency,entry->plugin->getLatencySamples());
                entry->latency.store(latency,std::memory_order_release);
                latencies[(size_t)i].store(latency,std::memory_order_release);
            }
        }
    }
    // Called only after the outer host has stopped processing. Also release
    // retired instances; their editors may still be open, so keep ownership.
    void release() {
        std::lock_guard<std::mutex> lock(lifecycle);
        for(auto& entries:owned)
            for(auto& entry:entries)entry->release();
    }
    juce::MemoryBlock getState(int slot) const {
        std::lock_guard<std::mutex> lock(lifecycle);
        juce::MemoryBlock state;
        if(auto* plugin=get(slot))plugin->getStateInformation(state);
        return state;
    }
private:
    static bool valid(int slot) noexcept {return slot>=0 && slot<slotCount;}
    juce::AudioPluginFormatManager formats;
    std::array<std::atomic<Entry*>,slotCount> active{};
    std::atomic<unsigned> readers{0};
    mutable std::mutex lifecycle;
    void reclaimRetiredLocked() {
        // Only load/poll on the message thread call this function. Never
        // destroy a third-party editor or plugin on the audio thread.
        if(readers.load(std::memory_order_seq_cst)!=0)return;
        for(int slot=0;slot<slotCount;++slot) {
            auto* current=active[(size_t)slot].load(std::memory_order_seq_cst);
            auto& entries=owned[(size_t)slot];
            entries.erase(std::remove_if(entries.begin(),entries.end(),[current](const auto& entry) {
                return entry.get()!=current && entry->plugin->getActiveEditor()==nullptr;
            }),entries.end());
        }
    }
    std::array<std::atomic<int>,slotCount> latencies{};
    HostedTransport transport; // outlives all owned plug-ins at destruction
    std::array<std::vector<std::unique_ptr<Entry>>,slotCount> owned;
    std::array<juce::String,slotCount> names,identifiers,portableIdentifiers;
    std::array<juce::File,slotCount> locations;
};
} // namespace skellpreset::host
