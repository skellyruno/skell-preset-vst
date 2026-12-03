#pragma once
#include <JuceHeader.h>
#include "../chain/HostedPresetSerialization.h"
#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

// File-system discovery only. Never execute or instantiate a third-party
// plug-in while searching. Incremental enumeration runs on the GUI timer,
// NOT the audio thread; actual VST3 validation happens only on user load.
namespace skellpreset::host {
struct InstalledVST3Bundle {
    juce::File file;
    juce::String name;
};

class InstalledVST3Index final {
public:
    static juce::var moduleMetadata(const juce::String& input){
        juce::var parsed;if(juce::JSON::parse(input,parsed).wasOk()&&parsed.isObject())return parsed;
        // Vendor moduleinfo is commonly JSON with comments/trailing commas.
        // Normalize only outside strings; never rewrite the installed file.
        const auto source=input.toStdString();std::string clean;clean.reserve(source.size());bool quoted=false,escaped=false;
        for(size_t i=0;i<source.size();++i){const char c=source[i];
            if(quoted){clean.push_back(c);if(escaped)escaped=false;else if(c=='\\')escaped=true;else if(c=='"')quoted=false;continue;}
            if(c=='"'){quoted=true;clean.push_back(c);continue;}
            if(c=='/'&&i+1<source.size()&&source[i+1]=='/'){while(i+1<source.size()&&source[i+1]!='\n')++i;clean.push_back(' ');continue;}
            if(c=='/'&&i+1<source.size()&&source[i+1]=='*'){i+=2;while(i+1<source.size()&&!(source[i]=='*'&&source[i+1]=='/'))++i;if(i+1>=source.size())return {}; ++i;clean.push_back(' ');continue;}
            clean.push_back(c);
        }
        std::string normalized;normalized.reserve(clean.size());quoted=false;escaped=false;
        for(size_t i=0;i<clean.size();++i){const char c=clean[i];
            if(quoted){normalized.push_back(c);if(escaped)escaped=false;else if(c=='\\')escaped=true;else if(c=='"')quoted=false;continue;}
            if(c=='"')quoted=true;
            if(c==','){auto next=i+1;while(next<clean.size()&&(clean[next]==' '||clean[next]=='\t'||clean[next]=='\r'||clean[next]=='\n'))++next;if(next<clean.size()&&(clean[next]==']'||clean[next]=='}'))continue;}
            normalized.push_back(c);
        }
        parsed=juce::var{};if(juce::JSON::parse(juce::String::fromUTF8(normalized.data(),(int)normalized.size()),parsed).wasOk()&&parsed.isObject())return parsed;
        return {};
    }
    static constexpr std::size_t maxFolders=512;
    static constexpr std::size_t maxBundles=1024;
    static constexpr int maxDepth=5;

    static juce::Array<juce::File> defaultRoots() {
        juce::Array<juce::File> roots;
       #if JUCE_WINDOWS
        const auto common=juce::SystemStats::getEnvironmentVariable("COMMONPROGRAMFILES",{});
        const auto local=juce::SystemStats::getEnvironmentVariable("LOCALAPPDATA",{});
        if(common.isNotEmpty())
            roots.add(juce::File(common).getChildFile("VST3"));
        if(local.isNotEmpty())
            roots.add(juce::File(local).getChildFile("Programs")
                          .getChildFile("Common").getChildFile("VST3"));
       #endif
        return roots;
    }

    void start(const juce::Array<juce::File>& roots) {
        queue.clear();
        visited.clear();
        bundles.clear();
        next=0;
        stoppedByLimit=false;
        for(const auto& root:roots)
            queueFolder(root,0);
    }

    // Traverse a few folders per GUI tick so normal scrolling, search and
    // dismissal stay responsive. Entries under an actual .vst3 bundle are
    // never traversed, even if that bundle is a directory.
    bool step(int foldersPerCall=2) {
        const auto previous=bundles.size();
        for(int count=0;count<foldersPerCall && next<queue.size();++count) {
            if(next>=maxFolders || bundles.size()>=maxBundles) {
                stoppedByLimit=true;
                next=queue.size();
                break;
            }
            const auto folder=queue[next++];
            juce::Array<juce::File> children;
            folder.file.findChildFiles(children,juce::File::findFilesAndDirectories,false);
            for(const auto& child:children) {
                if(child.hasFileExtension(".vst3")) {
                    if(!child.isDirectory() && !child.existsAsFile())continue;
                    if(std::none_of(bundles.begin(),bundles.end(),
                        [&child](const InstalledVST3Bundle& item) {
                            return item.file==child;
                        })) {
                        bundles.push_back({child,child.getFileNameWithoutExtension()});
                        if(bundles.size()>=maxBundles){stoppedByLimit=true;break;}
                    }
                } else if(child.isDirectory() && folder.depth<maxDepth) {
                    queueFolder(child,folder.depth+1);
                }
            }
        }
        if(bundles.size()!=previous) {
            std::sort(bundles.begin(),bundles.end(),
                [](const InstalledVST3Bundle& a,const InstalledVST3Bundle& b){
                    const int name=a.name.compareIgnoreCase(b.name);
                    return name==0?a.file.getFullPathName().compareIgnoreCase(b.file.getFullPathName())<0
                                  :name<0;
                });
        }
        return bundles.size()!=previous;
    }

    bool finished() const noexcept {
        return stoppedByLimit || next>=queue.size();
    }
    bool truncated() const noexcept {return stoppedByLimit;}
    const std::vector<InstalledVST3Bundle>& entries() const noexcept {return bundles;}
    static juce::File resolveInstalledBundle(const juce::String& basename){
        if(!hostedPreset::validBundle(basename))return {};
        InstalledVST3Index index;index.start(defaultRoots());
        while(!index.finished())index.step(16);
        juce::File match;
        for(const auto& item:index.entries())if(item.file.getFileName().equalsIgnoreCase(basename)){
            if(match!=juce::File{})return {}; // ambiguous installations require manual relink
            match=item.file;
        }
        return match;
    }
    static juce::File resolvePreset(const juce::MemoryBlock& preset,juce::String& className){
        className.clear();if(!hostedPreset::validBytes(preset))return {};
        const auto cid=juce::String::fromUTF8(static_cast<const char*>(preset.getData())+8,32);
        InstalledVST3Index index;index.start(defaultRoots());while(!index.finished())index.step(16);
        juce::File match;
        for(const auto& bundle:index.entries()){
            const auto info=bundle.file.getChildFile("Contents/Resources/moduleinfo.json");
            if(!info.existsAsFile()||info.getSize()>1024*1024)continue;
            const auto document=moduleMetadata(info.loadFileAsString());
            const auto classValues=document.getProperty("Classes",{});
            if(const auto* classes=classValues.getArray())for(const auto& entry:*classes)
                if(entry.getProperty("CID",{}).toString().equalsIgnoreCase(cid)){
                    if(match!=juce::File{})return {}; // ambiguity requires explicit relink
                    match=bundle.file;className=entry.getProperty("Name",{}).toString();
                }
        }
        return match;
    }

    std::vector<int> filter(juce::String query) const {
        query=query.trim();
        std::vector<int> result;
        for(int i=0;i<(int)bundles.size();++i) {
            const auto& item=bundles[(std::size_t)i];
            if(query.isEmpty() || item.name.containsIgnoreCase(query)
               || item.file.getFullPathName().containsIgnoreCase(query))
                result.push_back(i);
        }
        return result;
    }

private:
    struct Folder {juce::File file;int depth=0;};
    void queueFolder(const juce::File& folder,int depth) {
        if(!folder.isDirectory() || folder.hasFileExtension(".vst3"))return;
        if(queue.size()>=maxFolders){stoppedByLimit=true;return;}
        if(std::find(visited.begin(),visited.end(),folder)!=visited.end())return;
        visited.push_back(folder);
        queue.push_back({folder,depth});
    }
    std::vector<Folder> queue;
    std::vector<juce::File> visited;
    std::vector<InstalledVST3Bundle> bundles;
    std::size_t next=0;
    bool stoppedByLimit=false;
};
} // namespace skellpreset::host
