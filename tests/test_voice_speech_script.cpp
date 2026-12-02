#include "VoiceSpeechScript.h"
#include <iostream>
#include <string_view>
int main(){
    using skellpreset::voice::speechScript;
    const std::string_view s(speechScript);
    const std::string_view required[]={"{0,47}$'","$phrases.Add(('load '+$name))","$grammar.Name='SkellArtist'","$r.LoadGrammar($grammar)","[Math]::Min($confidence,0.84)","$confidence.ToString('0.000000'","$r.Dispose()","FromBase64String($encodedNames)","SetInputToDefaultAudioDevice()"};
    for(auto token:required)if(s.find(token)==s.npos){std::cerr<<"Missing "<<token<<'\n';return 1;}
    if(s.find("#include")!=s.npos||s.find("namespace skellpreset")!=s.npos||s.size()>4096||s.find("Invoke-Expression")!=s.npos)return 2;
    std::cout<<"10 speech literal checks passed\n";
}
