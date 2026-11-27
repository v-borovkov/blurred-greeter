#include "greeter.h"
#include <math.h>

static void cairo_squircle_path(cairo_t *cr, double x, double y, double w, double h, double rx, double ry, double n)
{
    if (rx > w / 2.0)
        rx = w / 2.0;
    if (ry > h / 2.0)
        ry = h / 2.0;

    const int steps = 200;
    const double exp_val = 2.0 / n;

    double cx_tr = x + w - rx, cy_tr = y + ry;
    double cx_br = x + w - rx, cy_br = y + h - ry;
    double cx_bl = x + rx, cy_bl = y + h - ry;
    double cx_tl = x + rx, cy_tl = y + ry;

    cairo_new_sub_path(cr);

    for (int i = 0; i <= steps; i++)
    {
        double t = -G_PI_2 + (G_PI_2 * i) / steps;
        double cos_t = cos(t), sin_t = sin(t);
        double px = cx_tr + rx * copysign(pow(fabs(cos_t), exp_val), cos_t);
        double py = cy_tr + ry * copysign(pow(fabs(sin_t), exp_val), sin_t);
        if (i == 0)
            cairo_move_to(cr, px, py);
        else
            cairo_line_to(cr, px, py);
    }

    for (int i = 0; i <= steps; i++)
    {
        double t = (G_PI_2 * i) / steps;
        double cos_t = cos(t), sin_t = sin(t);
        double px = cx_br + rx * copysign(pow(fabs(cos_t), exp_val), cos_t);
        double py = cy_br + ry * copysign(pow(fabs(sin_t), exp_val), sin_t);
        cairo_line_to(cr, px, py);
    }

    for (int i = 0; i <= steps; i++)
    {
        double t = G_PI_2 + (G_PI_2 * i) / steps;
        double cos_t = cos(t), sin_t = sin(t);
        double px = cx_bl + rx * copysign(pow(fabs(cos_t), exp_val), cos_t);
        double py = cy_bl + ry * copysign(pow(fabs(sin_t), exp_val), sin_t);
        cairo_line_to(cr, px, py);
    }

    for (int i = 0; i <= steps; i++)
    {
        double t = G_PI + (G_PI_2 * i) / steps;
        double cos_t = cos(t), sin_t = sin(t);
        double px = cx_tl + rx * copysign(pow(fabs(cos_t), exp_val), cos_t);
        double py = cy_tl + ry * copysign(pow(fabs(sin_t), exp_val), sin_t);
        cairo_line_to(cr, px, py);
    }

    cairo_close_path(cr);
}

void on_draw_dock_squircle(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data)
{
    (void)area;
    (void)data;
    if (width <= 0 || height <= 0)
        return;

    const BlurredSharedTheme *bt_sh = blurred_theme_get();
    double pad = (bt_sh->shadow_enabled && bt_sh->shadow_intensity > 0.01) ? 8.0 : 2.0;
    double x = pad;
    double y = pad;
    double w = (double)width - pad * 2.0;
    double h = (double)height - pad * 2.0;
    if (w <= 0 || h <= 0)
        return;

    const BlurredSharedTheme *bt = blurred_theme_get();
    double n = bt->exponent_n;
    double ry_scale = CLAMP(bt->ry / 88.0, 0.22, 1.15);
    double rx_scale = CLAMP(bt->rx_ratio / 0.41, 0.22, 1.25);
    double rx, ry;
    if (w >= h)
    {
        rx = MIN(w * 0.24 * rx_scale, h * 0.72 * rx_scale);
        ry = h * 0.44 * ry_scale;
    }
    else
    {
        rx = w * 0.44 * ry_scale;
        ry = MIN(h * 0.24 * rx_scale, w * 0.72 * rx_scale);
    }

    cairo_set_antialias(cr, CAIRO_ANTIALIAS_BEST);

    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_restore(cr);

    if (bt_sh->shadow_enabled && bt_sh->shadow_intensity > 0.01)
    {
        for (int i = 6; i >= 1; i--)
        {
            double sp = (double)i * 0.9;
            double a = (0.012 + (6.0 - i) * 0.0035) * bt_sh->shadow_intensity;
            cairo_save(cr);
            cairo_squircle_path(cr, x - sp, y - sp + i * 0.3, w + sp * 2.0, h + sp * 2.0, rx + sp, ry + sp, n);
            cairo_set_source_rgba(cr, 8.0 / 255.0, 10.0 / 255.0, 16.0 / 255.0, a);
            cairo_fill(cr);
            cairo_restore(cr);
        }
    }
    cairo_save(cr);
    cairo_squircle_path(cr, x + 1.0, y + 1.0, w - 2.0, h - 2.0, rx, ry, n);
    cairo_clip(cr);

    double op = bt->blur_enabled ? bt->glass_opacity : MIN(0.96, bt->glass_opacity + 0.35);
    cairo_pattern_t *sb_grad = cairo_pattern_create_linear(x, y, x + w, y + h);
    if (bt->is_light)
    {
        cairo_pattern_add_color_stop_rgba(sb_grad, 0.00, 245.0 / 255.0, 248.0 / 255.0, 253.0 / 255.0, op + 0.16);
        cairo_pattern_add_color_stop_rgba(sb_grad, 0.50, 234.0 / 255.0, 239.0 / 255.0, 248.0 / 255.0, op + 0.12);
        cairo_pattern_add_color_stop_rgba(sb_grad, 1.00, 222.0 / 255.0, 229.0 / 255.0, 241.0 / 255.0, op + 0.18);
    }
    else
    {
        cairo_pattern_add_color_stop_rgba(sb_grad, 0.00, 44.0 / 255.0, 50.0 / 255.0, 64.0 / 255.0, op);
        cairo_pattern_add_color_stop_rgba(sb_grad, 0.50, 28.0 / 255.0, 32.0 / 255.0, 42.0 / 255.0, MAX(0.20, op - 0.02));
        cairo_pattern_add_color_stop_rgba(sb_grad, 1.00, 16.0 / 255.0, 19.0 / 255.0, 26.0 / 255.0, MIN(0.98, op + 0.04));
    }
    cairo_set_source(cr, sb_grad);
    cairo_paint(cr);
    cairo_pattern_destroy(sb_grad);

    /* Inner white specular glass bevel */
    cairo_squircle_path(cr, x + 1.2, y + 1.2, w - 2.4, h - 2.4, rx, ry, n);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.24);
    cairo_set_line_width(cr, 1.4);
    cairo_stroke(cr);

    cairo_restore(cr);

    /* Exact 2px warm orange gradient border from Blurred-files */
    cairo_save(cr);
    cairo_squircle_path(cr, x + 1.0, y + 1.0, w - 2.0, h - 2.0, rx, ry, n);

    cairo_pattern_t *rim_grad = cairo_pattern_create_linear(x, y, x + w, y + h);
    cairo_pattern_add_color_stop_rgba(rim_grad, 0.0, bt->accent_start.red, bt->accent_start.green, bt->accent_start.blue, 0.92);
    cairo_pattern_add_color_stop_rgba(rim_grad, 0.5, bt->accent_mid.red, bt->accent_mid.green, bt->accent_mid.blue, 0.95);
    cairo_pattern_add_color_stop_rgba(rim_grad, 1.0, bt->accent_end.red, bt->accent_end.green, bt->accent_end.blue, 0.90);

    cairo_set_source(cr, rim_grad);
    cairo_set_line_width(cr, 2.0);
    cairo_stroke(cr);

    cairo_pattern_destroy(rim_grad);
    cairo_restore(cr);
}

void on_draw_squircle_bg(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data)
{
    (void)area;
    (void)data;
    if (width <= 0 || height <= 0)
        return;

    const BlurredSharedTheme *bt_sh = blurred_theme_get();
    double pad = (bt_sh->shadow_enabled && bt_sh->shadow_intensity > 0.01) ? 8.0 : 2.0;
    double x = pad;
    double y = pad;
    double w = (double)width - pad * 2.0;
    double h = (double)height - pad * 2.0;
    if (w <= 0 || h <= 0)
        return;

    const BlurredSharedTheme *bt = blurred_theme_get();
    double n = bt->exponent_n;
    double rx = w * bt->rx_ratio;
    double ry = bt->ry;

    cairo_set_antialias(cr, CAIRO_ANTIALIAS_BEST);

    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_restore(cr);

    if (bt_sh->shadow_enabled && bt_sh->shadow_intensity > 0.01)
    {
        for (int i = 6; i >= 1; i--)
        {
            double sp = (double)i * 0.9;
            double a = (0.012 + (6.0 - i) * 0.0035) * bt_sh->shadow_intensity;
            cairo_save(cr);
            cairo_squircle_path(cr, x - sp, y - sp + i * 0.3, w + sp * 2.0, h + sp * 2.0, rx + sp, ry + sp, n);
            cairo_set_source_rgba(cr, 8.0 / 255.0, 10.0 / 255.0, 16.0 / 255.0, a);
            cairo_fill(cr);
            cairo_restore(cr);
        }
    }
    cairo_save(cr);
    cairo_squircle_path(cr, x + 1.0, y + 1.0, w - 2.0, h - 2.0, rx, ry, n);
    cairo_clip(cr);

    double op = bt->blur_enabled ? bt->glass_opacity : MIN(0.96, bt->glass_opacity + 0.35);
    cairo_pattern_t *sb_grad = cairo_pattern_create_linear(x, y, x + w, y + h);
    if (bt->is_light)
    {
        cairo_pattern_add_color_stop_rgba(sb_grad, 0.00, 245.0 / 255.0, 248.0 / 255.0, 253.0 / 255.0, op + 0.16);
        cairo_pattern_add_color_stop_rgba(sb_grad, 0.50, 234.0 / 255.0, 239.0 / 255.0, 248.0 / 255.0, op + 0.12);
        cairo_pattern_add_color_stop_rgba(sb_grad, 1.00, 222.0 / 255.0, 229.0 / 255.0, 241.0 / 255.0, op + 0.18);
    }
    else
    {
        cairo_pattern_add_color_stop_rgba(sb_grad, 0.00, 44.0 / 255.0, 50.0 / 255.0, 64.0 / 255.0, op);
        cairo_pattern_add_color_stop_rgba(sb_grad, 0.50, 28.0 / 255.0, 32.0 / 255.0, 42.0 / 255.0, MAX(0.20, op - 0.03));
        cairo_pattern_add_color_stop_rgba(sb_grad, 1.00, 16.0 / 255.0, 19.0 / 255.0, 26.0 / 255.0, MIN(0.98, op + 0.02));
    }
    cairo_set_source(cr, sb_grad);
    cairo_paint(cr);
    cairo_pattern_destroy(sb_grad);

    /* Inner white specular glass bevel */
    cairo_squircle_path(cr, x + 1.2, y + 1.2, w - 2.4, h - 2.4, rx, ry, n);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.24);
    cairo_set_line_width(cr, 1.4);
    cairo_stroke(cr);

    cairo_restore(cr);

    /* Exact 2px warm orange gradient border (#FFB857 -> #FF6B00 -> #D14000) */
    cairo_save(cr);
    cairo_squircle_path(cr, x + 1.0, y + 1.0, w - 2.0, h - 2.0, rx, ry, n);

    cairo_pattern_t *rim_grad = cairo_pattern_create_linear(x, y, x + w, y + h);
    cairo_pattern_add_color_stop_rgba(rim_grad, 0.0, bt->accent_start.red, bt->accent_start.green, bt->accent_start.blue, 0.92);
    cairo_pattern_add_color_stop_rgba(rim_grad, 0.5, bt->accent_mid.red, bt->accent_mid.green, bt->accent_mid.blue, 0.95);
    cairo_pattern_add_color_stop_rgba(rim_grad, 1.0, bt->accent_end.red, bt->accent_end.green, bt->accent_end.blue, 0.90);

    cairo_set_source(cr, rim_grad);
    cairo_set_line_width(cr, 2.0);
    cairo_stroke(cr);

    cairo_pattern_destroy(rim_grad);
    cairo_restore(cr);
}