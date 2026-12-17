# Build locally, run offline tests and check the files in the distributable ZIP.
[CmdletBinding()]
param([string]$BuildDir = 'build')

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location -LiteralPath $root
try {
    $build = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($BuildDir)
    $packages = Join-Path $build 'packages'
    cmake -S . -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release -DVIRADIO_BUILD_TESTS=ON -DVIRADIO_BUILD_PLUGIN=ON
    if ($LASTEXITCODE) { throw 'CMake configuration failed' }
    cmake --build $build --parallel 4
    if ($LASTEXITCODE) { throw 'Compilation failed' }
    ctest --test-dir $build --output-on-failure
    if ($LASTEXITCODE) { throw 'Offline tests failed' }
    cpack --config (Join-Path $build 'CPackConfig.cmake') -B $packages
    if ($LASTEXITCODE) { throw 'Packaging failed' }

    $versionLine = Select-String -LiteralPath (Join-Path $build 'CMakeCache.txt') -Pattern '^CMAKE_PROJECT_VERSION:STATIC=(.+)$'
    $version = $versionLine.Matches[0].Groups[1].Value
    $zipPath = Join-Path $packages "VI-Album-Radio-v$version-windows-x64.zip"
    $expected = (Get-Content -LiteralPath "$zipPath.sha256" -Raw).Split(' ')[0]
    if ((Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash -ne $expected) {
        throw 'SHA256 mismatch'
    }
    $allowed = @(
        'plugins/VI-Album-Radio.asi'
        'plugins/VI-Album-Radio/README.txt'
        'plugins/VI-Album-Radio/library.example.txt'
        'plugins/VI-Album-Radio/volume.txt'
        'plugins/VI-Album-Radio/LICENSE'
        'plugins/VI-Album-Radio/THIRD_PARTY.md'
        'plugins/VI-Album-Radio/licenses/dr_libs.txt'
        'plugins/VI-Album-Radio/licenses/stb.txt'
        'plugins/VI-Album-Radio/licenses/vise.txt'
    )
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archive = [IO.Compression.ZipFile]::OpenRead($zipPath)
    try {
        $files = @($archive.Entries | Where-Object Name | ForEach-Object FullName)
        if (Compare-Object -ReferenceObject $allowed -DifferenceObject $files -CaseSensitive) {
            throw 'Unexpected or missing package file. Inspect before publishing.'
        }
        if (!$archive.GetEntry('plugins/VI-Album-Radio/Albums/')) { throw 'Missing default Albums folder' }
        $volume = $archive.GetEntry('plugins/VI-Album-Radio/volume.txt')
        $reader = [IO.StreamReader]::new($volume.Open())
        try {
            if ($reader.ReadToEnd() -notmatch '\A35(?:\r?\n)?\z') {
                throw 'The packaged volume.txt must contain only the default level 35'
            }
        } finally { $reader.Dispose() }
    } finally { $archive.Dispose() }
    Write-Output "Verified Windows package: $zipPath"
    Write-Output "SHA256: $expected"
} finally { Pop-Location }
