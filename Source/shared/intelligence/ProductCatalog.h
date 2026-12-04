#pragma once
// Generated from tools/intelligence/web/products.mjs. Do not hand-edit.
#include <array>
#include <string_view>
namespace skellcore::intelligence {
struct ProductEntry {std::string_view id,name,repository,tags;};
inline constexpr std::array<ProductEntry,16> productCatalog{{
    {"skell:preset","Skell Preset","https://github.com/skellyruno/skell-preset-vst","vocal chain|preset|vocal mixing|artist|compression|eq|reverb|delay|deess|width"},
    {"skell:rack","Skelliere Rack","https://github.com/skellyruno/skelliere-rack","modular rack|analog|compression|eq|saturation|dynamics|mixing"},
    {"skell:studio","Skell Studio","https://github.com/skellyruno/skell-studio","daw|recording|arrangement|mixer|hosting|production"},
    {"skell:match","Skell Sound Match","https://github.com/skellyruno/skell-sound-match","reference|sound match|vocal matching|preset matching"},
    {"skell:tune","SkellyTune Mini","https://github.com/skellyruno/skelltune-mini","pitch correction|autotune|tuning|formant"},
    {"skell:key","Skell Key","https://github.com/skellyruno/skell-key-vst","key|scale|pitch detection"},
    {"skell:deess","Skelly DeEsser","https://github.com/skellyruno/skell-deesser-vst","deess|sibilance|harsh consonants"},
    {"skell:eq","Skelly EQ","https://github.com/skellyruno/skell-eq-vst","eq|tone|frequency balance|brightness"},
    {"skell:spacer","Skell Spacer","https://github.com/skellyruno/skell-spacer-vst","masking|frequency ducking|vocal separation|instrumental|sidechain"},
    {"skell:separator","Skell Separator","https://github.com/skellyruno/skell-separator-vst","source separation|stems|isolate"},
    {"skell:master","Skelly Master","https://github.com/skellyruno/skell-master-vst","mastering|limiting|loudness|stereo width"},
    {"skell:delay","Skell Delay","https://github.com/skellyruno/skell-delay-vst","delay|echo|tempo"},
    {"skell:flang","Skell Flang","https://github.com/skellyruno/skell-flang-vst","flanger|chorus|modulation"},
    {"skell:adlib","Skell AdlibLab","https://github.com/skellyruno/skell-adliblab-vst","adlibs|doubler|vocal layers"},
    {"skell:afar","Skell Afar","https://github.com/skellyruno/skell-afar-vst","space|distance|spatial"},
    {"skell:glitch","Skell Glitch","https://github.com/skellyruno/skell-gate-vst","glitch|rhythm|gate"}
}};
}
