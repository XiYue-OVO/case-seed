#pragma once

// FileDialogs.h - 基于 IFileDialog 的原生文件/文件夹选择框

#include "Common.h"

#include <utility>
#include <vector>

using FileFilter = std::pair<std::wstring, std::wstring>;  // {显示名, 通配符}

bool PickFolder(HWND owner, std::wstring& outPath);
bool PickOpenFile(HWND owner, const std::wstring& title,
                  const std::vector<FileFilter>& filters, const std::wstring& defaultExt,
                  std::wstring& outPath);
bool PickSaveFile(HWND owner, const std::wstring& title,
                  const std::vector<FileFilter>& filters, const std::wstring& defaultExt,
                  std::wstring& outPath);
