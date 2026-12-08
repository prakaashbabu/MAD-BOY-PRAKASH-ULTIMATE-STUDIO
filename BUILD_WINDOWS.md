# Windows build

1. Install Visual Studio 2022 with Desktop development with C++.
2. Install CMake 3.22 or newer and Git.
3. Open x64 Native Tools Command Prompt.
4. From this folder run:
   `cmake -S . -B build -A x64 -DCMAKE_BUILD_TYPE=Release`
5. Build:
   `cmake --build build --config Release --parallel`
6. Run tests:
   `ctest --test-dir build -C Release --output-on-failure`

JUCE 8.0.4 is fetched by CMake unless a local JUCE checkout/package is configured.
