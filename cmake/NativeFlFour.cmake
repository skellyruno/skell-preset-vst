include(FetchContent)
set(SKELL_NATIVE_FL_REVISION "88ec555ea2bce9714c92707cc06a5abfd317c900")
set(SKELL_NATIVE_FL_SOURCE_DIR "" CACHE PATH "Pinned clean-room native FL engine source")
if(NOT SKELL_NATIVE_FL_SOURCE_DIR)
    FetchContent_Declare(SkellNativeFlFourSource
        GIT_REPOSITORY https://github.com/Ka1-S/LYNX-SHARE.git
        GIT_TAG "${SKELL_NATIVE_FL_REVISION}"
        SOURCE_SUBDIR _native_engine_sources_only)
    FetchContent_MakeAvailable(SkellNativeFlFourSource)
    set(SKELL_NATIVE_FL_SOURCE_DIR "${skellnativeflfoursource_SOURCE_DIR}")
endif()
set(_native_fl_core "${SKELL_NATIVE_FL_SOURCE_DIR}/src/core")
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(_native_fl_compat "${CMAKE_CURRENT_BINARY_DIR}/native-fl-compat/core")
set(_native_fl_port_flags)
if(MSVC)
    list(APPEND _native_fl_port_flags --msvc)
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_LIST_DIR}/../tools/prepare_native_fl_msvc.py"
        "${_native_fl_core}" "${_native_fl_compat}" ${_native_fl_port_flags}
        RESULT_VARIABLE _native_fl_port_result)
    if(NOT _native_fl_port_result EQUAL 0)
        message(FATAL_ERROR "Pinned native FL MSVC portability patch failed")
    endif()
set(_native_fl_maximus "${_native_fl_compat}/HarmlessFx.cpp")
set(_native_fl_dynamics "${_native_fl_compat}/FruityDynamics.cpp")
add_library(SkellNativeFlFour STATIC
    "${CMAKE_CURRENT_LIST_DIR}/../Source/chain/NativeFlFourDSP.cpp"
    "${_native_fl_dynamics}"
    "${_native_fl_maximus}"
    "${_native_fl_core}/MaximusFx.cpp"
    "${_native_fl_compat}/Reeverb2.cpp")
target_include_directories(SkellNativeFlFour PRIVATE "${SKELL_NATIVE_FL_SOURCE_DIR}/src")
if(_native_fl_compat)
    target_include_directories(SkellNativeFlFour BEFORE PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/native-fl-compat")
endif()
target_compile_features(SkellNativeFlFour PRIVATE cxx_std_20)
set_target_properties(SkellNativeFlFour PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(SkellNativeFlFour PRIVATE /W4 /fp:strict /utf-8 /Gy)
else()
    target_compile_options(SkellNativeFlFour PRIVATE -Wall -Wextra -ffp-contract=off -ffunction-sections -fdata-sections)
    if(UNIX AND NOT APPLE)
        target_link_options(SkellNativeFlFour INTERFACE -Wl,--gc-sections)
    endif()
endif()
