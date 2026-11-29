#pragma once
#include <JuceHeader.h>
#include <map>

namespace skellpreset::artistbank {
// Versioned native bank. All network and filesystem work runs on a library worker.
struct Metadata { juce::String artist, title, type, pair; };
using MetadataMap = std::map<juce::String, Metadata>;
struct SyncResult {
    MetadataMap metadata;
    int installed=0, updated=0, current=0, conflicts=0;
    juce::String error;
};
// Serialize native saves/imports with managed bank updates across host processes.
// Construct only on a worker; no audio/message-thread lock waits.
class LibraryMutationLock {
public:
    explicit LibraryMutationLock(const juce::File& libraryRoot);
    ~LibraryMutationLock();
    bool acquired() const noexcept {return locked;}
    LibraryMutationLock(const LibraryMutationLock&)=delete;
    LibraryMutationLock& operator=(const LibraryMutationLock&)=delete;
private:
    juce::InterProcessLock lock;
    bool locked=false;
};
// Message-independent worker only. All input is validated before writes.
SyncResult sync(const juce::File& libraryRoot, const juce::String& bankJson);
SyncResult syncEmbedded(const juce::File& libraryRoot);
// Apply a newer, completely validated data-only catalog and cache it for
// offline use. Never change the loaded processor state or local edited files.
bool applyPublicUpdate(const juce::File& libraryRoot,const juce::String& bankJson);
// Bounded HTTPS GET from the fixed public GitHub URL (worker/test only).
juce::String fetchPublicBankJson();
// Rate-limited per host process.
// Call only after posting the offline library snapshot to the editor.
bool refreshPublicBank(const juce::File& libraryRoot);
} // namespace skellpreset::artistbank
