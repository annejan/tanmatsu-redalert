// SPDX-FileCopyrightText: 2020 Electronic Arts Inc.
// SPDX-FileCopyrightText: Vanilla Conquer contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later AND LicenseRef-EA-GPL-Section-7
//
// PathsClass for the Tanmatsu: game data, settings and saves all live in one
// folder on the SD card (VC_DATA_DIR, see vc_tanmatsu.h). Replaces upstream's
// common/paths_posix.cpp, which needs HOME, XDG and /proc.
#include "paths.h"
#include "vc_tanmatsu.h"

#include <cerrno>
#include <cstring>
#include <sys/stat.h>

const char* PathsClass::Program_Path()
{
    if (ProgramPath.empty()) {
        ProgramPath = VC_DATA_DIR;
    }
    return ProgramPath.c_str();
}

const char* PathsClass::Data_Path()
{
    if (DataPath.empty()) {
        DataPath = Program_Path();
    }
    return DataPath.c_str();
}

const char* PathsClass::User_Path()
{
    if (UserPath.empty()) {
        UserPath = Program_Path();
    }
    return UserPath.c_str();
}

bool PathsClass::Create_Directory(const char* dirname)
{
    if (dirname == nullptr) {
        return true;
    }

    std::string temp = dirname;
    size_t pos = 0;
    do {
        pos = temp.find_first_of('/', pos + 1);
        if (mkdir(temp.substr(0, pos).c_str(), 0700) != 0 && errno != EEXIST) {
            return false;
        }
    } while (pos != std::string::npos);

    return true;
}

bool PathsClass::Is_Absolute(const char* path)
{
    return path != nullptr && path[0] == '/';
}

std::string PathsClass::Concatenate_Paths(const char* path1, const char* path2)
{
    return std::string(path1) + SEP + path2;
}

std::string PathsClass::Get_Filename(const char* path)
{
    const char* slash = strrchr(path, '/');
    return std::string(slash != nullptr ? slash + 1 : path);
}

std::string PathsClass::Argv_Path(const char* cmd_arg)
{
    std::string dir = cmd_arg;
    size_t slash = dir.find_last_of('/');
    if (slash != std::string::npos) {
        dir.resize(slash);
    }
    return dir;
}
