param([string]$QtRoot=$env:QT_ROOT,[string]$Release="build/p1-release")
$ErrorActionPreference="Stop"
if(!(Test-Path "$Release/ad-scale-system.exe")){throw "Build Release first"}
if(!(Select-String "$Release/CMakeCache.txt" -Pattern '^AD_SCALE_BUILD_TESTS:BOOL=OFF$')){throw "Tests must be OFF"}
$dest=New-Item -ItemType Directory -Path ("build/package-"+[guid]::NewGuid().ToString("N").Substring(0,8))
$stage=New-Item -ItemType Directory -Path "$dest/app"
Copy-Item "$Release/ad-scale-system.exe" $stage
Copy-Item docs/manual.md $stage
$env:PATH="$QtRoot/Tools/mingw1310_64/bin;$QtRoot/6.12.0/mingw_64/bin;$env:PATH"
& "$QtRoot/6.12.0/mingw_64/bin/windeployqt.exe" --release --compiler-runtime --no-translations --no-opengl-sw --no-system-d3d-compiler "$stage/ad-scale-system.exe"
if($LASTEXITCODE){throw "Qt deployment failed"}
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($stage.FullName,"$dest/app.zip")
& "$env:WINDIR/Microsoft.NET/Framework64/v4.0.30319/csc.exe" /nologo /target:winexe /platform:x64 /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll /r:Microsoft.CSharp.dll "/resource:$dest/app.zip,package.zip" "/out:$dest/AD-Setup.exe" "$PSScriptRoot\Setup.cs"
if($LASTEXITCODE){throw "Installer compilation failed"}
$check=Start-Process -FilePath "$dest/AD-Setup.exe" -ArgumentList "--verify" -WorkingDirectory $dest.FullName -WindowStyle Hidden -Wait -PassThru
if($check.ExitCode){throw "Isolated startup verification failed"}
Copy-Item "$dest/AD-Setup.exe" build/AD-Setup.exe
Write-Output "PASS: build/AD-Setup.exe"
