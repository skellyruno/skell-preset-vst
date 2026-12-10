#pragma once
#include <algorithm>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

// Metadata-only discovery: never load a DLL while enumerating the catalog.
namespace skellpreset::nativecatalog {
namespace fs=std::filesystem;
struct Effect { fs::path root,dll,name; };
inline fs::path canonical(const fs::path& p){
    std::error_code ec;auto out=fs::canonical(p,ec);return ec?fs::path{}:out;
}
inline bool directory(const fs::path& p){std::error_code ec;return fs::is_directory(p,ec);}
inline bool file(const fs::path& p){std::error_code ec;return fs::is_regular_file(p,ec);}
inline fs::path effectsDirectory(const fs::path& root){return root/"Plugins"/"Fruity"/"Effects";}
inline fs::path validateEffect(const fs::path& root,const fs::path& selected){
    const auto r=nativecatalog::canonical(root),dll=nativecatalog::canonical(selected);
    if(r.empty()||dll.empty()||!file(dll))return {};
    const auto dir=effectsDirectory(r);
    if(nativecatalog::canonical(dir)!=dir)return {};
    const auto folder=dll.parent_path(),name=folder.filename();
    auto expected=name;expected+="_x64.dll";
    // Require the exact canonical directory and filename convention. Do not
    // allow junctions/symlinks to escape the installation or rename an effect.
    if(folder.parent_path()!=dir||name.empty()||dll.filename()!=expected)return {};
    const auto selectedFolder=selected.parent_path();
    if(selectedFolder.filename()!=name||selected.filename()!=expected)return {};
    return dll;
}
inline std::vector<Effect> scan(const fs::path& root){
    std::vector<Effect> result;
    const auto r=nativecatalog::canonical(root);if(r.empty())return result;
    const auto dir=effectsDirectory(r);if(nativecatalog::canonical(dir)!=dir)return result;
    std::error_code ec;
    for(fs::directory_iterator it(dir,fs::directory_options::skip_permission_denied,ec),end;!ec&&it!=end;it.increment(ec)){
        const auto folder=it->path(),name=folder.filename();if(!directory(folder)||nativecatalog::canonical(folder)!=folder)continue;
        auto filename=name;filename+="_x64.dll";
        const auto candidate=folder/filename;
        const auto dll=validateEffect(r,candidate);
        if(!dll.empty()&&dll==candidate)result.push_back({r,dll,name});
    }
    std::sort(result.begin(),result.end(),[](const Effect& a,const Effect& b){return a.name<b.name;});
    return result;
}
inline std::vector<fs::path> installations(const fs::path& overrideRoot,const fs::path& programFiles){
    std::vector<fs::path> roots;
    const auto add=[&](const fs::path& p){
        if(p.empty())return;
        const auto r=nativecatalog::canonical(p);if(r.empty()||!directory(effectsDirectory(r)))return;
        if(std::find(roots.begin(),roots.end(),r)==roots.end())roots.push_back(r);
    };
    add(overrideRoot);
    if(programFiles.empty())return roots;
    const auto imageLine=programFiles/"Image-Line";
    std::error_code ec;
    std::vector<fs::path> found;
    for(fs::directory_iterator it(imageLine,fs::directory_options::skip_permission_denied,ec),end;!ec&&it!=end;it.increment(ec)){
        const auto name=it->path().filename().u8string();
        if(name.rfind("FL Studio",0)==0&&directory(it->path()))found.push_back(it->path());
    }
    std::sort(found.begin(),found.end());
    for(const auto& p:found)add(p);
    return roots;
}
} // namespace skellpreset::nativecatalog
