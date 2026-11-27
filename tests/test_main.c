#include "../src/greeter.h"
#include <sys/socket.h>
#include <unistd.h>
#include <stdint.h>
#include <string.h>

static void send_mock_frame(int fd, const char *json)
{
    uint32_t len = (uint32_t)strlen(json);
    g_assert_cmpint(write(fd, &len, sizeof(len)), ==, (ssize_t)sizeof(len));
    g_assert_cmpint(write(fd, json, len), ==, (ssize_t)len);
}

static char *recv_mock_frame(int fd)
{
    uint32_t len = 0;
    g_assert_cmpint(read(fd, &len, sizeof(len)), ==, (ssize_t)sizeof(len));
    g_assert_cmpuint(len, >, 0);
    g_assert_cmpuint(len, <, 16384);
    char *buf = g_malloc0(len + 1);
    g_assert_cmpint(read(fd, buf, len), ==, (ssize_t)len);
    return buf;
}

static gpointer mock_greetd_server_thread(gpointer data)
{
    int srv_fd = GPOINTER_TO_INT(data);

    char *m1 = recv_mock_frame(srv_fd);
    g_assert_nonnull(strstr(m1, "\"create_session\""));
    g_assert_nonnull(strstr(m1, "\"volo\""));
    g_free(m1);
    send_mock_frame(srv_fd, "{\"type\":\"auth_message\",\"auth_message_type\":\"secret\",\"auth_message\":\"Password:\"}");

    char *m2 = recv_mock_frame(srv_fd);
    g_assert_nonnull(strstr(m2, "\"post_auth_message_response\""));
    g_assert_nonnull(strstr(m2, "\"s3cr3t\""));
    g_free(m2);
    send_mock_frame(srv_fd, "{\"type\":\"success\"}");

    char *m3 = recv_mock_frame(srv_fd);
    g_assert_nonnull(strstr(m3, "\"start_session\""));
    g_assert_nonnull(strstr(m3, "\"wayfire\""));
    g_free(m3);
    send_mock_frame(srv_fd, "{\"type\":\"success\"}");

    close(srv_fd);
    return NULL;
}

static void test_greetd_ipc_roundtrip(void)
{
    int sv[2] = {-1, -1};
    g_assert_cmpint(socketpair(AF_UNIX, SOCK_STREAM, 0, sv), ==, 0);

    GThread *th = g_thread_new("mock-greetd", mock_greetd_server_thread, GINT_TO_POINTER(sv[1]));

    GreetdResponse *r1 = greetd_create_session(sv[0], "volo");
    g_assert_nonnull(r1);
    g_assert_cmpint(r1->type, ==, GREETD_RESP_AUTH_MSG);
    g_assert_cmpstr(r1->auth_msg_type, ==, "secret");
    greetd_response_free(r1);

    GreetdResponse *r2 = greetd_post_auth_response(sv[0], "s3cr3t");
    g_assert_nonnull(r2);
    g_assert_cmpint(r2->type, ==, GREETD_RESP_SUCCESS);
    greetd_response_free(r2);

    GreetdResponse *r3 = greetd_start_session(sv[0], "wayfire");
    g_assert_nonnull(r3);
    g_assert_cmpint(r3->type, ==, GREETD_RESP_SUCCESS);
    greetd_response_free(r3);

    greetd_close(sv[0]);
    g_thread_join(th);
}

static void test_greeter_ui_build(void)
{
    if (!gtk_init_check())
    {
        g_test_skip("No display available for GTK4 UI test");
        return;
    }

    GtkApplication *app = gtk_application_new("com.github.blurredgreeter.test", G_APPLICATION_DEFAULT_FLAGS);
    g_application_register(G_APPLICATION(app), NULL, NULL);
    activate_greeter(app, NULL);

    GList *wins = gtk_application_get_windows(app);
    g_assert_nonnull(wins);
    gtk_window_destroy(GTK_WINDOW(wins->data));
    g_object_unref(app);
}

int main(int argc, char **argv)
{
    g_setenv("GSK_RENDERER", "cairo", TRUE);
    g_setenv("GTK_A11Y", "none", TRUE);
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/greeter/ipc_roundtrip", test_greetd_ipc_roundtrip);
    g_test_add_func("/greeter/ui_build", test_greeter_ui_build);
    return g_test_run();
}
