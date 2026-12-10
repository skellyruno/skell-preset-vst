#include "../Source/chain/BoundedStateEncoding.h"
#include <string>
#include <random>
#include <iostream>
int main(){
    using skellpreset::stateEncoding::declaredSize;
    for(auto n:{1u,2u,3u,17u,131088u,2097151u}){
        auto frame=std::to_string(n)+"."+std::string((n*8+5)/6,'A');
        if(declaredSize(frame,1,2097151)!=n)return 1;
        if(declaredSize(frame+"A",1,2097151)||declaredSize(frame.substr(0,frame.size()-1),1,2097151))return 2;
        if(declaredSize(frame,1,n-1))return 3;
        frame.back()='!';if(declaredSize(frame,1,2097151))return 4;
    }
    for(const auto* bad:{"2147483647.A","4294967295.A","-1.A","999999999999999999999999999999.A","017.A","1.A","1.@@","1.","1.AAA","1. A","0.","1A.AA"})
        if(declaredSize(bad,1,2097151))return 5;
    std::mt19937 rng(491);
    for(int i=0;i<100000;++i){
        std::string input(rng()%128,' ');
        for(char& c:input)c=char(rng()%128);
        auto size=declaredSize(input,1,131088);
        if(size&&(*size<1||*size>131088))return 6;
    }
    std::cout<<"PASS bounded JUCE-state framing, maximum sizes and 100000 malformed/random inputs\n";
}
