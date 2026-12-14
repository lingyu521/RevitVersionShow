# RVT Version Viewer

[简体中文](README.md)

RVT Version Viewer reads the Revit release and build recorded in an RVT project's file metadata. It runs offline as a standalone Windows x64 executable and opens models in read-only mode.

## Download

[English EXE](https://github.com/lingyu521/RevitVersionShow/releases/latest/download/RevitVersionShow-en-US-win-x64.exe) · [Simplified Chinese EXE](https://github.com/lingyu521/RevitVersionShow/releases/latest/download/RevitVersionShow-zh-CN-win-x64.exe) · [Release notes and SHA-256 checksums](https://github.com/lingyu521/RevitVersionShow/releases/latest)

Double-click the downloaded EXE. Drop one or more RVT files into the window or choose **Select files** (Ctrl+O). Select rows and choose **Copy results** (Ctrl+C) to copy their file names, saved versions, builds, and statuses. The build column displays an em dash when an exact build identifier is unavailable.

The viewer recognizes RVT files saved in Revit 2014–2027. Testing covered two original Autodesk project files for each annual version. The desktop app was tested on Windows 11 25H2 x64. Windows 10 22H2 x64 is a build target and has yet to be tested on a physical machine.

**About** shows the version, author, copyright, and full MIT license. The project was authored by 王凌宇 (Lingyu Wang). [License](LICENSE)

## Build and test

Install the MSVC x64 build tools and a Windows SDK through Visual Studio. Run these commands from the project folder.

```bat
scripts\build.cmd zh-CN
scripts\build.cmd en-US
```

The builds produce `build\RevitVersionShow.exe` and `build\RevitVersionShow-en-US.exe`, respectively.

PowerShell 7.3 or later can fetch and verify the official Autodesk samples, then run the same executables against the full version range and representative error cases.

```powershell
.\tests\Get-Samples.ps1
.\tests\Test-Viewer.ps1 -Executable .\build\RevitVersionShow.exe -Language zh-CN
.\tests\Test-Viewer.ps1 -Executable .\build\RevitVersionShow-en-US.exe -Language en-US
```
