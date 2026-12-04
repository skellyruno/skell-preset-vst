#include "../Source/host/NativeEffectCatalog.h"
#include <chrono>
#include <fstream>
#include <iostream>
using namespace skellpreset::nativecatalog;
struct Fixture {fs::path root;~Fixture(){std::error_code ec;fs::remove_all(root,ec);}};
int main(){
    Fixture temp{fs::temp_directory_path()/("skell-native-catalog-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))};
    const auto pf=temp.root/"Program Files",root=pf/"Image-Line"/"FL Studio 2026",custom=temp.root/"Custom FL";
    auto make=[](const fs::path& path){fs::create_directories(path.parent_path());std::ofstream(path)<<"fixture, not a DLL";};
    auto limiter=effectsDirectory(root)/"Fruity Limiter"/"Fruity Limiter_x64.dll";
    auto maximus=effectsDirectory(root)/"Maximus"/"Maximus_x64.dll";
    make(limiter);make(maximus);
    make(effectsDirectory(root)/"Wrong"/"Other_x64.dll");
    make(effectsDirectory(root)/"Only 32"/"Only 32.dll");
    make(root/"Plugins/Fruity/Generators/Instrument/Instrument_x64.dll");
    make(effectsDirectory(custom)/"Echo"/"Echo_x64.dll");
    make(pf/"Image-Line/Not FL/Plugins/Fruity/Effects/Bad/Bad_x64.dll");
    auto roots=installations(custom,pf);
    if(roots.size()!=2||roots.front()!=skellpreset::nativecatalog::canonical(custom))return 1;
    if(installations(root,pf).size()!=1)return 2;
    auto list=scan(root);
    if(list.size()!=2||list[0].name!="Fruity Limiter"||list[1].name!="Maximus")return 3;
    if(validateEffect(root,limiter).empty()||!validateEffect(custom,limiter).empty())return 4;
    if(!validateEffect(root,root/"Plugins/Fruity/Generators/Instrument/Instrument_x64.dll").empty())return 5;
    if(!scan(temp.root/"missing").empty()||!installations({},temp.root/"missing").empty())return 6;
    fs::remove(maximus);if(scan(root).size()!=1||!validateEffect(root,maximus).empty())return 7;
    const auto outside=temp.root/"outside"/"Escape_x64.dll";make(outside);
    const auto escape=effectsDirectory(root)/"Escape"/"Escape_x64.dll";fs::create_directories(escape.parent_path());
    std::error_code ec;fs::create_symlink(outside,escape,ec);
    if(!ec&&(!validateEffect(root,escape).empty()||scan(root).size()!=1))return 8;
    std::cout<<"PASS installed effect discovery, multiple roots, duplicate roots, generator/32-bit exclusion, stale files and containment\n";
}
