# Puts the MSVC x64 tools on the path of the later steps of a GitHub job.
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object {
  if ($_ -match '^(INCLUDE|LIB|LIBPATH|PATH|VCToolsInstallDir|VCToolsRedistDir|WindowsSdkDir|WindowsSDKVersion)=(.+)$') {
    "$($Matches[1])=$($Matches[2])" >> $env:GITHUB_ENV
  }
}
