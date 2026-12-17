[CmdletBinding()]
param(
    [string]$QtRoot,
    [string]$MingwRoot,
    [string]$CMakeRoot = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake',
    [string]$BuildDir = 'build-release',
    [string]$InnoDir,
    [int]$Jobs = 4
)
$ErrorActionPreference = 'Stop'
# $PSScriptRoot is empty inside param() on Windows PowerShell 5.1
$tools = [IO.Path]::GetFullPath("$PSScriptRoot\..\..\..\_Tools")
if (!$QtRoot) { $QtRoot = "$tools\qt\6.8.3\mingw_64" }
if (!$MingwRoot) { $MingwRoot = "$tools\qt\Tools\mingw1310_64" }
if (!$InnoDir) { $InnoDir = "$tools\InnoSetup" }
function Find-Tool($preferred, $command) {
    if (Test-Path -LiteralPath $preferred) { return (Resolve-Path -LiteralPath $preferred).Path }
    return (Get-Command $command -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
}
function Run($file, [string[]]$arguments) {
    & $file @arguments
    if ($LASTEXITCODE -ne 0) { throw "$file failed with exit code $LASTEXITCODE" }
}
function Get-VerifiedFile($path, $url, $hash) {
    if (!(Test-Path -LiteralPath $path) -or (Get-FileHash -LiteralPath $path).Hash -ne $hash) {
        Run 'curl.exe' @('--fail','--location','--retry','3','--silent','--show-error','--output',$path,$url)
    }
    if ((Get-FileHash -LiteralPath $path).Hash -ne $hash) { throw "SHA-256 mismatch for $path" }
}

$root = (Resolve-Path "$PSScriptRoot\..").Path
$build = $BuildDir
if (![IO.Path]::IsPathRooted($build)) { $build = Join-Path $root $build }
$build = [IO.Path]::GetFullPath($build)
$dist = Join-Path $root 'dist'
$cmake = Find-Tool "$CMakeRoot\CMake\bin\cmake.exe" 'cmake.exe'
$ninja = Find-Tool "$CMakeRoot\Ninja\ninja.exe" 'ninja.exe'
$compiler = Find-Tool "$MingwRoot\bin\g++.exe" 'g++.exe'
$deploy = Find-Tool "$QtRoot\bin\windeployqt.exe" 'windeployqt.exe'
$qtBin = Split-Path $deploy
$qt = Split-Path $qtBin
$oldPath = $env:PATH
try {
    $env:PATH = "$qtBin;$(Split-Path $compiler);$oldPath"
    $versionLine = Select-String -Path "$root\CMakeLists.txt" -Pattern '^\s*set\(\s*PGR_VERSION\s+"([\d.]+)"'
    $version = $versionLine.Matches.Groups[1].Value
    if (!$version) { throw 'Missing PGR_VERSION' }
    if ($env:GITHUB_REF_TYPE -eq 'tag' -and $env:GITHUB_REF_NAME -ne "v$version") {
        throw "Release tag must match v$version"
    }
    $name = "MediaDownloaderQt6-$version"
    $stage = Join-Path $build ("pack-" + [guid]::NewGuid().ToString('N'))
    $app = Join-Path $stage $name
    New-Item -Type Directory -Force $app,$dist | Out-Null
    Remove-Item "$dist\*" -Recurse -Force -ErrorAction SilentlyContinue
    Run $cmake @('-S',$root,'-B',$build,'-G','Ninja','-DCMAKE_BUILD_TYPE=Release','-DBUILD_WITH_QT6=ON',
        "-DCMAKE_PREFIX_PATH=$qt","-DCMAKE_CXX_COMPILER=$compiler","-DCMAKE_MAKE_PROGRAM=$ninja",
        "-DLIBRARIES_LOCATION:PATH=$app","-DOUTPUT_PATH:PATH=$dist")
    Run $cmake @('--build',$build,'--parallel',"$Jobs")
    Copy-Item "$build\media-downloader.exe","$root\LICENSE.txt" $app
    Run $deploy @('--release','--compiler-runtime','--include-plugins','qsvg,qsvgicon,qwebp,qschannelbackend',"$app\media-downloader.exe")
    foreach ($file in 'iconengines\qsvgicon.dll','imageformats\qsvg.dll','imageformats\qwebp.dll','tls\qschannelbackend.dll',
        'platforms\qwindows.dll','Qt6Svg.dll','libgcc_s_seh-1.dll','libstdc++-6.dll','libwinpthread-1.dll') {
        if (!(Test-Path -LiteralPath "$app\$file")) { throw "Missing deployment file: $file" }
    }
    New-Item -Type Directory -Force "$app\local","$app\translations","$app\licenses" | Out-Null
    Copy-Item "$root\src\modern\icons\LICENSE" "$app\licenses\Lucide.txt"
    Copy-Item "$root\GPLv2","$root\GPLv3" "$app\licenses"
    Copy-Item "$root\translations\*.qm" "$app\translations"
    $upstream = 'MediaDownloaderQt6-5.6.8'
    $archive = Join-Path $build 'upstream.zip'
    Get-VerifiedFile $archive "https://github.com/mhogomchungu/media-downloader/releases/download/5.6.8/$upstream.zip" 'b6d5d9b5bc81c5498d2a1a147fc79d834880e93a9700479a52f15f686a5afdcb'
    Run "$env:SystemRoot/System32/tar.exe" @('-xf',$archive,'-C',$app,'--strip-components','1',"$upstream/3rdParty")
    $zip = Join-Path $dist "$name.zip"
    Run "$env:SystemRoot/System32/tar.exe" @('-acf',$zip,'-C',$stage,$name)

    $iscc = Join-Path $InnoDir 'ISCC.exe'
    if (!(Test-Path $iscc)) {
        $installed = Get-Command ISCC.exe -ErrorAction SilentlyContinue
        if ($installed) { $iscc = $installed.Source }
        elseif (Test-Path "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe") { $iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe" }
        else {
            $installer = Join-Path $build 'inno-6.7.1.exe'
            Get-VerifiedFile $installer 'https://github.com/jrsoftware/issrc/releases/download/is-6_7_1/innosetup-6.7.1.exe' '4d11e8050b6185e0d49bd9e8cc661a7a59f44959a621d31d11033124c4e8a7b0'
            $log = Join-Path $stage 'portable-inno.log'
            $arguments = "/PORTABLE=1 /VERYSILENT /CURRENTUSER /NORESTART /DIR=""$InnoDir"" /LOG=""$log"""
            $process = Start-Process $installer -ArgumentList $arguments -WindowStyle Hidden -Wait -PassThru
            if ($process.ExitCode -ne 0 -or !(Test-Path $iscc)) { throw "Portable Inno Setup failed. See $log" }
        }
    }
    Run $iscc @("$build\media-downloader_windows_installer_Qt6.iss")
    $setup = "$dist\MediaDownloaderModern-$version.setup.exe"
    $sums = foreach ($file in $zip,$setup) {
        '{0}  {1}' -f (Get-FileHash -LiteralPath $file).Hash.ToLowerInvariant(),[IO.Path]::GetFileName($file)
    }
    $sums | Set-Content -Encoding Ascii "$dist\SHA256SUMS.txt"
    $sums
} finally {
    $env:PATH = $oldPath
    if ($stage -and (Test-Path -LiteralPath $stage)) {
        Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
    }
}
