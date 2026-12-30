param([Parameter(Mandatory)][string]$Package,
      [string]$Core="$PSScriptRoot/build/daytona_recomp.chimeraCore")
$ErrorActionPreference='Stop'
$runner='H:\EMULADORES\chimera Nightly 2026-12-12 (414da0c9)\bin\chimera-run.exe'
$Package=(Resolve-Path -LiteralPath $Package).Path
$Core=(Resolve-Path -LiteralPath $Core).Path
$work=New-Item -ItemType Directory -Force "$PSScriptRoot/build/test-$(Get-Date -Format yyyyMMdd-HHmmss-fff)"
Push-Location $work.FullName
try {
    @('||    0,..............|','||    0,.D............|','||    0,..............|','||    0,...R..........|') | Set-Content -Encoding ascii movie.txt
    & $runner --new-project test.chimeraProject $Core --file "xbla=$Package" --movie movie.txt
    if ($LASTEXITCODE) { throw 'Falha ao criar projeto' }
    & $runner --project test.chimeraProject $Core --files (Split-Path -LiteralPath $Package) --cache-dir cache --frames 4 --dump XEX=loaded.bin --screenshot 0=first.tga --screenshot 3=last.tga *> run.log
    if ($LASTEXITCODE) { Get-Content run.log -Tail 20; throw "Falha em $work" }
    $hash=(Get-FileHash loaded.bin -Algorithm SHA1).Hash
    if ($hash -ne 'dc1542a916016138980df77bf6ae84aca94f2d58') { throw 'XEX incorreto' }
    if ((Get-FileHash first.tga).Hash -eq (Get-FileHash last.tga).Hash) { throw 'Sem resposta aos comandos' }
    Write-Output "XEX $hash OK. Capturas em $work"
} finally {
    Pop-Location
}

