// SPDX-FileCopyrightText: 2020 Electronic Arts Inc.
// SPDX-FileCopyrightText: Vanilla Conquer contributors
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later AND LicenseRef-EA-GPL-Section-7
//
// Upstream generates this file from common/gitinfo.cpp.in at configure time.
// The ESP-IDF build does not run that step, so it gets fixed values.
#include "gitinfo.h"

const char GitSHA1[] = "";
const char GitShortSHA1[] = "tanmatsu";
const char GitCommitDate[] = "";
const char GitCommitAuthorName[] = "";
const char GitTag[] = "";
time_t GitCommitTimeStamp = 0;
bool GitUncommittedChanges = false;
bool GitHaveInfo = false;
int GitRevision = 0;
