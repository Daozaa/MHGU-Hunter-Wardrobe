# Windows PowerShell 5.1 or PowerShell 7. Run from the extracted package.
param([string]$GameDir)
$ErrorActionPreference = 'Stop'
if (-not $GameDir) {
    if (Test-Path -LiteralPath (Join-Path $PSScriptRoot 'mhguxx-relink.exe')) {
        $GameDir = $PSScriptRoot
    } else {
        Add-Type -AssemblyName System.Windows.Forms
        $picker = New-Object System.Windows.Forms.FolderBrowserDialog
        $picker.Description = 'Select the folder containing mhguxx-relink.exe'
        if ($picker.ShowDialog() -ne 'OK') {return}
        $GameDir = $picker.SelectedPath
    }
}
$GameDir = (Resolve-Path -LiteralPath $GameDir).Path
$exe = Join-Path $GameDir 'mhguxx-relink.exe'
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {throw 'mhguxx-relink.exe not found.'}
if (Get-Process -Name 'mhguxx-relink' -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $exe}) {
    throw 'Close MHGUXX-Relink and try again.'
}
$src = Join-Path $PSScriptRoot 'runtime_mods\hunter-wardrobe'
if (-not (Test-Path -LiteralPath (Join-Path $src 'hunter_wardrobe.dll'))) {throw 'Extract the full zip first.'}
$runtime = Join-Path $GameDir 'runtime_mods'
$dest = Join-Path $runtime 'hunter-wardrobe'
$list = Join-Path $runtime 'enabled.txt'
$utf8 = New-Object System.Text.UTF8Encoding($false,$true)
$before = if (Test-Path -LiteralPath $list) {[IO.File]::ReadAllText($list,$utf8)} else {''}
$after = $before
if ($before -cnotmatch '(?m)^[ \t]*hunter-wardrobe[ \t]*(?:[#;].*)?\r?$') {
    if ($after.Length -and -not $after.EndsWith([char]10)) { $after += [Environment]::NewLine }
    $after += 'hunter-wardrobe' + [Environment]::NewLine
}
[IO.Directory]::CreateDirectory((Join-Path $dest 'mods')) | Out-Null
if ((Resolve-Path -LiteralPath $src).Path -ne (Resolve-Path -LiteralPath $dest).Path) {
    $files = @('mod.ini','hunter_wardrobe.dll')
    if (Test-Path -LiteralPath (Join-Path $src 'libhunter_wardrobe.so') -PathType Leaf) { $files += 'libhunter_wardrobe.so' }
    foreach ($rel in $files) {
        $to = Join-Path $dest $rel
        if (Test-Path -LiteralPath $to) {
            Copy-Item -LiteralPath $to -Destination ($to+'.'+[DateTime]::UtcNow.Ticks+'.bak')
        }
        Copy-Item -LiteralPath (Join-Path $src $rel) -Destination $to -Force
    }
}
# Import existing preferences only on first install. Never write to savedata.
$config = Join-Path $dest 'data'
[IO.Directory]::CreateDirectory($config) | Out-Null
$names = @('hunter_wardrobe_a.bin','hunter_wardrobe_b.bin')
if (!(Test-Path -LiteralPath (Join-Path $config $names[0])) -and !(Test-Path -LiteralPath (Join-Path $config $names[1]))) {
    $roots = @((Join-Path $GameDir 'save\save_0'),(Join-Path $env:APPDATA 'MHGUXX-Relink\save\save_0'),(Join-Path $env:APPDATA 'MHGURecomp\save\save_0'))
    foreach ($root in $roots) {
        $imported = $false
        foreach ($name in $names) {
            $source = Join-Path $root $name
            if ((Test-Path -LiteralPath $source -PathType Leaf) -and (Get-Item -LiteralPath $source).Length -in 100,924,8160) {
                Copy-Item -LiteralPath $source -Destination (Join-Path $config $name)
                $imported = $true
            }
        }
        if ($imported) { break }
    }
}
if ($after -ne $before) {
    $temp = Join-Path $runtime ([IO.Path]::GetRandomFileName())
    [IO.File]::WriteAllText($temp,$after,$utf8)
    if (Test-Path -LiteralPath $list) {
        [IO.File]::Replace($temp,$list,($list+'.'+[DateTime]::UtcNow.Ticks+'.bak'))
    } else {[IO.File]::Move($temp,$list)}
}
Write-Host "Hunter Wardrobe installed at $dest"
Write-Host 'In game: + > Options > Mod Options > Hunter Wardrobe. Also available in F1 > Mods.'
Write-Host 'Disable any old Hunter Wardrobe NROs before playing.'

