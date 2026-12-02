# Hash the pinned source bytes, permitting checkout line endings only. Never
# decode/re-encode text: non-ASCII comments are part of the source identity.
function(skell_verify_source_identity source expected label)
    file(READ "${source}" contents)
    string(REPLACE "\r\n" "\n" contents "${contents}")
    string(SHA256 actual "${contents}")
    if(NOT actual STREQUAL expected)
        message(FATAL_ERROR "${label} source identity differs: ${source}\nExpected LF SHA256: ${expected}\nActual LF SHA256: ${actual}")
    endif()
endfunction()
