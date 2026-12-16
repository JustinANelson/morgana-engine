Synchronize wire protocol changes between Kotlin (`shared-protocol`) and C++20 (`client-cpp`):
1. Read `.agents/skills/cpp-client-and-protocol/SKILL.md`.
2. Mirror any packet or field changes from `shared-protocol/src/main/kotlin/com/morgana/protocol/Packets.kt` into `client-cpp/src/protocol/Packets.hpp` and `Packets.cpp` (initializing default-omitted JSON fields explicitly).
3. Run `.\gradlew.bat :dev-tools:test --tests "*ParityContractTest*"` and `.\gradlew.bat :shared-protocol:test`.
4. Build and test `client-cpp`: `cmake --build client-cpp/build` and `ctest --test-dir client-cpp/build --output-on-failure`.
