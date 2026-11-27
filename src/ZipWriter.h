#pragma once

// ZipWriter.h - 零依赖标准 ZIP 打包器（stored 方法，不压缩，任何解压软件支持）
// 仅用于把生成的 .in/.out 打成无子文件夹的 zip；文件名均为 ASCII（T1.in 等）。

#include "Common.h"

#include <cstdint>
#include <string>
#include <vector>

struct ZipFileEntry {
    std::string name;               // zip 内路径，如 "T1.in"（不含子目录）
    std::vector<uint8_t> data;      // 文件原始字节
};

// 把所有 entries 写成一个标准 zip 文件。成功返回 true，失败时 err 给出原因。
// 写入采用"临时文件 + 原子替换"策略：目标文件要么完整存在，要么不存在，
// 不会留下半成品 zip。
bool WriteZipFile(const std::wstring& zipPath,
                  const std::vector<ZipFileEntry>& entries,
                  std::wstring* err = nullptr);

// CRC-32（IEEE 802.3），ZIP 标准使用
uint32_t Crc32(const uint8_t* data, size_t length);
