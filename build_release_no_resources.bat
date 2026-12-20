@echo off
setlocal enabledelayedexpansion

rem ============================================================
rem  Release build WITHOUT packaged Data resources
rem  Produces app\build\outputs\apk\release\app-release.apk with
rem  no assets/Data inside; the app reads the Data directory or
rem  archive already on the device, so adb install -r keeps it.
rem  Passes -PnoDataResources to Gradle, which skips
rem  zipReleaseData / injectReleaseZip and compiles release with
rem  loose-tree lookup enabled like debug.
rem ============================================================

set "ROOT=%~dp0"
cd /d "%ROOT%"

rem --- JDK 17 (must match the client build) ---
set "JAVA_HOME=D:\AndroidDependency\.jdks\jbr-17.0.14"
if not exist "%JAVA_HOME%\bin\java.exe" (
    echo [ERROR] JDK 17 not found: %JAVA_HOME%
    pause
    exit /b 1
)
set "PATH=%JAVA_HOME%\bin;%PATH%"

echo [INFO] JAVA_HOME = %JAVA_HOME%
echo [INFO] Building release without Data resources (assembleRelease -PnoDataResources) ...
echo.

call gradlew.bat assembleRelease -PnoDataResources=true %*
if errorlevel 1 (
    rem D8 can choke on stale incremental javac/kotlin nest-mates; clear and retry once.
    echo [WARN] First attempt failed; clearing release dex inputs and retrying ...
    rmdir /s /q "app\build\tmp\kotlin-classes\release" 2>nul
    rmdir /s /q "app\build\intermediates\javac\release" 2>nul
    rmdir /s /q "app\build\kotlinToolingMetadata" 2>nul
    call gradlew.bat assembleRelease -PnoDataResources=true %*
    if errorlevel 1 (
        echo [FAIL] Release build did not succeed.
        pause
        exit /b 1
    )
)

echo.
echo [OK] Release APK (no Data): %ROOT%app\build\outputs\apk\release_no_resources\app-release-no-resources.apk
echo [NOTE] Install with: adb install -r -g app\build\outputs\apk\release_no_resources\app-release-no-resources.apk
echo [NOTE] Existing Data on the device is kept; make sure it is present before launching.
endlocal
