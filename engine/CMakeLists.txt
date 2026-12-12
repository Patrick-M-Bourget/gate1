# The DSP Engine: plain C++. It includes and links nothing of JUCE's (tests/CMakeLists.txt checks it).
add_compile_options(${gate1_compile_options})
add_library(gate1_engine STATIC
    src/Engine.cpp
)
add_library(gate1::engine ALIAS gate1_engine)

target_include_directories(gate1_engine PUBLIC include PRIVATE src)
target_compile_features(gate1_engine PUBLIC cxx_std_20)
# plugkit's shared Engine pieces: the Smoother, the run grid, subnormal flushing, the settings hand-off and the
# units. Public, as a plugin's Engine headers usually read plugkit's types.
target_link_libraries(gate1_engine PUBLIC plugkit::dsp)

if(MSVC)
    target_compile_options(gate1_engine PRIVATE /W4)
else()
    target_compile_options(gate1_engine PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
endif()
