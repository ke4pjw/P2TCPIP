<#
.SYNOPSIS
  Puts a folder on the SD card in the P2, over the programming port.

.DESCRIPTION
  Loads sd_load.spin2 into the P2's RAM, then sends each file with an MD5 check. Files that are already the same are
  left alone. Folders are created as needed, one level deep. Nothing is ever deleted, and _BOOT_P2.BIX is never sent.
  8.3 names only.

.EXAMPLE
  .\Send-SdFiles.ps1 -Port COM6 -Check
  Shows what would change, without writing anything.

.EXAMPLE
  .\Send-SdFiles.ps1 -Port COM6
  Writes the files of the folder sdcard that are new or different.

.EXAMPLE
  .\Send-SdFiles.ps1 -Port COM6 -List
  Lists the files in the top folder of the card.

.NOTES
  Copyright (c) 2026 Terry E. Trapp, KE4PJW.  MIT License: see the file LICENSE.
#>
param(
    [Parameter(Mandatory)][string]$Port,        # never guessed: another P2 may be connected too
    [string]$Folder = (Join-Path $PSScriptRoot '..\sdcard'),
    [switch]$Check,
    [switch]$List,
    [string]$Spinc = 'C:\spin-tools\spinc.exe'
)
$ErrorActionPreference = 'Stop'
$Chunk = 4096                                   # as in sd_load.spin2
$Baud = 921600

function Read-Reply([int]$ms = 5000) {
    $sp.ReadTimeout = $ms
    try { $sp.ReadLine() } catch [TimeoutException] { throw "The P2 did not answer within $ms ms" }
}
function Send-Command([string]$line, [int]$ms = 5000) { $sp.Write("$line`r"); Read-Reply $ms }

# Compile
$bin = Join-Path ([IO.Path]::GetTempPath()) "sd_load_$PID"
Push-Location $PSScriptRoot
try { $out = & $Spinc -L .. -u -b -o $bin sd_load.spin2 } finally { Pop-Location }
if (-not (Test-Path "$bin.binary")) { throw "sd_load.spin2 did not compile:`n" + (($out | Select-String ': error') -join "`n") }
$img = [IO.File]::ReadAllBytes("$bin.binary")
Remove-Item "$bin.*"
$img = [byte[]]($img + (New-Object byte[] ((12 - $img.Length % 12) % 12)))      # so that the base64 text has no '='
$b64 = [Convert]::ToBase64String($img)

$sp = New-Object IO.Ports.SerialPort $Port, $Baud, 'None', 8, 'One'
$sp.NewLine = "`r`n"; $sp.ReadBufferSize = 65536; $sp.WriteBufferSize = 65536
$sp.Open()
$failed = 0
try {
    # Reset the P2 and load the program through its boot ROM.  Some boards reset on RTS alone, some need DTR as well
    foreach ($dtr in $false, $true, $false, $true) {
        $sp.DtrEnable = $dtr; $sp.RtsEnable = $true
        Start-Sleep -Milliseconds 10
        $sp.DtrEnable = $false; $sp.RtsEnable = $false
        Start-Sleep -Milliseconds 20
        $sp.DiscardInBuffer()
        $sp.Write("> Prop_Chk 0 0 0 0`r")
        $r = ''; $until = [DateTime]::Now.AddMilliseconds(500)
        while ([DateTime]::Now -lt $until -and $r -notmatch 'Prop_Ver') { $r += $sp.ReadExisting(); Start-Sleep -Milliseconds 10 }
        if ($r -match 'Prop_Ver') { break }
    }
    if ($r -notmatch 'Prop_Ver') { throw "No P2 answers on $Port" }
    $text = New-Object Text.StringBuilder '> Prop_Txt 0 0 0 0 '
    for ($i = 0; $i -lt $b64.Length; $i += 96) { [void]$text.Append($b64.Substring($i, [Math]::Min(96, $b64.Length - $i))).Append(' >') }
    $sp.Write($text.Append(' ~').ToString())
    do { $r = Read-Reply 10000 } until ($r -match '^SDLOAD')
    if ($r -notmatch 'READY') { throw "The SD card does not answer ($r). Is it in the socket?" }

    if ($List) {
        $sp.Write("LIST`r")
        while (($r = Read-Reply 10000) -ne 'END') { if ($r -like 'ERR*') { throw $r }; $r }
        return
    }

    $root = (Resolve-Path $Folder).Path.TrimEnd('\')
    $now = '/'
    foreach ($f in Get-ChildItem $root -Recurse -File | Sort-Object DirectoryName, Name) {
        $path = $f.FullName.Substring($root.Length).Replace('\', '/').ToUpper()
        if ($path -notmatch '^(/[A-Z0-9_~-]{1,8}(\.[A-Z0-9_~-]{1,3})?){1,2}$') { Write-Host "$path  SKIPPED: not an 8.3 name, or too deep"; $failed++; continue }
        if ($f.Name -eq '_BOOT_P2.BIX') { continue }
        $dir = $path.Substring(0, $path.LastIndexOf('/')); if (-not $dir) { $dir = '/' }
        if ($dir -ne $now) {
            $r = Send-Command ($(if ($Check) { 'CD ' } else { 'MKCD ' }) + $dir) 20000
            if ($r -ne 'OK') { Write-Host "$path  $(if ($Check) { 'new' } else { "FAILED: $r"; $failed++ })"; $now = ''; continue }
            $now = $dir
        }
        $md5 = (Get-FileHash $f.FullName -Algorithm MD5).Hash.ToLower()
        $r = Send-Command "MD5 $($f.Name)" 120000
        if ($r -like "OK $md5 *") { Write-Host "$path  the same"; continue }
        if ($Check) { Write-Host "$path  $(if ($r -like 'OK *') { 'different' } else { "new ($r)" })"; continue }
        $data = [IO.File]::ReadAllBytes($f.FullName)
        $r = Send-Command "PUT $($f.Name) $($data.Length) $md5" 20000
        if ($r -eq 'READY') {
            for ($o = 0; $o -lt $data.Length; $o += $Chunk) {
                $sp.Write($data, $o, [Math]::Min($Chunk, $data.Length - $o))
                $r = Read-Reply 15000
                if ($r -ne 'K') { break }
            }
            if ($data.Length -eq 0 -or $r -eq 'K') { $r = Read-Reply 120000 }
        }
        if ($r -eq "OK $md5") { Write-Host "$path  written, $($data.Length) bytes" } else { Write-Host "$path  FAILED: $r"; $failed++ }
    }
    [void](Send-Command 'BYE' 10000)
}
finally { $sp.Close() }
if ($failed) { throw "$failed file(s) not written" }
