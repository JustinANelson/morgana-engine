---
name: verification-and-tooling
description: Instructions for running Gradle checks, fast scoped verification, C++ client tests, Node tool tests, headless smoke tests, and process/port cleanup in Morgana ORPG.
---

# Verification & Tooling Skill

## Quality Gate Commands
Run the full verification gate before finishing any engine or wiki change:
```powershell
.\gradlew.bat check
```
For fast iterative verification on only the changed modules (Gradle + C++ CTest + Node tools):
```powershell
.\scripts\verify.ps1 -Scope changed
.\scripts\verify.ps1 -Scope full
```

## Module & Tool-Specific Verification
- **Kotlin Unit/Integration Tests**: `.\gradlew.bat test` (or `.\gradlew.bat :<module>:test`)
- **C++20 Client (`client-cpp/`)**:
  ```powershell
  cmake -B client-cpp/build -S client-cpp -G Ninja
  cmake --build client-cpp/build
  ctest --test-dir client-cpp/build --output-on-failure
  ```
- **Content & Schema Validation**:
  ```powershell
  .\gradlew.bat :server-app:validateContent
  .\gradlew.bat :server-app:exportContentSchemas
  ```
- **Wiki Maintenance**:
  ```powershell
  .\gradlew.bat :dev-tools:wikiImpact -PwikiArgs="--git HEAD~1"
  .\gradlew.bat :dev-tools:wikiIndex :dev-tools:wikiLint
  ```
- **Node Tool Suites**:
  ```powershell
  node --test tools/agent-coord/test/coord.test.mjs
  node --test tools/morgana-ctl/test/ctl.test.mjs
  ```
- **Run Dedicated Server & Headless Web Smoke Test**:
  ```powershell
  .\gradlew.bat :server-app:run --args="--game games/blank --web --agent"
  node smoke-test/run.mjs
  ```

## Process & Port Cleanup
Morgana uses ports `7001` (TCP), `7002` (WebSocket), `7003` (Admin API), and `8088` (web client) by default. When running in a linked worktree alongside another LLM, use your allocated port block:
```powershell
node tools/agent-coord/cli.mjs ports
```
To inspect or free a hung port/process:
```powershell
lsof -i :7002
fuser -k 7002/tcp
pgrep -af java
```
