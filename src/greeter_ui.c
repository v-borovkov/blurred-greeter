#include <gdk/wayland/gdkwayland.h>
#include "greeter.h"
#include <unistd.h>
#include <gtk4-layer-shell.h>
#include <pwd.h>
#include <string.h>

typedef struct {
    GtkWidget *window;
    GtkWidget *clock_lbl;
    GtkWidget *date_lbl;
    GtkWidget *user_dropdown;
    GtkWidget *session_dropdown;
    GtkWidget *pass_entry;
    GtkWidget *status_lbl;
    GtkWidget *login_btn;

    GPtrArray *usernames; /* char* */
    GPtrArray *sessions;  /* SessionEntry* */
    guint clock_timer_id;
} GreeterState;

static void free_session_entry(gpointer p)
{
    SessionEntry *se = (SessionEntry *)p;
    if (!se) return;
    g_free(se->name);
    g_free(se->exec_cmd);
    g_free(se);
}

static gboolean update_clock_cb(gpointer user_data)
{
    GreeterState *st = (GreeterState *)user_data;
    if (!st || !st->clock_lbl || !GTK_IS_LABEL(st->clock_lbl))
        return G_SOURCE_REMOVE;

    GDateTime *now = g_date_time_new_now_local();
    char *t_str = g_date_time_format(now, "%H:%M");
    char *d_str = g_date_time_format(now, "%A, %d %B %Y");
    gtk_label_set_text(GTK_LABEL(st->clock_lbl), t_str);
    gtk_label_set_text(GTK_LABEL(st->date_lbl), d_str);
    g_free(t_str);
    g_free(d_str);
    g_date_time_unref(now);
    return G_SOURCE_CONTINUE;
}

static void populate_human_users(GPtrArray *users)
{
    setpwent();
    struct passwd *pw;
    while ((pw = getpwent()) != NULL)
    {
        if (pw->pw_uid >= 1000 && pw->pw_uid < 60000 &&
            pw->pw_name && *pw->pw_name != '\0' &&
            pw->pw_shell && !g_str_has_suffix(pw->pw_shell, "nologin") &&
            !g_str_has_suffix(pw->pw_shell, "/false"))
        {
            g_ptr_array_add(users, g_strdup(pw->pw_name));
        }
    }
    endpwent();

    if (users->len == 0)
    {
        const char *cur = g_get_user_name();
        g_ptr_array_add(users, g_strdup(cur && *cur ? cur : "volo"));
    }
}

static void scan_sessions_dir(const char *dir_path, GPtrArray *sessions)
{
    if (!g_file_test(dir_path, G_FILE_TEST_IS_DIR))
        return;
    GDir *d = g_dir_open(dir_path, 0, NULL);
    if (!d)
        return;
    const char *ent;
    while ((ent = g_dir_read_name(d)) != NULL)
    {
        if (!g_str_has_suffix(ent, ".desktop"))
            continue;
        char *full = g_build_filename(dir_path, ent, NULL);
        GKeyFile *kf = g_key_file_new();
        if (g_key_file_load_from_file(kf, full, G_KEY_FILE_NONE, NULL))
        {
            gboolean hidden = g_key_file_get_boolean(kf, "Desktop Entry", "NoDisplay", NULL) ||
                              g_key_file_get_boolean(kf, "Desktop Entry", "Hidden", NULL);
            char *name = g_key_file_get_string(kf, "Desktop Entry", "Name", NULL);
            char *exec = g_key_file_get_string(kf, "Desktop Entry", "Exec", NULL);
            if (!hidden && name && exec && *name && *exec)
            {
                SessionEntry *se = g_new0(SessionEntry, 1);
                se->name = name;
                se->exec_cmd = exec;
                g_ptr_array_add(sessions, se);
            }
            else
            {
                g_free(name);
                g_free(exec);
            }
        }
        g_key_file_free(kf);
        g_free(full);
    }
    g_dir_close(d);
}

static void populate_sessions(GPtrArray *sessions)
{
    scan_sessions_dir("/usr/share/wayland-sessions", sessions);
    scan_sessions_dir("/usr/local/share/wayland-sessions", sessions);
    if (sessions->len == 0)
    {
        SessionEntry *wf = g_new0(SessionEntry, 1);
        wf->name = g_strdup("Wayfire");
        wf->exec_cmd = g_strdup("wayfire");
        g_ptr_array_add(sessions, wf);
    }
}

static char *get_greeter_state_file(void)
{
    if (greetd_is_available() && g_file_test("/var/cache/blurred-greeter", G_FILE_TEST_IS_DIR))
        return g_strdup("/var/cache/blurred-greeter/state.ini");
    char *dir = g_build_filename(g_get_user_config_dir(), "blurred", NULL);
    g_mkdir_with_parents(dir, 0755);
    char *p = g_build_filename(dir, "greeter_state.ini", NULL);
    g_free(dir);
    return p;
}

static void save_last_login_selection(const char *username, const char *session_name)
{
    char *path = get_greeter_state_file();
    GKeyFile *kf = g_key_file_new();
    g_key_file_set_string(kf, "Greeter", "last_user", username ? username : "");
    g_key_file_set_string(kf, "Greeter", "last_session", session_name ? session_name : "");
    g_key_file_save_to_file(kf, path, NULL);
    g_key_file_free(kf);
    g_free(path);
}

static void load_last_login_selection(char **out_user, char **out_session)
{
    *out_user = NULL;
    *out_session = NULL;
    char *path = get_greeter_state_file();
    GKeyFile *kf = g_key_file_new();
    if (g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL))
    {
        *out_user = g_key_file_get_string(kf, "Greeter", "last_user", NULL);
        *out_session = g_key_file_get_string(kf, "Greeter", "last_session", NULL);
    }
    g_key_file_free(kf);
    g_free(path);
}

static void attempt_login(GreeterState *st)
{
    if (!st || st->usernames->len == 0 || st->sessions->len == 0)
        return;

    guint u_idx = MIN(gtk_drop_down_get_selected(GTK_DROP_DOWN(st->user_dropdown)), st->usernames->len - 1);
    const char *user = g_ptr_array_index(st->usernames, u_idx);

    guint s_idx = MIN(gtk_drop_down_get_selected(GTK_DROP_DOWN(st->session_dropdown)), st->sessions->len - 1);
    SessionEntry *sess = g_ptr_array_index(st->sessions, s_idx);

    const char *raw_pass = gtk_editable_get_text(GTK_EDITABLE(st->pass_entry));
    char *pass_copy = g_strdup(raw_pass ? raw_pass : "");

    save_last_login_selection(user, sess->name);

    /* Safe Preview Mode when launched inside an active desktop without GREETD_SOCK */
    if (!greetd_is_available())
    {
        char *msg = g_strdup_printf("Preview Mode: would sign in '%s' -> %s", user, sess->name);
        gtk_label_set_text(GTK_LABEL(st->status_lbl), msg);
        g_free(msg);
        explicit_bzero(pass_copy, strlen(pass_copy));
        g_free(pass_copy);
        gtk_editable_set_text(GTK_EDITABLE(st->pass_entry), "");
        return;
    }

    gtk_widget_set_sensitive(st->login_btn, FALSE);
    gtk_widget_set_sensitive(st->pass_entry, FALSE);
    gtk_label_set_text(GTK_LABEL(st->status_lbl), "Authenticating...");

    int fd = greetd_connect();
    if (fd < 0)
    {
        gtk_label_set_text(GTK_LABEL(st->status_lbl), "Unable to connect to greetd socket");
        goto cleanup;
    }

    GreetdResponse *resp = greetd_create_session(fd, user);
    int safety_steps = 0;
    while (resp && resp->type == GREETD_RESP_AUTH_MSG && safety_steps++ < 6)
    {
        GreetdResponse *next = NULL;
        if (g_strcmp0(resp->auth_msg_type, "secret") == 0)
            next = greetd_post_auth_response(fd, pass_copy);
        else if (g_strcmp0(resp->auth_msg_type, "visible") == 0)
            next = greetd_post_auth_response(fd, user);
        else
            next = greetd_post_auth_response(fd, NULL);
        greetd_response_free(resp);
        resp = next;
    }

    if (resp && resp->type == GREETD_RESP_SUCCESS)
    {
        greetd_response_free(resp);
        GreetdResponse *start_r = greetd_start_session(fd, sess->exec_cmd);
        if (start_r && start_r->type == GREETD_RESP_SUCCESS)
        {
            greetd_response_free(start_r);
            greetd_close(fd);
            explicit_bzero(pass_copy, strlen(pass_copy));
            g_free(pass_copy);
            _exit(0);
        }
        gtk_label_set_text(GTK_LABEL(st->status_lbl),
                           (start_r && start_r->text) ? start_r->text : "Failed to start session");
        greetd_response_free(start_r);
        greetd_cancel_session(fd);
    }
    else
    {
        gtk_label_set_text(GTK_LABEL(st->status_lbl),
                           (resp && resp->text) ? resp->text : "Incorrect password");
        greetd_response_free(resp);
        greetd_cancel_session(fd);
    }
    greetd_close(fd);

cleanup:
    explicit_bzero(pass_copy, strlen(pass_copy));
    g_free(pass_copy);
    gtk_editable_set_text(GTK_EDITABLE(st->pass_entry), "");
    gtk_widget_set_sensitive(st->login_btn, TRUE);
    gtk_widget_set_sensitive(st->pass_entry, TRUE);
    gtk_widget_grab_focus(st->pass_entry);
}

static void on_login_clicked(GtkButton *btn, gpointer user_data)
{
    (void)btn;
    attempt_login((GreeterState *)user_data);
}

static void on_pass_activate(GtkEntry *entry, gpointer user_data)
{
    (void)entry;
    attempt_login((GreeterState *)user_data);
}

static void on_power_reboot(GtkButton *btn, gpointer user_data)
{
    (void)btn; (void)user_data;
    if (greetd_is_available())
        g_spawn_command_line_async("systemctl reboot", NULL);
}

static void on_power_shutdown(GtkButton *btn, gpointer user_data)
{
    (void)btn; (void)user_data;
    if (greetd_is_available())
        g_spawn_command_line_async("systemctl poweroff", NULL);
}

static gboolean on_key_pressed(GtkEventControllerKey *ctrl, guint keyval, guint keycode, GdkModifierType mods, gpointer user_data)
{
    (void)ctrl; (void)keycode; (void)mods;
    GreeterState *st = (GreeterState *)user_data;
    if (keyval == GDK_KEY_Escape && !greetd_is_available())
    {
        gtk_window_destroy(GTK_WINDOW(st->window));
        return TRUE;
    }
    return FALSE;
}

static char *resolve_greeter_wallpaper_path(void)
{
    GKeyFile *kf = g_key_file_new();
    char *wp = NULL;
    if (g_key_file_load_from_file(kf, "/etc/blurred/greeter.ini", G_KEY_FILE_NONE, NULL))
    {
        wp = g_key_file_get_string(kf, "Greeter", "wallpaper", NULL);
    }
    g_key_file_free(kf);
    if (wp && *wp != '\0' && g_file_test(wp, G_FILE_TEST_IS_REGULAR))
        return wp;
    g_free(wp);
    if (g_file_test(DATADIR "/wallpaper.jpg", G_FILE_TEST_IS_REGULAR))
        return g_strdup(DATADIR "/wallpaper.jpg");
    return NULL;
}

void activate_greeter(GtkApplication *app, gpointer user_data)
{
    (void)user_data;
    blurred_theme_init();
const BlurredSharedTheme *tsnap = blurred_theme_get();
GtkSettings *gset = gtk_settings_get_default();
if (gset && tsnap) {
    g_object_set(gset, "gtk-application-prefer-dark-theme", !tsnap->is_light, NULL);
}

    GtkCssProvider *provider = gtk_css_provider_new();
    if (g_file_test("src/greeter.css", G_FILE_TEST_EXISTS))
        gtk_css_provider_load_from_path(provider, "src/greeter.css");
    else if (g_file_test("greeter.css", G_FILE_TEST_EXISTS))
        gtk_css_provider_load_from_path(provider, "greeter.css");
    else
        gtk_css_provider_load_from_path(provider, DATADIR "/greeter.css");
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
GTK_STYLE_PROVIDER(provider),
GTK_STYLE_PROVIDER_PRIORITY_USER);
GreeterState *st = g_new0(GreeterState, 1);
st->usernames = g_ptr_array_new_with_free_func(g_free);
st->sessions = g_ptr_array_new_with_free_func(free_session_entry);
populate_human_users(st->usernames);
populate_sessions(st->sessions);
char *last_user = NULL, *last_sess = NULL;
load_last_login_selection(&last_user, &last_sess);
GtkWidget *win = gtk_application_window_new(app);
gtk_window_set_title(GTK_WINDOW(win), "Blurred Login");
gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
gtk_widget_add_css_class(win, "greeter-root-window");
st->window = win;
if ((GDK_IS_WAYLAND_DISPLAY(gdk_display_get_default()) && gtk_layer_is_supported()))
{
gtk_layer_init_for_window(GTK_WINDOW(win));
gtk_layer_set_layer(GTK_WINDOW(win), GTK_LAYER_SHELL_LAYER_OVERLAY);
gtk_layer_set_namespace(GTK_WINDOW(win), "blurred-greeter");
gtk_layer_set_anchor(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_TOP, TRUE);
gtk_layer_set_anchor(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
gtk_layer_set_anchor(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_LEFT, TRUE);
gtk_layer_set_anchor(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_RIGHT, TRUE);
gtk_layer_set_exclusive_zone(GTK_WINDOW(win), -1);
gtk_layer_set_keyboard_mode(GTK_WINDOW(win), GTK_LAYER_SHELL_KEYBOARD_MODE_EXCLUSIVE);
}
GtkEventController *kc = gtk_event_controller_key_new();
g_signal_connect(kc, "key-pressed", G_CALLBACK(on_key_pressed), st);
gtk_widget_add_controller(win, kc);
GtkWidget *root_overlay = gtk_overlay_new();
gtk_window_set_child(GTK_WINDOW(win), root_overlay);
char *wp_path = resolve_greeter_wallpaper_path();
if (wp_path)
{
    GtkWidget *bg_pic = gtk_picture_new_for_filename(wp_path);
    gtk_picture_set_content_fit(GTK_PICTURE(bg_pic), GTK_CONTENT_FIT_COVER);
    gtk_widget_set_can_target(bg_pic, FALSE);
    gtk_overlay_set_child(GTK_OVERLAY(root_overlay), bg_pic);
    g_free(wp_path);
}
/* Center Squircle Login Card */
GtkWidget *card_overlay = gtk_overlay_new();
gtk_widget_set_halign(card_overlay, GTK_ALIGN_CENTER);
gtk_widget_set_valign(card_overlay, GTK_ALIGN_CENTER);
gtk_widget_set_size_request(card_overlay, 410, 470);
GtkWidget *bg_canvas = gtk_drawing_area_new();
gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(bg_canvas), on_draw_squircle_bg, NULL, NULL);
blurred_theme_register_canvas(bg_canvas);
gtk_widget_set_can_target(bg_canvas, FALSE);
gtk_overlay_set_child(GTK_OVERLAY(card_overlay), bg_canvas);
GtkWidget *card_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
gtk_widget_add_css_class(card_box, "greeter-card-content");
gtk_widget_set_valign(card_box, GTK_ALIGN_CENTER);
st->clock_lbl = gtk_label_new("00:00");
gtk_widget_add_css_class(st->clock_lbl, "greeter-clock");
st->date_lbl = gtk_label_new("");
gtk_widget_add_css_class(st->date_lbl, "greeter-date");
update_clock_cb(st);
st->clock_timer_id = g_timeout_add_seconds(1, update_clock_cb, st);
GtkWidget *avatar = gtk_image_new_from_icon_name("avatar-default-symbolic");
gtk_image_set_pixel_size(GTK_IMAGE(avatar), 54);
gtk_widget_add_css_class(avatar, "greeter-avatar");
/* Preselected User Dropdown */
GtkStringList *ul = gtk_string_list_new(NULL);
guint u_sel = 0;
for (guint i = 0; i < st->usernames->len; i++)
{
const char *u = g_ptr_array_index(st->usernames, i);
gtk_string_list_append(ul, u);
if (last_user && g_strcmp0(u, last_user) == 0)
u_sel = i;
}
st->user_dropdown = gtk_drop_down_new(G_LIST_MODEL(ul), NULL);
gtk_drop_down_set_selected(GTK_DROP_DOWN(st->user_dropdown), u_sel);
gtk_widget_add_css_class(st->user_dropdown, "greeter-dropdown");
/* Session Dropdown (Wayfire default) */
GtkStringList *sl = gtk_string_list_new(NULL);
guint s_sel = 0;
for (guint i = 0; i < st->sessions->len; i++)
{
SessionEntry *se = g_ptr_array_index(st->sessions, i);
gtk_string_list_append(sl, se->name);
if (last_sess && g_strcmp0(se->name, last_sess) == 0)
s_sel = i;
else if (!last_sess && g_ascii_strcasecmp(se->name, "Wayfire") == 0)
s_sel = i;
}
st->session_dropdown = gtk_drop_down_new(G_LIST_MODEL(sl), NULL);
gtk_drop_down_set_selected(GTK_DROP_DOWN(st->session_dropdown), s_sel);
gtk_widget_add_css_class(st->session_dropdown, "greeter-dropdown");
/* Password Field (Auto-Focused so you just type password & press Enter) */
st->pass_entry = gtk_password_entry_new();
gtk_password_entry_set_show_peek_icon(GTK_PASSWORD_ENTRY(st->pass_entry), TRUE);
g_object_set(st->pass_entry, "placeholder-text", "Password", NULL);
gtk_widget_add_css_class(st->pass_entry, "greeter-pass-entry");
g_signal_connect(st->pass_entry, "activate", G_CALLBACK(on_pass_activate), st);
st->login_btn = gtk_button_new_with_label("Sign In");
gtk_widget_add_css_class(st->login_btn, "greeter-signin-btn");
g_signal_connect(st->login_btn, "clicked", G_CALLBACK(on_login_clicked), st);
st->status_lbl = gtk_label_new(
greetd_is_available() ? "" : "Preview Mode — Press Esc to close");
gtk_widget_add_css_class(st->status_lbl, "greeter-status");
gtk_box_append(GTK_BOX(card_box), st->clock_lbl);
gtk_box_append(GTK_BOX(card_box), st->date_lbl);
gtk_box_append(GTK_BOX(card_box), avatar);
if (st->usernames->len == 1)
{
    GtkWidget *single_user_lbl = gtk_label_new((const char *)g_ptr_array_index(st->usernames, 0));
    gtk_widget_add_css_class(single_user_lbl, "greeter-single-user");
    gtk_box_append(GTK_BOX(card_box), single_user_lbl);
    gtk_widget_set_visible(st->user_dropdown, FALSE);
}
gtk_box_append(GTK_BOX(card_box), st->user_dropdown);
gtk_box_append(GTK_BOX(card_box), st->session_dropdown);
gtk_box_append(GTK_BOX(card_box), st->pass_entry);
gtk_box_append(GTK_BOX(card_box), st->login_btn);
gtk_box_append(GTK_BOX(card_box), st->status_lbl);
gtk_overlay_add_overlay(GTK_OVERLAY(card_overlay), card_box);
gtk_overlay_add_overlay(GTK_OVERLAY(root_overlay), card_overlay);
/* Bottom-Right Power Pill (Reboot / Shut Down) */
GtkWidget *pwr_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
gtk_widget_set_halign(pwr_box, GTK_ALIGN_END);
gtk_widget_set_valign(pwr_box, GTK_ALIGN_END);
gtk_widget_set_margin_end(pwr_box, 28);
gtk_widget_set_margin_bottom(pwr_box, 24);
GtkWidget *btn_reb = gtk_button_new_with_label("Restart");
GtkWidget *btn_off = gtk_button_new_with_label("Shut Down");
gtk_widget_add_css_class(btn_reb, "greeter-power-btn");
gtk_widget_add_css_class(btn_off, "greeter-power-btn");
gtk_widget_add_css_class(btn_off, "danger");
g_signal_connect(btn_reb, "clicked", G_CALLBACK(on_power_reboot), st);
g_signal_connect(btn_off, "clicked", G_CALLBACK(on_power_shutdown), st);
gtk_box_append(GTK_BOX(pwr_box), btn_reb);
gtk_box_append(GTK_BOX(pwr_box), btn_off);
gtk_overlay_add_overlay(GTK_OVERLAY(root_overlay), pwr_box);
g_free(last_user);
g_free(last_sess);
gtk_window_present(GTK_WINDOW(win));
gtk_widget_grab_focus(st->pass_entry);
}
