# RVT 版本查看器

[English](README.en.md)

RVT 版本查看器从文件元数据读取 RVT 保存时使用的 Revit 版本和 Build。程序采用 Windows x64 单文件绿色版，可双击离线运行，只读访问模型。

## 下载

[简体中文 EXE](https://github.com/lingyu521/RevitVersionShow/releases/latest/download/RevitVersionShow-zh-CN-win-x64.exe) · [English EXE](https://github.com/lingyu521/RevitVersionShow/releases/latest/download/RevitVersionShow-en-US-win-x64.exe) · [发行记录和 SHA-256](https://github.com/lingyu521/RevitVersionShow/releases/latest)

双击下载的 EXE，将一个或多个 RVT 拖进窗口，或用 **选择文件**（Ctrl+O）多选添加。选中对应行后可点击 **复制结果**（Ctrl+C）。Build 字段缺少完整编号时显示「—」。

支持 Revit 2014–2027 的 14 个年度保存版本。每年用 Autodesk 原版建筑和结构项目各一份验证。桌面实测环境为 Windows 11 25H2 x64，Windows 10 22H2 x64 为构建目标，尚未实机验证。

点击 **关于** 可查看版本、作者、版权和许可。项目作者为王凌宇，源码采用 MIT 许可。 [许可证](LICENSE)

## 源码构建与复验

使用带 MSVC x64 工具和 Windows SDK 的 Visual Studio。在项目目录中分别构建简体中文和英文版。

```bat
scripts\build.cmd zh-CN
scripts\build.cmd en-US
```

生成的文件分别为 `build\RevitVersionShow.exe` 和 `build\RevitVersionShow-en-US.exe`。

在 PowerShell 7.3 或更新版本执行以下命令，可以从 Autodesk 获取样本并校验 SHA-256，再用同一 EXE 测试 14 个年度保存版本和异常文件。

```powershell
.\tests\Get-Samples.ps1
.\tests\Test-Viewer.ps1 -Executable .\build\RevitVersionShow.exe -Language zh-CN
.\tests\Test-Viewer.ps1 -Executable .\build\RevitVersionShow-en-US.exe -Language en-US
```
