#include "gd3.h"

namespace {

// Reads a null-terminated UTF-16 string, keeping the low byte of each character.
// Stops at the end of the file.
std::string readString(FILE* file) {
    std::string result;

    uint16_t ch;
    while (fread(&ch, sizeof(ch), 1, file) == 1 && ch != 0x00) {
        result += static_cast<char>(ch & 0xFF);
    }

    return result;
}

}

GD3 GD3::parseGd3(const std::string& path)
{
    GD3 gd3;
    std::string release;

    FILE* vgmFile = fopen(path.c_str(), "rb");
    if (!vgmFile) return gd3;

    uint32_t gd3Offset = 0;
    fseek(vgmFile, 0x14, SEEK_SET);

    // An offset of zero means there is no GD3 tag
    if (fread(&gd3Offset, sizeof(gd3Offset), 1, vgmFile) == 1 && gd3Offset != 0 &&
        fseek(vgmFile, gd3Offset + 8, SEEK_CUR) == 0) {
        // Each field but the date comes in English and then Japanese
        gd3._title = readString(vgmFile);
        readString(vgmFile);
        gd3._game = readString(vgmFile);
        readString(vgmFile);
        readString(vgmFile); // System
        readString(vgmFile);
        gd3._author = readString(vgmFile);
        readString(vgmFile);
        release = readString(vgmFile);
    }

    std::tm t = {};
    std::istringstream ss(release);
    ss >> std::get_time(&t, "%Y/%m/%d");
    auto to_time_t = std::mktime(&t);
    auto to_time_point = std::chrono::system_clock::from_time_t(to_time_t);
    
    gd3._releaseDate = std::chrono::year_month_day(std::chrono::floor<std::chrono::days>(to_time_point));

    fclose(vgmFile);

    return gd3;
}

const std::string& GD3::title() const
{
    return _title;
}

const std::string& GD3::game() const
{
    return _game;
}

const std::string& GD3::author() const
{
    return _author;
}

const std::chrono::year_month_day& GD3::releaseDate() const
{
    return _releaseDate;
}
