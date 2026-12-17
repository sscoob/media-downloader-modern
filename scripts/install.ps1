# Downloads the newest installer, checks it against the published SHA-256 sum and starts it.
[CmdletBinding()]
param([string]$Folder = $env:TEMP, [switch]$DownloadOnly)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
$base = 'https://github.com/sscoob/media-downloader-modern/releases/latest/download'
$sums = (Invoke-WebRequest "$base/SHA256SUMS.txt" -UseBasicParsing).Content
if ($sums -is [byte[]]) { $sums = [Text.Encoding]::UTF8.GetString($sums) }
if ($sums -notmatch '(?m)^([0-9a-fA-F]{64})[ *]+(MediaDownloaderModern-[0-9.]+\.setup\.exe)\s*$') { throw 'The newest release lists no installer.' }
$expected, $name = $Matches[1], $Matches[2]
$file = Join-Path $Folder $name
New-Item -ItemType Directory -Force -Path $Folder | Out-Null
Write-Host "Downloading $name ..."
Invoke-WebRequest "$base/$name" -OutFile $file -UseBasicParsing
if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $expected) {
    Remove-Item -LiteralPath $file
    throw 'The checksum does not match, the file was removed.'
}
Write-Host 'Checksum OK.'
if ($DownloadOnly) { $file } else { Start-Process -FilePath $file }
