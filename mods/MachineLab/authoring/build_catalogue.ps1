param(
    [Parameter(Mandatory)] [string] $GameDirectory,
    [Parameter(Mandatory)] [string] $OdradekRuntime,
    [Parameter(Mandatory)] [string] $ScratchDirectory,
    [Parameter(Mandatory, ParameterSetName='Machines')] [string] $VariantCache,
    [Parameter(ParameterSetName='Machines')] [switch] $Parts,
    [Parameter(Mandatory, ParameterSetName='Materials')] [switch] $Materials,
    [string] $Output
)

$ErrorActionPreference = 'Stop'
# Use a JDK 25 or 26 javac, the Odradek Java 25 runtime, and Python 3.
# VariantCache is the reconstructed variant cache directory, or 'stock' to
# generate a retail-only control in a separately specified output file.
if ($Parts -and $VariantCache -eq 'stock') { throw 'Part generation requires the six-variant cache.' }
if ($Parts -and !$Output) { $Output = Join-Path $PSScriptRoot '..\PartCatalogue.h' }
if (!$Output) {
    $Output = Join-Path $PSScriptRoot $(if ($Materials) { '..\MaterialCatalogue.h' } else { '..\Catalogue.h' })
}
if ($VariantCache -eq 'stock' -and
    [IO.Path]::GetFullPath($Output) -eq [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\Catalogue.h'))) {
    throw 'Supply a separate -Output file for a stock-only control.'
}
$modules = @('--add-modules=odradek.game.hfw',
             '--add-exports=odradek.game.hfw/sh.adelessfox.odradek.game.hfw.storage=ALL-UNNAMED',
             '--add-exports=odradek.game.hfw/sh.adelessfox.odradek.game.hfw.rtti=ALL-UNNAMED',
             '--add-exports=odradek.game.hfw/sh.adelessfox.odradek.game.hfw.rtti.data.ref=ALL-UNNAMED')
[IO.Directory]::CreateDirectory($ScratchDirectory) | Out-Null
$sources = @((Join-Path $PSScriptRoot 'ReadMachineSetups.java'))
if ($Materials) { $sources += (Join-Path $PSScriptRoot 'ReadMaterials.java') }
if ($Parts) {
    $sources += (Join-Path $PSScriptRoot 'ReadParts.java')
    $sources += (Join-Path $PSScriptRoot 'ReadLoadouts.java')
}
& javac -Xlint:all -Werror --system $OdradekRuntime -source 25 -target 25 @modules -d $ScratchDirectory @sources
if ($LASTEXITCODE) { throw 'Catalogue reader compilation failed.' }
if ($Parts) {
    $targets = Join-Path $ScratchDirectory 'part-setups.txt'
    $index = Join-Path $ScratchDirectory 'parts.tsv'
    & python -B -W error (Join-Path $PSScriptRoot 'parts.py') $targets
    if ($LASTEXITCODE) { throw 'Part target generation failed.' }
    $reader = @('ReadParts', $GameDirectory, $VariantCache, $index, $targets)
} elseif ($Materials) {
    $index = Join-Path $ScratchDirectory 'materials.tsv'
    $reader = @('ReadMaterials', $GameDirectory, $index)
    $generator = 'materials.py'
} else {
    $index = Join-Path $ScratchDirectory 'setups.tsv'
    $reader = @('ReadMachineSetups', $GameDirectory, $VariantCache, $index)
    $generator = 'catalogue.py'
}
$log = "$index.log"
& (Join-Path $OdradekRuntime 'bin/java.exe') -Xmx2g --enable-preview --enable-native-access=odradek.core --add-opens=java.base/sun.nio.ch=wtf.reversed.toolbox @modules -cp $ScratchDirectory @reader *> $log
if ($LASTEXITCODE -or (Select-String -Quiet -Pattern '\b(WARN|ERROR)\b' -LiteralPath $log)) { throw "Catalogue extraction failed. See $log." }
if ($Parts) {
    $data = Join-Path $ScratchDirectory 'loadouts.tsv'
    $log = "$data.log"
    & (Join-Path $OdradekRuntime 'bin/java.exe') -Xmx2g --enable-preview --enable-native-access=odradek.core --add-opens=java.base/sun.nio.ch=wtf.reversed.toolbox @modules -cp $ScratchDirectory ReadLoadouts $GameDirectory $VariantCache $data $targets *> $log
    if ($LASTEXITCODE -or (Select-String -Quiet -Pattern '\b(WARN|ERROR)\b' -LiteralPath $log)) { throw "Loadout extraction failed. See $log." }
    $profiles = Join-Path (Split-Path -Parent ([IO.Path]::GetFullPath($Output))) 'LoadoutCatalogue.h'
    & python -B -W error (Join-Path $PSScriptRoot 'loadouts.py') $index $data $profiles
    if ($LASTEXITCODE) { throw 'Loadout validation failed.' }
    & python -B -W error (Join-Path $PSScriptRoot 'parts.py') $Output --index $index
} else {
    & python -B -W error (Join-Path $PSScriptRoot $generator) $index $Output
}
if ($LASTEXITCODE) { throw 'Catalogue validation failed.' }
