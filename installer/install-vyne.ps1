param([string]$Folder, [switch]$Uninstall, [switch]$NoPrompt)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$vise = Join-Path $here 'vise'
$from = Join-Path $here 'plugins'
if (-not $Folder) { $Folder = $env:VYNE_FOLDER }
$ask = -not $NoPrompt -and -not [Console]::IsInputRedirected

function Stop-Install([string]$text) { Write-Host ''; Write-Host $text -ForegroundColor Yellow; exit 1 }
function Get-Hash([string]$path) { if ([IO.File]::Exists($path)) { (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash } }
function Test-Emulator([string]$dir) {
    $dir -and [IO.Directory]::Exists($dir) -and @(Get-ChildItem -LiteralPath $dir -File -Filter '*.exe' | Where-Object { $_.Name -ne 'game_scarlett_master.exe' }).Count
}
function Find-Lmb([string]$path) {
    $dir = "$path".Trim().Trim('"')
    if ([IO.File]::Exists($dir)) { $dir = Split-Path $dir }
    foreach ($d in $dir, $(if ($dir) { Split-Path $dir })) {
        if ($d -and [IO.File]::Exists((Join-Path $d 'larp_runtime.dll')) -and ([IO.File]::Exists((Join-Path $d 'larp-launcher.exe')) -or [IO.File]::Exists((Join-Path $d 'larp.exe')))) { return (Get-Item -LiteralPath $d).FullName }
    }
}
function Find-Warp([string]$path) {
    $dir = "$path".Trim().Trim('"')
    if ([IO.File]::Exists($dir)) { $dir = Split-Path $dir }
    foreach ($d in $dir, $(if ($dir) { Split-Path $dir })) {
        if ($d -and [IO.File]::Exists((Join-Path $d 'bin\warp_game.dll'))) {
            $data = if ($env:WARP_HOME) { $env:WARP_HOME } else { Join-Path $env:LOCALAPPDATA 'warp-hustler' }
            return (Join-Path $data 'program')
        }
        if ($d -and [IO.File]::Exists((Join-Path $d 'warp_game.dll')) -and [IO.File]::Exists((Join-Path $d 'warp-game.exe'))) { return (Get-Item -LiteralPath $d).FullName }
    }
}
function Find-Cnf([string]$path) {
    $dir = "$path".Trim().Trim('"').TrimEnd('\')
    if ([IO.File]::Exists($dir)) { $dir = Split-Path $dir }
    if (-not $dir) { return }
    foreach ($d in $dir, (Join-Path $dir 'bin')) {
        if ([IO.File]::Exists((Join-Path $d 'cnf.exe'))) { return (Get-Item -LiteralPath $d).FullName }
    }
    if ([IO.Directory]::Exists($dir)) {
        foreach ($x in Get-ChildItem -LiteralPath $dir -Directory -Force -ErrorAction SilentlyContinue) {
            $d = Join-Path $x.FullName 'bin'
            if ([IO.File]::Exists((Join-Path $d 'cnf.exe'))) { return $d }
        }
    }
}
function Select-Cnf {
    $tops = @($here, (Split-Path $here), (Get-Location).Path, (Join-Path $env:USERPROFILE 'Downloads'), [Environment]::GetFolderPath('Desktop'), [Environment]::GetFolderPath('MyDocuments'))
    foreach ($v in [IO.DriveInfo]::GetDrives()) {
        if ($v.DriveType -eq 'Fixed' -and $v.IsReady) { $tops += $v.Name; $tops += (Join-Path $v.Name 'Games') }
    }
    $seen = @{}
    $found = New-Object Collections.Generic.List[string]
    foreach ($t in $tops) {
        if (-not $t -or -not [IO.Directory]::Exists($t)) { continue }
        foreach ($d in @($t) + @(Get-ChildItem -LiteralPath $t -Directory -Filter '*cnf*' -ErrorAction SilentlyContinue | ForEach-Object FullName)) {
            $c = Find-Cnf $d
            if ($c -and -not $seen[$c]) { $seen[$c] = $true; $found.Add($c) }
        }
    }
    if (-not $found.Count) { return }
    Write-Host ''
    Write-Host 'cnf found:' -ForegroundColor Cyan
    for ($i = 0; $i -lt $found.Count; $i++) { Write-Host "  $($i + 1)) $($found[$i])" }
    $n = 0
    $reply = Read-Host 'Type its number to use it, or press Enter for your other emulators'
    if ([int]::TryParse("$reply".Trim(), [ref]$n) -and $n -ge 1 -and $n -le $found.Count) { $found[$n - 1] }
}
function Find-Vise([string]$dir) {
    if ([IO.File]::Exists((Join-Path $dir 'vise_core.dll')) -and [IO.File]::Exists((Join-Path $dir 'xinput1_4.dll'))) { $dir }
}
function Find-Emulator([string]$path, [string]$mode) {
    $text = [IO.File]::ReadAllText((Join-Path $vise 'Install-VISE.cmd'))
    $a = $text.IndexOf('#__VISE_PS_START__')
    $z = $text.IndexOf('# Entry Point: CLI Mode')
    if ($a -lt 0 -or $z -lt $a) { throw 'vise\Install-VISE.cmd is not the one that came with VYNE.' }
    $env:VISE_BUNDLE_DIR = $here
    $picked = & {
        param($code, $path, $mode)
        . ([scriptblock]::Create($code))
        if ($path) { Resolve-ExplicitTargetPath -RawPath $path -Mode $mode } else { Resolve-TargetRunnerFolder -Mode $mode }
    } $text.Substring($a, $z - $a) $path $mode
    if ($picked) { @($picked)[-1].DirPath }
}
function Invoke-Vise([string]$what, [string]$dir) {
    $rest = if ($what -eq 'install') { ' --no-trainer' } else { '' }
    $p = Start-Process -FilePath (Join-Path $vise 'Install-VISE.cmd') -ArgumentList "/$what `"$dir`"$rest" -NoNewWindow -Wait -PassThru
    $p.ExitCode
}

# The NPC clothes, hair and tattoos: made here from the player's own game, nothing is downloaded (cnf)
function Get-CnfGame {
    $t = Join-Path $env:LOCALAPPDATA 'cnf\game.txt'
    if ([IO.File]::Exists($t)) {
        $exe = "$(Get-Content -LiteralPath $t -TotalCount 1 -Encoding UTF8)".Trim().Trim('"')
        if ($exe -and [IO.File]::Exists($exe)) { return (Split-Path $exe) }
    }
    if ($ask) {
        $d = "$(Read-Host 'Paste your GTA 6 folder (the one with game_scarlett_master.exe) for the NPC clothes, or press Enter to skip them')".Trim().Trim('"')
        if ($d -and [IO.File]::Exists((Join-Path $d 'game_scarlett_master.exe'))) { return $d }
    }
}
function Remove-Clothes([string]$own) {
    $rec = Join-Path $own 'clothes\made.json'
    if (-not [IO.File]::Exists($rec)) { return }
    $m = Get-Content -LiteralPath $rec -Raw -Encoding UTF8 | ConvertFrom-Json
    foreach ($x in @($m.files)) { if ((Get-Hash $x.file) -eq $x.sha256) { Remove-Item -LiteralPath $x.file -Force } }
    Remove-Item -LiteralPath $rec -Force
    foreach ($top in (Join-Path $m.game 'pack\wardrobe000'), (Join-Path $own 'clothes')) {
        if (-not [IO.Directory]::Exists($top)) { continue }
        foreach ($d in @(Get-ChildItem -LiteralPath $top -Recurse -Directory | Sort-Object { $_.FullName.Length } -Descending | ForEach-Object FullName) + $top) {
            if (-not @(Get-ChildItem -LiteralPath $d -Force).Count) { Remove-Item -LiteralPath $d }
        }
    }
    Write-Host 'The NPC clothes are removed.'
}
function Add-Clothes([string]$own) {
    $src = Join-Path $here 'clothes'
    $py = Join-Path $src 'setup\python\python.exe'
    if (-not [IO.File]::Exists($py)) { return }
    $game = Get-CnfGame
    if (-not $game) { Write-Host 'The GTA 6 folder was not found, so the NPC clothes were left out. Everything else is installed.' -ForegroundColor Yellow; return }
    $pack = Join-Path $game 'pack\wardrobe000'
    $mark = Join-Path $game 'pack\wardrobe000.vyne.txt'   # says that the pack is VYNE's: a new cnf build in a new folder may replace it
    $rec = Join-Path $own 'clothes\made.json'
    $ver = Get-Hash (Join-Path $src 'version.txt')
    if ([IO.File]::Exists($rec)) {
        $m = Get-Content -LiteralPath $rec -Raw -Encoding UTF8 | ConvertFrom-Json
        $bad = @(@($m.files) | Where-Object { -not [IO.File]::Exists($_.file) })
        if ($m.version -eq $ver -and $m.game -eq $game -and -not $bad.Count) { Write-Host 'The NPC clothes are up to date.'; return }
    }
    elseif ([IO.Directory]::Exists($pack) -and -not [IO.File]::Exists($mark)) { Write-Host "Another clothes mod is already in $pack, so it was left alone and VYNE's NPC clothes were left out." -ForegroundColor Yellow; return }
    $tmp = Join-Path ([IO.Path]::GetTempPath()) ('vyne-clothes-' + [Guid]::NewGuid().ToString('N').Substring(0, 8))
    $free = (New-Object IO.DriveInfo ([IO.Path]::GetPathRoot($tmp))).AvailableFreeSpace
    if ($free -lt 3GB) { Write-Host 'The NPC clothes need 3 GB of free space while they are being made, so they were left out.' -ForegroundColor Yellow; return }
    Write-Host ''
    Write-Host 'Finding the NPC clothes, hair and tattoos in your game. This takes a few minutes...'
    [void](New-Item -ItemType Directory $tmp)
    $log = Join-Path $own 'clothes-setup.log'
    $begun = $false
    try {
        $a = @('-I', '-B', "`"$(Join-Path $src 'setup\setup.py')`"", 'build', '--game', "`"$game`"", '--out', "`"$tmp\out`"", '--work', "`"$tmp\work`"", '--yes', '--pause-rows', ',', '--layer-row', 'off')
        $p = Start-Process -FilePath $py -ArgumentList $a -NoNewWindow -Wait -PassThru -RedirectStandardOutput $log -RedirectStandardError "$log.err"
        if ($p.ExitCode -or -not (Select-String -LiteralPath $log -Pattern 'BUILD DONE' -Quiet)) { throw "the setup stopped (code $($p.ExitCode)). Its log: $log" }
        $begun = $true
        Remove-Clothes $own
        $to = Join-Path $own 'clothes'
        $list = @(Get-ChildItem -LiteralPath "$tmp\out\pack\wardrobe000" -Recurse -File | ForEach-Object { , @($_.FullName, (Join-Path $pack $_.FullName.Substring("$tmp\out\pack\wardrobe000\".Length))) })
        $list += @(Get-ChildItem -LiteralPath "$tmp\out\mods\rpf" -Recurse -File | ForEach-Object { , @($_.FullName, (Join-Path "$to\rpf" $_.Name)) })
        $list += , @("$tmp\out\mods\WardrobeStudio_added.txt", "$to\WardrobeStudio_added.txt")
        foreach ($n in 'WardrobeStudio_outfits.txt', 'WardrobeStudio_search.txt', 'WardrobeStudioArchives.dll') { $list += , @((Join-Path $src $n), (Join-Path $to $n)) }
        $list += , @((Join-Path $src 'version.txt'), $mark)
        $files = New-Object Collections.Generic.List[object]
        foreach ($x in $list) { $files.Add([ordered]@{ file = $x[1]; sha256 = (Get-Hash $x[0]) }) }
        [void](New-Item -ItemType Directory -Force $to)
        # written first, so a copy that stops halfway can be taken out again
        [IO.File]::WriteAllText($rec, ([ordered]@{ version = $ver; game = $game; files = $files.ToArray() } | ConvertTo-Json -Depth 4))
        for ($i = 0; $i -lt $list.Count; $i++) {
            [void](New-Item -ItemType Directory -Force (Split-Path $list[$i][1]))
            Copy-Item -LiteralPath $list[$i][0] -Destination $list[$i][1] -Force
            if ((Get-Hash $list[$i][1]) -ne $files[$i].sha256) { throw "$($list[$i][1]) was not copied correctly" }
        }
        Write-Host 'The NPC clothes, hair and tattoos are in.' -ForegroundColor Green
    }
    catch {
        $why = $_.Exception.Message
        if ($begun) { try { Remove-Clothes $own } catch { } }
        $kept = [IO.File]::Exists($rec)
        Write-Host "$(if ($kept) { 'The NPC clothes were not updated, the ones you had still work' } else { 'The NPC clothes were left out' }): $why" -ForegroundColor Yellow
        Write-Host 'They need the unchanged game files of build 1.0.2.1. The rest of VYNE is installed.' -ForegroundColor Yellow
    }
    finally { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue }
}

if (-not [IO.File]::Exists((Join-Path $vise 'Install-VISE.cmd'))) { Stop-Install 'The vise folder is missing. Unzip the whole download, then run this again.' }
if (-not $Folder -and $NoPrompt) { Stop-Install 'The folder of your emulator is needed: -Folder "<folder>"' }
if (-not $Folder -and $ask) { $Folder = Select-Cnf }
$lmb = Find-Lmb $Folder
$warp = if (-not $lmb) { Find-Warp $Folder }
if ($warp) { $lmb = $warp }
$cnf = if (-not $lmb -and $Folder) { Find-Cnf $Folder }
if ($cnf) { $lmb = $cnf }
if ($lmb) { $Folder = $lmb }
else {
    if (-not $Folder) {
        Write-Host 'cnf: if it is not found, paste the folder that has launch.cmd in it.' -ForegroundColor Cyan
        Write-Host 'LMB (Larp More Better): if it is not in the list, paste the folder that has larp-launcher.exe in it.' -ForegroundColor Cyan
        Write-Host 'Warp: paste the folder that has Play.exe in it.' -ForegroundColor Cyan
    }
    $Folder = Find-Emulator $Folder $(if ($Uninstall) { 'uninstall' } else { 'install' })
    $lmb = Find-Lmb $Folder
    $warp = if (-not $lmb) { Find-Warp $Folder }
    if ($warp) { $lmb = $warp }
    $cnf = if (-not $lmb -and $Folder) { Find-Cnf $Folder }
    if ($cnf) { $lmb = $cnf }
    if ($lmb) { $Folder = $lmb }
}
if ($warp -and -not [IO.File]::Exists((Join-Path $warp 'warp-game.exe'))) { Stop-Install 'Warp is not set up yet. Start the game with it once, close it, then run this again.' }
$sub = if ($cnf) { 'vyne' } elseif ($lmb) { 'mods' } else { 'plugins' }
if (-not $Folder) { Stop-Install 'No emulator folder was picked, so nothing was changed.' }
if (-not (Test-Emulator $Folder)) { Stop-Install "There is no emulator .exe in $Folder" }
Write-Host "Emulator: $Folder"
$base = $Folder.TrimEnd('\') + '\'
$running = @(Get-Process | Where-Object { try { $_.Path -and $_.Path.StartsWith($base, 'OrdinalIgnoreCase') } catch { $false } })
if ($running) { Stop-Install "Close the game first, then run this again. Still open: $(($running.ProcessName | Select-Object -Unique) -join ', ')" }

$at = if ($lmb) { $lmb } else { Find-Vise $Folder }
if ($Uninstall) {
    $record = if ($at) { Join-Path $at "$sub\VYNE\installed.json" }
    if (-not $record -or -not [IO.File]::Exists($record)) { Stop-Install 'VYNE was not installed here by this installer.' }
    $list = Get-Content -LiteralPath $record -Raw -Encoding UTF8 | ConvertFrom-Json
    foreach ($x in @($list.files)) {
        $p = Join-Path $at $x.file
        if ((Get-Hash $p) -eq $x.sha256) { Remove-Item -LiteralPath $p -Force; Write-Host "Removed $p" }
        elseif ([IO.File]::Exists($p)) { Write-Host "Kept, it was changed: $p" }
    }
    if ($cnf) { Remove-Clothes (Join-Path $at 'vyne\VYNE'); foreach ($n in 'clothes-setup.log', 'clothes-setup.log.err') { Remove-Item -LiteralPath (Join-Path $at "vyne\VYNE\$n") -Force -ErrorAction SilentlyContinue } }
    Remove-Item -LiteralPath $record -Force
    if ($cnf) { Remove-Item -LiteralPath (Join-Path $at 'vyne\vyne-loader.log') -Force -ErrorAction SilentlyContinue }
    $own = Join-Path $at "$sub\VYNE"
    foreach ($d in @(Get-ChildItem -LiteralPath $own -Directory | ForEach-Object FullName) + $own) { if (-not @(Get-ChildItem -LiteralPath $d -Force).Count) { Remove-Item -LiteralPath $d } }
    if ($cnf) {
        $d = Join-Path $at 'vyne'
        if ([IO.Directory]::Exists($d) -and -not @(Get-ChildItem -LiteralPath $d -Force).Count) { Remove-Item -LiteralPath $d }
        $d = Join-Path $at 'VYNE-backup'
        $old = if ([IO.Directory]::Exists($d)) { Get-ChildItem -LiteralPath $d -Recurse -File -Filter 'XINPUT1_4.dll' | Sort-Object { $_.Directory.Name } | Select-Object -Last 1 }
        if ($old -and -not [IO.File]::Exists((Join-Path $at 'XINPUT1_4.dll'))) { Copy-Item -LiteralPath $old.FullName -Destination $at; Write-Host 'The XINPUT1_4.dll that was there before VYNE is back.' }
    }
    if ($list.vise -and $ask -and (Read-Host 'This installer also put VISE there. Remove VISE too? (y/N)') -match '^\s*y') { [void](Invoke-Vise 'uninstall' $at) }
    Write-Host ''
    Write-Host "VYNE is removed. Your settings stay in $sub\VYNE." -ForegroundColor Green
    exit 0
}

foreach ($f in (Join-Path $from 'VYNE.asi'), (Join-Path $from 'VYNE\shvi_core.dll'), (Join-Path $from 'VYNE\VYNE-menu.asi')) {
    if (-not [IO.File]::Exists($f)) { Stop-Install "A file is missing: $f`nUnzip the whole download, then run INSTALL-VYNE.cmd again." }
}
$added = $false
if ($cnf) {
    if (-not [IO.File]::Exists((Join-Path $here 'cnf\XINPUT1_4.dll'))) { Stop-Install "A file is missing: $(Join-Path $here 'cnf\XINPUT1_4.dll')`nUnzip the whole download, then run INSTALL-VYNE.cmd again." }
    if ([IO.File]::Exists((Join-Path $cnf 'vyne\vyne-loader.txt'))) { Stop-Install 'VYNE already runs here through vyne\vyne-loader.txt, so nothing was changed.' }
    if ([IO.File]::Exists((Join-Path $cnf 'vise_core.dll'))) { Stop-Install 'VISE is in this cnf and uses the same file (xinput1_4.dll), so nothing was changed. Take VISE out first, then run this again.' }
    Write-Host 'This is cnf: VYNE goes in its bin folder. VISE is not needed.'
}
elseif ($lmb) {
    if ([IO.File]::Exists((Join-Path $lmb 'mods\vyne-loader.txt'))) { Stop-Install 'VYNE already runs here through mods\vyne-loader.txt, so nothing was changed.' }
    Write-Host "This is $(if ($warp) { 'Warp' } else { 'LMB' }): VYNE goes in its mods folder. VISE is not needed."
}
elseif ($at) { Write-Host "VISE is already there ($at), so it stays as it is." }
else {
    Write-Host 'Installing VISE...'
    $code = Invoke-Vise 'install' $Folder
    $at = Find-Vise $Folder
    if ($code -or -not $at) { Stop-Install "VISE could not be installed (code $code), see above. VYNE was not installed." }
    $added = $true
}
$record = Join-Path $at "$sub\VYNE\installed.json"
$mine = @{}
if ([IO.File]::Exists($record)) {
    $list = Get-Content -LiteralPath $record -Raw -Encoding UTF8 | ConvertFrom-Json
    $added = $added -or $list.vise
    foreach ($x in @($list.files)) { $mine[$x.file] = $x.sha256 }
}
$back = Join-Path $at "VYNE-backup\$(Get-Date -Format 'yyyyMMdd-HHmmss')"
$done = New-Object Collections.Generic.List[object]
Write-Host ''
Write-Host 'Installing VYNE...'
try {
    $all = @(Get-ChildItem -LiteralPath $from -Recurse -File | ForEach-Object { [pscustomobject]@{ FullName = $_.FullName; Name = "$sub\" + $_.FullName.Substring($from.Length + 1) } })
    if ($cnf) { $all = @($all | Where-Object { $_.Name -ne 'vyne\VYNE.asi' }) + [pscustomobject]@{ FullName = (Join-Path $here 'cnf\XINPUT1_4.dll'); Name = 'XINPUT1_4.dll' } }
    foreach ($f in $all) {
        $name = $f.Name
        $to = Join-Path $at $name
        $new = Get-Hash $f.FullName
        $have = Get-Hash $to
        if ($have -ne $new) {
            if ($have -and $have -ne $mine[$name]) {
                $b = Join-Path $back $name
                New-Item -ItemType Directory -Force -Path (Split-Path $b) | Out-Null
                Copy-Item -LiteralPath $to -Destination $b -Force
                Write-Host "  your old one is kept in $b"
            }
            New-Item -ItemType Directory -Force -Path (Split-Path $to) | Out-Null
            Copy-Item -LiteralPath $f.FullName -Destination $to -Force
            if ((Get-Hash $to) -ne $new) { throw "$to was not copied correctly." }
        }
        $done.Add([ordered]@{ file = $name; sha256 = $new })
        Write-Host "  $to"
    }
    [IO.File]::WriteAllText($record, ([ordered]@{ vise = [bool]$added; files = $done.ToArray() } | ConvertTo-Json -Depth 4))
} catch { Stop-Install "VYNE was not fully installed: $($_.Exception.Message)`nClose the game and run this again." }
if ($cnf) { Add-Clothes (Join-Path $at 'vyne\VYNE') }
if ([IO.File]::Exists((Join-Path $at "$sub\Kerosene.asi"))) { Write-Host 'Kerosene is there too, and it also opens with F4.' -ForegroundColor Yellow }
$hooks = @('mods\ViceHook.dll', 'bin\ViceHook.dll' | ForEach-Object { Join-Path $at $_ } | Where-Object { [IO.File]::Exists($_) })
if ($hooks -and -not $lmb) { Write-Host "Another ViceHook is in $($hooks -join ', '). Move it out if the game crashes: VISE has its own." -ForegroundColor Yellow }
Write-Host ''
Write-Host 'Done. Start the game the way you always do and press F4 to open VYNE.' -ForegroundColor Green
if ($cnf) {
    if ([IO.Directory]::Exists((Join-Path $cnf 'keyboard-mouse'))) { Write-Host 'The keyboard and mouse patch is here too. It keeps working.' -ForegroundColor Green }
    Write-Host 'A new cnf build comes in a new folder: run this again for that one.' -ForegroundColor Green
}
elseif ($warp) { Write-Host 'In Warp, Play with mods has to be on (button Mods on the Play page).' -ForegroundColor Green }
elseif ($lmb) { Write-Host 'In the LMB launcher, leave Clean Session off: it starts the game without mods.' -ForegroundColor Green }
if ($cnf) { Write-Host "If the menu does not open, look at $(Join-Path $at 'vyne\vyne-loader.log') and vyne\VYNE\shvi.log" }
else { Write-Host "If the menu does not open, look at start.log and shvi.log in $(Join-Path $at "$sub\VYNE")" }
exit 0
