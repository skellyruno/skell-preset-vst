# Frozen shared Sound Match stages, without configuring another plugin or UI.
include(FetchContent)
set(SKELL_MATCH_CORE_SOURCE_DIR "" CACHE PATH "Local SkellCore matched vocal source checkout")
if(NOT SKELL_MATCH_CORE_SOURCE_DIR)
    FetchContent_Declare(SkellMatchedVocalCore
        GIT_REPOSITORY https://github.com/skellyruno/skellcore-vst-template.git
        GIT_TAG 328b17ec1d2647ae1169e452f14838e1123a4d90
        SOURCE_SUBDIR _matched_vocal_headers_only)
    FetchContent_MakeAvailable(SkellMatchedVocalCore)
    set(SKELL_MATCH_CORE_SOURCE_DIR "${skellmatchedvocalcore_SOURCE_DIR}")
endif()
set(SKELL_MATCH_GRIDLINE_SOURCE_DIR "" CACHE PATH "Local pinned Gridline native room research source")
if(NOT SKELL_MATCH_GRIDLINE_SOURCE_DIR)
    FetchContent_Declare(SkellMatchedRoom
        GIT_REPOSITORY https://github.com/skellyruno/skell-studio.git
        GIT_TAG bc857c1808378410420cdd40d8585b0be6fbfbb4
        SOURCE_SUBDIR _matched_room_source_only)
    FetchContent_MakeAvailable(SkellMatchedRoom)
    set(SKELL_MATCH_GRIDLINE_SOURCE_DIR "${skellmatchedroom_SOURCE_DIR}/plugins/ml-plasma/vendor/gridline")
endif()
include("${CMAKE_CURRENT_LIST_DIR}/VerifySourceIdentity.cmake")
# Exact UTF-8 Git blob at bc857c1808378410420cdd40d8585b0be6fbfbb4.
# Verified against e215efa as well: both revisions contain identical bytes.
skell_verify_source_identity("${SKELL_MATCH_GRIDLINE_SOURCE_DIR}/src/engine/FullReverbRef.h"
    "04f44ad634fcf6965f01d9e1862e64d4453ef6540f3198fc2a4341c120f425c7" "Matched native room")
if(NOT EXISTS "${SKELL_MATCH_CORE_SOURCE_DIR}/SkellCore/include/SkellCore/backends/vocal/NativeVocalStyleChain.h")
    message(FATAL_ERROR "Shared matched vocal headers are missing")
endif()
add_library(SkellMatchedVocalNative STATIC "${CMAKE_CURRENT_LIST_DIR}/../Source/chain/NativeMatchedVocalDSP.cpp")
include("${CMAKE_CURRENT_LIST_DIR}/MatchedVocalCompilerCompat.cmake")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_include_directories(SkellMatchedVocalNative BEFORE PUBLIC
        "${CMAKE_CURRENT_BINARY_DIR}/matched-vocal-compat"
        "${SKELL_MATCH_CORE_SOURCE_DIR}/SkellCore/include/SkellCore/backends/vocal")
endif()
target_include_directories(SkellMatchedVocalNative PUBLIC "${SKELL_MATCH_CORE_SOURCE_DIR}/SkellCore/include")
target_include_directories(SkellMatchedVocalNative PRIVATE "${SKELL_MATCH_GRIDLINE_SOURCE_DIR}/src/engine")
target_link_libraries(SkellMatchedVocalNative PUBLIC SkellNativeFlangus)
target_compile_features(SkellMatchedVocalNative PUBLIC cxx_std_17)
set_target_properties(SkellMatchedVocalNative PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(SkellMatchedVocalNative PRIVATE /W4 /WX /fp:strict /utf-8)
else()
    target_compile_options(SkellMatchedVocalNative PRIVATE -Wall -Wextra -Werror -ffp-contract=off)
endif()
