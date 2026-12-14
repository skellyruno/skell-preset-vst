#include "../Source/ui/VoicePresetCommand.h"
#include <iostream>
#include <cstdlib>
using namespace skellpreset::voice;
int main() {
    const std::vector<Entry> entries{{43,"Alchemist"},{46,"Deuce"},{-1,"Yeat Main"},{-2,"Young Thug Main"},{-3,"Adynify"}};
    int checks=0;
    auto test=[&](std::string_view phrase,Status expected,int id=0,const std::vector<Entry>* catalog=nullptr){
        const auto result=resolve(phrase,catalog?*catalog:entries);
        if(result.status!=expected||(expected==Status::matched&&result.browserId!=id)){
            std::cerr<<"Unexpected resolution: "<<phrase<<'\n';std::exit(1);
        }
        ++checks;
    };
    test("Make me sound like Yeat.",Status::matched,-1);
    test("please load the Yeat preset please",Status::matched,-1);
    test("switch to Young Thug",Status::matched,-2);
    test("select Adynify",Status::matched,-3);
    test("use DEUCE!",Status::matched,46);
    test("load Alchemist",Status::matched,43);
    test("load Yeat Main",Status::matched,-1);
    test("load ye",Status::missing);
    test("load Drake",Status::missing);
    test("load Deuce and Yeat",Status::missing);
    test("don't load Yeat",Status::invalid);
    test("do not load Yeat",Status::invalid);
    test("load Yeat; delete files",Status::invalid);
    test("Yeat",Status::invalid);
    test("load ",Status::invalid);
    test("load Yeat\n",Status::invalid);
    test(std::string(257,'a'),Status::invalid);
    const std::vector<Entry> missing{{43,"Alchemist"},{46,"Deuce"}};
    test("make me sound like Yeat",Status::missing,0,&missing);
    auto duplicate=entries;duplicate.push_back({-4,"Yeat"});
    test("make me sound like Yeat",Status::ambiguous,0,&duplicate);
    test("load Yeat Main",Status::matched,-1,&duplicate);
    duplicate=entries;duplicate.push_back({-4,"Deuce"});
    test("load Deuce",Status::ambiguous,0,&duplicate);
    duplicate=entries;duplicate.push_back({-1,"Yeat Main"});
    test("load Yeat",Status::matched,-1,&duplicate);
    auto verify=[&](bool condition){if(!condition)std::exit(2);++checks;};
    verify(canAutoLoad(parseRecognition("OK|0.95|make me sound like Yeat")));
    verify(parseRecognition("OK|0.4|load Deuce").valid&&!canAutoLoad(parseRecognition("OK|0.4|load Deuce")));
    verify(canAutoLoad(parseRecognition("OK|0.85|load Deuce")));
    verify(!parseRecognition("OK|1.1|load Deuce").valid);
    verify(!parseRecognition("OK|0.9.5|load Deuce").valid);
    verify(!parseRecognition("OK|.|load Deuce").valid);
    verify(!parseRecognition("OK|0.9|load Deuce\nload Yeat").valid);
    verify(!parseRecognition("OK|0.9|load Deuce|load Yeat").valid);
    verify(!parseRecognition("UNAVAILABLE").valid);
    verify(!parseRecognition("OK|0.9|").valid);
    verify(!parseRecognition("OK|0.9|"+std::string(257,'a')).valid);
    std::cout<<checks<<" voice command assertions passed\n";
}
