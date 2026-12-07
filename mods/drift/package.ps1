param([string]$ModTool = 'RecompModTool', [string]$Clang = 'clang', [string]$Linker = 'ld.lld', [string]$HostCC = 'gcc')
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force build | Out-Null
    & python embed_sounds.py
    if ($LASTEXITCODE) { throw 'Drift sound embedding failed' }
    $sdk = '../../lib/sk2-decomp'
    & $Clang -target mips -mips2 -mabi=32 -O2 -G0 -mno-abicalls -mno-odd-spreg -mno-check-zero-division -ffreestanding -fno-pic -ffunction-sections -DM2CTX -D_LANGUAGE_C -DF3DEX_GBI_2 "-I$sdk/include" "-I$sdk/lib/ultralib/include" "-I$sdk/lib/ultralib/include/PR" -c drift.c -o build/mod.o
    if ($LASTEXITCODE) { throw 'Drift compilation failed' }
    & $Linker -flavor gnu -T ../spectator/mod.ld --emit-relocs --unresolved-symbols=ignore-all --gc-sections -e 0 build/mod.o -o build/mod.elf
    if ($LASTEXITCODE) { throw 'Drift link failed' }
    $previous = $env:PSModulePath
    try {
        $env:PSModulePath = "$env:windir/System32/WindowsPowerShell/v1.0/Modules"
        & $ModTool mod.toml build
        if ($LASTEXITCODE) { throw 'Drift mod packaging failed' }
    } finally { $env:PSModulePath = $previous }
    & $HostCC -shared -O2 -s -Wall -I../../lib/N64ModernRuntime/N64Recomp/include controller.c -lSDL2 -o build/drift_controller.dll
    if ($LASTEXITCODE) { throw 'Windows bumper helper build failed' }
    Compress-Archive -Force -Path build/snowboardkids2_drift.nrm,build/drift_controller.dll -DestinationPath build/snowboardkids2_drift.zip
} finally { Pop-Location }
