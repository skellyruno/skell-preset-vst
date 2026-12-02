#pragma once
#include <JuceHeader.h>
#include "VoicePresetCommand.h"
#include <atomic>
#include <cmath>
#include <functional>
#include <utility>

// One explicit utterance per button press. Windows desktop System.Speech runs
// in a disposable OS child, never in processBlock, and no audio is written.
namespace skellpreset::voice {
class Capture final : private juce::Timer {
public:
    using Completion=std::function<void(juce::String,double)>;
    ~Capture() override {cancel();}
    bool listening() const noexcept {return process!=nullptr;}
    bool start(const std::vector<std::string>& words,Completion callback) {
        cancel();
       #if JUCE_WINDOWS
        // Separate instances cannot simultaneously open the default mic.
        bool expected=false;
        if(!micBusy.compare_exchange_strong(expected,true))return false;
        ownsMic=true;
        const auto system=juce::SystemStats::getEnvironmentVariable("SystemRoot",{});
        if(system.isEmpty()){cancel();return false;}
        const auto executable=juce::File(system).getChildFile("System32")
            .getChildFile("WindowsPowerShell").getChildFile("v1.0").getChildFile("powershell.exe");
        if(!executable.existsAsFile()){cancel();return false;}
        // Fixed script only. Neither a transcript nor a filename enters the
        // script. No profile, network API, execution-policy override or files.
        static constexpr auto script=R"PS(
$ErrorActionPreference='Stop'
[Console]::OutputEncoding=[System.Text.UTF8Encoding]::new($false)
$r=$null
try {
  Add-Type -AssemblyName System.Speech
  $r=New-Object System.Speech.Recognition.SpeechRecognitionEngine
  $r.LoadGrammar((New-Object System.Speech.Recognition.DictationGrammar))
  # Constrained vocabulary hints are deliberately review-only.
  try {
    if($encodedNames.Length -gt 0) {
      $names=[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($encodedNames)).Split([char]10)
      $phrases=New-Object 'System.Collections.Generic.List[string]'
      foreach($name in $names){
        if($name -match '^[a-z0-9][a-z0-9 ]{0,47}
  $r.SetInputToDefaultAudioDevice()
  $r.InitialSilenceTimeout=[TimeSpan]::FromSeconds(5)
  $r.BabbleTimeout=[TimeSpan]::FromSeconds(5)
  $r.EndSilenceTimeout=[TimeSpan]::FromMilliseconds(700)
  $x=$r.Recognize([TimeSpan]::FromSeconds(8))
  if($null -eq $x -or $x.Text.Length -gt 256) {
    [Console]::WriteLine('NONE')
  } else {
    $confidence=$x.Confidence
    if($x.Grammar.Name -eq 'SkellArtist'){$confidence=[Math]::Min($confidence,0.84)}
    $score=$confidence.ToString('0.000000',[Globalization.CultureInfo]::InvariantCulture)
    [Console]::WriteLine(('OK|'+$score+'|'+$x.Text))
  }
} catch {
  [Console]::WriteLine('UNAVAILABLE')
} finally {
  if($null -ne $r){$r.Dispose()}
}
)PS";
        juce::MemoryBlock utf16;
        std::string names;
        for(const auto& word:words){
            if(word.empty()||word.size()>48||normalize(word)!=word||names.size()+word.size()>2352)continue;
            if(!names.empty())names+='\n';
            names+=word;
        }
        // Only Base64 alphabet enters the fixed script literal, never user code.
        const auto encodedNames=juce::Base64::toBase64(names.data(),names.size());
        const auto fullScript=("$encodedNames='"+encodedNames+"'\n"+juce::String(script)).toStdString();
        for(const char* c=fullScript.c_str();*c;++c){
            const unsigned char bytes[]{static_cast<unsigned char>(*c),0};
            utf16.append(bytes,sizeof(bytes));
        }
        const juce::StringArray arguments{executable.getFullPathName(),
            "-NoLogo","-NoProfile","-NonInteractive","-EncodedCommand",
            juce::Base64::toBase64(utf16.getData(),utf16.getSize())};
        process=std::make_unique<juce::ChildProcess>();
        if(!process->start(arguments,juce::ChildProcess::wantStdOut)){cancel();return false;}
        completion=std::move(callback);
        deadline=juce::Time::getMillisecondCounterHiRes()+20000.0;
        startTimer(75);
        return true;
       #else
        (void)words;
        (void)callback;
        return false;
       #endif
    }
    void cancel() {
        stopTimer();
        completion={};
        // JUCE ChildProcess destruction alone does not terminate the child.
        const bool released=!process || !process->isRunning() || process->kill();
        process.reset();
        if(ownsMic && released)micBusy.store(false);
        ownsMic=false; // on kill failure keep process-wide capture disabled
    }
private:
    void timerCallback() override {
        if(!process)return;
        if(process->isRunning()){
            if(juce::Time::getMillisecondCounterHiRes()<deadline)return;
            auto done=std::move(completion);
            cancel();
            if(done)done({},0.0);
            return;
        }
        // Child has exited: bounded read; never collect unbounded output.
        char buffer[1025]{};
        const int bytes=process->readProcessOutput(buffer,(int)sizeof(buffer));
        const auto exitCode=process->getExitCode();
        auto done=std::move(completion);
        cancel();
        if(!done)return;
        if(exitCode!=0 || bytes<=0 || bytes>1024){done({},0.0);return;}
        const auto text=juce::String::fromUTF8(buffer,bytes).trim();
        const auto result=parseRecognition(text.toStdString());
        if(!result.valid){done({},0.0);return;}
        done(juce::String::fromUTF8(result.transcript.c_str()),result.confidence);
    }
    inline static std::atomic<bool> micBusy{false};
    bool ownsMic=false;
    double deadline=0.0;
    std::unique_ptr<juce::ChildProcess> process;
    Completion completion;
};
} // namespace skellpreset::voice
){
          $phrases.Add(('load '+$name))
          $phrases.Add(('make me sound like '+$name))
        }
      }
      if($phrases.Count -gt 0){
        $choices=New-Object System.Speech.Recognition.Choices
        $choices.Add($phrases.ToArray())
        $builder=New-Object System.Speech.Recognition.GrammarBuilder
        $builder.Culture=$r.RecognizerInfo.Culture
        $builder.Append($choices)
        $grammar=New-Object System.Speech.Recognition.Grammar($builder)
        $grammar.Name='SkellArtist'
        $r.LoadGrammar($grammar)
      }
    }
  } catch {}

  $r.SetInputToDefaultAudioDevice()
  $r.InitialSilenceTimeout=[TimeSpan]::FromSeconds(5)
  $r.BabbleTimeout=[TimeSpan]::FromSeconds(5)
  $r.EndSilenceTimeout=[TimeSpan]::FromMilliseconds(700)
  $x=$r.Recognize([TimeSpan]::FromSeconds(8))
  if($null -eq $x -or $x.Text.Length -gt 256) {
    [Console]::WriteLine('NONE')
  } else {
    $score=$x.Confidence.ToString('R',[Globalization.CultureInfo]::InvariantCulture)
    [Console]::WriteLine(('OK|'+$score+'|'+$x.Text))
  }
} catch {
  [Console]::WriteLine('UNAVAILABLE')
} finally {
  if($null -ne $r){$r.Dispose()}
}
)PS";
        juce::MemoryBlock utf16;
        for(const char* c=script;*c;++c){
            const unsigned char bytes[]{static_cast<unsigned char>(*c),0};
            utf16.append(bytes,sizeof(bytes));
        }
        const juce::StringArray arguments{executable.getFullPathName(),
            "-NoLogo","-NoProfile","-NonInteractive","-EncodedCommand",
            juce::Base64::toBase64(utf16.getData(),utf16.getSize())};
        process=std::make_unique<juce::ChildProcess>();
        if(!process->start(arguments,juce::ChildProcess::wantStdOut)){cancel();return false;}
        completion=std::move(callback);
        deadline=juce::Time::getMillisecondCounterHiRes()+20000.0;
        startTimer(75);
        return true;
       #else
        (void)callback;
        return false;
       #endif
    }
    void cancel() {
        stopTimer();
        completion={};
        // JUCE ChildProcess destruction alone does not terminate the child.
        const bool released=!process || !process->isRunning() || process->kill();
        process.reset();
        if(ownsMic && released)micBusy.store(false);
        ownsMic=false; // on kill failure keep process-wide capture disabled
    }
private:
    void timerCallback() override {
        if(!process)return;
        if(process->isRunning()){
            if(juce::Time::getMillisecondCounterHiRes()<deadline)return;
            auto done=std::move(completion);
            cancel();
            if(done)done({},0.0);
            return;
        }
        // Child has exited: bounded read; never collect unbounded output.
        char buffer[1025]{};
        const int bytes=process->readProcessOutput(buffer,(int)sizeof(buffer));
        const auto exitCode=process->getExitCode();
        auto done=std::move(completion);
        cancel();
        if(!done)return;
        if(exitCode!=0 || bytes<=0 || bytes>1024){done({},0.0);return;}
        const auto text=juce::String::fromUTF8(buffer,bytes).trim();
        const auto result=parseRecognition(text.toStdString());
        if(!result.valid){done({},0.0);return;}
        done(juce::String::fromUTF8(result.transcript.c_str()),result.confidence);
    }
    inline static std::atomic<bool> micBusy{false};
    bool ownsMic=false;
    double deadline=0.0;
    std::unique_ptr<juce::ChildProcess> process;
    Completion completion;
};
} // namespace skellpreset::voice
