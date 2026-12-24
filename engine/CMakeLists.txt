# The foldathroo audio engine. Plain C++17, no JUCE, no plugin code.
# Later plugins can reuse this folder (the four band-limited fold shapes, the exponential fold level, Bias with an outside
# sound, Drive, the Strike envelope with Burst, the Follower, the LFO, the note oscillator, the loudness make-up).

add_library(foldathroo_engine STATIC
    src/Engine.cpp
    src/Resampling.cpp
)

target_include_directories(foldathroo_engine PUBLIC include)
target_compile_features(foldathroo_engine PUBLIC cxx_std_17)

if(FOLDATHROO_BUILD_TESTS)
    add_executable(foldathroo_engine_test tests/engine_test.cpp)
    target_link_libraries(foldathroo_engine_test PRIVATE foldathroo_engine)
    add_test(NAME engine COMMAND foldathroo_engine_test)
endif()
