#include "greeter.h"
int main(int argc, char **argv)
{
g_setenv("GSK_RENDERER", "cairo", TRUE);
g_setenv("GTK_A11Y", "none", FALSE);
GtkApplication *app = gtk_application_new("com.github.blurredgreeter", G_APPLICATION_DEFAULT_FLAGS);
g_signal_connect(app, "activate", G_CALLBACK(activate_greeter), NULL);
int status = g_application_run(G_APPLICATION(app), argc, argv);
g_object_unref(app);
return status;
}
