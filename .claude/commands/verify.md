Run the fast scoped verification suite (`scripts/verify.ps1 -Scope changed`), or `.\gradlew.bat check` before committing:
```powershell
powershell -ExecutionPolicy Bypass -File scripts/verify.ps1 -Scope changed
```
If `shared-protocol/` or `client-cpp/` changed, also run `ctest --test-dir client-cpp/build --output-on-failure`.
