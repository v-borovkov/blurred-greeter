#ifndef GREETER_H
#define GREETER_H

#include <gtk/gtk.h>
#include <gio/gio.h>
#include "blurred_theme.h"

#ifndef DATADIR
#define DATADIR "/usr/local/share/blurred_greeter"
#endif

typedef struct {
    char *name;
    char *exec_cmd;
} SessionEntry;

typedef enum {
    GREETD_RESP_SUCCESS = 0,
    GREETD_RESP_AUTH_MSG,
    GREETD_RESP_ERROR,
    GREETD_RESP_DISCONNECTED
} GreetdRespType;

typedef struct {
    GreetdRespType type;
    char *auth_msg_type;
    char *text;
} GreetdResponse;

/* squircle.c */
void on_draw_squircle_bg(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data);

/* greetd_ipc.c */
gboolean greetd_is_available(void);
int greetd_connect(void);
void greetd_close(int fd);
void greetd_response_free(GreetdResponse *resp);
GreetdResponse *greetd_create_session(int fd, const char *username);
GreetdResponse *greetd_post_auth_response(int fd, const char *response_nullable);
GreetdResponse *greetd_start_session(int fd, const char *cmd_line);
void greetd_cancel_session(int fd);

/* greeter_ui.c */
void activate_greeter(GtkApplication *app, gpointer user_data);

#endif /* GREETER_H */
