# Run from a VS x64 developer shell after the Release x64 solution build.
$ErrorActionPreference = 'Stop'
Push-Location "$PSScriptRoot/../XTrader"
try {
    $qt = $env:QTDIR
    if (!(Test-Path "$qt/bin/Qt6Widgets.dll")) { throw 'Set QTDIR to the Qt kit used for XTrader' }
    $out = 'x64/Release/SecurityTests'
    New-Item -ItemType Directory -Force $out | Out-Null
    $env:PATH = "$(Resolve-Path exec/Release);$qt/bin;$env:PATH"
    $env:QT_QPA_PLATFORM = 'offscreen'
    $env:QT_PLUGIN_PATH = "$qt/plugins"
    [xml]$project = Get-Content -Raw XTrader.vcxproj
    $includes = ($project.Project.ItemDefinitionGroup.ClCompile.AdditionalIncludeDirectories | Where-Object { $_ -like '*include\release*' } | Select-Object -First 1) -split ';' | Where-Object { $_ -and !$_.StartsWith('%') } | ForEach-Object { "/I$_" }
    & cl.exe /nologo /std:c++20 /Zc:__cplusplus /permissive- /EHsc /MD /utf-8 /w /c /DUNICODE /D_UNICODE /DPROTOBUF_USE_DLLS /DQT_NO_DEBUG /DNOMINMAX /I"$qt/include" /I"$qt/include/QtCore" /I"$qt/include/QtGui" /I"$qt/include/QtWidgets" /I"$qt/include/QtNetwork" /I"$qt/include/QtOpenGL" /I"$qt/include/QtOpenGLWidgets" /I"$qt/include/QtPrintSupport" @includes "/Fo$out/test.obj" ../tests/SecurityDetailTests.cpp
    if ($LASTEXITCODE) { throw 'Test compilation failed' }
    $link = Get-Content x64/Release/XTrader.tlog/link.command.1.tlog -Encoding Unicode | Select-Object -Skip 1
    if (!($link -match 'CViewSecurity.obj') -or !($link -match '\\main.obj$')) { throw 'Build XTrader Release x64 first' }
    $libraries = $link[0].Substring($link[0].IndexOf('/LIBPATH:' )).Split('/MANIFEST')[0]
    $objects = $link | Where-Object { $_ -match '\.obj$' -and $_ -notmatch '\\main.obj$' }
    @($libraries, "/SUBSYSTEM:CONSOLE /LTCG:INCREMENTAL /LTCGOUT:$out/test.iobj /OPT:REF /OUT:$out/test.exe $out/test.obj", $objects) | ForEach-Object { $_ } | Set-Content "$out/link.rsp" -Encoding ascii
    & link.exe /nologo "@$out/link.rsp"
    if ($LASTEXITCODE) { throw 'Test link failed' }
    foreach ($scale in '1','1.5') {
        $env:QT_SCALE_FACTOR = $scale
        & "$out/test.exe"
        if ($LASTEXITCODE) { throw "Tests failed at $scale with $LASTEXITCODE" }
    }
} finally {
    Pop-Location
}
