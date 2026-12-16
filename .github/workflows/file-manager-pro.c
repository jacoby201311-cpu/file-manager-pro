#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/dialog_ex.h>
#include <gui/modules/text_box.h>
#include <gui/modules/text_input.h>
#include <dialogs/dialogs.h>
#include <storage/storage.h>

typedef enum {
    ViewStart,
    ViewCreateChoice,
    ViewActions,
    ViewReadOrEdit,
    ViewConfirmDelete,
    ViewTextBox,
    ViewTextInput,
} AppView;

typedef enum {
    InputNewFolder,
    InputNewFile,
    InputRename,
    InputEditText,
} InputMode;

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    DialogEx* start_dialog;
    DialogEx* create_dialog;
    DialogEx* action_dialog;
    DialogEx* read_edit_dialog;
    DialogEx* confirm_dialog;
    TextBox* text_box;
    TextInput* text_input;
    DialogsApp* dialogs;
    Storage* storage;

    FuriString* selected_path;
    FuriString* start_text;
    FuriString* action_text;
    FuriString* file_content;
    char input_buffer[128];
    InputMode input_mode;
} FileManagerApp;

static void update_start_menu_text(FileManagerApp* app) {
    uint64_t total_space = 0;
    uint64_t free_space = 0;
    if(storage_common_fs_info(app->storage, "/ext", &total_space, &free_space) == FSE_OK) {
        uint32_t free_mb = (uint32_t)(free_space / (1024 * 1024));
        uint32_t total_mb = (uint32_t)(total_space / (1024 * 1024));
        furi_string_printf(
            app->start_text,
            "Made by TurkeyVr\naka Jacob McCollum\nSD: %lu/%lu MB Free",
            free_mb,
            total_mb);
    } else {
        furi_string_set(app->start_text, "Made by TurkeyVr\naka Jacob McCollum\nSD Card Ready");
    }
    dialog_ex_set_text(
        app->start_dialog,
        furi_string_get_cstr(app->start_text),
        64,
        30,
        AlignCenter,
        AlignCenter);
}

static void show_start_menu(FileManagerApp* app) {
    update_start_menu_text(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewStart);
}

static void open_browser(FileManagerApp* app) {
    DialogsFileBrowserOptions browser_options;
    dialog_file_browser_set_basic_options(&browser_options, "*", NULL);
    browser_options.hide_ext = false;

    if(dialog_file_browser_show(
           app->dialogs, app->selected_path, app->selected_path, &browser_options)) {
        FileInfo file_info;
        const char* full_path = furi_string_get_cstr(app->selected_path);
        const char* file_name = strrchr(full_path, '/');
        file_name = file_name ? file_name + 1 : full_path;

        if(storage_common_stat(app->storage, full_path, &file_info) == FSE_OK) {
            furi_string_printf(app->action_text, "Size: %llu bytes", file_info.size);
        } else {
            furi_string_set(app->action_text, "File selected");
        }

        dialog_ex_set_header(app->action_dialog, file_name, 64, 4, AlignCenter, AlignTop);
        dialog_ex_set_text(
            app->action_dialog,
            furi_string_get_cstr(app->action_text),
            64,
            28,
            AlignCenter,
            AlignCenter);

        view_dispatcher_switch_to_view(app->view_dispatcher, ViewActions);
    } else {
        show_start_menu(app);
    }
}

static void open_keyboard(FileManagerApp* app, InputMode mode, const char* header, const char* def) {
    app->input_mode = mode;
    strncpy(app->input_buffer, def, sizeof(app->input_buffer) - 1);
    app->input_buffer[sizeof(app->input_buffer) - 1] = '\0';

    text_input_set_header_text(app->text_input, header);
    text_input_set_result_callback(
        app->text_input,
        NULL,
        NULL,
        app->input_buffer,
        sizeof(app->input_buffer),
        false);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextInput);
}

static void text_input_done_callback(void* context) {
    FileManagerApp* app = context;
    FuriString* new_path = furi_string_alloc();

    if(app->input_mode == InputNewFolder) {
        furi_string_printf(new_path, "/ext/%s", app->input_buffer);
        storage_common_mkdir(app->storage, furi_string_get_cstr(new_path));
        show_start_menu(app);
    } else if(app->input_mode == InputNewFile) {
        furi_string_printf(new_path, "/ext/%s", app->input_buffer);
        File* file = storage_file_alloc(app->storage);
        if(storage_file_open(
               file, furi_string_get_cstr(new_path), FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            storage_file_write(file, "", 0);
        }
        storage_file_close(file);
        storage_file_free(file);

        furi_string_set(app->selected_path, furi_string_get_cstr(new_path));
        app->input_mode = InputEditText;
        strcpy(app->input_buffer, "Hello Flipper");
        text_input_set_header_text(app->text_input, "Write File Text:");
        text_input_set_result_callback(
            app->text_input,
            text_input_done_callback,
            app,
            app->input_buffer,
            sizeof(app->input_buffer),
            false);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextInput);
    } else if(app->input_mode == InputRename) {
        const char* old_cstr = furi_string_get_cstr(app->selected_path);
        const char* last_slash = strrchr(old_cstr, '/');
        if(last_slash) {
            size_t dir_len = last_slash - old_cstr;
            furi_string_set_strn(new_path, old_cstr, dir_len);
            furi_string_cat_printf(new_path, "/%s", app->input_buffer);
            storage_common_rename(app->storage, old_cstr, furi_string_get_cstr(new_path));
            furi_string_set(app->selected_path, furi_string_get_cstr(new_path));
        }
        open_browser(app);
    } else if(app->input_mode == InputEditText) {
        File* file = storage_file_alloc(app->storage);
        if(storage_file_open(
               file, furi_string_get_cstr(app->selected_path), FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            storage_file_write(file, app->input_buffer, strlen(app->input_buffer));
        }
        storage_file_close(file);
        storage_file_free(file);

        furi_string_printf(app->action_text, "Saved (%zu bytes)", strlen(app->input_buffer));
        dialog_ex_set_text(
            app->action_dialog,
            furi_string_get_cstr(app->action_text),
            64,
            28,
            AlignCenter,
            AlignCenter);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewActions);
    }

    furi_string_free(new_path);
}

static void start_dialog_callback(DialogExResult result, void* context) {
    FileManagerApp* app = context;
    if(result == DialogExResultLeft) {
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewCreateChoice);
    } else if(result == DialogExResultCenter) {
        furi_string_set(app->selected_path, "/ext");
        open_browser(app);
    } else if(result == DialogExResultRight) {
        update_start_menu_text(app);
    }
}

static void create_dialog_callback(DialogExResult result, void* context) {
    FileManagerApp* app = context;
    if(result == DialogExResultLeft) {
        open_keyboard(app, InputNewFolder, "New Folder in /ext:", "new_folder");
        text_input_set_result_callback(
            app->text_input,
            text_input_done_callback,
            app,
            app->input_buffer,
            sizeof(app->input_buffer),
            false);
    } else if(result == DialogExResultCenter) {
        open_keyboard(app, InputNewFile, "New File in /ext:", "note.txt");
        text_input_set_result_callback(
            app->text_input,
            text_input_done_callback,
            app,
            app->input_buffer,
            sizeof(app->input_buffer),
            false);
    } else {
        show_start_menu(app);
    }
}

static void action_dialog_callback(DialogExResult result, void* context) {
    FileManagerApp* app = context;
    if(result == DialogExResultLeft) {
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewConfirmDelete);
    } else if(result == DialogExResultCenter) {
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewReadOrEdit);
    } else if(result == DialogExResultRight) {
        const char* full_path = furi_string_get_cstr(app->selected_path);
        const char* file_name = strrchr(full_path, '/');
        file_name = file_name ? file_name + 1 : "renamed.txt";
        open_keyboard(app, InputRename, "Rename File:", file_name);
        text_input_set_result_callback(
            app->text_input,
            text_input_done_callback,
            app,
            app->input_buffer,
            sizeof(app->input_buffer),
            false);
    }
}

static void read_edit_dialog_callback(DialogExResult result, void* context) {
    FileManagerApp* app = context;
    if(result == DialogExResultLeft) {
        File* file = storage_file_alloc(app->storage);
        furi_string_reset(app->file_content);
        if(storage_file_open(
               file, furi_string_get_cstr(app->selected_path), FSAM_READ, FSOM_OPEN_EXISTING)) {
            char buf[1025];
            uint16_t read = storage_file_read(file, buf, 1024);
            buf[read] = '\0';
            furi_string_set(app->file_content, read > 0 ? buf : "(Empty file)");
        } else {
            furi_string_set(app->file_content, "Failed to open file.");
        }
        storage_file_close(file);
        storage_file_free(file);

        text_box_set_text(app->text_box, furi_string_get_cstr(app->file_content));
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextBox);
    } else if(result == DialogExResultCenter) {
        char existing[128] = {0};
        File* file = storage_file_alloc(app->storage);
        if(storage_file_open(
               file, furi_string_get_cstr(app->selected_path), FSAM_READ, FSOM_OPEN_EXISTING)) {
            uint16_t read = storage_file_read(file, existing, sizeof(existing) - 1);
            existing[read] = '\0';
        }
        storage_file_close(file);
        storage_file_free(file);
open_keyboard(app, InputEditText, "Edit File Text:", existing);
text_input_set_result_callback(
app->text_input,
text_input_done_callback,
app,
app->input_buffer,
sizeof(app->input_buffer),
false);
} else {
view_dispatcher_switch_to_view(app->view_dispatcher, ViewActions);
}
}
static void confirm_dialog_callback(DialogExResult result, void* context) {
FileManagerApp* app = context;
if(result == DialogExResultLeft) {
storage_simply_remove(app->storage, furi_string_get_cstr(app->selected_path));
open_browser(app);
} else {
view_dispatcher_switch_to_view(app->view_dispatcher, ViewActions);
}
}
static uint32_t nav_to_start_callback(void* context) {
UNUSED(context);
return ViewStart;
}
static uint32_t nav_to_actions_callback(void* context) {
UNUSED(context);
return ViewActions;
}
static uint32_t nav_to_read_edit_callback(void* context) {
UNUSED(context);
return ViewReadOrEdit;
}
static uint32_t nav_exit_callback(void* context) {
UNUSED(context);
return VIEW_NONE;
}
int32_t file_manager_pro_app(void* p) {
UNUSED(p);
FileManagerApp* app = malloc(sizeof(FileManagerApp));
app->selected_path = furi_string_alloc_set("/ext");
app->start_text = furi_string_alloc();
app->action_text = furi_string_alloc();
app->file_content = furi_string_alloc();
app->gui = furi_record_open(RECORD_GUI);
app->dialogs = furi_record_open(RECORD_DIALOGS);
app->storage = furi_record_open(RECORD_STORAGE);
app->view_dispatcher = view_dispatcher_alloc();
view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
// 1. Start Menu
app->start_dialog = dialog_ex_alloc();
dialog_ex_set_header(app->start_dialog, "File Manager Pro", 64, 4, AlignCenter, AlignTop);
dialog_ex_set_left_button_text(app->start_dialog, "Create");
dialog_ex_set_center_button_text(app->start_dialog, "Browse");
dialog_ex_set_right_button_text(app->start_dialog, "Refresh");
dialog_ex_set_result_callback(app->start_dialog, start_dialog_callback);
dialog_ex_set_context(app->start_dialog, app);
view_set_previous_callback(dialog_ex_get_view(app->start_dialog), nav_exit_callback);
view_dispatcher_add_view(
app->view_dispatcher, ViewStart, dialog_ex_get_view(app->start_dialog));
// 2. Create Choice Menu
app->create_dialog = dialog_ex_alloc();
dialog_ex_set_header(app->create_dialog, "Create New", 64, 4, AlignCenter, AlignTop);
dialog_ex_set_text(
app->create_dialog, "Create folder or file\ninside /ext root:", 64, 30, AlignCenter, AlignCenter);
dialog_ex_set_left_button_text(app->create_dialog, "Folder");
dialog_ex_set_center_button_text(app->create_dialog, "File");
dialog_ex_set_right_button_text(app->create_dialog, "Back");
dialog_ex_set_result_callback(app->create_dialog, create_dialog_callback);
dialog_ex_set_context(app->create_dialog, app);
view_set_previous_callback(dialog_ex_get_view(app->create_dialog), nav_to_start_callback);
view_dispatcher_add_view(
app->view_dispatcher, ViewCreateChoice, dialog_ex_get_view(app->create_dialog));
// 3. File Action Menu
app->action_dialog = dialog_ex_alloc();
dialog_ex_set_left_button_text(app->action_dialog, "Delete");
dialog_ex_set_center_button_text(app->action_dialog, "Read/Edit");
dialog_ex_set_right_button_text(app->action_dialog, "Rename");
dialog_ex_set_result_callback(app->action_dialog, action_dialog_callback);
dialog_ex_set_context(app->action_dialog, app);
view_set_previous_callback(dialog_ex_get_view(app->action_dialog), nav_to_start_callback);
view_dispatcher_add_view(
app->view_dispatcher, ViewActions, dialog_ex_get_view(app->action_dialog));
// 4. Read or Edit Choice
app->read_edit_dialog = dialog_ex_alloc();
dialog_ex_set_header(app->read_edit_dialog, "Read or Edit", 64, 4, AlignCenter, AlignTop);
dialog_ex_set_text(
app->read_edit_dialog, "View file or overwrite\nwith new text:", 64, 30, AlignCenter, AlignCenter);
dialog_ex_set_left_button_text(app->read_edit_dialog, "Read");
dialog_ex_set_center_button_text(app->read_edit_dialog, "Edit");
dialog_ex_set_right_button_text(app->read_edit_dialog, "Back");
dialog_ex_set_result_callback(app->read_edit_dialog, read_edit_dialog_callback);
dialog_ex_set_context(app->read_edit_dialog, app);
view_set_previous_callback(
dialog_ex_get_view(app->read_edit_dialog), nav_to_actions_callback);
view_dispatcher_add_view(
app->view_dispatcher, ViewReadOrEdit, dialog_ex_get_view(app->read_edit_dialog));
// 5. Confirm Delete Dialog
app->confirm_dialog = dialog_ex_alloc();
dialog_ex_set_header(app->confirm_dialog, "Confirm Delete", 64, 4, AlignCenter, AlignTop);
dialog_ex_set_text(
app->confirm_dialog, "Delete selected file?", 64, 30, AlignCenter, AlignCenter);
dialog_ex_set_left_button_text(app->confirm_dialog, "Yes");
dialog_ex_set_right_button_text(app->confirm_dialog, "No");
dialog_ex_set_result_callback(app->confirm_dialog, confirm_dialog_callback);
dialog_ex_set_context(app->confirm_dialog, app);
view_set_previous_callback(
dialog_ex_get_view(app->confirm_dialog), nav_to_actions_callback);
view_dispatcher_add_view(
app->view_dispatcher, ViewConfirmDelete, dialog_ex_get_view(app->confirm_dialog));
// 6. Text Viewer
app->text_box = text_box_alloc();
view_set_previous_callback(text_box_get_view(app->text_box), nav_to_read_edit_callback);
view_dispatcher_add_view(
app->view_dispatcher, ViewTextBox, text_box_get_view(app->text_box));
// 7. On-Screen Keyboard
app->text_input = text_input_alloc();
view_set_previous_callback(text_input_get_view(app->text_input), nav_to_start_callback);
view_dispatcher_add_view(
app->view_dispatcher, ViewTextInput, text_input_get_view(app->text_input));
show_start_menu(app);
view_dispatcher_run(app->view_dispatcher);
// Cleanup
view_dispatcher_remove_view(app->view_dispatcher, ViewStart);
view_dispatcher_remove_view(app->view_dispatcher, ViewCreateChoice);
view_dispatcher_remove_view(app->view_dispatcher, ViewActions);
view_dispatcher_remove_view(app->view_dispatcher, ViewReadOrEdit);
view_dispatcher_remove_view(app->view_dispatcher, ViewConfirmDelete);
view_dispatcher_remove_view(app->view_dispatcher, ViewTextBox);
view_dispatcher_remove_view(app->view_dispatcher, ViewTextInput);
dialog_ex_free(app->start_dialog);
dialog_ex_free(app->create_dialog);
dialog_ex_free(app->action_dialog);
dialog_ex_free(app->read_edit_dialog);
dialog_ex_free(app->confirm_dialog);
text_box_free(app->text_box);
text_input_free(app->text_input);
view_dispatcher_free(app->view_dispatcher);
furi_record_close(RECORD_GUI);
furi_record_close(RECORD_DIALOGS);
furi_record_close(RECORD_STORAGE);
furi_string_free(app->selected_path);
furi_string_free(app->start_text);
furi_string_free(app->action_text);
furi_string_free(app->file_content);
free(app);
return 0;
}
