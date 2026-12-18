// Copyright (c) 2026 Vlad Krupinskii <vladkrupinskii@gmail.com>
// SPDX-License-Identifier: Zlib

#pragma once

#include "data.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include <gio/gio.h>
#include <glib.h>
#include <gtk/gtk.h>
#include <libical/ical.h>

#define STR_TO_BOOL(str)     (g_str_equal((str), "1") || g_str_equal((str), "true"))
#define BOOL_TO_STR_NUM(val) ((val) ? "1" : "0")

// Print TODO formatted message.
#define TODO(format, ...) fprintf(stderr, "%s:%d:%s: TODO: " format "\n", __FILE__, __LINE__, __func__, ##__VA_ARGS__)
#define HERE              fprintf(stderr, "%s:%d:%s: HERE\n", __FILE__, __LINE__, __func__)

#define for_range(var, idx_start, idx_end)  for (gint64 var = (gint64)(idx_start); var < (gint64)(idx_end); ++var)
#define for_item_in_gptrarray(T, item, arr) for (T *item = (T *)arr->pdata; item < arr->pdata + arr->len; item++)
#define CONTINUE_IF(statement)                                                                                                   \
  if (statement) continue
#define CONTINUE_IF_NOT(statement)                                                                                               \
  if (!(statement)) continue

// Get current time
#define TIME_NOW time(NULL)
// Start timer
#define TIMER_START clock_t __timer_start = clock();
// Get elapsed time in milliseconds
#define TIMER_ELAPSED_MS ((double)(clock() - __timer_start) / CLOCKS_PER_SEC)
// Generate random seed
#define RANDOM_SEED() srand((unsigned int)(TIME_NOW ^ getpid()));

#define errands_util_replace_string(str_p, new_str)                                                                              \
  do {                                                                                                                           \
    g_clear_pointer((str_p), g_free);                                                                                            \
    *(str_p) = g_strdup((new_str));                                                                                              \
  } while (0)

// This is temporary buffer for printing formatted strings.
// If you need to get formatted string but not wanting to use malloc, use this.
// Default size is 8192 bytes. You can change it by defining TB_TMP_STR_BUFFER_SIZE.
// When buffer is full - starts overriding buffer from the beginning.
static inline const char *tmp_str_printf(const char *format, ...) {
#define BUFFER_SIZE 4096

  static char buffer[BUFFER_SIZE];
  static size_t offset = 0;

  if (!format) return NULL;

  va_list args;
  va_start(args, format);
  va_list args_copy;
  va_copy(args_copy, args);
  int len = vsnprintf(NULL, 0, format, args_copy);
  va_end(args_copy);
  if (len < 0) {
    va_end(args);
    return "";
  }

  if ((size_t)len >= BUFFER_SIZE - offset - 1) offset = 0;
  // Print the string
  vsnprintf(buffer + offset, BUFFER_SIZE - offset, format, args);
  const char *result = buffer + offset;
  offset += len + 1;
  va_end(args);

  return result;

#undef BUFFER_SIZE
}

static inline const char *generate_hex_as_str() {
  static char hex[8] = {0};
  sprintf(hex, "#%06x", rand() % 0xFFFFFF);
  return hex;
}

static inline int cmd_run_stdout(const char *cmd, char **std_out) {
  if (!cmd || !std_out) return -1;
  *std_out = NULL;
  FILE *fp = popen(cmd, "r");
  if (!fp) return -1;
  size_t cap = 4096;
  size_t len = 0;
  char *buf = malloc(cap);
  if (!buf) {
    pclose(fp);
    return -1;
  }
  // Read in chunks
  while (1) {
    // Ensure we have space for at least 1 more byte plus null terminator
    if (cap - len < 2) {
      size_t newcap = cap * 2;
      char *tmp = realloc(buf, newcap);
      if (!tmp) {
        free(buf);
        pclose(fp);
        return -1;
      }
      buf = tmp;
      cap = newcap;
    }
    size_t to_read = cap - len - 1; // Leave room for null terminator
    size_t nread = fread(buf + len, 1, to_read, fp);
    if (nread == 0) break;
    len += nread;
    if (ferror(fp)) {
      free(buf);
      pclose(fp);
      return -1;
    }
  }
  buf[len] = '\0';
  int status = pclose(fp);
  if (status == -1) {
    free(buf);
    return -1;
  }
  // Convert wait status to exit code
#ifdef WIFEXITED
  if (WIFEXITED(status)) {
    status = WEXITSTATUS(status);
  } else if (WIFSIGNALED(status)) {
    // Command terminated by signal, return negative signal number
    status = -WTERMSIG(status);
  }
  // else keep the raw status
#endif
  // Shrink buffer to actual size if significantly smaller
  if (len + 1 < cap / 2) {
    char *tmp = realloc(buf, len + 1);
    if (tmp) buf = tmp;
    // If realloc fails, we keep the original buffer (not a critical error)
  }
  *std_out = buf;
  return status;
}

// Get children of the widget
static inline GPtrArray *get_children(GtkWidget *parent) {
  GPtrArray *children = g_ptr_array_new();
  GtkWidget *first_child = gtk_widget_get_first_child(parent);
  if (first_child) {
    g_ptr_array_add(children, first_child);
    GtkWidget *next_child = gtk_widget_get_next_sibling(first_child);
    while (next_child) {
      g_ptr_array_add(children, next_child);
      next_child = gtk_widget_get_next_sibling(next_child);
    }
  }
  return children;
}

static inline void get_children_to_array(GtkWidget *parent, GPtrArray *children) {
  GtkWidget *first_child = gtk_widget_get_first_child(parent);
  if (first_child) {
    g_ptr_array_add(children, first_child);
    GtkWidget *next_child = gtk_widget_get_next_sibling(first_child);
    while (next_child) {
      g_ptr_array_add(children, next_child);
      next_child = gtk_widget_get_next_sibling(next_child);
    }
  }
}

static inline void get_children_sized(GtkWidget *parent, GtkWidget **children, size_t n) {
  GtkWidget *first_child = gtk_widget_get_first_child(parent);
  if (first_child) {
    children[0] = first_child;
    GtkWidget *next_child = gtk_widget_get_next_sibling(first_child);
    for (size_t i = 1; i < n && next_child; i++) {
      children[i] = next_child;
      next_child = gtk_widget_get_next_sibling(next_child);
    }
  }
}

#define for_child_in_parent(child, parent)                                                                                       \
  for (GtkWidget *child = gtk_widget_get_first_child(parent); child; child = gtk_widget_get_next_sibling(child))

static inline void gtk_box_remove_all(GtkWidget *box) {
  GtkWidget *child;
  while ((child = gtk_widget_get_first_child(box))) gtk_box_remove(GTK_BOX(box), child);
}

// Function to trim leading and trailing whitespace
static inline char *string_trim(char *str) {
  // Trim leading whitespace
  while (isspace((unsigned char)*str)) str++;
  // Trim trailing whitespace
  char *end = str + strlen(str) - 1;
  while (end > str && isspace((unsigned char)*end)) end--;
  // Null terminate the trimmed string
  *(end + 1) = '\0';
  return str;
}

static inline const char *gdk_rgba_to_str(const GdkRGBA *rgba) {
  if (rgba->red == 0 && rgba->green == 0 && rgba->blue == 0 && rgba->alpha == 0) return NULL;
  int r = (int)(rgba->red * 255);
  int g = (int)(rgba->green * 255);
  int b = (int)(rgba->blue * 255);
  return tmp_str_printf("#%02X%02X%02X", r, g, b);
}

// Add shortcut to the widget
static inline void errands_add_shortcut(GtkWidget *widget, const char *trigger, const char *action) {
  GtkEventController *ctrl = gtk_shortcut_controller_new();
  gtk_shortcut_controller_set_scope(GTK_SHORTCUT_CONTROLLER(ctrl), GTK_SHORTCUT_SCOPE_GLOBAL);
  GtkShortcut *sc = gtk_shortcut_new(gtk_shortcut_trigger_parse_string(trigger), gtk_shortcut_action_parse_string(action));
  gtk_shortcut_controller_add_shortcut(GTK_SHORTCUT_CONTROLLER(ctrl), sc);
  gtk_widget_add_controller(widget, ctrl);
}

// static inline bool g_strv_eq(GStrv a, GStrv b) {
//   guint a_len = a ? g_strv_length(a) : 0;
//   guint b_len = b ? g_strv_length(b) : 0;
//   if (a_len != b_len) return false;
//   return a && b ? g_strv_equal((const gchar *const *)a, (const gchar *const *)b) : false;
// }

static inline guint g_strv_hash(GStrv s) {
  guint hash = 0;
  if (s)
    for (; *s; s++) hash = hash * 31u + g_str_hash(*s);
  return hash;
}

static inline void g_strv_print(GStrv s) {
  if (!s) return;
  for_range(i, 0, g_strv_length(s)) g_print("%s ", s[i]);
  g_print("\n");
}

static inline gint g_strv_sort_func(gconstpointer a, gconstpointer b, gpointer data) {
  return g_utf8_collate(*(const gchar **)a, *(const gchar **)b);
}

static inline void g_strv_sort(GStrv strv) {
  if (!strv || !*strv) return;
  g_sort_array(strv, g_strv_length(strv), sizeof(const gchar *), g_strv_sort_func, NULL);
}

static inline GSimpleActionGroup *errands_add_action_group(void *widget, const char *group_name) {
  g_autoptr(GSimpleActionGroup) ag = g_simple_action_group_new();
  gtk_widget_insert_action_group(GTK_WIDGET(widget), group_name, G_ACTION_GROUP(ag));
  return ag;
}

static inline GSimpleAction *errands_add_action(GSimpleActionGroup *ag, const char *name, void *cb, void *data,
                                                const char *param_str) {
  g_autoptr(GVariantType) vtype = param_str ? g_variant_type_new(param_str) : NULL;
  g_autoptr(GSimpleAction) action = g_simple_action_new(name, vtype);
  g_signal_connect(action, "activate", G_CALLBACK(cb), data);
  g_action_map_add_action(G_ACTION_MAP(ag), G_ACTION(action));
  return action;
}

// Adds a stateful action to the action group.
// Callback is called when the state changes.
// Its type is `void (*cb)(GSimpleAction *action, GVariant *value, gpointer cb_data)`
static inline void errands_add_stateful_action(GSimpleActionGroup *ag, const char *name, const GVariantType *param_type,
                                               GVariant *initial_state, void *cb, void *cb_data) {
  g_autoptr(GSimpleAction) action = g_simple_action_new_stateful(name, param_type, initial_state);
  g_signal_connect(action, "change-state", G_CALLBACK(cb), cb_data);
  g_action_map_add_action(G_ACTION_MAP(ag), G_ACTION(action));
}

static inline gchar *str_to_markup(const char *str) {
  if (!str) return NULL;

  g_autoptr(GError) error = NULL;
  g_autofree gchar *escaped_text = g_markup_escape_text(str, -1);
  const char *pattern = "(http[s]?://[\\w\\-\\.]+(:\\d+)?(/\\S*)?)";
  g_autoptr(GRegex) regex = g_regex_new(pattern, G_REGEX_CASELESS, 0, &error);
  if (error) return NULL;
  gchar *markup = g_regex_replace(regex, escaped_text, -1, 0, "<a href=\"\\0\">\\0</a>", 0, &error);
  if (error) return NULL;

  return markup;
}

static inline void gtk_widget_add_css_string(GtkWidget *widget, const gchar *css) {
  g_autoptr(GtkCssProvider) provider = gtk_css_provider_new();
  gtk_css_provider_load_from_string(provider, css);
  gtk_style_context_add_provider_for_display(gtk_widget_get_display(widget), GTK_STYLE_PROVIDER(provider),
                                             GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
}

static inline void gtk_widget_set_color(GtkWidget *widget, const char *color) {
  g_assert_nonnull(widget);

  // Remove any existing custom color classes
  g_auto(GStrv) classes = gtk_widget_get_css_classes(widget);
  for (int i = 0; classes[i]; i++)
    if (g_str_has_prefix(classes[i], "custom-color-")) gtk_widget_remove_css_class(widget, classes[i]);

  // Remove previously-installed provider for this widget
  GtkCssProvider *old_provider = g_object_get_data(G_OBJECT(widget), "custom-color-provider");
  if (old_provider) {
    gtk_style_context_remove_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(old_provider));
    g_object_set_data(G_OBJECT(widget), "custom-color-provider", NULL);
  }

  if (!color) return;

  // Parse color string
  GdkRGBA rgba = {0};
  gboolean res = gdk_rgba_parse(&rgba, color);
  if (!res) return;
  const char *bg = gdk_rgba_to_str(&rgba);
  g_autofree gchar *css_class = g_strdup_printf("custom-color-%s", bg + 1);
  gtk_widget_add_css_class(widget, css_class);

  // Determine contrasting foreground color usinng YIQ formula
  double brightness = (rgba.red * 0.299) + (rgba.green * 0.587) + (rgba.blue * 0.114);
  const char *fg = brightness < 0.6 ? "white" : "black";

  // Build CSS rule and load it into a fresh provider
  const char *css_fmt = ".%s { background-color: %s; color: %s; }";
  g_autofree gchar *css = g_strdup_printf(css_fmt, css_class, bg, fg);
  g_autoptr(GtkCssProvider) provider = gtk_css_provider_new();
  gtk_css_provider_load_from_string(provider, css);
  gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(provider),
                                             GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_set_data(G_OBJECT(widget), "custom-color-provider", provider);
}

// static inline void errands_widget_add_shortcut(gpointer widget, const gchar *trigger, gpointer cb, gpointer data) {
//   GtkEventController *ctrl = gtk_shortcut_controller_new();
//   GtkShortcutTrigger *tg = gtk_shortcut_trigger_parse_string(trigger);
//   GtkShortcutAction *action = gtk_callback_action_new(GtkShortcutFunc callback, gpointer data, GDestroyNotify destroy);
//   GtkShortcut *shortcut = gtk_shortcut_new(tg, action);
//   gtk_shortcut_controller_add_shortcut(GTK_SHORTCUT_CONTROLLER(ctrl), shortcut);
// }

// ---------- LIST MODELS ---------- //

static inline void g_list_store_remove_data(GListStore *model, gpointer data) {
  if (!model || !data) return;
  guint pos;
  if (g_list_store_find(model, data, &pos)) g_list_store_remove(model, pos);
}

static inline void run_in_thread(GTaskThreadFunc fn, gpointer task_data, GAsyncReadyCallback finish_cb, gpointer finish_data) {
  GTask *task = g_task_new(NULL, NULL, finish_cb, finish_data);
  if (task_data) g_task_set_task_data(task, task_data, NULL);
  g_task_run_in_thread(task, fn);
  g_object_unref(task);
}

// ---------- ICAL ---------- //

#define for_vtodo_in_vcalendar(var, calendar)                                                                                    \
  for (icalcomponent *var = icalcomponent_get_first_component((calendar), ICAL_VTODO_COMPONENT); var;                            \
       var = icalcomponent_get_next_component((calendar), ICAL_VTODO_COMPONENT))

static inline GPtrArray *vcalendar_to_array(icalcomponent *calendar) {
  g_assert(icalcomponent_isa(calendar) == ICAL_VCALENDAR_COMPONENT);
  GPtrArray *array = g_ptr_array_new();
  for_vtodo_in_vcalendar(var, calendar) g_ptr_array_add(array, var);
  return array;
}

static inline icalcomponent *find_vtodo_by_uid(icalcomponent *ical, const char *uid) {
  icalcomponent *vtodo = icalcomponent_get_first_component(ical, ICAL_VTODO_COMPONENT);
  while (vtodo) {
    if (g_str_equal(uid, errands_data_get_uid(vtodo))) return vtodo;
    vtodo = icalcomponent_get_next_component(vtodo, ICAL_VTODO_COMPONENT);
  }
  return NULL;
}

static inline bool icaltime_is_null_date(const icaltimetype t) { return t.year == 0 && t.month == 0 && t.day == 0; }

static inline icaltimetype icaltime_merge_date_and_time(const struct icaltimetype date, const struct icaltimetype time) {
  icaltimetype result = date;
  result.hour = time.hour;
  result.minute = time.minute;
  result.second = time.second;
  result.is_date = false;
  return result;
}

static inline icaltimetype local_to_utc(icaltimetype value) {
  if (icaltime_is_null_time(value) || icaltime_is_date(value)) return value;
  g_autoptr(GDateTime) local = g_date_time_new_local(value.year, value.month, value.day, value.hour, value.minute, value.second);
  return icaltime_from_timet_with_zone(g_date_time_to_unix(local), 0, icaltimezone_get_utc_timezone());
}

static inline icaltimetype utc_to_local(icaltimetype value) {
  if (icaltime_is_null_time(value) || icaltime_is_date(value)) return value;
  // A time with a TZID (e.g. DUE;TZID=America/New_York from Tasks.org) holds wall-clock fields of that
  // zone, not UTC fields. Convert it to UTC first, otherwise it is shifted by the zone's UTC offset.
  icaltimezone *utc_zone = icaltimezone_get_utc_timezone();
  if (value.zone && value.zone != utc_zone) value = icaltime_convert_to_zone(value, utc_zone);
  g_autoptr(GDateTime) utc = g_date_time_new_utc(value.year, value.month, value.day, value.hour, value.minute, value.second);
  if (!utc) return icaltime_null_time();
  g_autoptr(GDateTime) local = g_date_time_to_local(utc);
  value.year = g_date_time_get_year(local);
  value.month = g_date_time_get_month(local);
  value.day = g_date_time_get_day_of_month(local);
  value.hour = g_date_time_get_hour(local);
  value.minute = g_date_time_get_minute(local);
  value.second = g_date_time_get_seconds(local);
  value.zone = NULL;
  value.is_daylight = 0;
  return value;
}

static inline time_t ical_to_utc_timet(icaltimetype t) {
  if (icaltime_is_null_time(t)) return 0;
  if (icaltime_is_date(t)) {
    icaltimetype midnight = t;
    midnight.hour = 0;
    midnight.minute = 0;
    midnight.second = 0;
    midnight.is_date = 0;
    midnight.is_daylight = 0;
    midnight.zone = NULL;
    icaltimetype u = local_to_utc(midnight);
    return icaltime_as_timet_with_zone(u, icaltimezone_get_utc_timezone());
  }
  if (t.zone == NULL) {
    icaltimetype u = local_to_utc(t);
    return icaltime_as_timet_with_zone(u, icaltimezone_get_utc_timezone());
  }
  // Explicit zone (including UTC): convert to UTC
  icaltimetype u = icaltime_convert_to_zone(t, icaltimezone_get_utc_timezone());
  return icaltime_as_timet_with_zone(u, icaltimezone_get_utc_timezone());
}

// Current local time, matching what the errands_data_get_*() getters return and the setters expect.
// (icaltime_from_timet_with_zone(…, NULL) yields UTC fields, so they must be converted to lcoal, not from local.)
static inline icaltimetype icaltime_now() {
  g_autoptr(GDateTime) dt = g_date_time_new_now_local();
  return utc_to_local(icaltime_from_timet_with_zone(g_date_time_to_unix(dt), 0, NULL));
}

// Today's date in the local time zone. icaltime_today() returns the date in UTC, which is
// yesterday's (east of UTC) or tomorrow's (west of UTC) date for part of the day.
// Start from icaltime_today() so that everything but the day (DATE type, zeroed time) stays as it was.
static inline icaltimetype errands_today() {
  g_autoptr(GDateTime) dt = g_date_time_new_now_local();
  icaltimetype today = icaltime_today();
  today.year = g_date_time_get_year(dt);
  today.month = g_date_time_get_month(dt);
  today.day = g_date_time_get_day_of_month(dt);
  return today;
}

// RFC 5545 requires DTSTART and DUE of a VTODO to have the same value type (DATE or DATE-TIME),
// and strict servers (sabre/dav, Baikal) reject the object otherwise with 415.
// Start for a repeating task that has none. Use the due date when there is one: a start of "today"
// lies after an overdue due date, and CalDAV servers (sabre/dav, Baikal) reject such a VTODO with 415.
static inline icaltimetype errands_default_dtstart(const icaltimetype due) {
  if (!icaltime_is_null_date(due)) return due;
  return errands_today();
}

// Make an existing start match the value type of the due date. Returns true if start was changed.
// Also moves a start that lies after the due date back to the due date: servers reject that too.
static inline bool errands_match_dtstart_to_due(icaltimetype *start, const icaltimetype due) {
  if (icaltime_is_null_date(*start) || icaltime_is_null_date(due)) return false;
  bool changed = false;
  if (icaltime_is_date(*start) != icaltime_is_date(due)) {
    if (icaltime_is_date(due)) {
      start->is_date = 1;
      start->hour = start->minute = start->second = 0;
      start->zone = NULL;
    } else {
      start->is_date = 0;
      start->hour = due.hour;
      start->minute = due.minute;
      start->second = due.second;
    }
    changed = true;
  }
  if (icaltime_compare(*start, due) > 0) {
    *start = due;
    changed = true;
  }
  return changed;
}

// Compare two rules by value. memcmp() doesn't work with libical 4: the struct holds a refcount and
// pointers to the BYDAY/BYMONTH/... arrays, so two copies of the same rule never compared equal.
static inline bool icalrecurrence_compare(const struct icalrecurrencetype *a, const struct icalrecurrencetype *b) {
  if (!a || !b) return false;
  if (a == b) return true;
  char *sa = icalrecurrencetype_as_string_r((struct icalrecurrencetype *)a);
  char *sb = icalrecurrencetype_as_string_r((struct icalrecurrencetype *)b);
  bool equal = g_strcmp0(sa, sb) == 0;
  icalmemory_free_buffer(sa);
  icalmemory_free_buffer(sb);
  return equal;
}
