#include "ZipWriter.h"

#include <cstdio>
#include <fstream>

namespace {

uint32_t s_crcTable[256];
bool s_crcReady = false;

void InitCrcTable() {
    if (s_crcReady) return;
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int k = 0; k < 8; ++k) {
            c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        }
        s_crcTable[i] = c;
    }
    s_crcReady = true;
}

void Put16(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}

void Put32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
}

// DOS 时间/日期（ZIP 头里的字段）
void DosDateTime(uint16_t& date, uint16_t& time) {
    SYSTEMTIME st{};
    GetSystemTime(&st);
    time = static_cast<uint16_t>((st.wHour << 11) | (st.wMinute << 5) | (st.wSecond / 2));
    date = static_cast<uint16_t>(((st.wYear - 1980) << 9) | (st.wMonth << 5) | st.wDay);
}

}  // namespace

uint32_t Crc32(const uint8_t* data, size_t length) {
    InitCrcTable();
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < length; ++i) {
        crc = s_crcTable[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

bool WriteZipFile(const std::wstring& zipPath,
                  const std::vector<ZipFileEntry>& entries,
                  std::wstring* err) {
    InitCrcTable();
    uint16_t dosDate = 0;
    uint16_t dosTime = 0;
    DosDateTime(dosDate, dosTime);

    std::vector<uint8_t> blob;
    // 收集 central directory 记录（name, crc, size, localHeaderOffset）
    struct Central {
        std::string name;
        uint32_t crc = 0;
        uint32_t size = 0;
        uint32_t offset = 0;
    };
    std::vector<Central> central;
    central.reserve(entries.size());

    for (const ZipFileEntry& e : entries) {
        const uint32_t offset = static_cast<uint32_t>(blob.size());
        const uint32_t crc = Crc32(e.data.data(), e.data.size());
        const uint32_t size = static_cast<uint32_t>(e.data.size());
        const uint16_t nameLen = static_cast<uint16_t>(e.name.size());

        // ---- Local file header (signature 0x04034b50) ----
        Put32(blob, 0x04034b50u);
        Put16(blob, 20);           // version needed
        Put16(blob, 0);            // flags（纯 ASCII 文件名，无需 UTF-8 标志）
        Put16(blob, 0);            // compression method = stored
        Put16(blob, dosTime);
        Put16(blob, dosDate);
        Put32(blob, crc);
        Put32(blob, size);         // compressed size = uncompressed size
        Put32(blob, size);
        Put16(blob, nameLen);
        Put16(blob, 0);            // extra length
        blob.insert(blob.end(), e.name.begin(), e.name.end());
        // ---- 文件数据 ----
        blob.insert(blob.end(), e.data.begin(), e.data.end());

        central.push_back(Central{e.name, crc, size, offset});
    }

    const uint32_t centralOffset = static_cast<uint32_t>(blob.size());
    for (const Central& c : central) {
        const uint16_t nameLen = static_cast<uint16_t>(c.name.size());
        // ---- Central directory header (signature 0x02014b50) ----
        Put32(blob, 0x02014b50u);
        Put16(blob, 20);           // version made by
        Put16(blob, 20);           // version needed
        Put16(blob, 0);            // flags
        Put16(blob, 0);            // method = stored
        Put16(blob, dosTime);
        Put16(blob, dosDate);
        Put32(blob, c.crc);
        Put32(blob, c.size);
        Put32(blob, c.size);
        Put16(blob, nameLen);
        Put16(blob, 0);            // extra
        Put16(blob, 0);            // file comment
        Put16(blob, 0);            // disk number
        Put16(blob, 0);            // internal attrs
        Put32(blob, 0);            // external attrs
        Put32(blob, c.offset);     // local header offset
        blob.insert(blob.end(), c.name.begin(), c.name.end());
    }

    const uint32_t centralSize = static_cast<uint32_t>(blob.size()) - centralOffset;
    const uint16_t count = static_cast<uint16_t>(central.size());

    // ---- End of central directory (signature 0x06054b50) ----
    Put32(blob, 0x06054b50u);
    Put16(blob, 0);                // disk number
    Put16(blob, 0);                // central dir start disk
    Put16(blob, count);            // entries on this disk
    Put16(blob, count);            // total entries
    Put32(blob, centralSize);
    Put32(blob, centralOffset);
    Put16(blob, 0);                // comment length

    // ---- 临时文件 + 原子替换：避免半成品 zip ----
    const std::wstring tmpPath = zipPath + L".tmp";
    {
        std::ofstream file(tmpPath, std::ios::binary | std::ios::trunc);
        if (!file) {
            if (err) *err = L"无法创建临时 zip 文件: " + tmpPath;
            return false;
        }
        if (!blob.empty()) {
            file.write(reinterpret_cast<const char*>(blob.data()),
                       static_cast<std::streamsize>(blob.size()));
        }
        file.close();
        if (!file) {
            DeleteFileW(tmpPath.c_str());
            if (err) *err = L"写入 zip 数据失败（磁盘空间可能不足）: " + tmpPath;
            return false;
        }
    }

    // 删除旧 zip（覆盖场景），再把 tmp 提升为正式文件
    if (GetFileAttributesW(zipPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
        if (!DeleteFileW(zipPath.c_str())) {
            DeleteFileW(tmpPath.c_str());
            if (err) {
                const DWORD e = GetLastError();
                *err = L"无法删除旧 zip 文件（可能权限不足）。错误码 " +
                       std::to_wstring(e) + L": " + zipPath;
            }
            return false;
        }
    }
    if (!MoveFileW(tmpPath.c_str(), zipPath.c_str())) {
        DeleteFileW(tmpPath.c_str());
        if (err) {
            const DWORD e = GetLastError();
            *err = L"无法生成 zip 文件（可能权限不足）。错误码 " +
                   std::to_wstring(e) + L": " + zipPath;
        }
        return false;
    }
    return true;
}
