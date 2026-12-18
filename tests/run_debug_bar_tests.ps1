# Run after building XTrader Release x64 from a VS developer shell.
param([string]$QtRoot = 'D:\Qt\6.11.2\msvc2022_64', [switch]$LoadTest)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..\XTrader").Path
$work = Join-Path $env:TEMP ("XTrader-DebugBar-" + [guid]::NewGuid())
New-Item -ItemType Directory $work | Out-Null
Write-Output "Test output $work"
$objects = Get-ChildItem "$root\x64\Release\*.obj" | Where-Object Name -ne 'main.obj'
if ('CDebugBar.obj' -notin $objects.Name) { throw 'Build XTrader Release x64 first.' }
Copy-Item "$root\exec\Release\ini","$root\exec\Release\sql" $work -Recurse
$previousPath = $env:PATH
$previousFonts = $env:QT_QPA_FONTDIR
$previousPlatform = $env:QT_QPA_PLATFORM
Push-Location $work
try {
    $env:PATH = "$QtRoot\bin;$root\exec\Release;$previousPath"
    $env:QT_QPA_FONTDIR = "$env:windir\Fonts"
    $env:QT_QPA_PLATFORM = 'offscreen'
    if ($LoadTest) {
        $loadObjects = $objects | Where-Object Name -in 'CDebugBarCenter.obj','request.obj','request.pb.obj','market.pb.obj','ai.pb.obj'
        & cl.exe /nologo /w /std:c++20 /Zc:__cplusplus /MD /EHsc /DPROTOBUF_USE_DLLS /DQT_NO_DEBUG "/I$root\request" "/I$root\include\release\libevent" "/I$root\include\release\protobuf" "/I$QtRoot\include" "/I$QtRoot\include\QtCore" "$PSScriptRoot\DebugBarLoadTests.cpp" /link /LTCG "/LIBPATH:$root\libs\release" "/LIBPATH:$QtRoot\lib" Qt6Core.lib ws2_32.lib libprotobuf.lib abseil_dll.lib $loadObjects.FullName
        if ($LASTEXITCODE -ne 0) { throw 'Load test build failed' }
        & .\DebugBarLoadTests.exe
        if ($LASTEXITCODE -ne 0) { throw 'Load test failed' }
        return
    }
    [xml]$project = Get-Content -Raw "$root\XTrader.vcxproj"
    $libraries = ($project.Project.ItemDefinitionGroup.Link.AdditionalDependencies | Where-Object { $_ -match 'libprotobuf\.lib;' } | Select-Object -First 1) -split ';' | Where-Object { $_ -like '*.lib' }
    $includes = @('.', 'request', 'include\release\libevent', 'include\release\spdlog', 'include\release\protobuf','include\release\rapidjson','include\release\sqlite','include\release\botan-3','thirty\qwt') | ForEach-Object { "/I$root\$_" }
    $qtIncludes = @('.', 'QtWidgets','QtCore','QtGui','QtNetwork','QtTest','QtOpenGLWidgets','QtOpenGL') | ForEach-Object { "/I$QtRoot\include\$_" }
    foreach ($extension in 'iobj','ipdb') {
        $cache = "$root\x64\Release\XTrader.$extension"
        if (Test-Path $cache) { Copy-Item $cache "DebugBarTests.$extension" }
    }
    & cl.exe /nologo /w /std:c++20 /Zc:__cplusplus /EHsc /MD /utf-8 /bigobj /DPROTOBUF_USE_DLLS /DQT_NO_DEBUG /DQT_WIDGETS_LIB /DQT_GUI_LIB /DQT_CORE_LIB /DUNICODE /D_UNICODE @includes @qtIncludes "$PSScriptRoot\DebugBarTests.cpp" /link /LTCG:incremental /SUBSYSTEM:CONSOLE "/LIBPATH:$root\libs\release" "/LIBPATH:$root\libs\debug" "/LIBPATH:$QtRoot\lib" $objects.FullName @libraries Qt6Core.lib Qt6Gui.lib Qt6Widgets.lib Qt6Test.lib Qt6Svg.lib Qt6OpenGL.lib Qt6OpenGLWidgets.lib Qt6PrintSupport.lib Qt6Concurrent.lib Qt6Network.lib user32.lib shell32.lib advapi32.lib gdi32.lib ole32.lib
    if ($LASTEXITCODE -ne 0) { throw 'Test build failed' }
    & .\DebugBarTests.exe
    if ($LASTEXITCODE -ne 0) { throw "Test failed with $LASTEXITCODE" }
} finally {
    Pop-Location
    $env:PATH = $previousPath
    $env:QT_QPA_FONTDIR = $previousFonts
    $env:QT_QPA_PLATFORM = $previousPlatform
}
