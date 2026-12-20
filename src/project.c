// Copyright (c) 2026 Vlad Krupinskii <vladkrupinskii@gmail.com>
// SPDX-License-Identifier: Zlib

#include "project.h"
#include "config.h"
#include "sync.h"
#include "task-list-item.h"
#include "utils.h"

#include <gio/gio.h>
#include <glib-object.h>
#include <glib.h>
#include <stdio.h>

G_DEFINE_TYPE(ErrandsProject, errands_project, G_TYPE_OBJECT)

enum {
  PROP_0,

  PROP_UID,
  PROP_NAME,
  PROP_TYPE,
  PROP_CALDAV_AUTH_TYPE,
  PROP_CALDAV_URL,
  PROP_CALDAV_USERNAME,
  PROP_CALDAV_PASSWORD,
  PROP_CALDAV_OAUTH,
  PROP_MODEL,

  N_PROPERTIES,
};

static GParamSpec *obj_properties[N_PROPERTIES] = {NULL};

static void get_property(GObject *object, guint prop_id, GValue *value, GParamSpec *pspec) {
  ErrandsProject *self = ERRANDS_PROJECT(object);
  switch (prop_id) {
  case PROP_TYPE: g_value_set_uint(value, self->type); break;
  case PROP_UID: g_value_set_string(value, self->uid); break;
  case PROP_NAME: g_value_set_string(value, self->name); break;
  case PROP_CALDAV_AUTH_TYPE: g_value_set_uint(value, self->auth_type); break;
  case PROP_CALDAV_URL: g_value_set_string(value, self->caldav_url); break;
  case PROP_CALDAV_USERNAME: g_value_set_string(value, self->caldav_username); break;
  case PROP_CALDAV_PASSWORD: g_value_set_string(value, self->caldav_password); break;
  case PROP_CALDAV_OAUTH: g_value_set_string(value, self->caldav_oauth); break;
  case PROP_MODEL: g_value_set_pointer(value, self->model); break;
  default: G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec); break;
  }
}

static void set_property(GObject *object, guint prop_id, const GValue *value, GParamSpec *pspec) {
  ErrandsProject *self = ERRANDS_PROJECT(object);
  switch (prop_id) {
  case PROP_TYPE: self->type = g_value_get_uint(value); break;
  case PROP_UID: errands_util_replace_string(&self->uid, g_value_get_string(value)); break;
  case PROP_NAME: errands_util_replace_string(&self->name, g_value_get_string(value)); break;
  case PROP_CALDAV_AUTH_TYPE: self->auth_type = g_value_get_uint(value); break;
  case PROP_CALDAV_URL: errands_util_replace_string(&self->caldav_url, g_value_get_string(value)); break;
  case PROP_CALDAV_USERNAME: errands_util_replace_string(&self->caldav_username, g_value_get_string(value)); break;
  case PROP_CALDAV_PASSWORD: errands_util_replace_string(&self->caldav_password, g_value_get_string(value)); break;
  case PROP_CALDAV_OAUTH: errands_util_replace_string(&self->caldav_oauth, g_value_get_string(value)); break;
  default: G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec); break;
  }
}

static void finalize(GObject *gobject) {
  ErrandsProject *self = ERRANDS_PROJECT(gobject);
  g_clear_pointer(&self->path, g_free);
  g_clear_pointer(&self->config_path, g_free);
  g_clear_pointer(&self->name, g_free);
  g_clear_pointer(&self->caldav_url, g_free);
  g_clear_pointer(&self->caldav_username, g_free);
  g_clear_pointer(&self->caldav_password, g_free);
  g_clear_pointer(&self->caldav_oauth, g_free);
  g_list_store_remove_all(self->model);
  g_clear_object(&self->model);
  G_OBJECT_CLASS(errands_project_parent_class)->finalize(gobject);
}

static void errands_project_class_init(ErrandsProjectClass *class) {
  GObjectClass *object_class = G_OBJECT_CLASS(class);
  object_class->finalize = finalize;
  object_class->get_property = get_property;
  object_class->set_property = set_property;

  obj_properties[PROP_UID] = g_param_spec_string("uid", "UID", "Project UID", NULL, G_PARAM_READWRITE);
  obj_properties[PROP_NAME] = g_param_spec_string("name", "Name", "Project Name", NULL, G_PARAM_READWRITE);
  obj_properties[PROP_TYPE] =
      g_param_spec_uint("type", "Type", "Project Type", 0, G_MAXUINT, ERRANDS_PROJECT_TYPE_LOCAL, G_PARAM_READWRITE);
  obj_properties[PROP_CALDAV_AUTH_TYPE] = g_param_spec_uint("caldav-auth-type", "Auth Type", "Auth Type", 0, G_MAXUINT,
                                                            ERRANDS_PROJECT_AUTH_TYPE_BASIC, G_PARAM_READWRITE);
  obj_properties[PROP_CALDAV_URL] = g_param_spec_string("caldav-url", "CalDAV URL", "CalDAV URL", NULL, G_PARAM_READWRITE);
  obj_properties[PROP_CALDAV_USERNAME] =
      g_param_spec_string("caldav-username", "CalDAV Username", "CalDAV Username", NULL, G_PARAM_READWRITE);
  obj_properties[PROP_CALDAV_PASSWORD] =
      g_param_spec_string("caldav-password", "CalDAV Password", "CalDAV Password", NULL, G_PARAM_READWRITE);
  obj_properties[PROP_CALDAV_OAUTH] =
      g_param_spec_string("caldav-oauth", "CalDAV OAuth", "CalDAV OAuth", NULL, G_PARAM_READWRITE);
  obj_properties[PROP_MODEL] = g_param_spec_pointer("model", "Task Lists Model", "Task Lists Model", G_PARAM_READABLE);

  g_object_class_install_properties(object_class, N_PROPERTIES, obj_properties);
}

static void errands_project_init(ErrandsProject *self) { self->model = g_list_store_new(ERRANDS_TYPE_TASK_LIST_ITEM); }

ErrandsProject *errands_project_new() { return g_object_new(ERRANDS_TYPE_PROJECT, NULL); }

// ---------- PRIVATE ---------- //

static gint sort_func(gconstpointer a, gconstpointer b, gpointer data) {
  ErrandsTaskListItem *item_a = (ErrandsTaskListItem *)a;
  ErrandsTaskListItem *item_b = (ErrandsTaskListItem *)b;
  int pos_a = errands_data_get_position(item_a->ical);
  int pos_b = errands_data_get_position(item_b->ical);
  if (pos_a > 0 && pos_b <= 0) return -1;
  if (pos_a <= 0 && pos_b > 0) return 1;
  if (pos_a > 0 && pos_b > 0 && pos_a != pos_b) return (pos_a > pos_b) - (pos_a < pos_b);
  g_autofree gchar *folded1 = g_utf8_casefold(item_a->title, -1);
  g_autofree gchar *folded2 = g_utf8_casefold(item_b->title, -1);
  return g_utf8_collate(folded1, folded2);
}

// ---------- PUBLIC ---------- //

ErrandsProject *errands_project_new_create(ErrandsProjectType type, const gchar *name, ErrandsProjectAuthType auth_type,
                                           const gchar *url, const gchar *username, const gchar *password, const gchar *oauth) {
  ErrandsProject *self = errands_project_new();
  self->uid = g_uuid_string_random();
  self->path = g_build_path(projects_dir, self->uid, NULL);
  self->config_path = g_build_path(self->path, "errands-project.ini", NULL);
  self->type = type;
  self->name = g_strdup(name);
  self->caldav_url = g_strdup(url);
  self->caldav_username = g_strdup(username);
  self->caldav_password = g_strdup(password);
  self->caldav_oauth = g_strdup(oauth);

  return self;
}

ErrandsProject *errands_project_new_from_path(const gchar *path) {
  g_assert_nonnull(path);

  g_autoptr(GError) error = NULL;
  g_autoptr(GDir) dir = g_dir_open(path, 0, &error);
  if (error) {
    g_warning("Couldn't open project at '%s': %s", path, error->message);
    return NULL;
  }
  g_autofree gchar *config_path = g_build_filename(path, "errands-project.ini", NULL);
  g_autoptr(GKeyFile) conf = g_key_file_new();
  g_key_file_load_from_file(conf, config_path, G_KEY_FILE_NONE, &error);
  if (error) {
    g_warning("Couldn't open project configuration: %s", error->message);
    return NULL;
  }
  // Load project config
  ErrandsProject *project = errands_project_new();
  project->path = g_strdup(path);
  project->config_path = g_strdup(config_path);
  g_autofree gchar *uid = g_key_file_get_string(conf, "project", "uid", &error);
  errands_project_set_uid(project, uid);
  g_autofree gchar *name = g_key_file_get_string(conf, "project", "name", &error);
  errands_project_set_name(project, name);
  g_autofree gchar *type = g_key_file_get_string(conf, "project", "type", &error);
  if (g_strcmp0("type", "local")) errands_project_set_type(project, ERRANDS_PROJECT_TYPE_LOCAL);
  else if (g_strcmp0("type", "caldav")) {
    errands_project_set_type(project, ERRANDS_PROJECT_TYPE_CALDAV);
    g_autofree gchar *url = g_key_file_get_string(conf, "caldav", "url", &error);
    errands_project_set_caldav_url(project, url);
    g_autofree gchar *username = g_key_file_get_string(conf, "caldav", "username", &error);
    errands_project_set_caldav_username(project, username);
  }
  // Load task-lists
  for (const gchar *file = g_dir_read_name(dir); file; file = g_dir_read_name(dir)) {
    if (!g_str_has_suffix(file, ".ics")) continue;
    g_autofree gchar *path = g_build_filename(project->path, file, NULL);
    g_autoptr(ErrandsTaskListItem) item = errands_task_list_item_load_from_ics(project, path);
    if (!item) continue;
    if (errands_data_get_deleted(item->ical)) {
      errands_sync_push_list(item);
      remove(path);
      continue;
    }
    g_list_store_append(project->model, item);
  }
  errands_project_sort(project);
  g_message("Project: Loaded from path %s", path);
  return project;
}

void errands_project_add(ErrandsProject *self, ErrandsTaskListItem *item) {
  g_list_store_append(self->model, item);
  errands_project_sort(self);
}

void errands_project_save_config(ErrandsProject *self) {
  g_autoptr(GKeyFile) conf = g_key_file_new();
  g_key_file_set_string(conf, "project", "uid", self->uid);
  g_key_file_set_string(conf, "project", "name", self->name);
  switch (self->type) {
  case ERRANDS_PROJECT_TYPE_LOCAL: g_key_file_set_string(conf, "project", "type", "local"); break;
  case ERRANDS_PROJECT_TYPE_CALDAV: {
    g_key_file_set_string(conf, "project", "type", "caldav");
    g_key_file_set_string(conf, "caldav", "url", self->caldav_url);
    g_key_file_set_string(conf, "caldav", "username", self->caldav_username);
  } break;
  }
  g_autoptr(GError) error = NULL;
  if (!g_key_file_save_to_file(conf, self->config_path, &error)) g_warning("Failed to save project config: %s", error->message);
}

void errands_project_sort(ErrandsProject *self) {
  g_list_store_sort(self->model, sort_func, NULL);
  guint n_items = g_list_model_get_n_items(G_LIST_MODEL(self->model));
  for (guint i = 0; i < n_items; i++) {
    g_autoptr(ErrandsTaskListItem) item = g_list_model_get_item(G_LIST_MODEL(self->model), i);
    guint position = i + 1;
    if (errands_data_get_position(item->ical) == position) continue;
    errands_data_set_position(item->ical, position);
    errands_task_list_item_save_now(item);
  }
}

// ---------- GETTERS ---------- //

const gchar *errands_project_get_uid(ErrandsProject *self) { return self->uid; }
const gchar *errands_project_get_name(ErrandsProject *self) { return self->name; }
ErrandsProjectType errands_project_get_project_type(ErrandsProject *self) { return self->type; }
const gchar *errands_project_get_caldav_url(ErrandsProject *self) { return self->caldav_url; }
const gchar *errands_project_get_caldav_username(ErrandsProject *self) { return self->caldav_username; }

// ---------- SETTERS ---------- //

void errands_project_set_uid(ErrandsProject *self, const gchar *uid) { g_object_set(self, "uid", uid, NULL); }
void errands_project_set_name(ErrandsProject *self, const gchar *name) { g_object_set(self, "name", name, NULL); }
void errands_project_set_type(ErrandsProject *self, ErrandsProjectType type) { g_object_set(self, "type", type, NULL); }
void errands_project_set_caldav_url(ErrandsProject *self, const gchar *caldav_url) {
  g_object_set(self, "caldav-url", caldav_url, NULL);
}
void errands_project_set_caldav_username(ErrandsProject *self, const gchar *caldav_username) {
  g_object_set(self, "caldav-username", caldav_username, NULL);
}
