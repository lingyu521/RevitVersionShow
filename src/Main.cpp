#include "Resource.h"
#include "RvtReader.h"
#include "UiText.h"

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <strsafe.h>
#include <uxtheme.h>
#include <wrl/client.h>

#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <optional>
#include <span>
#include <thread>
#include <utility>
#include <vector>

namespace {

using Microsoft::WRL::ComPtr;

constexpr wchar_t windowClass[] = L"RevitVersionShow.Main";
constexpr UINT resultsReady = WM_APP + 1;
constexpr UINT_PTR statusTimer = 1;
constexpr int chooseCommand = 101;
constexpr int copyCommand = 102;
constexpr int clearCommand = 103;
constexpr int selectAllCommand = 104;
constexpr int aboutCommand = 105;
constexpr int fileListId = 201;
constexpr int statusId = 202;
constexpr int minimumWidth = 690;
constexpr int minimumHeight = 370;

const wchar_t* BuildText(const rvt::Result& result) {
    return result.build.empty() ? L"—" : result.build.c_str();
}

std::wstring ResultHeader(const wchar_t* firstColumn) {
    return std::wstring(firstColumn) + L'\t' + ui::versionColumn
        + L'\t' + ui::buildColumn + L'\t' + ui::statusColumn + L"\r\n";
}

std::wstring LoadLicenseText(HINSTANCE instance) {
    const HRSRC resource = FindResourceW(instance, MAKEINTRESOURCEW(IDR_LICENSE), RT_RCDATA);
    if (!resource) {
        return {};
    }
    const auto resourceSize = SizeofResource(instance, resource);
    const HGLOBAL data = LoadResource(instance, resource);
    const auto* bytes = static_cast<const char*>(LockResource(data));
    if (!bytes || resourceSize == 0 || resourceSize > 64 * 1024) {
        return {};
    }
    const auto byteCount = static_cast<int>(resourceSize);
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, byteCount, nullptr, 0);
    if (count == 0) {
        return {};
    }
    std::wstring utf16(static_cast<std::size_t>(count), L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, byteCount, utf16.data(), count)) {
        return {};
    }
    std::wstring display;
    display.reserve(utf16.size());
    for (std::size_t index = 0; index < utf16.size(); ++index) {
        if (utf16[index] == L'\n' && (index == 0 || utf16[index - 1] != L'\r')) {
            display += L'\r';
        }
        display += utf16[index];
    }
    return display;
}

INT_PTR CALLBACK AboutDialog(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_INITDIALOG) {
        const auto instance = reinterpret_cast<HINSTANCE>(lparam);
        const auto license = LoadLicenseText(instance);
        SetDlgItemTextW(dialog, IDC_LICENSE_TEXT, license.empty() ? ui::licenseFailed : license.c_str());
        SetFocus(GetDlgItem(dialog, IDOK));
        return FALSE;
    }
    if (message == WM_COMMAND && (LOWORD(wparam) == IDOK || LOWORD(wparam) == IDCANCEL)) {
        EndDialog(dialog, LOWORD(wparam));
        return TRUE;
    }
    return FALSE;
}

struct Row {
    std::wstring path;
    std::optional<rvt::Result> result;
};

struct Job {
    int row;
    std::wstring path;
};

struct Completed {
    int row;
    rvt::Result result;
};

LRESULT CALLBACK DropReceiver(HWND control, UINT message, WPARAM wparam, LPARAM lparam,
    UINT_PTR id, DWORD_PTR owner) {
    if (message == WM_DROPFILES) {
        return SendMessageW(reinterpret_cast<HWND>(owner), message, wparam, lparam);
    }
    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(control, DropReceiver, id);
    }
    return DefSubclassProc(control, message, wparam, lparam);
}

class Viewer {
public:
    explicit Viewer(HINSTANCE instance) : instance_(instance) {}
    ~Viewer() {
        StopWorker();
        if (textFont_) {
            DeleteObject(textFont_);
        }
        if (titleFont_) {
            DeleteObject(titleFont_);
        }
        if (versionFont_) {
            DeleteObject(versionFont_);
        }
    }

    int Run(int show, std::span<wchar_t*> paths);

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT OnMessage(UINT message, WPARAM wparam, LPARAM lparam);
    bool CreateControls();
    void SetFonts();
    void Layout();
    void Paint();
    void ChooseFiles();
    void ReadDrop(HDROP drop);
    void AddFiles(std::vector<std::wstring> paths);
    void WorkerLoop();
    void ApplyResults();
    void StopWorker();
    void CopySelected();
    void Clear();
    void UpdateStatus();
    void ShowStatus(const wchar_t* message);
    LRESULT Notify(NMHDR* notification);
    int Scale(int value) const { return MulDiv(value, static_cast<int>(dpi_), 96); }

    HINSTANCE instance_;
    HWND window_ = nullptr;
    HWND title_ = nullptr;
    HWND choose_ = nullptr;
    HWND copy_ = nullptr;
    HWND clear_ = nullptr;
    HWND about_ = nullptr;
    HWND list_ = nullptr;
    HWND empty_ = nullptr;
    HWND status_ = nullptr;
    HICON icon_ = nullptr;
    HFONT textFont_ = nullptr;
    HFONT titleFont_ = nullptr;
    HFONT versionFont_ = nullptr;
    UINT dpi_ = 96;
    std::vector<Row> rows_;
    std::size_t completedCount_ = 0;
    std::size_t recognizedCount_ = 0;

    std::thread worker_;
    std::mutex queueMutex_;
    std::condition_variable workAvailable_;
    std::deque<Job> jobs_;
    std::deque<Completed> completed_;
    bool stopping_ = false;
};

int Viewer::Run(int show, std::span<wchar_t*> paths) {
    icon_ = LoadIconW(instance_, MAKEINTRESOURCEW(IDI_VIEWER));
    WNDCLASSEXW windowRegistration{};
    windowRegistration.cbSize = sizeof(windowRegistration);
    windowRegistration.lpfnWndProc = WindowProc;
    windowRegistration.hInstance = instance_;
    windowRegistration.hIcon = icon_;
    windowRegistration.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowRegistration.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    windowRegistration.lpszClassName = windowClass;
    windowRegistration.hIconSm = icon_;
    if (!RegisterClassExW(&windowRegistration)) {
        return 1;
    }

    dpi_ = GetDpiForSystem();
    const DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    RECT size{0, 0, Scale(895), Scale(530)};
    AdjustWindowRectExForDpi(&size, style, FALSE, 0, dpi_);
    if (!CreateWindowExW(0, windowClass, ui::title, style, CW_USEDEFAULT, CW_USEDEFAULT,
        size.right - size.left, size.bottom - size.top, nullptr, nullptr, instance_, this)) {
        return 1;
    }

    ShowWindow(window_, show);
    UpdateWindow(window_);
    SetFocus(choose_);
    AddFiles({paths.begin(), paths.end()});

    ACCEL shortcuts[]{
        {FVIRTKEY | FCONTROL, 'O', chooseCommand},
        {FVIRTKEY | FCONTROL, 'C', copyCommand},
        {FVIRTKEY | FCONTROL, 'A', selectAllCommand}
    };
    const HACCEL accelerators = CreateAcceleratorTableW(shortcuts, ARRAYSIZE(shortcuts));
    MSG message{};
    int outcome = 0;
    while ((outcome = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        if (TranslateAcceleratorW(window_, accelerators, &message)
            || IsDialogMessageW(window_, &message)) {
            continue;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (accelerators) {
        DestroyAcceleratorTable(accelerators);
    }
    return outcome < 0 ? 1 : static_cast<int>(message.wParam);
}

LRESULT CALLBACK Viewer::WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        const auto* creation = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        auto* viewer = static_cast<Viewer*>(creation->lpCreateParams);
        viewer->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(viewer));
    }
    auto* viewer = reinterpret_cast<Viewer*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return viewer ? viewer->OnMessage(message, wparam, lparam)
                  : DefWindowProcW(window, message, wparam, lparam);
}

bool Viewer::CreateControls() {
    const auto control = [this](DWORD extended, LPCWSTR type, LPCWSTR label, DWORD style, int id) {
        return CreateWindowExW(extended, type, label, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0,
            window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
    };
    title_ = control(0, WC_STATICW, ui::title, SS_LEFT | SS_CENTERIMAGE, -1);
    choose_ = control(0, WC_BUTTONW, ui::selectFiles, WS_TABSTOP | BS_DEFPUSHBUTTON, chooseCommand);
    copy_ = control(0, WC_BUTTONW, ui::copyResults, WS_TABSTOP | WS_DISABLED, copyCommand);
    clear_ = control(0, WC_BUTTONW, ui::clearList, WS_TABSTOP | WS_DISABLED, clearCommand);
    about_ = control(0, WC_BUTTONW, ui::about, WS_TABSTOP, aboutCommand);
    list_ = control(WS_EX_CLIENTEDGE, WC_LISTVIEWW, ui::listName,
        WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER, fileListId);
    empty_ = control(WS_EX_CLIENTEDGE, WC_STATICW, ui::dropPrompt,
        SS_CENTER | SS_CENTERIMAGE | SS_NOTIFY, -1);
    const auto initialStatus = std::wstring(L"0") + ui::files;
    status_ = control(0, WC_STATICW, initialStatus.c_str(), SS_LEFT | SS_CENTERIMAGE, statusId);

    if (!title_ || !choose_ || !copy_ || !clear_ || !about_ || !list_ || !empty_ || !status_) {
        return false;
    }

    SetWindowTheme(list_, L"Explorer", nullptr);
    ListView_SetExtendedListViewStyle(list_,
        LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP | LVS_EX_INFOTIP);
    constexpr const wchar_t* columns[]{ui::fileNameColumn, ui::versionColumn, ui::buildColumn, ui::statusColumn};
    for (int index = 0; index < ARRAYSIZE(columns); ++index) {
        LVCOLUMNW column{};
        column.mask = LVCF_TEXT | LVCF_SUBITEM;
        column.pszText = const_cast<wchar_t*>(columns[index]);
        column.iSubItem = index;
        if (ListView_InsertColumn(list_, index, &column) == -1) {
            return false;
        }
    }
    SetFonts();
    ShowWindow(list_, SW_HIDE);
    DragAcceptFiles(window_, TRUE);
    for (const HWND target : {list_, empty_}) {
        SetWindowSubclass(target, DropReceiver, 1, reinterpret_cast<DWORD_PTR>(window_));
        DragAcceptFiles(target, TRUE);
    }
    worker_ = std::thread(&Viewer::WorkerLoop, this);
    return true;
}

void Viewer::SetFonts() {
    NONCLIENTMETRICSW metrics{sizeof(metrics)};
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi_);
    LOGFONTW description = metrics.lfMessageFont;
    description.lfHeight = -Scale(15);
    description.lfWeight = FW_NORMAL;
    wcscpy_s(description.lfFaceName, ui::font);
    const HFONT text = CreateFontIndirectW(&description);
    description.lfWeight = FW_BOLD;
    const HFONT version = CreateFontIndirectW(&description);
    description.lfHeight = -Scale(25);
    const HFONT title = CreateFontIndirectW(&description);
    for (const HWND control : {choose_, copy_, clear_, about_, list_, empty_, status_}) {
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(text), TRUE);
    }
    SendMessageW(title_, WM_SETFONT, reinterpret_cast<WPARAM>(title), TRUE);
    if (textFont_) {
        DeleteObject(textFont_);
    }
    if (titleFont_) {
        DeleteObject(titleFont_);
    }
    if (versionFont_) {
        DeleteObject(versionFont_);
    }
    textFont_ = text;
    titleFont_ = title;
    versionFont_ = version;
}

void Viewer::Layout() {
    if (!list_) {
        return;
    }
    RECT bounds{};
    GetClientRect(window_, &bounds);
    const int margin = Scale(22);
    const int innerWidth = std::max(0, static_cast<int>(bounds.right) - 2 * margin);
    const int listTop = Scale(110);
    const int listHeight = std::max(0, static_cast<int>(bounds.bottom) - listTop - Scale(49));
    MoveWindow(title_, Scale(64), Scale(17), std::max(0, innerWidth - Scale(42)), Scale(34), TRUE);
    MoveWindow(choose_, margin, Scale(63), Scale(124), Scale(33), TRUE);
    MoveWindow(copy_, margin + Scale(134), Scale(63), Scale(100), Scale(33), TRUE);
    MoveWindow(clear_, margin + Scale(244), Scale(63), Scale(100), Scale(33), TRUE);
    MoveWindow(about_, margin + innerWidth - Scale(88), Scale(63), Scale(88), Scale(33), TRUE);
    MoveWindow(list_, margin, listTop, innerWidth, listHeight, TRUE);
    MoveWindow(empty_, margin, listTop, innerWidth, listHeight, TRUE);
    MoveWindow(status_, margin, listTop + listHeight + Scale(7), innerWidth, Scale(31), TRUE);

    RECT listBounds{};
    GetClientRect(list_, &listBounds);
    const int nonNameWidth = Scale(128) + Scale(165) + Scale(155);
    const int nameWidth = std::max(Scale(155),
        static_cast<int>(listBounds.right) - nonNameWidth - GetSystemMetricsForDpi(SM_CXVSCROLL, dpi_));
    ListView_SetColumnWidth(list_, 0, nameWidth);
    ListView_SetColumnWidth(list_, 1, Scale(128));
    ListView_SetColumnWidth(list_, 2, Scale(165));
    ListView_SetColumnWidth(list_, 3, Scale(155));
}

void Viewer::Paint() {
    PAINTSTRUCT paint{};
    const HDC dc = BeginPaint(window_, &paint);
    if (icon_) {
        DrawIconEx(dc, Scale(22), Scale(19), icon_, Scale(29), Scale(29), 0, nullptr, DI_NORMAL);
    }
    EndPaint(window_, &paint);
}

LRESULT Viewer::OnMessage(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_CREATE:
        dpi_ = GetDpiForWindow(window_);
        return CreateControls() ? 0 : -1;
    case WM_SIZE:
        Layout();
        return 0;
    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lparam);
        info->ptMinTrackSize = {Scale(minimumWidth), Scale(minimumHeight)};
        return 0;
    }
    case WM_DPICHANGED: {
        dpi_ = HIWORD(wparam);
        const auto& bounds = *reinterpret_cast<const RECT*>(lparam);
        SetFonts();
        SetWindowPos(window_, nullptr, bounds.left, bounds.top, bounds.right - bounds.left,
            bounds.bottom - bounds.top, SWP_NOZORDER | SWP_NOACTIVATE);
        Layout();
        InvalidateRect(window_, nullptr, TRUE);
        return 0;
    }
    case WM_PAINT:
        Paint();
        return 0;
    case WM_CTLCOLORSTATIC: {
        const auto dc = reinterpret_cast<HDC>(wparam);
        const auto control = reinterpret_cast<HWND>(lparam);
        SetTextColor(dc, GetSysColor(control == title_ ? COLOR_WINDOWTEXT : COLOR_GRAYTEXT));
        SetBkMode(dc, TRANSPARENT);
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
    }
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case chooseCommand: ChooseFiles(); return 0;
        case copyCommand: CopySelected(); return 0;
        case clearCommand: Clear(); return 0;
        case aboutCommand:
            if (DialogBoxParamW(instance_, MAKEINTRESOURCEW(IDD_ABOUT), window_, AboutDialog,
                reinterpret_cast<LPARAM>(instance_)) == -1) {
                ShowStatus(ui::aboutFailed);
            }
            return 0;
        case selectAllCommand:
            if (!rows_.empty()) {
                SetFocus(list_);
                ListView_SetItemState(list_, -1, LVIS_SELECTED, LVIS_SELECTED);
            }
            return 0;
        default: break;
        }
        break;
    case WM_NOTIFY:
        return Notify(reinterpret_cast<NMHDR*>(lparam));
    case WM_DROPFILES:
        ReadDrop(reinterpret_cast<HDROP>(wparam));
        return 0;
    case resultsReady:
        ApplyResults();
        return 0;
    case WM_TIMER:
        if (wparam == statusTimer) {
            UpdateStatus();
        }
        return 0;
    case WM_DESTROY:
        StopWorker();
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window_, message, wparam, lparam);
}

LRESULT Viewer::Notify(NMHDR* notification) {
    if (notification->hwndFrom != list_) {
        return 0;
    }
    switch (notification->code) {
    case LVN_ITEMCHANGED:
        EnableWindow(copy_, ListView_GetSelectedCount(list_) != 0);
        return 0;
    case LVN_GETINFOTIPW: {
        auto* tip = reinterpret_cast<NMLVGETINFOTIPW*>(notification);
        if (tip->iItem >= 0 && static_cast<std::size_t>(tip->iItem) < rows_.size()) {
            const auto& path = rows_[static_cast<std::size_t>(tip->iItem)].path;
            StringCchCopyW(tip->pszText, static_cast<std::size_t>(tip->cchTextMax), path.c_str());
        }
        return 0;
    }
    case NM_CUSTOMDRAW: {
        const auto* draw = reinterpret_cast<NMLVCUSTOMDRAW*>(notification);
        if (draw->nmcd.dwDrawStage == CDDS_PREPAINT) {
            return CDRF_NOTIFYITEMDRAW;
        }
        if (draw->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
            return CDRF_NOTIFYSUBITEMDRAW;
        }
        if (draw->nmcd.dwDrawStage == (CDDS_ITEMPREPAINT | CDDS_SUBITEM)) {
            const HFONT font = draw->iSubItem == 1 ? versionFont_ : textFont_;
            if (font) {
                SelectObject(draw->nmcd.hdc, font);
                return CDRF_NEWFONT;
            }
        }
        return CDRF_DODEFAULT;
    }
    default:
        return 0;
    }
}

void Viewer::ChooseFiles() {
    ComPtr<IFileOpenDialog> dialog;
    HRESULT result = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(dialog.GetAddressOf()));
    if (FAILED(result)) {
        ShowStatus(ui::dialogFailed);
        return;
    }
    FILEOPENDIALOGOPTIONS options{};
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST
        | FOS_FORCEFILESYSTEM | FOS_DONTADDTORECENT | FOS_NOCHANGEDIR);
    constexpr COMDLG_FILTERSPEC types[]{ {ui::fileFilter, L"*.rvt"} };
    dialog->SetFileTypes(ARRAYSIZE(types), types);
    dialog->SetTitle(ui::selectDialog);

    result = dialog->Show(window_);
    if (result == HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
        return;
    }
    ComPtr<IShellItemArray> selected;
    if (FAILED(result) || FAILED(dialog->GetResults(selected.GetAddressOf()))) {
        ShowStatus(ui::selectionFailed);
        return;
    }

    DWORD count = 0;
    selected->GetCount(&count);
    std::vector<std::wstring> paths;
    paths.reserve(count);
    for (DWORD index = 0; index < count; ++index) {
        ComPtr<IShellItem> item;
        PWSTR path = nullptr;
        if (SUCCEEDED(selected->GetItemAt(index, item.GetAddressOf()))
            && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            paths.emplace_back(path);
            CoTaskMemFree(path);
        }
    }
    AddFiles(std::move(paths));
}

void Viewer::ReadDrop(HDROP drop) {
    const UINT size = DragQueryFileW(drop, 0xffffffff, nullptr, 0);
    std::vector<std::wstring> paths;
    paths.reserve(size);
    for (UINT index = 0; index < size; ++index) {
        const UINT length = DragQueryFileW(drop, index, nullptr, 0);
        std::wstring path(static_cast<std::size_t>(length) + 1, L'\0');
        if (DragQueryFileW(drop, index, path.data(), length + 1) != 0) {
            path.resize(length);
            paths.push_back(std::move(path));
        }
    }
    DragFinish(drop);
    AddFiles(std::move(paths));
}

void Viewer::AddFiles(std::vector<std::wstring> paths) {
    if (paths.empty()) {
        return;
    }
    std::deque<Job> added;
    ShowWindow(empty_, SW_HIDE);
    ShowWindow(list_, SW_SHOW);
    SendMessageW(list_, WM_SETREDRAW, FALSE, 0);
    for (auto& path : paths) {
        std::wstring name(rvt::FileName(path));
        LVITEMW item{};
        item.mask = LVIF_TEXT;
        item.iItem = static_cast<int>(rows_.size());
        item.pszText = name.data();
        const int index = ListView_InsertItem(list_, &item);
        if (index == -1) {
            break;
        }
        ListView_SetItemText(list_, index, 3, const_cast<wchar_t*>(ui::pending));
        added.push_back({index, path});
        rows_.push_back({std::move(path), std::nullopt});
    }
    SendMessageW(list_, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(list_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    {
        std::lock_guard lock(queueMutex_);
        for (auto& job : added) {
            jobs_.push_back(std::move(job));
        }
    }
    workAvailable_.notify_one();
    UpdateStatus();
}

void Viewer::WorkerLoop() {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    for (;;) {
        Job job{};
        {
            std::unique_lock lock(queueMutex_);
            workAvailable_.wait(lock, [this] { return stopping_ || !jobs_.empty(); });
            if (stopping_) {
                break;
            }
            job = std::move(jobs_.front());
            jobs_.pop_front();
        }
        auto result = SUCCEEDED(com) ? rvt::Inspect(job.path) : rvt::Result{rvt::State::ReadError, 0, {}};
        {
            std::lock_guard lock(queueMutex_);
            if (stopping_) {
                break;
            }
            const bool notify = completed_.empty();
            completed_.push_back({job.row, std::move(result)});
            if (notify) {
                PostMessageW(window_, resultsReady, 0, 0);
            }
        }
    }
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
}

void Viewer::ApplyResults() {
    std::deque<Completed> received;
    {
        std::lock_guard lock(queueMutex_);
        received.swap(completed_);
    }
    for (auto& item : received) {
        auto version = rvt::VersionText(item.result);
        ListView_SetItemText(list_, item.row, 1, version.data());
        ListView_SetItemText(list_, item.row, 2, const_cast<wchar_t*>(BuildText(item.result)));
        ListView_SetItemText(list_, item.row, 3, const_cast<wchar_t*>(rvt::StateText(item.result.state)));
        ++completedCount_;
        if (item.result.state == rvt::State::Recognized) {
            ++recognizedCount_;
        }
        rows_[static_cast<std::size_t>(item.row)].result = std::move(item.result);
    }
    UpdateStatus();
}

void Viewer::StopWorker() {
    if (!worker_.joinable()) {
        return;
    }
    {
        std::lock_guard lock(queueMutex_);
        stopping_ = true;
    }
    workAvailable_.notify_one();
    CancelSynchronousIo(worker_.native_handle());
    worker_.join();
}

bool WriteClipboard(HWND owner, const std::wstring& value) {
    const auto byteCount = (value.size() + 1) * sizeof(wchar_t);
    const HGLOBAL buffer = GlobalAlloc(GMEM_MOVEABLE, byteCount);
    if (!buffer) {
        return false;
    }
    void* const destination = GlobalLock(buffer);
    if (!destination) {
        GlobalFree(buffer);
        return false;
    }
    std::memcpy(destination, value.c_str(), byteCount);
    GlobalUnlock(buffer);
    bool success = false;
    if (OpenClipboard(owner)) {
        success = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, buffer) != nullptr;
        CloseClipboard();
    }
    if (!success) {
        GlobalFree(buffer);
    }
    return success;
}

void Viewer::CopySelected() {
    if (ListView_GetSelectedCount(list_) == 0) {
        return;
    }
    std::wstring text = ResultHeader(ui::fileNameColumn);
    for (int index = ListView_GetNextItem(list_, -1, LVNI_SELECTED); index != -1;
        index = ListView_GetNextItem(list_, index, LVNI_SELECTED)) {
        const auto& row = rows_[static_cast<std::size_t>(index)];
        text.append(rvt::FileName(row.path));
        text += L'\t';
        if (row.result) {
            text += rvt::VersionText(*row.result);
            text += L'\t';
            text += BuildText(*row.result);
            text += L'\t';
            text += rvt::StateText(row.result->state);
        } else {
            text += L"—\t—\t";
            text += ui::pending;
        }
        text += L"\r\n";
    }
    ShowStatus(WriteClipboard(window_, text) ? ui::copied : ui::copyFailed);
}

void Viewer::Clear() {
    if (completedCount_ != rows_.size()) {
        return;
    }
    ListView_DeleteAllItems(list_);
    rows_.clear();
    completedCount_ = 0;
    recognizedCount_ = 0;
    ShowWindow(list_, SW_HIDE);
    ShowWindow(empty_, SW_SHOW);
    EnableWindow(copy_, FALSE);
    UpdateStatus();
    SetFocus(choose_);
}

void Viewer::UpdateStatus() {
    KillTimer(window_, statusTimer);
    const bool busy = completedCount_ < rows_.size();
    const auto total = std::to_wstring(rows_.size());
    std::wstring label;
    if (busy) {
        label = ui::reading + std::to_wstring(completedCount_) + L" / " + total;
    } else {
        label = total + (rows_.size() == 1 ? ui::oneFile : ui::files);
        if (!rows_.empty()) {
            label += L"    ·    " + std::to_wstring(recognizedCount_) + ui::recognizedCount;
        }
        if (recognizedCount_ != rows_.size()) {
            label += L"    ·    " + std::to_wstring(rows_.size() - recognizedCount_) + ui::unrecognizedCount;
        }
    }
    SetWindowTextW(status_, label.c_str());
    EnableWindow(clear_, !busy && !rows_.empty());
}

void Viewer::ShowStatus(const wchar_t* message) {
    SetWindowTextW(status_, message);
    SetTimer(window_, statusTimer, 3000, nullptr);
}

// Use the release executable itself for repeatable sample verification.
int InspectToStandardOutput(std::span<wchar_t*> paths) {
    const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    if (paths.empty() || output == nullptr || output == INVALID_HANDLE_VALUE) {
        return 2;
    }
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(com)) {
        return 1;
    }
    std::wstring report = ResultHeader(ui::pathColumn);
    for (const auto* path : paths) {
        const auto result = rvt::Inspect(path);
        report += path;
        report += L'\t';
        report += rvt::VersionText(result);
        report += L'\t';
        report += BuildText(result);
        report += L'\t';
        report += rvt::StateText(result.state);
        report += L"\r\n";
    }
    CoUninitialize();

    DWORD written = 0;
    DWORD consoleMode = 0;
    const int length = static_cast<int>(report.size());
    if (GetConsoleMode(output, &consoleMode)) {
        return WriteConsoleW(output, report.data(), static_cast<DWORD>(length), &written, nullptr)
            && written == static_cast<DWORD>(length) ? 0 : 1;
    }
    const int byteCount = WideCharToMultiByte(CP_UTF8, 0, report.data(), length, nullptr, 0, nullptr, nullptr);
    if (byteCount <= 0) {
        return 1;
    }
    std::string bytes(static_cast<std::size_t>(byteCount), '\0');
    WideCharToMultiByte(CP_UTF8, 0, report.data(), length, bytes.data(), byteCount, nullptr, nullptr);
    return WriteFile(output, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr)
        && written == bytes.size() ? 0 : 1;
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    int count = 0;
    auto** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    const auto paths = arguments && count > 1
        ? std::span(arguments + 1, static_cast<std::size_t>(count - 1)) : std::span<wchar_t*>{};
    if (!paths.empty() && std::wstring_view(paths.front()) == L"--inspect") {
        const int result = InspectToStandardOutput(paths.subspan(1));
        LocalFree(arguments);
        return result;
    }

    const auto com = OleInitialize(nullptr);
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES};
    if (FAILED(com) || !InitCommonControlsEx(&controls)) {
        if (SUCCEEDED(com)) {
            OleUninitialize();
        }
        LocalFree(arguments);
        return 1;
    }
    int result = 0;
    {
        Viewer viewer(instance);
        result = viewer.Run(show, paths);
    }
    OleUninitialize();
    LocalFree(arguments);
    if (result != 0) {
        MessageBoxW(nullptr, ui::startFailed, ui::title, MB_OK | MB_ICONERROR);
    }
    return result;
}
