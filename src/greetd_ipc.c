#include "greeter.h"
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

gboolean greetd_is_available(void)
{
    const char *sock = g_getenv("GREETD_SOCK");
    return (sock != NULL && *sock != '\0');
}

int greetd_connect(void)
{
    const char *sock_path = g_getenv("GREETD_SOCK");
    if (!sock_path || *sock_path == '\0')
        return -1;

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    g_strlcpy(addr.sun_path, sock_path, sizeof(addr.sun_path));

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0)
    {
        close(fd);
        return -1;
    }
    return fd;
}

void greetd_close(int fd)
{
    if (fd >= 0)
        close(fd);
}

void greetd_response_free(GreetdResponse *resp)
{
    if (!resp)
        return;
    g_free(resp->auth_msg_type);
    g_free(resp->text);
    g_free(resp);
}

static char *json_escape_string(const char *src)
{
    GString *out = g_string_new("\"");
    if (src)
    {
        for (const char *p = src; *p != '\0'; p++)
        {
            unsigned char c = (unsigned char)*p;
            if (c == '"')
                g_string_append(out, "\\\"");
            else if (c == '\\')
                g_string_append(out, "\\\\");
            else if (c == '\n')
                g_string_append(out, "\\n");
            else if (c == '\r')
                g_string_append(out, "\\r");
            else if (c == '\t')
                g_string_append(out, "\\t");
            else if (c >= 0x20)
                g_string_append_c(out, (char)c);
        }
    }
    g_string_append_c(out, '"');
    return g_string_free(out, FALSE);
}

static char *json_extract_field(const char *json, const char *key)
{
    if (!json || !key)
        return NULL;
    char *needle = g_strdup_printf("\"%s\"", key);
    const char *pos = strstr(json, needle);
    g_free(needle);
    if (!pos)
        return NULL;

    pos = strchr(pos + strlen(key) + 2, ':');
    if (!pos)
        return NULL;
    pos++;
    while (*pos == ' ' || *pos == '\t' || *pos == '\n' || *pos == '\r')
        pos++;
    if (*pos != '"')
        return NULL;
    pos++;

    GString *val = g_string_new(NULL);
    while (*pos != '\0' && *pos != '"')
    {
        if (*pos == '\\' && *(pos + 1) != '\0')
        {
            pos++;
            if (*pos == 'n')
                g_string_append_c(val, '\n');
            else if (*pos == 't')
                g_string_append_c(val, '\t');
            else
                g_string_append_c(val, *pos);
        }
        else
        {
            g_string_append_c(val, *pos);
        }
        pos++;
    }
    return g_string_free(val, FALSE);
}

static gboolean write_all(int fd, const void *buf, size_t len)
{
    const uint8_t *p = (const uint8_t *)buf;
    size_t off = 0;
    while (off < len)
    {
        ssize_t n = write(fd, p + off, len - off);
        if (n <= 0)
            return FALSE;
        off += (size_t)n;
    }
    return TRUE;
}

static gboolean read_all(int fd, void *buf, size_t len)
{
    uint8_t *p = (uint8_t *)buf;
    size_t off = 0;
    while (off < len)
    {
        ssize_t n = read(fd, p + off, len - off);
        if (n <= 0)
            return FALSE;
        off += (size_t)n;
    }
    return TRUE;
}

static GreetdResponse *greetd_roundtrip(int fd, const char *payload)
{
    GreetdResponse *resp = g_new0(GreetdResponse, 1);
    resp->type = GREETD_RESP_DISCONNECTED;
    if (fd < 0 || !payload)
        return resp;

    uint32_t out_len = (uint32_t)strlen(payload);
    if (!write_all(fd, &out_len, sizeof(out_len)) || !write_all(fd, payload, out_len))
        return resp;

    uint32_t in_len = 0;
    if (!read_all(fd, &in_len, sizeof(in_len)) || in_len == 0 || in_len > 65536)
        return resp;

    char *buf = g_malloc0(in_len + 1);
    if (!read_all(fd, buf, in_len))
    {
        g_free(buf);
        return resp;
    }

    char *rtype = json_extract_field(buf, "type");
    if (g_strcmp0(rtype, "success") == 0)
    {
        resp->type = GREETD_RESP_SUCCESS;
    }
    else if (g_strcmp0(rtype, "auth_message") == 0)
    {
        resp->type = GREETD_RESP_AUTH_MSG;
        resp->auth_msg_type = json_extract_field(buf, "auth_message_type");
        resp->text = json_extract_field(buf, "auth_message");
    }
    else
    {
        resp->type = GREETD_RESP_ERROR;
        resp->text = json_extract_field(buf, "description");
    }

    g_free(rtype);
    g_free(buf);
    return resp;
}

GreetdResponse *greetd_create_session(int fd, const char *username)
{
    char *u_esc = json_escape_string(username);
    char *msg = g_strdup_printf("{\"type\":\"create_session\",\"username\":%s}", u_esc);
    GreetdResponse *r = greetd_roundtrip(fd, msg);
    g_free(u_esc);
    g_free(msg);
    return r;
}

GreetdResponse *greetd_post_auth_response(int fd, const char *response_nullable)
{
    char *msg = NULL;
    if (response_nullable != NULL)
    {
        char *r_esc = json_escape_string(response_nullable);
        msg = g_strdup_printf("{\"type\":\"post_auth_message_response\",\"response\":%s}", r_esc);
        explicit_bzero(r_esc, strlen(r_esc));
        g_free(r_esc);
    }
    else
    {
        msg = g_strdup("{\"type\":\"post_auth_message_response\",\"response\":null}");
    }
    GreetdResponse *r = greetd_roundtrip(fd, msg);
    explicit_bzero(msg, strlen(msg));
    g_free(msg);
    return r;
}

GreetdResponse *greetd_start_session(int fd, const char *cmd_line)
{
    int argc = 0;
    char **argv = NULL;
    if (!g_shell_parse_argv(cmd_line, &argc, &argv, NULL) || argc == 0)
    {
        g_strfreev(argv);
        GreetdResponse *err = g_new0(GreetdResponse, 1);
        err->type = GREETD_RESP_ERROR;
        err->text = g_strdup("Invalid session Exec command");
        return err;
    }

    GString *arr = g_string_new("[");
    for (int i = 0; i < argc; i++)
    {
        if (i > 0)
            g_string_append_c(arr, ',');
        char *arg_esc = json_escape_string(argv[i]);
        g_string_append(arr, arg_esc);
        g_free(arg_esc);
    }
    g_string_append_c(arr, ']');
    g_strfreev(argv);

    char *msg = g_strdup_printf("{\"type\":\"start_session\",\"cmd\":%s,\"env\":[]}", arr->str);
    g_string_free(arr, TRUE);
    GreetdResponse *r = greetd_roundtrip(fd, msg);
    g_free(msg);
    return r;
}

void greetd_cancel_session(int fd)
{
    GreetdResponse *r = greetd_roundtrip(fd, "{\"type\":\"cancel_session\"}");
    greetd_response_free(r);
}
