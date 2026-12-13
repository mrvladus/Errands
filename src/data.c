// Copyright (c) 2026 Vlad Krupinskii <vladkrupinskii@gmail.com>
// SPDX-License-Identifier: Zlib

#include "data.h"
#include "settings.h"
#include "state.h"
#include "sync.h"
#include "task-list-item.h"
#include "utils.h"

#include <gio/gio.h>
#include <glib-object.h>
#include <glib.h>
#include <json-glib/json-glib.h>
#include <libical/ical.h>

// ---------- GLOBALS ---------- //

GListStore *task_lists_model = NULL;

gchar *user_dir, *calendars_dir;

// ---------- PRIVATE FUNCTIONS ---------- //

static void create_backup() {
  g_autofree gchar *backups_dir = g_build_filename(user_dir, "backups", NULL);
  g_mkdir_with_parents(backups_dir, 0755);
  // Count files in backups_dir
  char *out = NULL;
  int res = cmd_run_stdout(tmp_str_printf("ls %s | wc -l", backups_dir), &out);
  if (res != 0 && !out) return;
  // Remove oldest backup
  if (strtoul(out, NULL, 10) >= 20) {
    g_message("User Data: Removing oldest backup");
    system(tmp_str_printf("rm -f $(find %s/* -type f | sort | head -n 1)", backups_dir));
  }
  free(out);
  // Create backup
  time_t t = TIME_NOW;
  struct tm *tm = localtime(&t);
  char time_str[15];
  strftime(time_str, sizeof(time_str), "%Y%m%d%H%M%S", tm);
  res = system(tmp_str_printf("cd %s && tar -cJf backups/%s.tar.xz calendars", user_dir, time_str));
  g_message("User Data: %s backup at %s", res == 0 ? "Created" : "Failed to create",
            tmp_str_printf("%s/%s.tar.xz", backups_dir, time_str));
}

static void migrate_from_46() {
  g_autofree gchar *filename = g_build_filename(user_dir, "data.json", NULL);
  if (!g_file_test(filename, G_FILE_TEST_EXISTS)) return;
  g_message("User Data: Migrate from 46.x");
  g_autoptr(GError) error = NULL;
  g_autoptr(JsonParser) parser = json_parser_new();
  json_parser_load_from_file(parser, filename, &error);
  if (error != NULL) {
    g_critical("Unable to parse '%s': %s", filename, error->message);
    return;
  }

  JsonObject *root = json_node_get_object(json_parser_get_root(parser));

  // Process tags
  JsonArray *tags_arr = json_object_get_array_member(root, "tags");
  if (tags_arr) {
    g_autoptr(GStrvBuilder) tags_builder = g_strv_builder_new();
    for_range(i, 0, json_array_get_length(tags_arr)) g_strv_builder_add(tags_builder, json_array_get_string_element(tags_arr, i));
    GStrv tags = g_strv_builder_end(tags_builder);
    errands_settings_set_tags(state.settings, tags);
  }

  // Process lists
  JsonArray *lists = json_object_get_array_member(root, "lists");
  for_range(i, 0, json_array_get_length(lists)) {
    JsonObject *list = json_node_get_object(json_array_get_element(lists, i));
    const gchar *list_uid = json_object_get_string_member(list, "uid");
    const gchar *list_name = json_object_get_string_member(list, "name");
    const gchar *list_color = json_object_get_string_member(list, "color");
    gboolean list_deleted = json_object_get_boolean_member(list, "deleted");
    gboolean list_synced = json_object_get_boolean_member(list, "synced");

    g_autoptr(ErrandsTaskListItem) list_item =
        errands_task_list_item_create(list_uid, list_name, list_color, list_deleted, list_synced);

    // Process tasks
    JsonArray *tasks = json_object_get_array_member(root, "tasks");
    for_range(j, 0, json_array_get_length(tasks)) {
      JsonObject *task = json_node_get_object(json_array_get_element(tasks, j));
      const gchar *task_list_uid = json_object_get_string_member(task, "list_uid");
      if (!g_str_equal(task_list_uid, list_uid)) continue;

      // Process attachments
      JsonArray *task_attachments_arr = json_object_get_array_member(task, "attachments");
      g_autoptr(GStrvBuilder) attachments_builder = g_strv_builder_new();
      for_range(k, 0, json_array_get_length(task_attachments_arr))
          g_strv_builder_add(attachments_builder, json_array_get_string_element(task_attachments_arr, k));
      g_auto(GStrv) attachments = g_strv_builder_end(attachments_builder);

      // Process tags
      JsonArray *task_tags_arr = json_object_get_array_member(task, "tags");
      g_autoptr(GStrvBuilder) tags_builder = g_strv_builder_new();
      for_range(k, 0, json_array_get_length(task_tags_arr))
          g_strv_builder_add(tags_builder, json_array_get_string_element(task_tags_arr, k));
      g_auto(GStrv) tags = g_strv_builder_end(tags_builder);

      // Process properties
      const gchar *uid = json_object_get_string_member(task, "uid");
      const gchar *text = json_object_get_string_member(task, "text");
      const gchar *parent = json_object_get_string_member(task, "parent");
      const gchar *changed = json_object_get_string_member(task, "changed_at");
      const gchar *created = json_object_get_string_member(task, "created_at");
      const gchar *due = json_object_get_string_member(task, "due_date");
      const gchar *notes = json_object_get_string_member(task, "notes");
      const gchar *rrule = json_object_get_string_member(task, "rrule");
      const gchar *start = json_object_get_string_member(task, "start_date");
      gboolean completed = json_object_get_boolean_member(task, "completed");
      gboolean deleted = json_object_get_boolean_member(task, "deleted");
      gboolean notified = json_object_get_boolean_member(task, "notified");
      gboolean synced = json_object_get_boolean_member(task, "synced");
      gint64 priority = json_object_get_int_member(task, "priority");
      gint64 percent_complete = json_object_get_int_member(task, "percent_complete");

      // Create iCalendar event
      icalcomponent *ical = icalcomponent_new_vtodo();

      if (completed) errands_data_set_completed(ical, icaltime_now());
      if (tags) errands_data_set_tags(ical, tags);
      if (changed) errands_data_set_changed(ical, icaltime_from_string(changed));
      if (created) errands_data_set_created(ical, icaltime_from_string(created));
      if (due) errands_data_set_due(ical, icaltime_from_string(due));
      if (notes) errands_data_set_notes(ical, notes);
      if (parent) errands_data_set_parent(ical, parent);
      if (percent_complete) errands_data_set_percent(ical, percent_complete);
      if (priority) errands_data_set_priority(ical, priority);
      if (rrule) {
        struct icalrecurrencetype *rrule_ = icalrecurrencetype_new_from_string(rrule);
        if (rrule_) {
          errands_data_set_rrule(ical, rrule_);
          icalrecurrencetype_unref(rrule_);
        }
      }
      if (start) errands_data_set_start(ical, icaltime_from_string(start));
      if (text) errands_data_set_text(ical, text);
      if (uid) errands_data_set_uid(ical, uid);
      if (attachments) errands_data_set_attachments(ical, attachments);
      errands_data_set_deleted(ical, deleted);
      errands_data_set_notified(ical, notified);
      errands_data_set_synced(ical, synced);
      icalcomponent_add_component(list_item->ical, ical);
    }
    errands_task_list_item_save_now(list_item);
  }
  remove(filename);
  g_message("User Data: Migrated successfully");
}

static gint task_lists_sort_func(gconstpointer a, gconstpointer b, gpointer data) {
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

// ---------- PUBLIC FUNCTIONS ---------- //

void errands_data_init() {
  task_lists_model = g_list_store_new(ERRANDS_TYPE_TASK_LIST_ITEM);
  user_dir = g_build_filename(g_get_user_data_dir(), "errands", NULL);
  calendars_dir = g_build_filename(user_dir, "calendars", NULL);

  g_mkdir_with_parents(calendars_dir, 0755);
  migrate_from_46();
  create_backup();

  icalproperty_set_allow_empty_properties(true);

  // --- Load lists --- //

  g_autoptr(GDir) dir = g_dir_open(calendars_dir, 0, NULL);
  if (!dir) return;
  TIMER_START;
  const char *filename = NULL;
  int n = 0;
  while ((filename = g_dir_read_name(dir))) {
    if (!g_str_has_suffix(filename, ".ics")) continue;
    g_autofree gchar *path = g_build_filename(calendars_dir, filename, NULL);
    g_autoptr(ErrandsTaskListItem) item = errands_task_list_item_load_from_ics(path);
    if (!item) continue;
    if (errands_data_get_deleted(item->ical)) {
      errands_sync_push_list(item);
      remove(path);
      continue;
    }
    g_list_store_append(task_lists_model, item);
    g_message("User Data: Loaded calendar: %s", item->uid);
    n++;
  }
  errands_data_sort_task_lists();
  g_message("User Data: Loaded %d task-lists in %f sec.", n, TIMER_ELAPSED_MS);
}

void errands_data_cleanup(void) {
  g_message("User Data: Cleanup");
  if (user_dir) g_free(user_dir);
  if (calendars_dir) g_free(calendars_dir);
  g_list_store_remove_all(task_lists_model);
  g_object_unref(task_lists_model);
}

void errands_data_sort_task_lists(void) {
  g_list_store_sort(task_lists_model, task_lists_sort_func, NULL);
  guint n_items = g_list_model_get_n_items(G_LIST_MODEL(task_lists_model));
  for (guint i = 0; i < n_items; i++) {
    g_autoptr(ErrandsTaskListItem) item = g_list_model_get_item(G_LIST_MODEL(task_lists_model), i);
    int position = i + 1;
    if (errands_data_get_position(item->ical) == position) continue;
    errands_data_set_position(item->ical, position);
    errands_task_list_item_save_now(item);
  }
}

// ---------- PROPERTIES ---------- //

static icalproperty *get_x_prop(icalcomponent *ical, const char *xprop, const char *default_val) {
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_X_PROPERTY);
  while (property) {
    const char *name = icalproperty_get_x_name(property);
    if (name && g_str_equal(name, xprop)) return property;
    property = icalcomponent_get_next_property(ical, ICAL_X_PROPERTY);
  }
  if (!default_val) return NULL;
  property = icalproperty_new_x(default_val);
  icalproperty_set_x_name(property, xprop);
  icalcomponent_add_property(ical, property);
  return property;
}

static const char *get_x_prop_value(icalcomponent *ical, const char *xprop, const char *default_val) {
  icalproperty *property = get_x_prop(ical, xprop, default_val);
  if (!property) return NULL;
  return icalproperty_get_x(property);
}

static void set_x_prop_value(icalcomponent *ical, const char *xprop, const char *val) {
  icalproperty *property = get_x_prop(ical, xprop, val);
  if (!val) {
    if (property) icalcomponent_remove_property(ical, property);
    return;
  }
  if (property) icalproperty_set_x(property, val);
}

// --- BOOL --- //

bool errands_data_get_cancelled(icalcomponent *ical) {
  icalproperty_status status = icalcomponent_get_status(ical);
  return status == ICAL_STATUS_CANCELLED;
}

bool errands_data_get_deleted(icalcomponent *ical) {
  const char *val = get_x_prop_value(ical, "X-ERRANDS-DELETED", "0");
  return STR_TO_BOOL(val);
}

bool errands_data_get_notified(icalcomponent *ical) {
  const char *val = get_x_prop_value(ical, "X-ERRANDS-NOTIFIED", "0");
  return STR_TO_BOOL(val);
}

bool errands_data_get_synced(icalcomponent *ical) {
  const char *val = get_x_prop_value(ical, "X-ERRANDS-SYNCED", "0");
  return STR_TO_BOOL(val);
}

bool errands_data_is_completed(icalcomponent *ical) {
  icaltimetype time = errands_data_get_completed(ical);
  return !icaltime_is_null_time(time);
}

bool errands_data_is_due(icalcomponent *ical) {
  icaltimetype due_time = errands_data_get_due(ical);
  if (icaltime_is_null_time(due_time)) return false;
  bool is_due = false;
  if (icaltime_is_date(due_time)) {
    icaltimetype today = icaltime_today();
    is_due = icaltime_compare_date_only(due_time, today) < 1;
  } else {
    icaltimetype now = icaltime_now();
    is_due = icaltime_compare(due_time, now) < 1;
  }
  return is_due;
}

void errands_data_set_cancelled(icalcomponent *ical, bool value) {
  icalcomponent_set_status(ical, value ? ICAL_STATUS_CANCELLED : ICAL_STATUS_NEEDSACTION);
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}

void errands_data_set_deleted(icalcomponent *ical, bool value) {
  set_x_prop_value(ical, "X-ERRANDS-DELETED", BOOL_TO_STR_NUM(value));
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}

void errands_data_set_notified(icalcomponent *ical, bool value) {
  set_x_prop_value(ical, "X-ERRANDS-NOTIFIED", BOOL_TO_STR_NUM(value));
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}

void errands_data_set_synced(icalcomponent *ical, bool value) {
  set_x_prop_value(ical, "X-ERRANDS-SYNCED", BOOL_TO_STR_NUM(value));
}

// --- INT --- //

int errands_data_get_percent(icalcomponent *ical) {
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_PERCENTCOMPLETE_PROPERTY);
  return property ? icalproperty_get_percentcomplete(property) : 0;
}

int errands_data_get_priority(icalcomponent *ical) {
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_PRIORITY_PROPERTY);
  return property ? icalproperty_get_priority(property) : 0;
}

int errands_data_get_position(icalcomponent *ical) {
  const char *val = get_x_prop_value(ical, "X-ERRANDS-POSITION", "0");
  return atoi(val);
}

void errands_data_set_percent(icalcomponent *ical, int value) {
  // PERCENT-COMPLETE may occur only once. Drop every copy instead of updating the first: a task that arrived
  // with two kept the stale one (e.g. 100 next to 0 after reopening a repeating task).
  icalproperty *property;
  while ((property = icalcomponent_get_first_property(ical, ICAL_PERCENTCOMPLETE_PROPERTY))) {
    icalcomponent_remove_property(ical, property);
    icalproperty_free(property);
  }
  icalcomponent_add_property(ical, icalproperty_new_percentcomplete(value));
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}

void errands_data_set_priority(icalcomponent *ical, int value) {
  value = CLAMP(value, 0, 9);
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_PRIORITY_PROPERTY);
  if (property) icalproperty_set_priority(property, value);
  else icalcomponent_add_property(ical, icalproperty_new_priority(value));

  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}

void errands_data_set_position(icalcomponent *ical, int value) {
  set_x_prop_value(ical, "X-ERRANDS-POSITION", tmp_str_printf("%d", value));
}

// --- STRING --- //

const char *errands_data_get_color(icalcomponent *ical) {
  if (icalcomponent_isa(ical) == ICAL_VCALENDAR_COMPONENT) return get_x_prop_value(ical, "X-APPLE-CALENDAR-COLOR", NULL);
  else {
    icalproperty *property = icalcomponent_get_first_property(ical, ICAL_COLOR_PROPERTY);
    return property ? icalproperty_get_color(property) : NULL;
  }
}

const char *errands_data_get_list_name(icalcomponent *ical) { return get_x_prop_value(ical, "X-WR-CALNAME", "Untitled"); }

const char *errands_data_get_list_description(icalcomponent *ical) { return get_x_prop_value(ical, "X-WR-CALDESC", NULL); }

const char *errands_data_get_notes(icalcomponent *ical) { return icalcomponent_get_description(ical); }

const char *errands_data_get_parent(icalcomponent *ical) {
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_RELATEDTO_PROPERTY);
  return property ? icalproperty_get_relatedto(property) : NULL;
}

const char *errands_data_get_text(icalcomponent *ical) { return icalcomponent_get_summary(ical); }

const char *errands_data_get_uid(icalcomponent *ical) {
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_UID_PROPERTY);
  return property ? icalproperty_get_uid(property) : NULL;
}

void errands_data_set_notes(icalcomponent *ical, const char *value) {
  if (!value || !*value) {
    icalproperty *property = icalcomponent_get_first_property(ical, ICAL_DESCRIPTION_PROPERTY);
    if (property) icalcomponent_remove_property(ical, property);
  } else icalcomponent_set_description(ical, value);
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}

void errands_data_set_color(icalcomponent *ical, const char *value) {
  const char *color = value;
  g_autofree char *fixed_color = NULL;
  if (color && *color && !g_str_has_prefix(color, "#") && strlen(color) != 7) {
    fixed_color = g_strndup(color, 7);
    color = fixed_color;
  }
  if (icalcomponent_isa(ical) == ICAL_VCALENDAR_COMPONENT) {
    if (!color || !*color) color = generate_hex_as_str();
    set_x_prop_value(ical, "X-APPLE-CALENDAR-COLOR", color);
  } else {
    icalproperty *property = icalcomponent_get_first_property(ical, ICAL_COLOR_PROPERTY);
    if (!color || !*color) {
      if (property) icalcomponent_remove_property(ical, property);
    } else if (property) icalproperty_set_color(property, color);
    else icalcomponent_add_property(ical, icalproperty_new_color(color));
    errands_data_set_changed(ical, icaltime_now());
  }
  errands_data_set_synced(ical, false);
}

void errands_data_set_list_name(icalcomponent *ical, const char *value) {
  set_x_prop_value(ical, "X-WR-CALNAME", value);
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}

void errands_data_set_list_description(icalcomponent *ical, const char *value) {
  set_x_prop_value(ical, "X-WR-CALDESC", value);
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}

void errands_data_set_parent(icalcomponent *ical, const char *value) {
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_RELATEDTO_PROPERTY);
  if (!value || g_str_equal(value, "")) {
    if (property) icalcomponent_remove_property(ical, property);
  } else {
    if (property) icalproperty_set_relatedto(property, value);
    else icalcomponent_add_property(ical, icalproperty_new_relatedto(value));
  }
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}

void errands_data_set_text(icalcomponent *ical, const char *value) {
  if (!value || !*value) {
    icalproperty *property = icalcomponent_get_first_property(ical, ICAL_SUMMARY_PROPERTY);
    if (property) icalcomponent_remove_property(ical, property);
  } else icalcomponent_set_summary(ical, value);
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}

void errands_data_set_uid(icalcomponent *ical, const char *value) {
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_UID_PROPERTY);
  if (!value || !*value) {
    if (property) icalcomponent_remove_property(ical, property);
  } else {
    if (property) return;
    icalcomponent_add_property(ical, icalproperty_new_uid(value));
  }
  errands_data_set_synced(ical, FALSE);
  errands_data_set_changed(ical, icaltime_now());
}

// --- RRULE --- //

struct icalrecurrencetype *errands_data_get_rrule(icalcomponent *ical) {
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_RRULE_PROPERTY);
  return property ? icalproperty_get_rrule(property) : NULL;
}

bool errands_data_set_rrule(icalcomponent *ical, struct icalrecurrencetype *value) {
  bool is_no_recurrence = !value || (value && value->freq == ICAL_NO_RECURRENCE);
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_RRULE_PROPERTY);
  if (is_no_recurrence) {
    if (property) icalcomponent_remove_property(ical, property);
  } else {
    if (property) icalproperty_set_rrule(property, value);
    else icalcomponent_add_property(ical, icalproperty_new_rrule(value));
  }
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());

  return true;
}

// --- STRV --- //

GStrv errands_data_get_attachments(icalcomponent *ical) {
  if (!ical) return NULL;

  const char *val = get_x_prop_value(ical, "X-ERRANDS-ATTACHMENTS", NULL);
  return val ? g_strsplit(val, ",", -1) : NULL;
}

GStrv errands_data_get_tags(icalcomponent *ical) {
  if (!ical) return NULL;

  g_autoptr(GStrvBuilder) builder = g_strv_builder_new();
  for (icalproperty *p = icalcomponent_get_first_property(ical, ICAL_CATEGORIES_PROPERTY); p;
       p = icalcomponent_get_next_property(ical, ICAL_CATEGORIES_PROPERTY)) {
    g_strv_builder_add(builder, icalproperty_get_categories(p));
  }
  GStrv res = g_strv_builder_end(builder);
  return (res && res[0]) ? res : NULL;
}

void errands_data_set_attachments(icalcomponent *ical, GStrv value) {
  if (!value) set_x_prop_value(ical, "X-ERRANDS-ATTACHMENTS", NULL);
  else {
    g_autofree gchar *str = g_strjoinv(",", value);
    set_x_prop_value(ical, "X-ERRANDS-ATTACHMENTS", str);
  }
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}

void errands_data_set_tags(icalcomponent *ical, GStrv value) {
  g_autoptr(GPtrArray) properties = g_ptr_array_new();
  for (icalproperty *property = icalcomponent_get_first_property(ical, ICAL_CATEGORIES_PROPERTY); property;
       property = icalcomponent_get_next_property(ical, ICAL_CATEGORIES_PROPERTY))
    g_ptr_array_add(properties, property);
  for (guint i = 0; i < properties->len; i++) icalcomponent_remove_property(ical, g_ptr_array_index(properties, i));
  if (value)
    for (gsize i = 0; value[i]; i++)
      if (*value[i]) icalcomponent_add_property(ical, icalproperty_new_categories(value[i]));
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}

gboolean errands_data_add_tag(icalcomponent *ical, const char *tag) {
  for (icalproperty *p = icalcomponent_get_first_property(ical, ICAL_CATEGORIES_PROPERTY); p;
       p = icalcomponent_get_next_property(ical, ICAL_CATEGORIES_PROPERTY)) {
    const char *t = icalproperty_get_categories(p);
    if (g_strcmp0(tag, t) == 0) return FALSE;
  }
  icalcomponent_add_property(ical, icalproperty_new_categories(tag));
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
  return TRUE;
}

bool errands_data_remove_tag(icalcomponent *ical, const char *tag) {
  g_autoptr(GPtrArray) properties = g_ptr_array_new();
  for (icalproperty *property = icalcomponent_get_first_property(ical, ICAL_CATEGORIES_PROPERTY); property;
       property = icalcomponent_get_next_property(ical, ICAL_CATEGORIES_PROPERTY))
    g_ptr_array_add(properties, property);
  gboolean removed = FALSE;
  for (guint i = 0; i < properties->len; i++) {
    icalproperty *property = g_ptr_array_index(properties, i);
    const char *value = icalproperty_get_categories(property);
    if (!removed && g_strcmp0(tag, value) == 0) {
      icalcomponent_remove_property(ical, property);
      removed = TRUE;
    }
  }
  if (removed) {
    errands_data_set_synced(ical, false);
    errands_data_set_changed(ical, icaltime_now());
  }
  return removed;
}

// --- TIME --- //

icaltimetype errands_data_get_changed(icalcomponent *ical) {
  icaltimetype result = {0};
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_LASTMODIFIED_PROPERTY);
  if (property) result = icalproperty_get_lastmodified(property);
  else {
    property = icalcomponent_get_first_property(ical, ICAL_DTSTAMP_PROPERTY);
    // Some clients (e.g. Tasks.org) don't write LAST-MODIFIED; fall back to DTSTAMP.
    // Don't write anything back: a getter that stamps the task makes it look locally changed.
    if (property) result = icalproperty_get_dtstamp(property);
    else return icaltime_null_time();
  }
  return utc_to_local(result);
}

icaltimetype errands_data_get_completed(icalcomponent *ical) {
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_COMPLETED_PROPERTY);
  if (property) return utc_to_local(icalproperty_get_completed(property));
  return icaltime_null_time();
}

icaltimetype errands_data_get_created(icalcomponent *ical) {
  icaltimetype result = {0};
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_CREATED_PROPERTY);
  if (property) result = icalproperty_get_created(property);
  else {
    // Read-only fallback. This runs in the sort comparator: writing CREATED here marked tasks unsynced,
    // gave them LAST-MODIFIED = now and re-uploaded them just because the list was sorted.
    property = icalcomponent_get_first_property(ical, ICAL_DTSTAMP_PROPERTY);
    if (property) result = icalproperty_get_dtstamp(property);
    else return icaltime_null_time();
  }
  return utc_to_local(result);
}

icaltimetype errands_data_get_due(icalcomponent *ical) { return utc_to_local(icalcomponent_get_due(ical)); }
icaltimetype errands_data_get_end(icalcomponent *ical) { return utc_to_local(icalcomponent_get_dtend(ical)); }
icaltimetype errands_data_get_start(icalcomponent *ical) { return utc_to_local(icalcomponent_get_dtstart(ical)); }

void errands_data_set_changed(icalcomponent *ical, icaltimetype value) {
  value = local_to_utc(value);
  icalcomponent_set_dtstamp(ical, value);
  icalproperty *last_modified = icalcomponent_get_first_property(ical, ICAL_LASTMODIFIED_PROPERTY);
  if (last_modified) {
    icalproperty_set_lastmodified(last_modified, value);
  } else icalcomponent_add_property(ical, icalproperty_new_lastmodified(value));
}

void errands_data_set_completed(icalcomponent *ical, icaltimetype value) {
  value = local_to_utc(value);
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_COMPLETED_PROPERTY);
  if (icaltime_is_null_time(value)) {
    if (property) icalcomponent_remove_property(ical, property);
    errands_data_set_percent(ical, 0);
    icalcomponent_set_status(ical, ICAL_STATUS_NEEDSACTION);
  } else {
    if (property) icalproperty_set_completed(property, value);
    else icalcomponent_add_property(ical, icalproperty_new_completed(value));
    errands_data_set_percent(ical, 100);
    icalcomponent_set_status(ical, ICAL_STATUS_COMPLETED);
  }
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}

void errands_data_set_created(icalcomponent *ical, icaltimetype value) {
  value = local_to_utc(value);
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_CREATED_PROPERTY);
  if (icaltime_is_null_time(value)) {
    if (property) icalcomponent_remove_property(ical, property);
  } else if (property) icalproperty_set_created(property, value);
  else icalcomponent_add_property(ical, icalproperty_new_created(value));
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}

void errands_data_set_due(icalcomponent *ical, icaltimetype value) {
  value = local_to_utc(value);
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_DUE_PROPERTY);
  if (icaltime_is_null_time(value)) {
    if (property) icalcomponent_remove_property(ical, property);
  } else icalcomponent_set_due(ical, value);
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}

void errands_data_set_end(icalcomponent *ical, icaltimetype value) {
  value = local_to_utc(value);
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_DTEND_PROPERTY);
  if (icaltime_is_null_time(value)) {
    if (property) icalcomponent_remove_property(ical, property);
  } else icalcomponent_set_dtend(ical, value);
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}

void errands_data_set_start(icalcomponent *ical, icaltimetype value) {
  value = local_to_utc(value);
  icalproperty *property = icalcomponent_get_first_property(ical, ICAL_DTSTART_PROPERTY);
  if (icaltime_is_null_time(value)) {
    if (property) icalcomponent_remove_property(ical, property);
  } else icalcomponent_set_dtstart(ical, value);
  errands_data_set_synced(ical, false);
  errands_data_set_changed(ical, icaltime_now());
}
