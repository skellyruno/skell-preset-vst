# Shared DSP, with explicit revision and an opt-in local source checkout.
# Do not configure Skellay's plugin/UI or duplicate native engine code.
include(FetchContent)
set(SKELLAY_ENGINE_REVISION "ceb72dd8c87b57fa50b1cfe23224dce2ae9564f9")
set(SKELLAY_SOURCE_DIR "" CACHE PATH "Optional local Skellay source checkout")
if(SKELLAY_SOURCE_DIR)
    set(_skellay_root "${SKELLAY_SOURCE_DIR}")
else()
    FetchContent_Declare(SkellaySharedDSP
        GIT_REPOSITORY https://github.com/skellyruno/skellay.git
        GIT_TAG "${SKELLAY_ENGINE_REVISION}"
        GIT_SHALLOW FALSE
        SOURCE_SUBDIR _native_sources_only)
    FetchContent_MakeAvailable(SkellaySharedDSP)
    set(_skellay_root "${skellayshareddsp_SOURCE_DIR}")
endif()
set(_skellay_delay "${_skellay_root}/native/Delay.cpp")
if(MSVC)
    # MSVC Release loses the settled matrix gains in the four-iteration
    # aggregate-return loop. Spell out those same four calls without changing
    # the ramp arithmetic, FP mode, or optimization level. Keep upstream clean
    # and fail closed if the pinned input or patch site changes.
    include("${CMAKE_CURRENT_LIST_DIR}/VerifySourceIdentity.cmake")
    skell_verify_source_identity("${_skellay_delay}"
        "35c8173ef6929c52465ade3d0828c6dd6f98e401de26e16a1febe23d3f37a1b2" "Skellay Delay")
    file(READ "${_skellay_delay}" _delay_source)
    string(REPLACE "\r\n" "\n" _delay_source "${_delay_source}")
    set(_gain_loop [=[    for (int k = 0; k < 4; ++k)
    {
        const auto r = ramp (gCur[k], gTarget[k], step, n);
        g[k] = r.start;
        gi[k] = r.inc;
    }]=])
    string(FIND "${_delay_source}" "${_gain_loop}" _gain_site)
    if(_gain_site EQUAL -1)
        message(FATAL_ERROR "Pinned Skellay gain loop adaptation site missing")
    endif()
    set(_gain_calls "")
    foreach(_k RANGE 0 3)
        string(APPEND _gain_calls "    { const auto r = ramp (gCur[${_k}], gTarget[${_k}], step, n); g[${_k}] = r.start; gi[${_k}] = r.inc; }\n")
    endforeach()
    string(REPLACE "${_gain_loop}" "${_gain_calls}" _delay_source "${_delay_source}")
    set(_skellay_delay "${CMAKE_CURRENT_BINARY_DIR}/skellay-msvc/Delay.cpp")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/skellay-msvc")
    file(CONFIGURE OUTPUT "${_skellay_delay}" CONTENT "@_delay_source@" @ONLY)
endif()
add_library(skellay_shared_native STATIC
    "${_skellay_delay}"
    "${_skellay_root}/native/FruityDelayBank.cpp"
    "${_skellay_root}/native/SkellayEngine.cpp")
target_include_directories(skellay_shared_native PUBLIC "${_skellay_root}/native")
target_compile_features(skellay_shared_native PUBLIC cxx_std_17)
set_target_properties(skellay_shared_native PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(skellay_shared_native PRIVATE /W4 /fp:strict /utf-8)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(skellay_shared_native PRIVATE -Wall -Wextra -Werror -ffp-contract=off)
endif()
message(STATUS "Skellay shared native source revision: ${SKELLAY_ENGINE_REVISION}")
