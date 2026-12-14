#pragma once
#include "FlPresetImport.h"
#include "NativeDelayRack.h"

// Control-thread connector for named, validated native FL delay states.
// The caller owns the prepared engine and must not replace it from processBlock.
// Does not allocate delay storage for unassigned rack slots.
namespace skellpreset::flimport {
inline std::optional<skellay::Configuration> sharedDelayConfiguration(const Record& record) {
    skellay::Model model;
    if(record.name=="Fruity Delay 2")model=skellay::Model::classic;
    else if(record.name=="Fruity Delay 3")model=skellay::Model::modern;
    else if(record.name=="Fruity Delay Bank")model=skellay::Model::bank;
    else return {};
    skellay::Configuration config{model,record.payload};
    if(!nativeDelay::validState(nativeDelay::type(model),record.payload))return {};
    return config;
}
}
