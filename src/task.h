// Copyright (c) 2026 Vlad Krupinskii <vladkrupinskii@gmail.com>
// SPDX-License-Identifier: Zlib

#pragma once

#include "task-item.h"

#include <gtk/gtk.h>
#include <libical/ical.h>

#define ERRANDS_TYPE_TASK (errands_task_get_type())
G_DECLARE_FINAL_TYPE(ErrandsTask, errands_task, ERRANDS, TASK, GtkBox)

struct _ErrandsTask {
  GtkBox parent_instance;

  guint toolbar_update_id;

  GSimpleActionGroup *ag;

  GtkWidget *expander;
  GtkWidget *card;
  GtkWidget *complete_btn;
  GtkWidget *title;
  GtkWidget *edit_title;
  GtkWidget *sub_toggle_btn;
  GtkWidget *menu_btn;
  GtkWidget *popover_menu;
  GtkWidget *toolbar;
  GtkWidget *priority_btn;
  GtkWidget *priority_btn_content;
  GtkWidget *tags_box;
  GtkWidget *dtstart_btn;
  GtkWidget *dtstart_btn_content;
  GtkWidget *dtend_btn;
  GtkWidget *dtend_btn_content;
  GtkWidget *rrule_btn;
  GtkWidget *rrule_btn_content;
  GtkWidget *notes_btn;
  GtkWidget *attachments_btn;
  GtkWidget *attachments_btn_content;
  GtkTextView *text_view;
  GtkTextBuffer *buffer;
  GtkWidget *entry_apply_btn;
  GtkWidget *progress_bar;
  GtkWidget *counter;
  GtkWidget *cancel_btn;
  GtkDropControllerMotion *drop_motion_ctrl;

  // Property bindings to the current item. Row widgets are recycled by the list view,
  // so these must be released before the widget is bound to another item.
  GPtrArray *bindings;

  // GObject Properties
  ErrandsTaskItem *item;
  const char *color;
  const char *notes;
  icaltimetype dtstart;
  icaltimetype dtend;
  guint priority;
  GStrv tags;
  GStrv attachments;
  struct icalrecurrencetype *rrule;
};

ErrandsTask *errands_task_new();
void errands_task_set_item(ErrandsTask *task, ErrandsTaskItem *item);
void errands_task_unbind_item(ErrandsTask *task);
void errands_task_add_binding(ErrandsTask *task, GBinding *binding);
