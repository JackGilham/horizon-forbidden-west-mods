param(
    [Parameter(Mandatory)] [string] $GameDirectory,
    [Parameter(Mandatory)] [string] $OdradekRuntime,
    [Parameter(Mandatory)] [string] $ScratchDirectory,
    [Parameter(Mandatory)] [string] $VariantCache,
    [string] $Output = (Join-Path $PSScriptRoot '..\Catalogue.h')
)

$ErrorActionPreference = 'Stop'
# Use a JDK 25 or 26 javac, the Odradek Java 25 runtime, and Python 3.
# VariantCache is the reconstructed variant cache directory, or 'stock' to
# generate a retail-only control in a separately specified output file.
if ($VariantCache -eq 'stock' -and
    [IO.Path]::GetFullPath($Output) -eq [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\Catalogue.h'))) {
    throw 'Supply a separate -Output file for a stock-only control.'
}
$modules = @('--add-modules=odradek.game.hfw',
             '--add-exports=odradek.game.hfw/sh.adelessfox.odradek.game.hfw.rtti=ALL-UNNAMED',
             '--add-exports=odradek.game.hfw/sh.adelessfox.odradek.game.hfw.rtti.data.ref=ALL-UNNAMED')
[IO.Directory]::CreateDirectory($ScratchDirectory) | Out-Null
& javac -Xlint:all -Werror --system $OdradekRuntime -source 25 -target 25 @modules -d $ScratchDirectory (Join-Path $PSScriptRoot 'ReadMachineSetups.java')
if ($LASTEXITCODE) { throw 'Catalogue reader compilation failed.' }
$index = Join-Path $ScratchDirectory 'setups.tsv'
$log = Join-Path $ScratchDirectory 'catalogue-reader.log'
& (Join-Path $OdradekRuntime 'bin/java.exe') -Xmx2g --enable-preview --enable-native-access=odradek.core --add-opens=java.base/sun.nio.ch=wtf.reversed.toolbox --add-exports=odradek.game.hfw/sh.adelessfox.odradek.game.hfw.storage=ALL-UNNAMED @modules -cp $ScratchDirectory ReadMachineSetups $GameDirectory $VariantCache $index *> $log
if ($LASTEXITCODE -or (Select-String -Quiet -Pattern '\b(WARN|ERROR)\b' -LiteralPath $log)) { throw "Catalogue extraction failed. See $log." }
& python -B -W error (Join-Path $PSScriptRoot 'catalogue.py') $index $Output
if ($LASTEXITCODE) { throw 'Catalogue validation failed.' }
