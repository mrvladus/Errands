// Copyright (c) 2026 Vlad Krupinskii <vladkrupinskii@gmail.com>
// SPDX-License-Identifier: Zlib

#include "sidebar.h"
#include "about-dialog.h"
#include "color-button.h"
#include "config.h"
#include "data.h"
#include "project-dialog.h"
#include "project.h"
#include "settings-dialog.h"
#include "settings.h"
#include "state.h"
#include "sync.h"
#include "task-item.h"
#include "task-list-item.h"
#include "task-list.h"
#include "utils.h"
#include "window.h"

#include <adwaita.h>
#include <gdk/gdk.h>
#include <gio/gio.h>
#include <glib-object.h>
#include <glib.h>
#include <glib/gi18n.h>
#include <gtk/gtk.h>
#include <libical/ical.h>
#include <stdio.h>

static void on_add_project_action_cb(GSimpleAction *action, GVariant *param, ErrandsSidebar *self);
static void on_import_action_cb(GSimpleAction *action, GVariant *param, ErrandsSidebar *self);
static void on_move_up_action_cb(GSimpleAction *action, GVariant *param, ErrandsSidebar *self);
static void on_move_down_action_cb(GSimpleAction *action, GVariant *param, ErrandsSidebar *self);
static void on_sync_action_cb(GSimpleAction *action, GVariant *param, ErrandsSidebar *self);
static void on_switch_list_prev_action_cb(GSimpleAction *action, GVariant *param, ErrandsSidebar *self);
static void on_switch_list_next_action_cb(GSimpleAction *action, GVariant *param, ErrandsSidebar *self);

static void on_sidebar_activated_cb(AdwSidebar *self, guint index, gpointer user_data);
static void on_menu_show_cb(ErrandsSidebar *self, AdwSidebarItem *item, AdwSidebar *sidebar);
static gboolean on_drop_cb(AdwSidebar *self, guint index, const GValue *value, GdkDragAction preferred_action,
                           gpointer user_data);
static gboolean on_file_drop_cb(AdwSidebar *self, const GValue *value, double x, double y, GtkDropTarget *target);
static void on_entry_changed_cb(ErrandsSidebar *self, GtkEntry *entry);
static void on_entry_activated_cb(ErrandsSidebar *self, GtkEntry *entry);
static void on_create_btn_clicked_cb(ErrandsSidebar *self, GtkButton *btn);

static ErrandsSidebar *self = NULL;

// ---------- WIDGET TEMPLATE ---------- //

G_DEFINE_TYPE(ErrandsSidebar, errands_sidebar, ADW_TYPE_BIN)

static void finalize(GObject *gobject) {
  gtk_widget_dispose_template(GTK_WIDGET(gobject), ERRANDS_TYPE_SIDEBAR);
  g_clear_object(&self->project_dialog);
  G_OBJECT_CLASS(errands_sidebar_parent_class)->finalize(gobject);
}

static void errands_sidebar_class_init(ErrandsSidebarClass *klass) {
  G_OBJECT_CLASS(klass)->finalize = finalize;

  gtk_widget_class_set_template_from_resource(GTK_WIDGET_CLASS(klass), RESOURCE_PATH "/ui/sidebar.ui");
  gtk_widget_class_bind_template_child(GTK_WIDGET_CLASS(klass), ErrandsSidebar, popover);
  gtk_widget_class_bind_template_child(GTK_WIDGET_CLASS(klass), ErrandsSidebar, create_btn);
  gtk_widget_class_bind_template_child(GTK_WIDGET_CLASS(klass), ErrandsSidebar, entry);
  gtk_widget_class_bind_template_child(GTK_WIDGET_CLASS(klass), ErrandsSidebar, sidebar);
  gtk_widget_class_bind_template_child(GTK_WIDGET_CLASS(klass), ErrandsSidebar, all_counter);
  gtk_widget_class_bind_template_child(GTK_WIDGET_CLASS(klass), ErrandsSidebar, today_counter);
  gtk_widget_class_bind_template_child(GTK_WIDGET_CLASS(klass), ErrandsSidebar, sync_indicator);

  gtk_widget_class_bind_template_callback(GTK_WIDGET_CLASS(klass), on_sidebar_activated_cb);
  gtk_widget_class_bind_template_callback(GTK_WIDGET_CLASS(klass), on_entry_changed_cb);
  gtk_widget_class_bind_template_callback(GTK_WIDGET_CLASS(klass), on_entry_activated_cb);
  gtk_widget_class_bind_template_callback(GTK_WIDGET_CLASS(klass), on_create_btn_clicked_cb);
  gtk_widget_class_bind_template_callback(GTK_WIDGET_CLASS(klass), on_file_drop_cb);
  gtk_widget_class_bind_template_callback(GTK_WIDGET_CLASS(klass), on_menu_show_cb);
}

static gboolean counter_binding_transform_func(GBinding *binding, const GValue *from_value, GValue *to_value,
                                               gpointer user_data) {
  gint count = g_value_get_int(from_value);
  g_value_set_string(to_value, count <= 0 ? "" : tmp_str_printf("%d", count));
  gtk_widget_set_visible(GTK_WIDGET(user_data), count > 0);
  return TRUE;
}

static AdwSidebarItem *create_sidebar_task_list_item_create_func(ErrandsTaskListItem *item, gpointer data) {
  g_assert_nonnull(item);
  g_assert(ERRANDS_IS_TASK_LIST_ITEM(item));

  AdwSidebarItem *self = adw_sidebar_item_new(item->title);
  g_object_set_data(G_OBJECT(self), "item", item);
  g_object_bind_property(item, "title", self, "title", G_BINDING_SYNC_CREATE);
  GtkWidget *counter = gtk_label_new(NULL);
  g_object_bind_property_full(item, "count", counter, "label", G_BINDING_SYNC_CREATE, counter_binding_transform_func, NULL,
                              counter, NULL);
  gtk_widget_add_css_class(counter, "dim-label");
  gtk_widget_add_css_class(counter, "caption");
  gtk_widget_add_css_class(counter, "counter");
  gtk_widget_set_valign(counter, GTK_ALIGN_CENTER);
  ErrandsColorButton *color = errands_color_button_new();
  g_object_bind_property(item, "color", color, "rgba", G_BINDING_SYNC_CREATE | G_BINDING_BIDIRECTIONAL);
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_box_append(GTK_BOX(box), counter);
  gtk_box_append(GTK_BOX(box), GTK_WIDGET(color));
  adw_sidebar_item_set_suffix(self, box);
  errands_task_list_item_update_count(item);

  return self;
}

static void errands_sidebar_init(ErrandsSidebar *sidebar) {
  self = sidebar;
  gtk_widget_init_template(GTK_WIDGET(self));

  self->ag = errands_add_action_group(self, "sidebar");
  errands_add_action(self->ag, "add-project", on_add_project_action_cb, self, NULL);
  errands_add_action(self->ag, "import", on_import_action_cb, self, NULL);
  errands_add_action(self->ag, "switch-list-prev", on_switch_list_prev_action_cb, self, NULL);
  errands_add_action(self->ag, "switch-list-next", on_switch_list_next_action_cb, self, NULL);
  errands_add_action(self->ag, "preferences", errands_settings_dialog_show, self, NULL);
  errands_add_action(self->ag, "about", errands_about_dialog_show, self, NULL);
  errands_add_action(self->ag, "move-up", on_move_up_action_cb, self, NULL);
  errands_add_action(self->ag, "move-down", on_move_down_action_cb, self, NULL);
  GSimpleAction *sync_action = errands_add_action(self->ag, "sync", on_sync_action_cb, NULL, NULL);
  g_object_bind_property(state.settings, "sync-enabled", sync_action, "enabled", G_BINDING_SYNC_CREATE);

  GType dnd_types[] = {ERRANDS_TYPE_TASK_ITEM};
  adw_sidebar_setup_drop_target(ADW_SIDEBAR(self->sidebar), GDK_ACTION_MOVE | GDK_ACTION_COPY, dnd_types,
                                G_N_ELEMENTS(dnd_types));
  g_signal_connect(self->sidebar, "drop", G_CALLBACK(on_drop_cb), self);

  // Load projects
  for (guint i = 0; i < g_list_model_get_n_items(G_LIST_MODEL(projects_model)); ++i) {
    g_autoptr(ErrandsProject) p = g_list_model_get_item(G_LIST_MODEL(projects_model), i);
    AdwSidebarSection *s = adw_sidebar_section_new();
    adw_sidebar_section_bind_model(s, G_LIST_MODEL(p->model),
                                   (AdwSidebarSectionCreateItemFunc)create_sidebar_task_list_item_create_func, NULL, NULL);
    adw_sidebar_section_set_title(s, p->name);
    g_object_bind_property(p, "name", s, "title", G_BINDING_SYNC_CREATE);
    GtkWidget *btn = gtk_menu_button_new();
    gtk_widget_add_css_class(btn, "flat");
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(btn), "errands-more-symbolic");
    GtkWidget *popover = gtk_popover_new();
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(btn), popover);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *entry = gtk_entry_new();
    g_object_bind_property(p, "name", entry, "text", G_BINDING_SYNC_CREATE | G_BINDING_BIDIRECTIONAL);
    gtk_box_append(GTK_BOX(box), entry);
    gtk_popover_set_child(GTK_POPOVER(popover), box);

    adw_sidebar_section_set_suffix(s, btn);
    adw_sidebar_append(self->sidebar, s);
  }

  errands_sidebar_update_filter_rows();
}

ErrandsSidebar *errands_sidebar_new() { return g_object_new(ERRANDS_TYPE_SIDEBAR, NULL); }

// ---------- PUBLIC ---------- //

void errands_sidebar_toggle_sync_indicator(gboolean on) {
  if (!self) return;
  gtk_revealer_set_reveal_child(self->sync_indicator, on);
}

ErrandsTaskListItem *errands_sidebar_find_list(const char *uid) {
  g_return_val_if_fail(uid != NULL, NULL);

  g_autoptr(GListModel) sections_model = adw_sidebar_get_sections(self->sidebar);
  for (guint i = 1; i < g_list_model_get_n_items(sections_model); i++) {
    g_autoptr(AdwSidebarSection) section = g_list_model_get_item(sections_model, i);
    g_autoptr(GListModel) lists_model = adw_sidebar_section_get_items(section);
    g_warning("%d", g_list_model_get_n_items(lists_model));
    for (guint i = 0; i < g_list_model_get_n_items(lists_model); i++) {
      g_autoptr(ErrandsTaskListItem) item = g_list_model_get_item(lists_model, i);
      if (item && g_str_equal(uid, item->uid)) return item;
    }
  }
  return NULL;
}

void errands_sidebar_select_last_opened_page(void) {
  if (!self) return;
  const char *last_uid = errands_settings_get_last_list_uid(state.settings);
  int idx = -1;
  g_autoptr(GListModel) sections_model = adw_sidebar_get_sections(self->sidebar);
  for (guint s = 1; s < g_list_model_get_n_items(sections_model); ++s) {
    g_autoptr(AdwSidebarSection) section = g_list_model_get_item(sections_model, s);
    g_autoptr(GListModel) model = adw_sidebar_section_get_items(section);
    for (guint i = 0; i < g_list_model_get_n_items(model); ++i) {
      g_autoptr(AdwSidebarItem) sidebar_item = g_list_model_get_item(model, i);
      ErrandsTaskListItem *item = g_object_get_data(G_OBJECT(sidebar_item), "item");
      if (item->uid && g_str_equal(last_uid, item->uid)) {
        idx = i;
        break;
      }
    }
  }
  idx = idx == -1 ? 0 : idx + 2;
  adw_sidebar_set_selected(ADW_SIDEBAR(self->sidebar), idx);
  g_signal_emit_by_name(self->sidebar, "activated", idx, NULL);
}

void errands_sidebar_update_filter_rows(void) {
  if (!self) return;
  gboolean show_completed = errands_settings_get_show_completed(state.settings);
  gboolean show_cancelled = errands_settings_get_show_cancelled(state.settings);
  g_autoptr(GListModel) sections_model = adw_sidebar_get_sections(self->sidebar);
  guint total = 0, completed = 0, today = 0, today_completed = 0, n_lists = g_list_model_get_n_items(sections_model) - 1;
  for (guint s = 1; s < g_list_model_get_n_items(sections_model); ++s) {
    g_autoptr(AdwSidebarSection) section = g_list_model_get_item(sections_model, s);
    g_autoptr(GListModel) model = adw_sidebar_section_get_items(section);
    for (guint i = 0; i < g_list_model_get_n_items(model); ++i) {
      g_autoptr(AdwSidebarItem) sidebar_item = g_list_model_get_item(model, i);
      ErrandsTaskListItem *item = g_object_get_data(G_OBJECT(sidebar_item), "item");
      if (errands_data_get_deleted(item->ical)) continue;
      g_autoptr(GPtrArray) components = vcalendar_to_array(item->ical);
      for (guint j = 0; components && j < components->len; j++) {
        icalcomponent *c = g_ptr_array_index(components, j);
        if (errands_data_get_deleted(c)) continue;
        bool is_completed = errands_data_is_completed(c);
        if (!show_completed && is_completed) continue;
        bool is_cancelled = errands_data_get_cancelled(c);
        if (!show_cancelled && is_cancelled) continue;
        if (is_completed) completed++;
        if (errands_data_is_due(c)) {
          today++;
          if (is_completed) today_completed++;
        }
        total++;
      }
    }
  }
  gtk_label_set_label(self->all_counter, total - completed > 0 ? tmp_str_printf("%d", total - completed) : "");
  gtk_label_set_label(self->today_counter, today - today_completed > 0 ? tmp_str_printf("%d", today - today_completed) : "");
  gtk_widget_set_visible(GTK_WIDGET(self->all_counter), total - completed > 0);
  gtk_widget_set_visible(GTK_WIDGET(self->today_counter), today - today_completed > 0);
  gtk_widget_set_visible(GTK_WIDGET(self->sidebar), n_lists > 0);
}

void errands_sidebar_delete_list(const char *uid) {
  if (!self) return;
  g_message("Sidebar: Deleting list %s", uid);
  errands_task_list_item_delete(errands_sidebar_find_list(uid));
  errands_sidebar_update_filter_rows();
  // errands_data_sort_task_lists();
}

// --- ACTIONS --- //

static void on_import_action_finish_cb(GObject *obj, GAsyncResult *res) {
  g_autoptr(GError) error = NULL;
  g_autoptr(GFile) file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(obj), res, &error);
  if (!file) {
    if (error && !g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
      g_warning("Import: Failed to open file: %s", error->message);
    return;
  }
  g_autofree gchar *path = g_file_get_path(file);
  if (!path) return;
  g_autoptr(ErrandsTaskListItem) item = errands_task_list_item_load_from_ics(NULL, path);
  if (!item) return;
  // errands_data_sort_task_lists();
  errands_task_list_item_save(item);
  errands_sidebar_update_filter_rows();
  errands_settings_set_last_list_uid(state.settings, item->uid);
  errands_sidebar_select_last_opened_page();
}

static void on_add_project_action_cb(GSimpleAction *action, GVariant *param, ErrandsSidebar *self) {
  if (!self->project_dialog) self->project_dialog = errands_project_dialog_new();
  errands_project_dialog_show_for_new_project(self->project_dialog);
}

static void on_import_action_cb(GSimpleAction *action, GVariant *param, ErrandsSidebar *self) {
  g_autoptr(GtkFileDialog) dialog = gtk_file_dialog_new();
  g_autoptr(GtkFileFilter) filter = gtk_file_filter_new();
  gtk_file_filter_add_pattern(filter, "*.ics");
  gtk_file_dialog_set_default_filter(dialog, filter);
  gtk_file_dialog_open(dialog, GTK_WINDOW(state.main_window), NULL, (GAsyncReadyCallback)on_import_action_finish_cb, self);
}

static void on_move_up_action_cb(GSimpleAction *action, GVariant *param, ErrandsSidebar *self) {
  // g_autoptr(ErrandsTaskListItem) top = g_list_model_get_item(G_LIST_MODEL(task_lists_model), self->move_item_idx - 1);
  // errands_data_set_position(top->ical, errands_data_get_position(top->ical) + 1);
  // g_autoptr(ErrandsTaskListItem) bottom = g_list_model_get_item(G_LIST_MODEL(task_lists_model), self->move_item_idx);
  // errands_data_set_position(bottom->ical, errands_data_get_position(bottom->ical) - 1);
  // errands_data_sort_task_lists();
  // errands_task_list_item_save(top);
  // errands_task_list_item_save(bottom);
}

static void on_move_down_action_cb(GSimpleAction *action, GVariant *param, ErrandsSidebar *self) {
  // g_autoptr(ErrandsTaskListItem) top = g_list_model_get_item(G_LIST_MODEL(task_lists_model), self->move_item_idx);
  // errands_data_set_position(top->ical, errands_data_get_position(top->ical) + 1);
  // g_autoptr(ErrandsTaskListItem) bottom = g_list_model_get_item(G_LIST_MODEL(task_lists_model), self->move_item_idx + 1);
  // errands_data_set_position(bottom->ical, errands_data_get_position(bottom->ical) - 1);
  // errands_data_sort_task_lists();
  // errands_task_list_item_save(top);
  // errands_task_list_item_save(bottom);
}

static void on_sync_action_cb(GSimpleAction *action, GVariant *param, ErrandsSidebar *self) { errands_sync(); }

static void on_switch_list_prev_action_cb(GSimpleAction *action, GVariant *param, ErrandsSidebar *self) {
  g_autoptr(GtkSelectionModel) model = adw_sidebar_get_items(ADW_SIDEBAR(self->sidebar));
  guint n = g_list_model_get_n_items(G_LIST_MODEL(model));
  guint selected = adw_sidebar_get_selected(ADW_SIDEBAR(self->sidebar));
  selected = selected == 0 ? n - 1 : selected - 1;
  adw_sidebar_set_selected(ADW_SIDEBAR(self->sidebar), selected);
  g_signal_emit_by_name(self->sidebar, "activated", selected, NULL);
}

static void on_switch_list_next_action_cb(GSimpleAction *action, GVariant *param, ErrandsSidebar *self) {
  g_autoptr(GtkSelectionModel) model = adw_sidebar_get_items(ADW_SIDEBAR(self->sidebar));
  guint n = g_list_model_get_n_items(G_LIST_MODEL(model));
  guint selected = adw_sidebar_get_selected(ADW_SIDEBAR(self->sidebar));
  selected = selected + 1 == n ? 0 : selected + 1;
  adw_sidebar_set_selected(ADW_SIDEBAR(self->sidebar), selected);
  g_signal_emit_by_name(self->sidebar, "activated", selected, NULL);
}

// --- SIGNAL HANDLERS --- //

static void on_sidebar_activated_cb(AdwSidebar *self, guint index, gpointer user_data) {
  ErrandsTaskList *task_list = state.main_window->task_list;
  if (index == 0) errands_task_list_show_all_tasks(task_list);
  else if (index == 1) errands_task_list_show_today_tasks(task_list);
  else {
    AdwSidebarItem *item = adw_sidebar_get_item(self, index);
    if (item) {
      ErrandsTaskListItem *tl_item = g_object_get_data(G_OBJECT(item), "item");
      errands_settings_set_last_list_uid(state.settings, tl_item->uid);
      errands_task_list_show_task_list(task_list, tl_item);
    }
  }
  adw_navigation_split_view_set_show_content(state.main_window->split_view, true);
  adw_overlay_split_view_set_show_sidebar(state.main_window->task_list->overlay_split_view, false);
  gboolean collapsed = adw_navigation_split_view_get_collapsed(state.main_window->split_view);
  if (collapsed) adw_sidebar_set_selected(self, GTK_INVALID_LIST_POSITION);
}

// Enable / Disable actions based on item position
static void on_menu_show_cb(ErrandsSidebar *self, AdwSidebarItem *item, AdwSidebar *sidebar) {
  if (!ADW_IS_SIDEBAR_ITEM(item)) return;
  self->move_item_idx = adw_sidebar_item_get_index(item) - 2;
  GSimpleAction *up_action = G_SIMPLE_ACTION(g_action_map_lookup_action(G_ACTION_MAP(self->ag), "move-up"));
  g_simple_action_set_enabled(up_action, self->move_item_idx > 0);
  GSimpleAction *down_action = G_SIMPLE_ACTION(g_action_map_lookup_action(G_ACTION_MAP(self->ag), "move-down"));
  // g_simple_action_set_enabled(down_action, self->move_item_idx < g_list_model_get_n_items(G_LIST_MODEL(task_lists_model)) - 1);
}

static void on_entry_changed_cb(ErrandsSidebar *self, GtkEntry *entry) {
  const char *text = gtk_editable_get_text(GTK_EDITABLE(entry));
  gtk_widget_set_sensitive(self->create_btn, !g_str_equal("", text));
}

static void on_entry_activated_cb(ErrandsSidebar *self, GtkEntry *entry) {
  gtk_popover_popdown(GTK_POPOVER(self->popover));
  const char *text = gtk_editable_get_text(GTK_EDITABLE(entry));
  if (g_str_equal(text, "")) return;
  g_autofree gchar *uid = g_uuid_string_random();
  g_autoptr(ErrandsTaskListItem) item = errands_task_list_item_create(NULL, uid, text, NULL, false, false);
  g_message("New List Dialog: Create new list: '%s'", item->uid);
  // errands_data_sort_task_lists();
  errands_task_list_item_save(item);
  errands_sidebar_update_filter_rows();
  errands_settings_set_last_list_uid(state.settings, item->uid);
  errands_sidebar_select_last_opened_page();
  gtk_editable_set_text(GTK_EDITABLE(entry), "");
}

static void on_create_btn_clicked_cb(ErrandsSidebar *self, GtkButton *btn) {
  g_signal_emit_by_name(self->entry, "activate", self, self->entry, NULL);
}

static gboolean on_drop_cb(AdwSidebar *self, guint index, const GValue *value, GdkDragAction preferred_action,
                           gpointer user_data) {
  if (!G_VALUE_HOLDS(value, ERRANDS_TYPE_TASK_ITEM) || index < 1) return FALSE;
  ErrandsTaskItem *task = g_value_get_object(value);
  // Set task due date as today
  if (index == 1) {
    g_message("Sidebar: DND: Set task as today: %s", errands_task_item_get_uid(task));
    icaltimetype today = icaltime_today();
    errands_task_item_set_dtend(task, &today);
    on_sidebar_activated_cb(self, 1, NULL);
    return TRUE;
  }
  ErrandsTaskListItem *drop_list = errands_task_item_get_list(task);
  // g_autoptr(ErrandsTaskListItem) list = g_list_model_get_item(G_LIST_MODEL(task_lists_model), index - 2);
  // if (drop_list == list) return FALSE;
  // return errands_task_item_move(task, NULL, list);
}

static gboolean on_file_drop_cb(AdwSidebar *self, const GValue *value, double x, double y, GtkDropTarget *target) {
  if (!G_VALUE_HOLDS(value, G_TYPE_FILE)) return FALSE;
  GFile *file = g_value_get_object(value);
  g_autofree gchar *path = g_file_get_path(file);
  if (!g_str_has_suffix(path, ".ics")) {
    errands_window_add_toast(_("Only .ics files are supported"), 3);
    return FALSE;
  }
  g_autoptr(ErrandsTaskListItem) item = errands_task_list_item_load_from_ics(NULL, path);
  if (!item) {
    errands_window_add_toast(_("Can't load list. It's incorrect or already exists"), 4);
    return FALSE;
  }
  // g_list_store_append(task_lists_model, item);
  return TRUE;
}
