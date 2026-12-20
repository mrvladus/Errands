// Copyright (c) 2026 Vlad Krupinskii <vladkrupinskii@gmail.com>
// SPDX-License-Identifier: Zlib

#pragma once

#include <adwaita.h>

#define ERRANDS_TYPE_PROJECT_DIALOG (errands_project_dialog_get_type())
G_DECLARE_FINAL_TYPE(ErrandsProjectDialog, errands_project_dialog, ERRANDS, PROJECT_DIALOG, AdwDialog)

ErrandsProjectDialog *errands_project_dialog_new();
void errands_project_dialog_show_for_new_project(ErrandsProjectDialog *self);
