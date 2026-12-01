param([string]$ModTool = 'RecompModTool', [string]$Clang = 'clang', [string]$Linker = 'ld.lld')
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force build | Out-Null
    & $Clang -target mips -mips2 -mabi=32 -O2 -G0 -mno-abicalls -mno-odd-spreg -mno-check-zero-division -ffreestanding -fno-pic -ffunction-sections -Wall -Wextra -c spectator.c -o build/mod.o
    if ($LASTEXITCODE) { throw 'Spectator compilation failed' }
    & $Linker -flavor gnu -T mod.ld --emit-relocs --unresolved-symbols=ignore-all --gc-sections -e 0 build/mod.o -o build/mod.elf
    if ($LASTEXITCODE) { throw 'Spectator link failed' }
    $modulePath = $env:PSModulePath
    try {
        # RecompModTool invokes Windows PowerShell to zip the package, even from pwsh.
        $env:PSModulePath = "$env:windir/System32/WindowsPowerShell/v1.0/Modules"
        & $ModTool mod.toml build
    } finally { $env:PSModulePath = $modulePath }
    if ($LASTEXITCODE) { throw 'Spectator packaging failed' }
} finally { Pop-Location }
