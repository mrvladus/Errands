// Copyright (c) 2026 Vlad Krupinskii <vladkrupinskii@gmail.com>
// SPDX-License-Identifier: Zlib

#include "project-dialog.h"
#include "config.h"
#include "project.h"
#include "state.h"
#include "utils.h"

#include <adwaita.h>
#include <glib-object.h>
#include <glib.h>
#include <glib/gi18n.h>
#include <gtk/gtk.h>

static void child_cb(GtkWidget *child);

// ---------- WIDGET TEMPLATE ---------- //

struct _ErrandsProjectDialog {
  AdwBin parent_instance;
  AdwEntryRow *url_row;
  AdwEntryRow *username_row;
  AdwPasswordEntryRow *password_row;
  AdwPasswordEntryRow *oauth_row;

  // Properties
  guint type;
  gchar *url;
  gchar *username;
  gchar *password;
  gchar *oauth;
};

G_DEFINE_TYPE(ErrandsProjectDialog, errands_project_dialog, ADW_TYPE_DIALOG)

enum {
  PROP_0,

  PROP_TYPE,
  PROP_URL,
  PROP_USERNAME,
  PROP_PASSWORD,
  PROP_OAUTH,

  N_PROPERTIES,
};

static GParamSpec *obj_properties[N_PROPERTIES] = {NULL};

static void get_property(GObject *object, guint prop_id, GValue *value, GParamSpec *pspec) {
  ErrandsProjectDialog *self = ERRANDS_PROJECT_DIALOG(object);
  switch (prop_id) {
  case PROP_TYPE: g_value_set_uint(value, self->type); break;
  case PROP_URL: g_value_set_string(value, self->url); break;
  case PROP_USERNAME: g_value_set_string(value, self->username); break;
  case PROP_PASSWORD: g_value_set_string(value, self->password); break;
  case PROP_OAUTH: g_value_set_string(value, self->oauth); break;
  default: G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec); break;
  }
}

static void set_property(GObject *object, guint prop_id, const GValue *value, GParamSpec *pspec) {
  ErrandsProjectDialog *self = ERRANDS_PROJECT_DIALOG(object);
  switch (prop_id) {
  case PROP_TYPE: {
    self->type = g_value_get_uint(value);
    gtk_widget_set_visible(GTK_WIDGET(self->url_row), self->type == ERRANDS_PROJECT_TYPE_CALDAV);
    gtk_widget_set_visible(GTK_WIDGET(self->username_row), self->type == ERRANDS_PROJECT_TYPE_CALDAV);
    gtk_widget_set_visible(GTK_WIDGET(self->password_row), self->type == ERRANDS_PROJECT_TYPE_CALDAV);
    gtk_widget_set_visible(GTK_WIDGET(self->oauth_row), self->type == ERRANDS_PROJECT_TYPE_CALDAV);
  } break;
  case PROP_URL: errands_util_replace_string(&self->url, g_value_get_string(value)); break;
  case PROP_USERNAME: errands_util_replace_string(&self->username, g_value_get_string(value)); break;
  case PROP_PASSWORD: errands_util_replace_string(&self->password, g_value_get_string(value)); break;
  case PROP_OAUTH: errands_util_replace_string(&self->oauth, g_value_get_string(value)); break;
  default: G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec); break;
  }
}

static void finalize(GObject *gobject) {
  gtk_widget_dispose_template(GTK_WIDGET(gobject), ERRANDS_TYPE_PROJECT_DIALOG);
  G_OBJECT_CLASS(errands_project_dialog_parent_class)->finalize(gobject);
}

static void errands_project_dialog_class_init(ErrandsProjectDialogClass *class) {
  GObjectClass *object_class = G_OBJECT_CLASS(class);
  object_class->finalize = finalize;
  object_class->get_property = get_property;
  object_class->set_property = set_property;

  obj_properties[PROP_TYPE] =
      g_param_spec_uint("type", "Type", "Project Type", 0, G_MAXUINT, ERRANDS_PROJECT_TYPE_LOCAL, G_PARAM_READWRITE);
  obj_properties[PROP_URL] = g_param_spec_string("url", "URL", "Project URL", "", G_PARAM_READWRITE);
  obj_properties[PROP_USERNAME] = g_param_spec_string("username", "Username", "Project Username", "", G_PARAM_READWRITE);
  obj_properties[PROP_PASSWORD] = g_param_spec_string("password", "Password", "Project Password", "", G_PARAM_READWRITE);
  obj_properties[PROP_OAUTH] = g_param_spec_string("oauth", "OAuth", "Project OAuth Token", "", G_PARAM_READWRITE);
  g_object_class_install_properties(object_class, N_PROPERTIES, obj_properties);

  gtk_widget_class_set_template_from_resource(GTK_WIDGET_CLASS(class), UI_RESOURCE("project-dialog"));

  gtk_widget_class_bind_template_child(GTK_WIDGET_CLASS(class), ErrandsProjectDialog, url_row);
  gtk_widget_class_bind_template_child(GTK_WIDGET_CLASS(class), ErrandsProjectDialog, username_row);
  gtk_widget_class_bind_template_child(GTK_WIDGET_CLASS(class), ErrandsProjectDialog, password_row);
  gtk_widget_class_bind_template_child(GTK_WIDGET_CLASS(class), ErrandsProjectDialog, oauth_row);
}

static void errands_project_dialog_init(ErrandsProjectDialog *self) { gtk_widget_init_template(GTK_WIDGET(self)); }

ErrandsProjectDialog *errands_project_dialog_new() { return g_object_ref_sink(g_object_new(ERRANDS_TYPE_PROJECT_DIALOG, NULL)); }

// ---------- PUBLIC FUNCTIONS ---------- //

void errands_project_dialog_show_for_new_project(ErrandsProjectDialog *self) {
  adw_dialog_set_title(ADW_DIALOG(self), _("New Project"));
  adw_dialog_present(ADW_DIALOG(self), GTK_WIDGET(state.main_window));
  g_object_set(self, "type", ERRANDS_PROJECT_TYPE_LOCAL, NULL);
  ErrandsProject *p = errands_project_new();
}

// ---------- CALLBACKS ---------- //

static void child_cb(GtkWidget *child) {}
