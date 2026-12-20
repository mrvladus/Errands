// Copyright (c) 2026 Vlad Krupinskii <vladkrupinskii@gmail.com>
// SPDX-License-Identifier: Zlib

#pragma once

#include "task-list-item.h"

#include <gio/gio.h>
#include <glib-object.h>
#include <glib.h>

#define ERRANDS_TYPE_PROJECT (errands_project_get_type())
G_DECLARE_FINAL_TYPE(ErrandsProject, errands_project, ERRANDS, PROJECT, GObject)

typedef enum {
  ERRANDS_PROJECT_TYPE_LOCAL,
  ERRANDS_PROJECT_TYPE_CALDAV,
} ErrandsProjectType;

typedef enum {
  ERRANDS_PROJECT_AUTH_TYPE_BASIC,
  ERRANDS_PROJECT_AUTH_TYPE_OAUTH,
} ErrandsProjectAuthType;

struct _ErrandsProject {
  GObject parent_instance;

  gchar *path;        // Path to the directory
  gchar *config_path; // Path to the errands-project.ini

  // Properties
  gchar *uid;
  gchar *name;
  ErrandsProjectType type;
  gchar *caldav_url;
  ErrandsProjectAuthType auth_type;
  gchar *caldav_username;
  gchar *caldav_password;
  gchar *caldav_oauth;
  GListStore *model;
};

ErrandsProject *errands_project_new();
ErrandsProject *errands_project_new_create(ErrandsProjectType type, const gchar *name, ErrandsProjectAuthType auth_type,
                                           const gchar *url, const gchar *username, const gchar *password, const gchar *oauth);
// Load project from the directory containing `errands-project.ini`
ErrandsProject *errands_project_new_from_path(const gchar *path);
void errands_project_add(ErrandsProject *self, ErrandsTaskListItem *item);
// Save project configuration
void errands_project_save_config(ErrandsProject *self);
void errands_project_sort(ErrandsProject *self);

// ---------- PROPERTIES ---------- //

const gchar *errands_project_get_uid(ErrandsProject *self);
const gchar *errands_project_get_name(ErrandsProject *self);
ErrandsProjectType errands_project_get_project_type(ErrandsProject *self);
const gchar *errands_project_get_caldav_url(ErrandsProject *self);
const gchar *errands_project_get_caldav_username(ErrandsProject *self);

void errands_project_set_uid(ErrandsProject *self, const gchar *uid);
void errands_project_set_name(ErrandsProject *self, const gchar *name);
void errands_project_set_type(ErrandsProject *self, ErrandsProjectType type);
void errands_project_set_caldav_url(ErrandsProject *self, const gchar *caldav_url);
void errands_project_set_caldav_username(ErrandsProject *self, const gchar *caldav_username);
