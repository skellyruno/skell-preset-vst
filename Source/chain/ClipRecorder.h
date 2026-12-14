#pragma once
// Post-FX WAV capture for SkellPreset. Inspired by 322 DAW's arm/record/clip
// workflow, but adapted to a host-owned VST3 stream: no browser microphone,
// WebM/Opus, invented waveform, or disk I/O on the audio callback.
// One SPSC lock-free AbstractFifo transfers interleaved stereo blocks to a
// dedicated background WAV writer thread. The original DSP processor remains.
#include <JuceHeader.h>
#include <atomic>
#include <memory>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace skellpreset::capture {
class ClipRecorder final : private juce::Thread {
public:
    ClipRecorder() : juce::Thread("SkellPreset WAV Capture"), fifo(1) {}
    ~ClipRecorder() override {stop();}
    ClipRecorder(const ClipRecorder&)=delete;
    ClipRecorder& operator=(const ClipRecorder&)=delete;

    juce::Result start(const juce::File& path,double sampleRate) {
        if(!std::isfinite(sampleRate)||sampleRate<8000.||sampleRate>192000.)
            return juce::Result::fail("Invalid host sample rate");
        if(path.getFullPathName().isEmpty()||path.getFileExtension().toLowerCase()!=".wav")
            return juce::Result::fail("Choose a .wav file");
        if(!path.getParentDirectory().isDirectory())
            return juce::Result::fail("Recording folder does not exist");
        if(path.isDirectory())return juce::Result::fail("Choose a WAV file, not a folder");
        // Stage beside the destination. An existing take remains intact until
        // the new WAV is drained, finalized and successfully renamed.
        struct StagedFile {
            juce::File file;
            bool retain=false;
            ~StagedFile(){if(!retain)file.deleteFile();}
        } staged{path.getSiblingFile(path.getFileNameWithoutExtension()+
                                    ".recording-"+juce::Uuid().toString()+".wav")};
        std::unique_ptr<juce::FileOutputStream> fileStream(staged.file.createOutputStream());
        if(!fileStream||!fileStream->openedOk())
            return juce::Result::fail("Cannot create recording file");
        auto* nextFileStream=fileStream.get();
        std::unique_ptr<juce::OutputStream> stream(std::move(fileStream));
        juce::WavAudioFormat wav;
        const auto options=juce::AudioFormatWriter::Options{}
            .withSampleRate(sampleRate).withNumChannels(2)
            .withBitsPerSample(24);
        auto next=wav.createWriterFor(stream,options);
        if(!next)return juce::Result::fail("Cannot prepare 24-bit WAV writer");
        // The new JUCE 8 writer API transfers stream ownership only on
        // success. No leaked/double-deleted OutputStream is possible.
        // Invalid/unwritable requests above do not interrupt an active take.
        const auto previous=stop();
        if(previous.failed())return previous;
        const int frames=(int)std::clamp(sampleRate*4.,32768.,768000.);
        fifo.setTotalSize(frames);
        ring.setSize(2,frames,false,true,true);
        scratch.setSize(2,2048,false,true,true);
        writer=std::move(next);fileStreamForStatus=nextFileStream;
        destination=path;pendingOutput=staged.file;staged.retain=true;
        writeFailed.store(false,std::memory_order_relaxed);
        written.store(0,std::memory_order_relaxed);
        dropped.store(0,std::memory_order_relaxed);
        sampleRateHz=sampleRate;
        if(!startThread()) {
            writer.reset();fileStreamForStatus=nullptr;
            pendingOutput.deleteFile();pendingOutput=juce::File{};destination=juce::File{};
            ring=juce::AudioBuffer<float>{};scratch=juce::AudioBuffer<float>{};
            sampleRateHz=0.;
            return juce::Result::fail("Cannot start the recording writer");
        }
        recording.store(true,std::memory_order_release);
        return juce::Result::ok();
    }

    juce::Result stop() {
        recording.store(false,std::memory_order_seq_cst);
        // A callback may have passed the initial armed check. Do not delete
        // ring/writer until every in-flight producer has finished writing.
        while(inFlight.load(std::memory_order_seq_cst)!=0)
            juce::Thread::yield();
        signalThreadShouldExit();
        if(isThreadRunning()) {
            // Wait until pending FIFO is drained and WAV header finalized.
            // Never forcibly terminate a WAV writer while it owns the file.
            // If a slow disk delays the flush, keeping the data intact is
            // safer than killing the worker halfway through the RIFF header.
            waitForThreadToExit(-1);
        }
        writer.reset();fileStreamForStatus=nullptr;
        auto result=juce::Result::ok();
        if(pendingOutput!=juce::File{}) {
            lastTake=pendingOutput;
            if(written.load(std::memory_order_relaxed)==0 && destination.existsAsFile()) {
                pendingOutput.deleteFile();lastTake=destination;
                result=juce::Result::fail("No audio arrived. The existing WAV was retained.");
            } else if(!writeFailed.load(std::memory_order_acquire) && pendingOutput.replaceFileIn(destination)) {
                lastTake=destination;
            } else {
                result=juce::Result::fail("The destination was not replaced. Recovery audio is at: "+
                                          pendingOutput.getFullPathName());
            }
            // Keep recovery audio on disk when writing/replacement failed.
            pendingOutput=juce::File{};destination=juce::File{};
        }
        // The producer is quiescent and the writer has drained/joined.
        // Release the four-second FIFO rather than retaining it for the
        // lifetime of a stopped recorder. Never deallocate on processBlock.
        ring=juce::AudioBuffer<float>{};
        scratch=juce::AudioBuffer<float>{};
        sampleRateHz=0.;
        return result;
    }

    // Realtime callback: no allocations, sleeps, locks, disk access, or host
    // operations. Excess audio is dropped rather than blocking the DAW.
    void push(const float* left,const float* right,int frames) noexcept {
        if(!recording.load(std::memory_order_acquire)||!left||frames<=0)return;
        inFlight.fetch_add(1,std::memory_order_seq_cst);
        if(!recording.load(std::memory_order_seq_cst)){
            inFlight.fetch_sub(1,std::memory_order_release);return;
        }
        int remain=frames,offset=0;
        while(remain>0) {
            const int ready=std::min(remain,fifo.getFreeSpace());
            if(ready<=0)break;
            int start1=0,size1=0,start2=0,size2=0;
            fifo.prepareToWrite(ready,start1,size1,start2,size2);
            if(size1>0){
                ring.copyFrom(0,start1,left+offset,size1);
                ring.copyFrom(1,start1,(right?right:left)+offset,size1);
            }
            if(size2>0){
                ring.copyFrom(0,start2,left+offset+size1,size2);
                ring.copyFrom(1,start2,(right?right:left)+offset+size1,size2);
            }
            fifo.finishedWrite(size1+size2);
            offset+=size1+size2;remain-=size1+size2;
        }
        if(remain>0)dropped.fetch_add((std::uint64_t)remain,std::memory_order_relaxed);
        inFlight.fetch_sub(1,std::memory_order_release);
    }

    bool isRecording() const noexcept {return recording.load(std::memory_order_acquire);}
    // Non-realtime diagnostics, queried only by the recorder's owner.
    std::size_t reservedFrames() const noexcept {return static_cast<std::size_t>(ring.getNumSamples());}
    juce::File lastTakeFile() const {return lastTake;} // non-realtime owner only
    std::uint64_t framesWritten() const noexcept {return written.load(std::memory_order_relaxed);}
    std::uint64_t droppedFrames() const noexcept {return dropped.load(std::memory_order_relaxed);}
    double secondsWritten() const noexcept {
        return sampleRateHz>0.?framesWritten()/sampleRateHz:0.;
    }

private:
    void run() override {
        for(;;){
            int pos1=0,count1=0,pos2=0,count2=0;
            fifo.prepareToRead(2048,pos1,count1,pos2,count2);
            const int count=count1+count2;
            if(count==0){
                if(threadShouldExit())break;
                juce::Thread::sleep(3);continue;
            }
            if(count1>0){
                scratch.copyFrom(0,0,ring,0,pos1,count1);
                scratch.copyFrom(1,0,ring,1,pos1,count1);
            }
            if(count2>0){
                scratch.copyFrom(0,count1,ring,0,pos2,count2);
                scratch.copyFrom(1,count1,ring,1,pos2,count2);
            }
            const bool ok=writer&&writer->writeFromAudioSampleBuffer(scratch,0,count);
            fifo.finishedRead(count);
            if(!ok){
                writeFailed.store(true,std::memory_order_release);
                dropped.fetch_add((std::uint64_t)count,std::memory_order_relaxed);
                recording.store(false,std::memory_order_release);
                break;
            }
            written.fetch_add((std::uint64_t)count,std::memory_order_relaxed);
        }
        if(!writer || !writer->flush())writeFailed.store(true,std::memory_order_release);
        if(fileStreamForStatus){
            fileStreamForStatus->flush();
            if(fileStreamForStatus->getStatus().failed())writeFailed.store(true,std::memory_order_release);
        }
        writer.reset();fileStreamForStatus=nullptr; // Finalize outside audio thread.
    }
    juce::AbstractFifo fifo;
    juce::AudioBuffer<float> ring,scratch;
    std::unique_ptr<juce::AudioFormatWriter> writer;
    juce::FileOutputStream* fileStreamForStatus=nullptr; // owned by writer
    juce::File destination,pendingOutput,lastTake;
    std::atomic<bool> writeFailed{false};
    std::atomic<bool> recording{false};
    std::atomic<int> inFlight{0};
    std::atomic<std::uint64_t> written{0},dropped{0};
    double sampleRateHz=0.;
};
} // namespace skellpreset::capture
