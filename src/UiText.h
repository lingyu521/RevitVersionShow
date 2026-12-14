#pragma once

#ifdef VIEWER_ENGLISH
#define VIEWER_TITLE "RVT Version Viewer"
#define VIEWER_ABOUT_TITLE "About RVT Version Viewer"
#define VIEWER_FONT "Segoe UI"
#define VIEWER_VERSION_LABEL "Version"
#define VIEWER_AUTHOR_LABEL "Author"
#define VIEWER_COPYRIGHT_LABEL "Copyright"
#define VIEWER_SUPPORT_LABEL "Supported versions"
#define VIEWER_SUPPORT_RANGE "Revit 2014–2027 (14 annual versions)"
#define VIEWER_LICENSE_LABEL "MIT License"
#define VIEWER_CLOSE_LABEL "Close"
#define VIEWER_VERSION_BLOCK "040904B0"
#define VIEWER_LANGUAGE_ID 0x0409
#define VIEWER_EXECUTABLE_NAME "RevitVersionShow-en-US.exe"
#else
#define VIEWER_TITLE "RVT 版本查看器"
#define VIEWER_ABOUT_TITLE "关于 RVT 版本查看器"
#define VIEWER_FONT "Microsoft YaHei UI"
#define VIEWER_VERSION_LABEL "版本"
#define VIEWER_AUTHOR_LABEL "作者"
#define VIEWER_COPYRIGHT_LABEL "版权"
#define VIEWER_SUPPORT_LABEL "支持版本"
#define VIEWER_SUPPORT_RANGE "Revit 2014–2027（14 个年度版本）"
#define VIEWER_LICENSE_LABEL "MIT 许可协议"
#define VIEWER_CLOSE_LABEL "关闭"
#define VIEWER_VERSION_BLOCK "080404B0"
#define VIEWER_LANGUAGE_ID 0x0804
#define VIEWER_EXECUTABLE_NAME "RevitVersionShow.exe"
#endif

#ifndef RC_INVOKED
namespace ui {

inline constexpr wchar_t title[] = L"" VIEWER_TITLE;
inline constexpr wchar_t font[] = L"" VIEWER_FONT;
inline constexpr wchar_t buildColumn[] = L"Build";

#ifdef VIEWER_ENGLISH
inline constexpr wchar_t selectFiles[] = L"Select files";
inline constexpr wchar_t copyResults[] = L"Copy results";
inline constexpr wchar_t clearList[] = L"Clear list";
inline constexpr wchar_t about[] = L"About";
inline constexpr wchar_t listName[] = L"RVT files and saved versions";
inline constexpr wchar_t dropPrompt[] = L"Drop RVT files here";
inline constexpr wchar_t fileNameColumn[] = L"File name";
inline constexpr wchar_t pathColumn[] = L"Path";
inline constexpr wchar_t versionColumn[] = L"Saved version";
inline constexpr wchar_t statusColumn[] = L"Status";
inline constexpr wchar_t selectDialog[] = L"Select RVT files";
inline constexpr wchar_t fileFilter[] = L"Revit projects (*.rvt)";
inline constexpr wchar_t pending[] = L"Pending";
inline constexpr wchar_t reading[] = L"Reading  ";
inline constexpr wchar_t oneFile[] = L" file";
inline constexpr wchar_t files[] = L" files";
inline constexpr wchar_t recognizedCount[] = L" recognized";
inline constexpr wchar_t unrecognizedCount[] = L" unrecognized";
inline constexpr wchar_t copied[] = L"Selected results copied";
inline constexpr wchar_t copyFailed[] = L"Clipboard unavailable. Try again.";
inline constexpr wchar_t licenseFailed[] = L"Unable to read the built-in license.";
inline constexpr wchar_t aboutFailed[] = L"Unable to open the About window";
inline constexpr wchar_t dialogFailed[] = L"Unable to open the file picker";
inline constexpr wchar_t selectionFailed[] = L"Unable to read the selected files";
inline constexpr wchar_t startFailed[] = L"Unable to open RVT Version Viewer.";
inline constexpr wchar_t recognized[] = L"Recognized";
inline constexpr wchar_t unknownVersion[] = L"Version unknown";
inline constexpr wchar_t wrongExtension[] = L"RVT files only";
inline constexpr wchar_t invalidFile[] = L"Invalid RVT file";
inline constexpr wchar_t damagedFile[] = L"Damaged/incomplete";
inline constexpr wchar_t fileInUse[] = L"File in use";
inline constexpr wchar_t accessDenied[] = L"Access denied";
inline constexpr wchar_t fileNotFound[] = L"File not found";
inline constexpr wchar_t readError[] = L"Read failed";
#else
inline constexpr wchar_t selectFiles[] = L"选择文件";
inline constexpr wchar_t copyResults[] = L"复制结果";
inline constexpr wchar_t clearList[] = L"清空列表";
inline constexpr wchar_t about[] = L"关于";
inline constexpr wchar_t listName[] = L"RVT 文件及保存版本";
inline constexpr wchar_t dropPrompt[] = L"将 RVT 文件拖到这里";
inline constexpr wchar_t fileNameColumn[] = L"文件名";
inline constexpr wchar_t pathColumn[] = L"路径";
inline constexpr wchar_t versionColumn[] = L"保存版本";
inline constexpr wchar_t statusColumn[] = L"状态";
inline constexpr wchar_t selectDialog[] = L"选择 RVT 文件";
inline constexpr wchar_t fileFilter[] = L"Revit 项目 (*.rvt)";
inline constexpr wchar_t pending[] = L"等待读取";
inline constexpr wchar_t reading[] = L"正在读取  ";
inline constexpr wchar_t oneFile[] = L" 个文件";
inline constexpr wchar_t files[] = L" 个文件";
inline constexpr wchar_t recognizedCount[] = L" 个已识别";
inline constexpr wchar_t unrecognizedCount[] = L" 个未识别";
inline constexpr wchar_t copied[] = L"已复制所选结果";
inline constexpr wchar_t copyFailed[] = L"无法写入剪贴板，请重试";
inline constexpr wchar_t licenseFailed[] = L"无法读取内置许可文本。";
inline constexpr wchar_t aboutFailed[] = L"无法打开关于窗口";
inline constexpr wchar_t dialogFailed[] = L"无法打开文件选择窗口";
inline constexpr wchar_t selectionFailed[] = L"无法读取所选文件";
inline constexpr wchar_t startFailed[] = L"无法打开 RVT 版本查看器。";
inline constexpr wchar_t recognized[] = L"已识别";
inline constexpr wchar_t unknownVersion[] = L"无法确认版本";
inline constexpr wchar_t wrongExtension[] = L"仅支持 RVT";
inline constexpr wchar_t invalidFile[] = L"无效 RVT 文件";
inline constexpr wchar_t damagedFile[] = L"文件损坏或不完整";
inline constexpr wchar_t fileInUse[] = L"文件被占用";
inline constexpr wchar_t accessDenied[] = L"无读取权限";
inline constexpr wchar_t fileNotFound[] = L"文件不存在";
inline constexpr wchar_t readError[] = L"读取失败";
#endif

} // namespace ui
#endif
