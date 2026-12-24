Invoke-WebRequest -OutFile ninja.zip https://github.com/ninja-build/ninja/releases/download/v1.12.1/ninja-win.zip
Invoke-WebRequest -OutFile ccache.zip https://github.com/ccache/ccache/releases/download/v4.10.2/ccache-4.10.2-windows-x86_64.zip
# (each download checked against the hash it had when it was pinned)
if ((Get-FileHash ninja.zip -Algorithm SHA256).Hash -ne "F550FEC705B6D6FF58F2DB3C374C2277A37691678D6ABA463ADCBB129108467A") { throw "ninja.zip: unexpected SHA-256" }
if ((Get-FileHash ccache.zip -Algorithm SHA256).Hash -ne "6252F081876A9A9F700FAE13A5AEC5D0D486B28261D7F1F72AC11C7AD9DF4DA9") { throw "ccache.zip: unexpected SHA-256" }
Expand-Archive ninja.zip -DestinationPath "$env:RUNNER_TEMP\tools"
Expand-Archive ccache.zip -DestinationPath $env:RUNNER_TEMP
Copy-Item "$env:RUNNER_TEMP\ccache-4.10.2-windows-x86_64\ccache.exe" "$env:RUNNER_TEMP\tools"
Remove-Item ninja.zip, ccache.zip
"$env:RUNNER_TEMP\tools" | Out-File -Append -Encoding utf8 $env:GITHUB_PATH
# clang 22, as the Linux jobs have it from apt.llvm.org: the image's
# LLVM (20) is older than the STL of Visual Studio 18 (MSVC 14.52)
# accepts (error STL1000), and the committed profiles need 22
$ProgressPreference = "SilentlyContinue"
Invoke-WebRequest -OutFile llvm.exe https://github.com/llvm/llvm-project/releases/download/llvmorg-22.1.8/LLVM-22.1.8-win64.exe
if ((Get-FileHash llvm.exe -Algorithm SHA256).Hash -ne "16E5709785FEF73C854646241C4A92C5CD574318D1B33C63330DD7721903E55C") { throw "llvm.exe: unexpected SHA-256" }
Start-Process -Wait -FilePath .\llvm.exe -ArgumentList "/S", "/D=$env:RUNNER_TEMP\llvm"
Remove-Item llvm.exe
& "$env:RUNNER_TEMP\llvm\bin\clang.exe" --version
if ($LASTEXITCODE -ne 0) { throw "clang 22 did not install" }
"$env:RUNNER_TEMP\llvm\bin" | Out-File -Append -Encoding utf8 $env:GITHUB_PATH
