# Use -SignEngineCommand { param($File) ... } to sign the uninstaller in place.
# For remote signing, run -PrepareEngineDir first, then -SignedEngineDir with the signed file.
[CmdletBinding(DefaultParameterSetName='Unsigned')]
param(
    [Parameter(Mandatory)] [string] $SourceDir,
    [Parameter(Mandatory)] [ValidatePattern('^\d+\.\d+\.\d+$')] [string] $AppVersion,
    [string] $OutputDir = 'dist',
    [Parameter(Mandatory, ParameterSetName='Sign')] [scriptblock] $SignEngineCommand,
    [Parameter(Mandatory, ParameterSetName='Prepare')] [string] $PrepareEngineDir,
    [Parameter(Mandatory, ParameterSetName='Finish')] [string] $SignedEngineDir
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$source = (Resolve-Path -LiteralPath $SourceDir).Path
$output = (New-Item -ItemType Directory -Force -Path $OutputDir).FullName
$work = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid()))
try {
    $sha256 = '8a5a6711c3766a6e5fb74f280ba0e3551e719ce94538d901fdbd1f8f9920b3f0'
    $install = "$work\innosetup.exe"
    Invoke-WebRequest "https://github.com/jrsoftware/issrc/releases/download/is-7_1_1/innosetup-7.1.1-x64.exe" -OutFile $install
    if ((Get-FileHash $install -Algorithm SHA256).Hash -ne $sha256) { throw 'Inno Setup checksum mismatch' }
    $compiler = "$work\Inno"
    $process = Start-Process $install -ArgumentList "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /CURRENTUSER /PORTABLE=1 /DIR=`"$compiler`"" -Wait -PassThru
    if ($process.ExitCode) { throw "Inno Setup installation exited $($process.ExitCode)" }
    $iscc = Get-Item "$compiler\ISCC.exe"
    # ISCC's FileVersion resource is 0.0.0.0. Verify its bytes instead.
    if ((Get-FileHash $iscc.FullName -Algorithm SHA256).Hash -ne 'e0f9f1dc32032650c6629f6dee41eb6d20ba140e4e3c07c25d8a24f9ba781644') {
        throw 'Unexpected Inno Setup 7.1.1 compiler'
    }
    $options = @("/DSourceDir=$source", "/DAppVersion=$AppVersion", "/O$output")
    $script = "$PSScriptRoot\nounn.iss"
    if ($SignEngineCommand -or $PrepareEngineDir) {
        if ($SignEngineCommand) { $PrepareEngineDir = "$work\engine" }
        $engine = (New-Item -ItemType Directory -Path $PrepareEngineDir).FullName
        # Without a SignTool, ISCC stops after writing the unsigned engine.
        & $iscc.FullName @options "/DSignedEngineDir=$engine" $script
        $files = @(Get-ChildItem "$engine\uninst-*.e64" -File)
        if ($files.Count -ne 1) { throw 'Expected one Inno Setup uninstaller' }
        # SignPath and the Windows signature provider expect a PE filename.
        $unsigned = Rename-Item $files[0].FullName -NewName "$($files[0].Name).exe" -PassThru
        if ((Get-AuthenticodeSignature $unsigned.FullName).Status -ne 'NotSigned') {
            throw 'Expected an unsigned Inno Setup uninstaller'
        }
        if (!$SignEngineCommand) {
            $global:LASTEXITCODE = 0
            return
        }
        & $SignEngineCommand $unsigned.FullName
        $SignedEngineDir = $engine
    }
    if ($SignedEngineDir) {
        $engine = (Resolve-Path -LiteralPath $SignedEngineDir).Path
        $files = @(Get-ChildItem "$engine\uninst-*.e64.exe" -File)
        if ($files.Count -ne 1 -or (Get-AuthenticodeSignature $files[0].FullName).Status -ne 'Valid') {
            throw 'Expected one signed Inno Setup uninstaller'
        }
        Copy-Item $files[0].FullName (Join-Path $work $files[0].BaseName)
        $options += "/DSignedEngineDir=$work"
    }
    & $iscc.FullName @options $script
    if ($LASTEXITCODE) { throw "ISCC exited $LASTEXITCODE" }
    Get-Item "$output\nounn-$AppVersion-windows-x64-setup.exe"
} finally {
    Remove-Item -Recurse -Force -LiteralPath $work.FullName
}
