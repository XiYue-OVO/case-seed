#include "FileDialogs.h"

#include <shobjidl_core.h>

namespace {

void ApplyFilters(IFileDialog* dialog, const std::vector<FileFilter>& filters,
                  std::vector<std::wstring>& nameStore,
                  std::vector<std::wstring>& patternStore,
                  std::vector<COMDLG_FILTERSPEC>& specs) {
    nameStore.clear();
    patternStore.clear();
    specs.clear();
    nameStore.reserve(filters.size());
    patternStore.reserve(filters.size());
    specs.reserve(filters.size());
    for (const auto& f : filters) {
        nameStore.push_back(f.first);
        patternStore.push_back(f.second);
    }
    for (size_t i = 0; i < nameStore.size(); ++i) {
        specs.push_back(COMDLG_FILTERSPEC{nameStore[i].c_str(), patternStore[i].c_str()});
    }
    if (!specs.empty()) {
        dialog->SetFileTypes(static_cast<UINT>(specs.size()), specs.data());
        dialog->SetFileTypeIndex(1);
    }
}

bool GetResultPath(IFileDialog* dialog, std::wstring& outPath) {
    IShellItem* item = nullptr;
    if (FAILED(dialog->GetResult(&item))) {
        return false;
    }
    PWSTR raw = nullptr;
    const HRESULT hr = item->GetDisplayName(SIGDN_FILESYSPATH, &raw);
    item->Release();
    if (FAILED(hr) || raw == nullptr) {
        return false;
    }
    outPath = raw;
    CoTaskMemFree(raw);
    return true;
}

}  // namespace

bool PickFolder(HWND owner, std::wstring& outPath) {
    IFileOpenDialog* dialog = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL,
                                  IID_PPV_ARGS(&dialog));
    if (FAILED(hr)) {
        return false;
    }
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_PATHMUSTEXIST);
    dialog->SetTitle(L"选择输出文件夹");
    hr = dialog->Show(owner);
    bool ok = false;
    if (SUCCEEDED(hr)) {
        ok = GetResultPath(dialog, outPath);
    }
    dialog->Release();
    return ok;
}

bool PickOpenFile(HWND owner, const std::wstring& title,
                  const std::vector<FileFilter>& filters, const std::wstring& defaultExt,
                  std::wstring& outPath) {
    IFileOpenDialog* dialog = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL,
                                  IID_PPV_ARGS(&dialog));
    if (FAILED(hr)) {
        return false;
    }
    dialog->SetTitle(title.c_str());
    if (!defaultExt.empty()) {
        dialog->SetDefaultExtension(defaultExt.c_str());
    }
    std::vector<std::wstring> names;
    std::vector<std::wstring> patterns;
    std::vector<COMDLG_FILTERSPEC> specs;
    ApplyFilters(dialog, filters, names, patterns, specs);

    hr = dialog->Show(owner);
    bool ok = false;
    if (SUCCEEDED(hr)) {
        ok = GetResultPath(dialog, outPath);
    }
    dialog->Release();
    return ok;
}

bool PickSaveFile(HWND owner, const std::wstring& title,
                  const std::vector<FileFilter>& filters, const std::wstring& defaultExt,
                  std::wstring& outPath) {
    IFileSaveDialog* dialog = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_ALL,
                                  IID_PPV_ARGS(&dialog));
    if (FAILED(hr)) {
        return false;
    }
    dialog->SetTitle(title.c_str());
    if (!defaultExt.empty()) {
        dialog->SetDefaultExtension(defaultExt.c_str());
    }
    std::vector<std::wstring> names;
    std::vector<std::wstring> patterns;
    std::vector<COMDLG_FILTERSPEC> specs;
    ApplyFilters(dialog, filters, names, patterns, specs);

    hr = dialog->Show(owner);
    bool ok = false;
    if (SUCCEEDED(hr)) {
        ok = GetResultPath(dialog, outPath);
    }
    dialog->Release();
    return ok;
}
