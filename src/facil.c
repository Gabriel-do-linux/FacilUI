/* FacilUI — implementacao. Um estado global so: nada de objetos pro usuario.
   Backend escolhido sozinho: Wayland se WAYLAND_DISPLAY existir, senao X11.
   Force com FACIL_BACKEND=wayland ou FACIL_BACKEND=x11. */
#define _GNU_SOURCE
#include "facil.h"

#include <cairo/cairo.h>
#include <ctype.h>
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <pwd.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include <fcntl.h>
#include <sys/mman.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"
#include "xdg-decoration-client-protocol.h"

#define MAX_IMAGENS 64
#define MAX_TECLAS 128

typedef struct {
    char caminho[512];
    cairo_surface_t *superficie;
} ImagemCache;

static struct {
    int aberto;
    int backend; /* 1=X11 2=Wayland */
    int largura, altura, fps;
    int barra; char titulo[128]; int mouse_raw_y; int maximizado;
    unsigned int ultimo_serial; long long ultimo_clique_barra_ns;
    cairo_t *cr;
    cairo_surface_t *superficie;
    unsigned char *pixels;
    int mouse_x, mouse_y, mouse_apertado, clique_neste_quadro;
    int clique_direito, roda_mouse;
    int teclas[MAX_TECLAS], n_teclas;
    char digitado[512]; int n_digitado;      /* texto digitado neste quadro */
    unsigned char tecla_segurada[2048];      /* KeyDown */
    int foco_x, foco_y, foco_ativo;          /* campo de texto com foco */
    int arrastando_x, arrastando_y, arrastando; /* slider */
    int combo_x, combo_y, combo_aberto;
    int lista_x[16], lista_y[16], lista_scroll[16], n_listas;
    int pendente_w, pendente_h;              /* redimensionar no fim do quadro */
    long long inicio_ns;
    int shift_apertado, caps_ligado;
    long long ultimo_quadro_ns;
    long long quadros;
    double fps_atual;
    ImagemCache imagens[MAX_IMAGENS];
    int n_imagens;
    char imagens_falha[MAX_IMAGENS][512];
    int n_imagens_falha;

    /* X11 */
    Display *dpy;
    Window win;
    GC gc;
    XImage *ximage;
    Atom wm_delete;

    /* Wayland */
    struct wl_display *wl_dpy;
    struct wl_compositor *wl_comp;
    struct wl_shm *wl_shm;
    struct wl_seat *wl_seat;
    struct wl_pointer *wl_pointer;
    struct wl_keyboard *wl_keyboard;
    struct xdg_wm_base *wl_wm;
    struct zxdg_decoration_manager_v1 *wl_deco_mgr;
    struct zxdg_toplevel_decoration_v1 *wl_deco;
    struct wl_surface *wl_surface;
    struct xdg_surface *wl_xdg_surface;
    struct xdg_toplevel *wl_toplevel;
    struct wl_buffer *wl_buffers[2];
    unsigned char *wl_pixels[2];
    int wl_busy[2];
    int wl_atual;
    int wl_configurado;
    void *wl_pool_mem;
    size_t wl_pool_tam;
    void *wl_old[16]; size_t wl_old_tam[16]; int n_wl_old;
} G;

static long long agora_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static void cor_cairo(unsigned int cor, double alfa) {
    cairo_set_source_rgba(G.cr, ((cor >> 16) & 255) / 255.0,
                          ((cor >> 8) & 255) / 255.0, (cor & 255) / 255.0, alfa);
}

static int altura_total(void) { return G.altura + G.barra; }
static cairo_t *criar_cr(void) {
    cairo_t *cr = cairo_create(G.superficie);
    if (G.barra) cairo_translate(cr, 0, G.barra); /* conteudo abaixo da barra */
    return cr;
}

/* Caminho de imagem do jeito que pessoa escreve, nao so do jeito que o
   fopen entende:
   - "icone.png"        -> pasta atual, pasta do executavel e
                           /usr/share/facil (onde o .deb poe os exemplos)
   - "~/icone.png"      -> expande o ~ pra home (C nao expande sozinho)
   - "$HOME/icone.png"  -> expande variavel no comeco
   - "file:///..."      -> tira o file:// e desfaz %20 etc.
   - "/caminho/completo/icone.png" -> usa como esta
   Se nao achar em nenhum lugar, avisa UMA vez no terminal (nao 60x/s). */
/* Foto de verdade nem sempre e PNG: JPG, WebP, BMP e GIF entram pelo
   gdk-pixbuf (presente em todo GNOME), carregado na hora com dlopen pra
   nao virar dependencia dura. Sem ele, PNG continua funcionando. */
static int tentar_pixbuf(const char *caminho, cairo_surface_t **saida) {
    typedef void *(*novo_fn)(const char *, void **);
    typedef int (*int_fn)(void *);
    typedef unsigned char *(*pixels_fn)(void *);
    typedef void (*unref_fn)(void *);
    static void *lib;
    static novo_fn pb_novo;
    static int_fn pb_w, pb_h, pb_canais, pb_stride, pb_alpha;
    static pixels_fn pb_pixels;
    static unref_fn pb_unref;
    if (!lib) {
        lib = dlopen("libgdk_pixbuf-2.0.so.0", RTLD_LAZY);
        if (!lib) return 0;
        pb_novo = (novo_fn)dlsym(lib, "gdk_pixbuf_new_from_file");
        pb_w = (int_fn)dlsym(lib, "gdk_pixbuf_get_width");
        pb_h = (int_fn)dlsym(lib, "gdk_pixbuf_get_height");
        pb_canais = (int_fn)dlsym(lib, "gdk_pixbuf_get_n_channels");
        pb_stride = (int_fn)dlsym(lib, "gdk_pixbuf_get_rowstride");
        pb_alpha = (int_fn)dlsym(lib, "gdk_pixbuf_get_has_alpha");
        pb_pixels = (pixels_fn)dlsym(lib, "gdk_pixbuf_get_pixels");
        pb_unref = (unref_fn)dlsym(lib, "g_object_unref");
        if (!pb_novo || !pb_w || !pb_h || !pb_pixels || !pb_unref) return 0;
    }
    void *pb = pb_novo(caminho, NULL);
    if (!pb) return 0;
    int w = pb_w(pb), h = pb_h(pb);
    int canais = pb_canais ? pb_canais(pb) : 3;
    int stride = pb_stride ? pb_stride(pb) : w * canais;
    int alpha = pb_alpha ? pb_alpha(pb) : 0;
    unsigned char *px = pb_pixels(pb);
    if (w <= 0 || h <= 0 || !px || canais < 3) { pb_unref(pb); return 0; }
    cairo_surface_t *s =
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(s);
        pb_unref(pb);
        return 0;
    }
    unsigned char *dst = cairo_image_surface_get_data(s);
    int dstride = cairo_image_surface_get_stride(s);
    for (int y = 0; y < h; y++) {
        unsigned char *linha = px + (size_t)y * stride;
        unsigned int *saida_linha = (unsigned int *)(dst + (size_t)y * dstride);
        for (int x = 0; x < w; x++) {
            unsigned char *p = linha + (size_t)x * canais;
            unsigned int a = alpha && canais >= 4 ? p[3] : 255;
            /* cairo ARGB32 e premultiplicado */
            unsigned int r = p[0] * a / 255, g = p[1] * a / 255,
                         b = p[2] * a / 255;
            saida_linha[x] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
    cairo_surface_mark_dirty(s);
    pb_unref(pb);
    *saida = s;
    return 1;
}

static int tentar_png(const char *caminho, cairo_surface_t **saida) {
    if (!caminho || !caminho[0]) return 0;
    cairo_surface_t *s = cairo_image_surface_create_from_png(caminho);
    if (cairo_surface_status(s) == CAIRO_STATUS_SUCCESS) {
        *saida = s;
        return 1;
    }
    cairo_surface_destroy(s);
    /* nao era PNG (ou era JPG com nome .png): tenta pelo conteudo */
    return tentar_pixbuf(caminho, saida);
}

static void avisar_falha_imagem(const char *caminho) {
    for (int i = 0; i < G.n_imagens_falha; i++)
        if (!strcmp(G.imagens_falha[i], caminho)) return;
    if (G.n_imagens_falha < MAX_IMAGENS) {
        snprintf(G.imagens_falha[G.n_imagens_falha], 512, "%s", caminho);
        G.n_imagens_falha++;
    }
    fprintf(stderr,
            "FacilUI: nao consegui abrir a imagem \"%s\".\n"
            "  Procurei na pasta atual, na pasta do programa e em "
            "/usr/share/facil.\n"
            "  Confira se o arquivo existe nesse caminho (pasta/arquivo) "
            "e se ele e uma imagem de verdade (PNG, JPG, WebP, BMP, GIF).\n",
            caminho);
}

static cairo_surface_t *carregar_imagem(const char *caminho_original) {
    if (!caminho_original || !caminho_original[0]) return NULL;
    for (int i = 0; i < G.n_imagens; i++)
        if (!strcmp(G.imagens[i].caminho, caminho_original))
            return G.imagens[i].superficie;

    char caminho[PATH_MAX];
    snprintf(caminho, sizeof(caminho), "%s", caminho_original);
    size_t nt = strlen(caminho);
    while (nt > 0 && (caminho[nt - 1] == ' ' || caminho[nt - 1] == '\t'))
        caminho[--nt] = 0;
    /* pasta com barra do jeito que a pessoa escreve:
       "imagens/logo.png", "./imagens/logo.png", "imagens//logo.png"
       e ate "imagens\\logo.png" (barra invertida) viram o mesmo caminho */
    for (size_t i = 0; caminho[i]; i++)
        if (caminho[i] == '\\') caminho[i] = '/';
    {
        char limpo[PATH_MAX];
        size_t j = 0;
        for (size_t i = 0; caminho[i] && j + 1 < sizeof(limpo); i++) {
            if (caminho[i] == '/' && j > 0 && limpo[j - 1] == '/') continue;
            limpo[j++] = caminho[i];
        }
        limpo[j] = 0;
        snprintf(caminho, sizeof(caminho), "%s", limpo);
        nt = strlen(caminho);
        while (nt > 1 && caminho[nt - 1] == '/') caminho[--nt] = 0;
    }

    /* aspas coladas no caminho: "\"icone.png\"" */
    size_t nc = strlen(caminho);
    if (nc >= 2 && caminho[0] == '"' && caminho[nc - 1] == '"') {
        memmove(caminho, caminho + 1, nc - 2);
        caminho[nc - 2] = 0;
    }
    /* file:///caminho%20com%20espaco.png */
    if (!strncmp(caminho, "file://", 7)) {
        char limpo[PATH_MAX];
        size_t j = 0;
        for (size_t i = 7; caminho[i] && j + 1 < sizeof(limpo); i++) {
            if (caminho[i] == '%' && isxdigit((unsigned char)caminho[i + 1]) &&
                isxdigit((unsigned char)caminho[i + 2])) {
                char hex[3] = {caminho[i + 1], caminho[i + 2], 0};
                limpo[j++] = (char)strtol(hex, NULL, 16);
                i += 2;
            } else {
                limpo[j++] = caminho[i];
            }
        }
        limpo[j] = 0;
        snprintf(caminho, sizeof(caminho), "%s", limpo);
    }
    /* ~/... e ~usuario/... */
    if (caminho[0] == '~' && (caminho[1] == '/' || caminho[1] == 0)) {
        const char *home = getenv("HOME");
        if (home && home[0]) {
            char expandido[PATH_MAX];
            snprintf(expandido, sizeof(expandido), "%s%s", home, caminho + 1);
            snprintf(caminho, sizeof(caminho), "%s", expandido);
        }
    } else if (caminho[0] == '~') {
        char usuario[128];
        const char *barra = strchr(caminho, '/');
        size_t tam = barra ? (size_t)(barra - caminho - 1) : strlen(caminho + 1);
        if (tam > 0 && tam < sizeof(usuario)) {
            memcpy(usuario, caminho + 1, tam);
            usuario[tam] = 0;
            struct passwd *pw = getpwnam(usuario);
            if (pw && pw->pw_dir) {
                char expandido[PATH_MAX];
                snprintf(expandido, sizeof(expandido), "%s%s", pw->pw_dir,
                         barra ? barra : "");
                snprintf(caminho, sizeof(caminho), "%s", expandido);
            }
        }
    }
    /* $HOME/... ou ${HOME}/... no comeco */
    if (caminho[0] == '$') {
        char nome[128];
        const char *resto = NULL;
        if (caminho[1] == '{') {
            const char *fecha = strchr(caminho, '}');
            if (fecha && (size_t)(fecha - caminho - 2) < sizeof(nome)) {
                memcpy(nome, caminho + 2, (size_t)(fecha - caminho - 2));
                nome[fecha - caminho - 2] = 0;
                resto = fecha + 1;
            }
        } else {
            size_t i = 1;
            while (isalnum((unsigned char)caminho[i]) || caminho[i] == '_') i++;
            if (i > 1 && i - 1 < sizeof(nome)) {
                memcpy(nome, caminho + 1, i - 1);
                nome[i - 1] = 0;
                resto = caminho + i;
            }
        }
        const char *valor = resto ? getenv(nome) : NULL;
        if (valor && valor[0]) {
            char expandido[PATH_MAX];
            snprintf(expandido, sizeof(expandido), "%s%s", valor, resto);
            snprintf(caminho, sizeof(caminho), "%s", expandido);
        }
    }

    cairo_surface_t *s = NULL;
    if (!tentar_png(caminho, &s) && caminho[0] != '/') {
        /* relativo: pasta do executavel (rodar de outra pasta nao quebra) */
        char exe[PATH_MAX];
        ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
        if (n > 0) {
            exe[n] = 0;
            char *barra = strrchr(exe, '/');
            if (barra) {
                *barra = 0;
                char candidato[PATH_MAX];
                size_t le = strlen(exe), lc = strlen(caminho);
                if (le + 1 + lc < sizeof(candidato)) {
                    memcpy(candidato, exe, le);
                    candidato[le] = '/';
                    memcpy(candidato + le + 1, caminho, lc + 1);
                    tentar_png(candidato, &s);
                }
            }
        }
        /* exemplos instalados pelo .deb: "icone.png" acha sozinho */
        if (!s) {
            char candidato[PATH_MAX];
            snprintf(candidato, sizeof(candidato), "/usr/share/facil/%s", caminho);
            if (!tentar_png(candidato, &s)) {
                snprintf(candidato, sizeof(candidato),
                         "/usr/local/share/facil/%s", caminho);
                tentar_png(candidato, &s);
            }
        }
        /* "imagens/icone.png" sem a pasta imagens aqui: tenta so o nome
           do arquivo nos exemplos instalados */
        if (!s) {
            const char *nome = strrchr(caminho, '/');
            if (nome && nome[1]) {
                char candidato[PATH_MAX];
                snprintf(candidato, sizeof(candidato), "/usr/share/facil/%s",
                         nome + 1);
                tentar_png(candidato, &s);
            }
        }
    }
    if (!s) {
        avisar_falha_imagem(caminho_original);
        return NULL;
    }
    if (G.n_imagens < MAX_IMAGENS) {
        snprintf(G.imagens[G.n_imagens].caminho, 512, "%s", caminho_original);
        G.imagens[G.n_imagens].superficie = s;
        G.n_imagens++;
    }
    return s;
}

static void desenhar_imagem(cairo_surface_t *img, double x, double y, double w, double h) {
    if (!img) return;
    int iw = cairo_image_surface_get_width(img);
    int ih = cairo_image_surface_get_height(img);
    if (iw <= 0 || ih <= 0) return;
    cairo_save(G.cr);
    cairo_translate(G.cr, x, y);
    cairo_scale(G.cr, w / iw, h / ih);
    cairo_set_source_surface(G.cr, img, 0, 0);
    cairo_paint(G.cr);
    cairo_restore(G.cr);
}

static void retangulo_redondo(double x, double y, double w, double h, double r) {
    cairo_new_path(G.cr);
    cairo_arc(G.cr, x + w - r, y + r, r, -1.5708, 0);
    cairo_arc(G.cr, x + w - r, y + h - r, r, 0, 1.5708);
    cairo_arc(G.cr, x + r, y + h - r, r, 1.5708, 3.1416);
    cairo_arc(G.cr, x + r, y + r, r, 3.1416, 4.7124);
    cairo_close_path(G.cr);
}


static void fila_tecla(int t) {
    if (t && G.n_teclas < MAX_TECLAS) G.teclas[G.n_teclas++] = t;
    if (t > 0 && t < 2048) G.tecla_segurada[t] = 1;
}
static void soltar_tecla(int t) {
    if (t > 0 && t < 2048) G.tecla_segurada[t] = 0;
}
static void fila_texto(const char *bytes, int n) {
    for (int i = 0; i < n && G.n_digitado < 500; i++)
        G.digitado[G.n_digitado++] = bytes[i];
    G.digitado[G.n_digitado] = 0;
}

static int clique_na_barra(int x, int raw_y, unsigned int serial);

/* ---------------- X11 ---------------- */

static int abrir_x11(const char *titulo) {
    G.dpy = XOpenDisplay(NULL);
    if (!G.dpy) return 0;
    int tela = DefaultScreen(G.dpy);
    G.win = XCreateSimpleWindow(G.dpy, RootWindow(G.dpy, tela), 0, 0,
                                G.largura, altura_total(), 0,
                                BlackPixel(G.dpy, tela), 0x10131a);
    XStoreName(G.dpy, G.win, titulo);
    XSelectInput(G.dpy, G.win, ExposureMask | ButtonPressMask | ButtonReleaseMask |
                                    PointerMotionMask | KeyPressMask | KeyReleaseMask | StructureNotifyMask);
    G.wm_delete = XInternAtom(G.dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(G.dpy, G.win, &G.wm_delete, 1);
    XMapWindow(G.dpy, G.win);
    G.gc = XCreateGC(G.dpy, G.win, 0, NULL);
    G.pixels = calloc((size_t)G.largura * altura_total(), 4);
    G.ximage = XCreateImage(G.dpy, DefaultVisual(G.dpy, tela), 24, ZPixmap, 0,
                            (char *)G.pixels, G.largura, altura_total(), 32, G.largura * 4);
    G.superficie = cairo_image_surface_create_for_data(
        G.pixels, CAIRO_FORMAT_ARGB32, G.largura, altura_total(), G.largura * 4);
    G.cr = criar_cr();
    XFlush(G.dpy);
    return 1;
}

static void eventos_x11(void) {
    while (XPending(G.dpy)) {
        XEvent ev;
        XNextEvent(G.dpy, &ev);
        if (ev.type == MotionNotify) {
            G.mouse_x = ev.xmotion.x;
            G.mouse_raw_y = ev.xmotion.y;
            G.mouse_y = ev.xmotion.y - G.barra;
        } else if (ev.type == ButtonPress && ev.xbutton.button == 4) {
            G.roda_mouse -= 1;
        } else if (ev.type == ButtonPress && ev.xbutton.button == 5) {
            G.roda_mouse += 1;
        } else if (ev.type == ButtonPress && ev.xbutton.button == 3) {
            G.clique_direito = 1;
        } else if (ev.type == ButtonPress && ev.xbutton.button == 1) {
            G.mouse_x = ev.xbutton.x;
            G.mouse_raw_y = ev.xbutton.y;
            G.mouse_y = ev.xbutton.y - G.barra;
            if (clique_na_barra(ev.xbutton.x, ev.xbutton.y, 0)) {
                /* barra consumiu o clique: nao vira clique no conteudo */
            } else {
                if (!G.mouse_apertado) G.clique_neste_quadro = 1;
                G.mouse_apertado = 1;
            }
        } else if (ev.type == ButtonRelease && ev.xbutton.button == 1) {
            G.mouse_apertado = 0;
        } else if (ev.type == KeyPress || ev.type == KeyRelease) {
            char buf[32]; KeySym ks = 0;
            int n = (ev.type == KeyPress)
                ? XLookupString(&ev.xkey, buf, sizeof(buf) - 1, &ks, NULL) : 0;
            if (!ks) ks = XLookupKeysym(&ev.xkey, 0);
            int t = 0;
            if (ks == XK_Escape) t = 27;
            else if (ks == XK_Return || ks == XK_KP_Enter) t = '\n';
            else if (ks == XK_BackSpace) t = 8;
            else if (ks == XK_Delete) t = 127;
            else if (ks == XK_Tab) t = 9;
            else if (ks == XK_space) t = ' ';
            else if (ks == XK_Up) t = 1000;
            else if (ks == XK_Down) t = 1001;
            else if (ks == XK_Left) t = 1002;
            else if (ks == XK_Right) t = 1003;
            else if (ks == XK_Home) t = 1004;
            else if (ks == XK_End) t = 1005;
            else if (ks >= 32 && ks < 127) t = (int)ks;
            if (ev.type == KeyRelease) { soltar_tecla(t); continue; }
            fila_tecla(t);
            if (n > 0 && (unsigned char)buf[0] >= 32 && buf[0] != 127) {
                if (n == 1 && (unsigned char)buf[0] >= 128) {
                    char u[2] = {(char)(0xC0 | ((unsigned char)buf[0] >> 6)),
                                 (char)(0x80 | (buf[0] & 0x3F))};
                    fila_texto(u, 2);
                } else fila_texto(buf, n);
            }
        } else if (ev.type == ConfigureNotify) {
            if (ev.xconfigure.width != G.largura || ev.xconfigure.height != altura_total()) {
                G.pendente_w = ev.xconfigure.width;
                G.pendente_h = ev.xconfigure.height;
            }
        } else if (ev.type == ClientMessage &&
                   (Atom)ev.xclient.data.l[0] == G.wm_delete) {
            G.aberto = 0;
        } else if (ev.type == DestroyNotify) {
            G.aberto = 0;
        }
    }
}

/* ---------------- Wayland ---------------- */

static void wl_buffer_release(void *data, struct wl_buffer *buffer) {
    (void)buffer;
    G.wl_busy[(int)(long)data] = 0;
}
static const struct wl_buffer_listener wl_buffer_listener = {wl_buffer_release};

static void wl_pointer_enter(void *d, struct wl_pointer *p, uint32_t s,
                             struct wl_surface *surf, wl_fixed_t x, wl_fixed_t y) {
    (void)d; (void)p; (void)s; (void)surf;
    G.mouse_x = wl_fixed_to_int(x);
    G.mouse_raw_y = wl_fixed_to_int(y);
    G.mouse_y = G.mouse_raw_y - G.barra;
}
static void wl_pointer_leave(void *d, struct wl_pointer *p, uint32_t s, struct wl_surface *surf) {
    (void)d; (void)p; (void)s; (void)surf;
}
static void wl_pointer_motion(void *d, struct wl_pointer *p, uint32_t t, wl_fixed_t x, wl_fixed_t y) {
    (void)d; (void)p; (void)t;
    G.mouse_x = wl_fixed_to_int(x);
    G.mouse_raw_y = wl_fixed_to_int(y);
    G.mouse_y = G.mouse_raw_y - G.barra;
}
static void wl_pointer_button(void *d, struct wl_pointer *p, uint32_t s, uint32_t t,
                              uint32_t button, uint32_t state) {
    (void)d; (void)p; (void)s; (void)t;
    if (button == 0x111) { /* BTN_RIGHT */
        if (state == WL_POINTER_BUTTON_STATE_PRESSED) G.clique_direito = 1;
        return;
    }
    if (button != 0x110) return; /* BTN_LEFT */
    if (state == WL_POINTER_BUTTON_STATE_PRESSED) {
        G.ultimo_serial = s;
        if (clique_na_barra(G.mouse_x, G.mouse_raw_y, s)) return;
        if (!G.mouse_apertado) G.clique_neste_quadro = 1;
        G.mouse_apertado = 1;
    } else {
        G.mouse_apertado = 0;
    }
}
static void wl_pointer_axis(void *d, struct wl_pointer *p, uint32_t t, uint32_t axis, wl_fixed_t v) {
    (void)d; (void)p; (void)t;
    if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL && v != 0)
        G.roda_mouse += v > 0 ? 1 : -1;
}
/* Eventos novos do wl_pointer (seat v5+): NUNCA deixar NULL no listener,
 * senao a libwayland aborta com "listener function for opcode N is NULL"
 * assim que o compositor manda o evento (ex.: frame apos motion). */
static void wl_pointer_frame(void *d, struct wl_pointer *p) { (void)d; (void)p; }
static void wl_pointer_axis_source(void *d, struct wl_pointer *p, uint32_t s) {
    (void)d; (void)p; (void)s;
}
static void wl_pointer_axis_stop(void *d, struct wl_pointer *p, uint32_t t, uint32_t a) {
    (void)d; (void)p; (void)t; (void)a;
}
static void wl_pointer_axis_discrete(void *d, struct wl_pointer *p, uint32_t a, int32_t v) {
    (void)d; (void)p; (void)a; (void)v;
}
static void wl_pointer_axis_value120(void *d, struct wl_pointer *p, uint32_t a, int32_t v) {
    (void)d; (void)p; (void)a; (void)v;
}
static void wl_pointer_axis_relative_direction(void *d, struct wl_pointer *p,
                                               uint32_t a, uint32_t dir) {
    (void)d; (void)p; (void)a; (void)dir;
}
static const struct wl_pointer_listener wl_pointer_listener = {
    .enter = wl_pointer_enter,
    .leave = wl_pointer_leave,
    .motion = wl_pointer_motion,
    .button = wl_pointer_button,
    .axis = wl_pointer_axis,
    .frame = wl_pointer_frame,
    .axis_source = wl_pointer_axis_source,
    .axis_stop = wl_pointer_axis_stop,
    .axis_discrete = wl_pointer_axis_discrete,
    .axis_value120 = wl_pointer_axis_value120,
    .axis_relative_direction = wl_pointer_axis_relative_direction,
};

static int evdev_para_tecla(uint32_t code) {
    if (code == 1) return 27;
    if (code == 28) return '\n';
    if (code == 14) return 8;
    if (code == 15) return 9;
    if (code == 111) return 127;
    if (code == 57) return ' ';
    if (code == 103) return 1000;
    if (code == 108) return 1001;
    if (code == 105) return 1002;
    if (code == 106) return 1003;
    if (code == 102) return 1004;
    if (code == 107) return 1005;
    static const char *linha1 = "1234567890";
    if (code >= 2 && code <= 11) return linha1[code - 2];
    static const char *linha2 = "qwertyuiop";
    if (code >= 16 && code <= 25) return linha2[code - 16];
    static const char *linha3 = "asdfghjkl";
    if (code >= 30 && code <= 38) return linha3[code - 30];
    static const char *linha4 = "zxcvbnm";
    if (code >= 44 && code <= 50) return linha4[code - 44];
    return 0;
}

static char evdev_para_caractere(uint32_t code) {
    int base = evdev_para_tecla(code);
    int maiuscula = G.shift_apertado ^ G.caps_ligado;
    if (base >= 'a' && base <= 'z') return maiuscula ? base - 32 : base;
    if (base >= '0' && base <= '9' && G.shift_apertado) {
        static const char *simbolos = ")!@#$%^&*(";
        return simbolos[base - '0'];
    }
    if (base == ' ') return ' ';
    struct { uint32_t code; char normal, shift; } pont[] = {
        {12,'-','_'},{13,'=','+'},{26,'[','{'},{27,']','}'},
        {39,';',':'},{40,'\'','"'},{41,'`','~'},{43,'\\','|'},
        {51,',','<'},{52,'.','>'},{53,'/','?'}};
    for (unsigned i = 0; i < sizeof(pont)/sizeof(pont[0]); i++)
        if (pont[i].code == code)
            return G.shift_apertado ? pont[i].shift : pont[i].normal;
    return 0;
}

static void wl_keyboard_keymap(void *d, struct wl_keyboard *k, uint32_t f, int fd, uint32_t size) {
    (void)d; (void)k; (void)f; (void)size;
    close(fd);
}
static void wl_keyboard_enter(void *d, struct wl_keyboard *k, uint32_t s,
                              struct wl_surface *surf, struct wl_array *keys) {
    (void)d; (void)k; (void)s; (void)surf; (void)keys;
}
static void wl_keyboard_leave(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *surf) {
    (void)d; (void)k; (void)s; (void)surf;
}
static void wl_keyboard_key(void *d, struct wl_keyboard *k, uint32_t s, uint32_t t,
                            uint32_t key, uint32_t state) {
    (void)d; (void)k; (void)s; (void)t;
    if (key == 42 || key == 54) G.shift_apertado =
        state == WL_KEYBOARD_KEY_STATE_PRESSED;
    if (state != WL_KEYBOARD_KEY_STATE_PRESSED) {
        soltar_tecla(evdev_para_tecla(key));
        return;
    }
    if (key == 58) G.caps_ligado = !G.caps_ligado;
    fila_tecla(evdev_para_tecla(key));
    char c = evdev_para_caractere(key);
    if (c) fila_texto(&c, 1);
}
static void wl_keyboard_modifiers(void *d, struct wl_keyboard *k, uint32_t s,
                                  uint32_t a, uint32_t b, uint32_t c, uint32_t e) {
    (void)d; (void)k; (void)s; (void)a; (void)b; (void)c; (void)e;
}
/* repeat_info (opcode 5, wl_keyboard v4+): o compositor manda logo ao
 * criar o teclado. Com NULL aqui a libwayland abortava na abertura:
 * "listener function for opcode 5 of wl_keyboard is NULL". */
static void wl_keyboard_repeat_info(void *d, struct wl_keyboard *k,
                                    int32_t rate, int32_t delay) {
    (void)d; (void)k; (void)rate; (void)delay;
}
static const struct wl_keyboard_listener wl_keyboard_listener = {
    .keymap = wl_keyboard_keymap,
    .enter = wl_keyboard_enter,
    .leave = wl_keyboard_leave,
    .key = wl_keyboard_key,
    .modifiers = wl_keyboard_modifiers,
    .repeat_info = wl_keyboard_repeat_info,
};

static void wl_seat_capabilities(void *d, struct wl_seat *seat, uint32_t caps) {
    (void)d;
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !G.wl_pointer) {
        G.wl_pointer = wl_seat_get_pointer(seat);
        wl_pointer_add_listener(G.wl_pointer, &wl_pointer_listener, NULL);
    }
    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !G.wl_keyboard) {
        G.wl_keyboard = wl_seat_get_keyboard(seat);
        wl_keyboard_add_listener(G.wl_keyboard, &wl_keyboard_listener, NULL);
    }
}
static void wl_seat_name(void *d, struct wl_seat *seat, const char *name) {
    (void)d; (void)seat; (void)name;
}
static const struct wl_seat_listener wl_seat_listener = {wl_seat_capabilities, wl_seat_name};

static void wl_wm_ping(void *d, struct xdg_wm_base *wm, uint32_t serial) {
    (void)d;
    xdg_wm_base_pong(wm, serial);
}
static const struct xdg_wm_base_listener wl_wm_listener = {wl_wm_ping};

static void wl_xdg_configure(void *d, struct xdg_surface *surf, uint32_t serial) {
    (void)d;
    xdg_surface_ack_configure(surf, serial);
    G.wl_configurado = 1;
}
static const struct xdg_surface_listener wl_xdg_listener = {wl_xdg_configure};

static void wl_toplevel_configure(void *d, struct xdg_toplevel *t, int32_t w, int32_t h,
                                  struct wl_array *states) {
    (void)d; (void)t; (void)states;
    if (w > 0 && h > 0 && (w != G.largura || h != altura_total())) {
        G.pendente_w = w; G.pendente_h = h;
    }
}
static void wl_toplevel_close(void *d, struct xdg_toplevel *t) {
    (void)d; (void)t;
    G.aberto = 0;
}
static const struct xdg_toplevel_listener wl_toplevel_listener = {
    wl_toplevel_configure, wl_toplevel_close};

static void wl_registry_global(void *d, struct wl_registry *reg, uint32_t name,
                               const char *interface, uint32_t version) {
    (void)d;
    if (!strcmp(interface, wl_compositor_interface.name)) {
        G.wl_comp = wl_registry_bind(reg, name, &wl_compositor_interface, version < 4 ? version : 4);
    } else if (!strcmp(interface, wl_shm_interface.name)) {
        G.wl_shm = wl_registry_bind(reg, name, &wl_shm_interface, 1);
    } else if (!strcmp(interface, xdg_wm_base_interface.name)) {
        G.wl_wm = wl_registry_bind(reg, name, &xdg_wm_base_interface, version < 2 ? version : 2);
        xdg_wm_base_add_listener(G.wl_wm, &wl_wm_listener, NULL);
    } else if (!strcmp(interface, zxdg_decoration_manager_v1_interface.name)) {
        G.wl_deco_mgr = wl_registry_bind(reg, name,
            &zxdg_decoration_manager_v1_interface, 1);
    } else if (!strcmp(interface, wl_seat_interface.name)) {
        G.wl_seat = wl_registry_bind(reg, name, &wl_seat_interface, version < 5 ? version : 5);
        wl_seat_add_listener(G.wl_seat, &wl_seat_listener, NULL);
    }
}
static void wl_registry_remove(void *d, struct wl_registry *reg, uint32_t name) {
    (void)d; (void)reg; (void)name;
}
static const struct wl_registry_listener wl_registry_listener = {
    wl_registry_global, wl_registry_remove};

static void wl_deco_configure(void *d, struct zxdg_toplevel_decoration_v1 *deco,
                              uint32_t mode) {
    (void)d; (void)deco;
    if (mode == ZXDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE && !G.barra) {
        /* compositor mandou a gente desenhar: liga a barra e cresce a janela */
        G.barra = 40;
        G.pendente_w = G.largura;
        G.pendente_h = altura_total();
    } else if (mode == ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE && G.barra) {
        G.barra = 0;
        G.pendente_w = G.largura;
        G.pendente_h = G.altura;
    }
}
static const struct zxdg_toplevel_decoration_v1_listener wl_deco_listener = {
    wl_deco_configure};

static int abrir_wayland(const char *titulo) {
    G.wl_dpy = wl_display_connect(NULL);
    if (!G.wl_dpy) return 0;
    struct wl_registry *reg = wl_display_get_registry(G.wl_dpy);
    wl_registry_add_listener(reg, &wl_registry_listener, NULL);
    wl_display_roundtrip(G.wl_dpy);
    if (!G.wl_comp || !G.wl_shm || !G.wl_wm) return 0;

    G.wl_surface = wl_compositor_create_surface(G.wl_comp);
    G.wl_xdg_surface = xdg_wm_base_get_xdg_surface(G.wl_wm, G.wl_surface);
    xdg_surface_add_listener(G.wl_xdg_surface, &wl_xdg_listener, NULL);
    G.wl_toplevel = xdg_surface_get_toplevel(G.wl_xdg_surface);
    xdg_toplevel_add_listener(G.wl_toplevel, &wl_toplevel_listener, NULL);
    xdg_toplevel_set_title(G.wl_toplevel, titulo);
    xdg_toplevel_set_app_id(G.wl_toplevel, "facilui");
    if (G.wl_deco_mgr) {
        /* pede barra do servidor; se ele recusar, o configure avisa
           client_side e a gente desenha a nossa (wl_deco_configure) */
        G.wl_deco = zxdg_decoration_manager_v1_get_toplevel_decoration(
            G.wl_deco_mgr, G.wl_toplevel);
        zxdg_toplevel_decoration_v1_add_listener(G.wl_deco, &wl_deco_listener, NULL);
        zxdg_toplevel_decoration_v1_set_mode(
            G.wl_deco, ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
    } else {
        /* sem decoracao do servidor (ex.: GNOME): barra propria,
           senao a janela nasce sem mover/fechar, como o Gabriel viu */
        G.barra = 40;
    }
    wl_surface_commit(G.wl_surface);
    while (!G.wl_configurado) {
        if (wl_display_dispatch(G.wl_dpy) < 0) return 0;
    }

    int stride = G.largura * 4;
    G.wl_pool_tam = (size_t)stride * altura_total() * 2;
    int fd = memfd_create("facilui", MFD_CLOEXEC);
    if (fd < 0 || ftruncate(fd, (off_t)G.wl_pool_tam) < 0) return 0;
    G.wl_pool_mem = mmap(NULL, G.wl_pool_tam, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (G.wl_pool_mem == MAP_FAILED) return 0;
    struct wl_shm_pool *pool = wl_shm_create_pool(G.wl_shm, fd, (int32_t)G.wl_pool_tam);
    for (int i = 0; i < 2; i++) {
        G.wl_pixels[i] = (unsigned char *)G.wl_pool_mem + (size_t)stride * altura_total() * i;
        G.wl_buffers[i] = wl_shm_pool_create_buffer(
            pool, stride * altura_total() * i, G.largura, altura_total(), stride, WL_SHM_FORMAT_ARGB8888);
        wl_buffer_add_listener(G.wl_buffers[i], &wl_buffer_listener, (void *)(long)i);
    }
    wl_shm_pool_destroy(pool);
    close(fd);
    G.wl_atual = 0;
    G.pixels = G.wl_pixels[0];
    G.superficie = cairo_image_surface_create_for_data(
        G.pixels, CAIRO_FORMAT_ARGB32, G.largura, altura_total(), stride);
    G.cr = criar_cr();
    return 1;
}

static void eventos_wayland(int espera_ms) {
    wl_display_dispatch_pending(G.wl_dpy);
    wl_display_flush(G.wl_dpy);
    struct pollfd pfd = {wl_display_get_fd(G.wl_dpy), POLLIN, 0};
    if (poll(&pfd, 1, espera_ms) > 0 && (pfd.revents & POLLIN)) {
        if (wl_display_dispatch(G.wl_dpy) < 0) G.aberto = 0;
    }
}

/* ---------------- API publica: so isto o usuario ve ---------------- */

int janela(const char *titulo, int largura, int altura, int fps) {
    memset(&G, 0, sizeof(G));
    G.largura = largura > 0 ? largura : 800;
    G.altura = altura > 0 ? altura : 600;
    snprintf(G.titulo, sizeof(G.titulo), "%s", titulo ? titulo : "FacilUI");
    if (getenv("FACIL_FORCAR_BARRA")) G.barra = 40;
    G.fps = fps > 0 ? fps : 60;
    const char *forcar = getenv("FACIL_BACKEND");
    int ok = 0;
    if (forcar && !strcmp(forcar, "x11")) {
        ok = abrir_x11(titulo ? titulo : "FacilUI");
        G.backend = 1;
    } else if (forcar && !strcmp(forcar, "wayland")) {
        ok = abrir_wayland(titulo ? titulo : "FacilUI");
        G.backend = 2;
    } else if (getenv("WAYLAND_DISPLAY")) {
        ok = abrir_wayland(titulo ? titulo : "FacilUI");
        G.backend = 2;
        if (!ok) { ok = abrir_x11(titulo ? titulo : "FacilUI"); G.backend = 1; }
    } else {
        ok = abrir_x11(titulo ? titulo : "FacilUI");
        G.backend = 1;
    }
    G.aberto = ok;
    G.inicio_ns = agora_ns();
    G.ultimo_quadro_ns = G.inicio_ns;
    return ok;
}

int aberta(void) { return G.aberto; }

void limpar(unsigned int cor) {
    if (!G.cr) return;
    /* clique e teclas valem pro quadro que comeca agora: eventos ja foram
       coletados no mostrar() anterior */
    cor_cairo(cor, 1.0);
    cairo_paint(G.cr);
}

void texto(const char *t, int x, int y, int tamanho, unsigned int cor) {
    if (!G.cr || !t) return;
    cairo_select_font_face(G.cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(G.cr, tamanho > 0 ? tamanho : 20);
    cor_cairo(cor, 1.0);
    cairo_move_to(G.cr, x, y + (tamanho > 0 ? tamanho : 20) * 0.85);
    cairo_show_text(G.cr, t);
}

void retangulo(int x, int y, int largura, int altura, unsigned int cor) {
    if (!G.cr) return;
    cor_cairo(cor, 1.0);
    cairo_rectangle(G.cr, x, y, largura, altura);
    cairo_fill(G.cr);
}

static int dentro(int x, int y, int w, int h) {
    return G.mouse_x >= x && G.mouse_x < x + w && G.mouse_y >= y && G.mouse_y < y + h;
}

static int desenhar_botao(const char *img, const char *nome, int x, int y, int w, int h) {
    if (!G.cr) return 0;
    int hover = dentro(x, y, w, h);
    unsigned int fundo = hover ? (G.mouse_apertado ? 0x1d4ed8 : 0x2563eb) : 0x1e293b;
    cor_cairo(fundo, 1.0);
    retangulo_redondo(x, y, w, h, 12);
    cairo_fill(G.cr);
    cor_cairo(hover ? 0x93c5fd : 0x475569, 1.0);
    cairo_set_line_width(G.cr, 2);
    retangulo_redondo(x + 1, y + 1, w - 2, h - 2, 11);
    cairo_stroke(G.cr);

    int texto_x = x;
    if (img) {
        cairo_surface_t *s = carregar_imagem(img);
        if (s) {
            int lado = h - 16;
            if (lado > 0) desenhar_imagem(s, x + 8, y + 8, lado, lado);
            texto_x = x + 8 + lado + 8;
        }
    }
    if (nome && nome[0]) {
        int tamanho = h / 2;
        if (tamanho > 28) tamanho = 28;
        if (tamanho < 12) tamanho = 12;
        cairo_select_font_face(G.cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(G.cr, tamanho);
        cairo_text_extents_t ext;
        cairo_text_extents(G.cr, nome, &ext);
        double tx = img ? texto_x : x + (w - ext.width) / 2.0;
        cor_cairo(0xffffff, 1.0);
        cairo_move_to(G.cr, tx, y + h / 2.0 + tamanho * 0.35);
        cairo_show_text(G.cr, nome);
    }
    return hover && G.clique_neste_quadro;
}

int botao(const char *nome, int x, int y, int largura, int altura) {
    return desenhar_botao(NULL, nome, x, y, largura, altura);
}

int botao_com_imagem(const char *imagem_png, const char *nome,
                     int x, int y, int largura, int altura) {
    return desenhar_botao(imagem_png, nome, x, y, largura, altura);
}

void imagem(const char *imagem_png, int x, int y, int largura, int altura) {
    if (!G.cr) return;
    cairo_surface_t *s = carregar_imagem(imagem_png);
    if (!s) return;
    int w = largura > 0 ? largura : cairo_image_surface_get_width(s);
    int h = altura > 0 ? altura : cairo_image_surface_get_height(s);
    desenhar_imagem(s, x, y, w, h);
}

/* ---------------- API em ingles (v2) ----------------
   color_or_image: "0xRRGGBB", "#RRGGBB" ou caminho de imagem.
   Terminou em .png/.jpg/.jpeg/.webp/.bmp/.gif = imagem (a real, do
   arquivo); qualquer outra coisa = cor. */

static int eh_imagem(const char *s) {
    if (!s) return 0;
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '"')) n--;
    static const char *exts[] = {".png", ".jpg", ".jpeg",
                                 ".webp", ".bmp", ".gif"};
    for (size_t e = 0; e < sizeof(exts) / sizeof(exts[0]); e++) {
        size_t m = strlen(exts[e]);
        if (n < m) continue;
        size_t i = 0;
        while (i < m &&
               tolower((unsigned char)s[n - m + i]) == exts[e][i])
            i++;
        if (i == m) return 1;
    }
    return 0;
}

static unsigned int ler_cor(const char *s, unsigned int padrao) {
    if (!s || !s[0]) return padrao;
    if (s[0] == '#') return (unsigned int)strtoul(s + 1, NULL, 16);
    return (unsigned int)strtoul(s, NULL, 0);
}

/* imagem cobrindo o retangulo inteiro (corta o excesso, sem deformar) */
static void desenhar_imagem_cover(cairo_surface_t *img, double x, double y, double w, double h) {
    if (!img) return;
    int iw = cairo_image_surface_get_width(img);
    int ih = cairo_image_surface_get_height(img);
    if (iw <= 0 || ih <= 0) return;
    double escala = w / iw > h / ih ? w / iw : h / ih;
    cairo_save(G.cr);
    cairo_rectangle(G.cr, x, y, w, h);
    cairo_clip(G.cr);
    cairo_translate(G.cr, x + (w - iw * escala) / 2, y + (h - ih * escala) / 2);
    cairo_scale(G.cr, escala, escala);
    cairo_set_source_surface(G.cr, img, 0, 0);
    cairo_paint(G.cr);
    cairo_restore(G.cr);
}

/* fundo de um retangulo arredondado: cor ou imagem, identificado sozinho */
static void fundo_estilo(int x, int y, int w, int h, const char *color_or_image,
                         unsigned int cor_padrao, double raio) {
    if (eh_imagem(color_or_image)) {
        cairo_surface_t *img = carregar_imagem(color_or_image);
        if (img) {
            cairo_save(G.cr);
            retangulo_redondo(x, y, w, h, raio);
            cairo_clip(G.cr);
            desenhar_imagem_cover(img, x, y, w, h);
            cairo_restore(G.cr);
            return;
        }
    }
    cor_cairo(ler_cor(color_or_image, cor_padrao), 1.0);
    retangulo_redondo(x, y, w, h, raio);
    cairo_fill(G.cr);
}

int OpenWindow(const char *title, int width, int height, int fps_count) {
    return janela(title, width, height, fps_count);
}

int WindowOpen(void) { return aberta(); }

void CleanWindow(const char *color_or_image) {
    if (!G.cr) return;
    if (eh_imagem(color_or_image)) {
        cairo_surface_t *img = carregar_imagem(color_or_image);
        if (img) { desenhar_imagem_cover(img, 0, 0, G.largura, G.altura); return; }
    }
    limpar(ler_cor(color_or_image, 0x10131a));
}

int Button(const char *label, int x, int y, int width, int height,
           const char *color_or_image) {
    if (!G.cr) return 0;
    int hover = dentro(x, y, width, height);
    fundo_estilo(x, y, width, height, color_or_image, 0x1e293b, 12);
    if (hover) { /* brilho no hover, escurece apertado */
        cor_cairo(G.mouse_apertado ? 0x000000 : 0xffffff, G.mouse_apertado ? 0.25 : 0.15);
        retangulo_redondo(x, y, width, height, 12);
        cairo_fill(G.cr);
    }
    cor_cairo(hover ? 0xffffff : 0x475569, hover ? 0.9 : 1.0);
    cairo_set_line_width(G.cr, 2);
    retangulo_redondo(x + 1, y + 1, width - 2, height - 2, 11);
    cairo_stroke(G.cr);
    if (label && label[0]) {
        int tamanho = height / 2;
        if (tamanho > 28) tamanho = 28;
        if (tamanho < 12) tamanho = 12;
        cairo_select_font_face(G.cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(G.cr, tamanho);
        cairo_text_extents_t ext;
        cairo_text_extents(G.cr, label, &ext);
        cor_cairo(0x000000, 0.45); /* sombra pra ler sobre imagem */
        cairo_move_to(G.cr, x + (width - ext.width) / 2.0 + 1, y + height / 2.0 + tamanho * 0.35 + 1);
        cairo_show_text(G.cr, label);
        cor_cairo(0xffffff, 1.0);
        cairo_move_to(G.cr, x + (width - ext.width) / 2.0, y + height / 2.0 + tamanho * 0.35);
        cairo_show_text(G.cr, label);
    }
    return hover && G.clique_neste_quadro ? 1 : 0;
}

void Widget(const char *content, int x, int y, int width, int height,
            const char *color_or_image) {
    if (!G.cr) return;
    fundo_estilo(x, y, width, height, color_or_image, 0x1e293b, 14);
    cor_cairo(0x475569, 0.8);
    cairo_set_line_width(G.cr, 1.5);
    retangulo_redondo(x + 1, y + 1, width - 2, height - 2, 13);
    cairo_stroke(G.cr);
    if (!content || !content[0]) return;
    if (eh_imagem(content)) { /* conteudo e imagem */
        cairo_surface_t *img = carregar_imagem(content);
        if (img) {
            cairo_save(G.cr);
            retangulo_redondo(x, y, width, height, 14);
            cairo_clip(G.cr);
            desenhar_imagem_cover(img, x, y, width, height);
            cairo_restore(G.cr);
        }
        return;
    }
    /* conteudo e texto: quebra em linhas cabendo na largura */
    int tamanho = 22;
    cairo_select_font_face(G.cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(G.cr, tamanho);
    char copia[1024];
    snprintf(copia, sizeof(copia), "%s", content);
    double margem = 18, maxw = width - margem * 2, ly = y + margem + tamanho * 0.85;
    char linha[256] = "";
    char *save = NULL;
    for (char *palavra = strtok_r(copia, " \n", &save); palavra;
         palavra = strtok_r(NULL, " \n", &save)) {
        char tentativa[256];
        snprintf(tentativa, sizeof(tentativa), "%s%s%s", linha, linha[0] ? " " : "", palavra);
        cairo_text_extents_t ext;
        cairo_text_extents(G.cr, tentativa, &ext);
        if (ext.width > maxw && linha[0]) {
            cor_cairo(0x000000, 0.45);
            cairo_move_to(G.cr, x + margem + 1, ly + 1);
            cairo_show_text(G.cr, linha);
            cor_cairo(0xffffff, 1.0);
            cairo_move_to(G.cr, x + margem, ly);
            cairo_show_text(G.cr, linha);
            ly += tamanho * 1.35;
            if (ly > y + height - 8) return;
            snprintf(linha, sizeof(linha), "%s", palavra);
        } else {
            snprintf(linha, sizeof(linha), "%s", tentativa);
        }
    }
    if (linha[0] && ly <= y + height - 8) {
        cor_cairo(0x000000, 0.45);
        cairo_move_to(G.cr, x + margem + 1, ly + 1);
        cairo_show_text(G.cr, linha);
        cor_cairo(0xffffff, 1.0);
        cairo_move_to(G.cr, x + margem, ly);
        cairo_show_text(G.cr, linha);
    }
}

void WPrintf(int x, int y, const char *format, ...) {
    if (!G.cr || !format) return;
    char buf[1024];
    va_list ap;
    va_start(ap, format);
    vsnprintf(buf, sizeof(buf), format, ap);
    va_end(ap);
    /* sombra + texto branco, tamanho fixo legivel */
    texto(buf, x + 1, y + 1, 24, 0x000000);
    texto(buf, x, y, 24, 0xffffff);
}

int FPSCount(void) {
    int f = (int)(G.fps_atual + 0.5);
    if (f > G.fps) f = G.fps;
    return f;
}

int KeyPressed(int key) { return tecla(key); }
/* ---------------- Widgets v3: campos, escolhas, listas ----------------
   Mesmo estilo de sempre: sem objeto, sem callback. Campo de texto usa
   a variavel do usuario; escolha devolve o valor novo pra guardar. */

static double largura_texto(const char *t, int tamanho) {
    cairo_select_font_face(G.cr, "Sans", CAIRO_FONT_SLANT_NORMAL,
                           CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(G.cr, tamanho);
    cairo_text_extents_t ext;
    cairo_text_extents(G.cr, t, &ext);
    return ext.width;
}

static void apagar_ultimo_caractere(char *text) {
    size_t n = strlen(text);
    if (!n) return;
    n--;
    while (n > 0 && (text[n] & 0xC0) == 0x80) n--; /* meio de UTF-8 */
    text[n] = 0;
}

static int campo_texto(char *text, int max, int x, int y, int w, int h,
                       const char *placeholder, int senha, int multilinha) {
    if (!G.cr || !text || max < 2) return 0;
    int hover = dentro(x, y, w, h);
    if (G.clique_neste_quadro) {
        if (hover) { G.foco_ativo = 1; G.foco_x = x; G.foco_y = y; }
        else if (G.foco_ativo && G.foco_x == x && G.foco_y == y) G.foco_ativo = 0;
    }
    int foco = G.foco_ativo && G.foco_x == x && G.foco_y == y;
    int enter = 0;
    if (foco) {
        for (int i = 0; i < G.n_teclas; i++) {
            if (G.teclas[i] == 8) apagar_ultimo_caractere(text);
            else if (G.teclas[i] == 9) G.foco_ativo = 0; /* Tab sai do campo */
            else if (G.teclas[i] == '\n' && multilinha) {
                size_t n = strlen(text);
                if ((int)n < max - 1) { text[n] = '\n'; text[n + 1] = 0; }
            } else if (G.teclas[i] == '\n') enter = 1;
        }
        if (G.n_digitado) {
            size_t n = strlen(text);
            for (int i = 0; i < G.n_digitado && (int)n < max - 1; i++)
                text[n++] = G.digitado[i];
            text[n] = 0;
        }
        foco = G.foco_ativo && G.foco_x == x && G.foco_y == y;
    }

    cor_cairo(0x111827, 1.0);
    retangulo_redondo(x, y, w, h, 10);
    cairo_fill(G.cr);
    cor_cairo(foco ? 0x3b82f6 : 0x475569, 1.0);
    cairo_set_line_width(G.cr, foco ? 3 : 1.5);
    retangulo_redondo(x + 1, y + 1, w - 2, h - 2, 9);
    cairo_stroke(G.cr);

    int tamanho = 20;
    cairo_save(G.cr);
    cairo_rectangle(G.cr, x + 4, y + 2, w - 8, h - 4);
    cairo_clip(G.cr);
    if (!multilinha) {
        char mostrar[1024];
        if (senha) {
            int n = 0;
            for (const char *c = text; *c; c++)
                if ((*c & 0xC0) != 0x80 && n < 1000) mostrar[n++] = '*';
            mostrar[n] = 0;
        } else {
            snprintf(mostrar, sizeof(mostrar), "%s", text);
        }
        const char *conteudo = mostrar[0] ? mostrar : (placeholder ? placeholder : "");
        double tw = largura_texto(conteudo, tamanho);
        double desloc = tw > w - 28 ? tw - (w - 28) : 0;
        cor_cairo(mostrar[0] ? 0xffffff : 0x64748b, 1.0);
        cairo_move_to(G.cr, x + 14 - desloc, y + h / 2.0 + tamanho * 0.35);
        cairo_show_text(G.cr, conteudo);
        if (foco && (int)((agora_ns() - G.inicio_ns) / 500000000LL) % 2 == 0) {
            double cx = x + 14 + (tw > w - 28 ? w - 28 : tw) + 2;
            if (!mostrar[0]) cx = x + 14;
            cor_cairo(0xffffff, 1.0);
            cairo_set_line_width(G.cr, 2);
            cairo_move_to(G.cr, cx, y + h / 2.0 - tamanho * 0.55);
            cairo_line_to(G.cr, cx, y + h / 2.0 + tamanho * 0.45);
            cairo_stroke(G.cr);
        }
    } else {
        /* quebra em linhas (respeita \n) e mostra as ultimas que cabem */
        char linhas[64][256]; int n_linhas = 0;
        char copia[4096];
        snprintf(copia, sizeof(copia), "%s", text[0] ? text : (placeholder ? placeholder : ""));
        char *save1 = NULL;
        for (char *parte = strtok_r(copia, "\n", &save1); parte && n_linhas < 64;
             parte = strtok_r(NULL, "\n", &save1)) {
            char linha[256] = ""; char *save2 = NULL;
            char parte_copia[1024];
            snprintf(parte_copia, sizeof(parte_copia), "%s", parte);
            for (char *pal = strtok_r(parte_copia, " ", &save2); pal && n_linhas < 64;
                 pal = strtok_r(NULL, " ", &save2)) {
                char tent[256];
                snprintf(tent, sizeof(tent), "%s%s%s", linha, linha[0] ? " " : "", pal);
                if (largura_texto(tent, tamanho) > w - 28 && linha[0]) {
                    snprintf(linhas[n_linhas++], 256, "%s", linha);
                    snprintf(linha, sizeof(linha), "%s", pal);
                } else snprintf(linha, sizeof(linha), "%s", tent);
            }
            if (n_linhas < 64) snprintf(linhas[n_linhas++], 256, "%s", linha);
        }
        int cabem = (h - 20) / 27; if (cabem < 1) cabem = 1;
        int comeco = n_linhas > cabem ? n_linhas - cabem : 0;
        cor_cairo(text[0] ? 0xffffff : 0x64748b, 1.0);
        for (int i = comeco; i < n_linhas; i++) {
            largura_texto(linhas[i], tamanho); /* define fonte/tamanho */
            cairo_move_to(G.cr, x + 14, y + 14 + (i - comeco + 1) * 27 - 7);
            cairo_show_text(G.cr, linhas[i]);
        }
        if (foco && (int)((agora_ns() - G.inicio_ns) / 500000000LL) % 2 == 0) {
            const char *ultima = n_linhas ? linhas[n_linhas - 1] : "";
            double cx = x + 16 + largura_texto(ultima, tamanho);
            double cy = y + 14 + (n_linhas - comeco) * 27 - 7;
            cor_cairo(0xffffff, 1.0);
            cairo_set_line_width(G.cr, 2);
            cairo_move_to(G.cr, cx, cy - 16);
            cairo_line_to(G.cr, cx, cy + 5);
            cairo_stroke(G.cr);
        }
    }
    cairo_restore(G.cr);
    return enter;
}

int TextField(char *text, int max, int x, int y, int width, int height,
              const char *placeholder) {
    return campo_texto(text, max, x, y, width, height, placeholder, 0, 0);
}
int PasswordField(char *text, int max, int x, int y, int width, int height,
                  const char *placeholder) {
    return campo_texto(text, max, x, y, width, height, placeholder, 1, 0);
}
int TextArea(char *text, int max, int x, int y, int width, int height,
             const char *placeholder) {
    return campo_texto(text, max, x, y, width, height, placeholder, 0, 1);
}

static void rotulo_ao_lado(const char *label, int x, int y) {
    if (!label) return;
    largura_texto(label, 20);
    cor_cairo(0xffffff, 1.0);
    cairo_move_to(G.cr, x, y);
    cairo_show_text(G.cr, label);
}

int Checkbox(const char *label, int x, int y, int value) {
    if (!G.cr) return value;
    int area_w = 34 + (label ? (int)largura_texto(label, 20) : 0);
    if (dentro(x, y, area_w, 28) && G.clique_neste_quadro) value = !value;
    cor_cairo(value ? 0x2563eb : 0x111827, 1.0);
    retangulo_redondo(x, y, 26, 26, 6);
    cairo_fill(G.cr);
    cor_cairo(0x64748b, 1.0);
    cairo_set_line_width(G.cr, 1.5);
    retangulo_redondo(x + 1, y + 1, 24, 24, 5);
    cairo_stroke(G.cr);
    if (value) {
        cor_cairo(0xffffff, 1.0);
        cairo_set_line_width(G.cr, 3.5);
        cairo_move_to(G.cr, x + 6, y + 13);
        cairo_line_to(G.cr, x + 11, y + 19);
        cairo_line_to(G.cr, x + 20, y + 7);
        cairo_stroke(G.cr);
    }
    rotulo_ao_lado(label, x + 36, y + 20);
    return value;
}

int Switch(const char *label, int x, int y, int value) {
    if (!G.cr) return value;
    int area_w = 62 + (label ? (int)largura_texto(label, 20) : 0);
    if (dentro(x, y, area_w, 30) && G.clique_neste_quadro) value = !value;
    cor_cairo(value ? 0x22c55e : 0x334155, 1.0);
    retangulo_redondo(x, y, 52, 28, 14);
    cairo_fill(G.cr);
    cor_cairo(0xffffff, 1.0);
    cairo_arc(G.cr, x + (value ? 38 : 14), y + 14, 10, 0, 6.2832);
    cairo_fill(G.cr);
    rotulo_ao_lado(label, x + 62, y + 21);
    return value;
}

int Radio(const char *label, int x, int y, int value, int current) {
    if (!G.cr) return current;
    int area_w = 34 + (label ? (int)largura_texto(label, 20) : 0);
    if (dentro(x, y, area_w, 28) && G.clique_neste_quadro) current = value;
    cor_cairo(0x111827, 1.0);
    cairo_arc(G.cr, x + 13, y + 13, 12, 0, 6.2832);
    cairo_fill(G.cr);
    cor_cairo(0x64748b, 1.0);
    cairo_set_line_width(G.cr, 1.5);
    cairo_arc(G.cr, x + 13, y + 13, 12, 0, 6.2832);
    cairo_stroke(G.cr);
    if (current == value) {
        cor_cairo(0x3b82f6, 1.0);
        cairo_arc(G.cr, x + 13, y + 13, 6, 0, 6.2832);
        cairo_fill(G.cr);
    }
    rotulo_ao_lado(label, x + 34, y + 20);
    return current;
}

int Tab(const char *label, int x, int y, int width, int height,
        int value, int current) {
    if (!G.cr) return current;
    if (dentro(x, y, width, height) && G.clique_neste_quadro) current = value;
    int ativo = current == value;
    cor_cairo(ativo ? 0x2563eb : 0x1e293b, 1.0);
    retangulo_redondo(x, y, width, height, 10);
    cairo_fill(G.cr);
    if (label) {
        double tw = largura_texto(label, 20);
        cor_cairo(ativo ? 0xffffff : 0x94a3b8, 1.0);
        cairo_move_to(G.cr, x + (width - tw) / 2, y + height / 2.0 + 7);
        cairo_show_text(G.cr, label);
    }
    return current;
}

int Slider(int x, int y, int width, int value, int min, int max) {
    if (!G.cr || max <= min) return value;
    if (G.clique_neste_quadro && dentro(x - 6, y - 8, width + 12, 40)) {
        G.arrastando = 1; G.arrastando_x = x; G.arrastando_y = y;
    }
    if (!G.mouse_apertado) G.arrastando = 0;
    if (G.arrastando && G.arrastando_x == x && G.arrastando_y == y) {
        double f = (double)(G.mouse_x - x) / width;
        if (f < 0) f = 0;
        if (f > 1) f = 1;
        value = min + (int)(f * (max - min) + 0.5);
    }
    if (value < min) value = min;
    if (value > max) value = max;
    double f = (double)(value - min) / (max - min);
    cor_cairo(0x334155, 1.0);
    retangulo_redondo(x, y + 8, width, 8, 4);
    cairo_fill(G.cr);
    cor_cairo(0x2563eb, 1.0);
    if (f > 0) { retangulo_redondo(x, y + 8, (int)(width * f), 8, 4); cairo_fill(G.cr); }
    cor_cairo(0xffffff, 1.0);
    cairo_arc(G.cr, x + width * f, y + 12, 12, 0, 6.2832);
    cairo_fill(G.cr);
    cor_cairo(0x2563eb, 1.0);
    cairo_arc(G.cr, x + width * f, y + 12, 12, 0, 6.2832);
    cairo_set_line_width(G.cr, 3);
    cairo_stroke(G.cr);
    char buf[32]; snprintf(buf, sizeof(buf), "%d", value);
    rotulo_ao_lado(buf, x + width + 18, y + 19);
    return value;
}

int NumberField(int x, int y, int width, int height, int value, int min, int max) {
    if (!G.cr) return value;
    if (G.clique_neste_quadro && dentro(x, y, 40, height)) value--;
    if (G.clique_neste_quadro && dentro(x + width - 40, y, 40, height)) value++;
    if (dentro(x, y, width, height)) value -= G.roda_mouse;
    if (value < min) value = min;
    if (value > max) value = max;
    cor_cairo(0x111827, 1.0);
    retangulo_redondo(x, y, width, height, 10);
    cairo_fill(G.cr);
    cor_cairo(0x475569, 1.0);
    cairo_set_line_width(G.cr, 1.5);
    retangulo_redondo(x + 1, y + 1, width - 2, height - 2, 9);
    cairo_stroke(G.cr);
    char buf[32]; snprintf(buf, sizeof(buf), "%d", value);
    double tw = largura_texto(buf, 20);
    cor_cairo(0xffffff, 1.0);
    cairo_move_to(G.cr, x + (width - tw) / 2, y + height / 2.0 + 7);
    cairo_show_text(G.cr, buf);
    rotulo_ao_lado("-", x + 15, y + height / 2.0 + 7);
    rotulo_ao_lado("+", x + width - 27, y + height / 2.0 + 7);
    return value;
}

void ProgressBar(int x, int y, int width, int height, int percent,
                 const char *color_or_image) {
    if (!G.cr) return;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    cor_cairo(0x1e293b, 1.0);
    retangulo_redondo(x, y, width, height, height / 2);
    cairo_fill(G.cr);
    int cheio = width * percent / 100;
    if (cheio > 4)
        fundo_estilo(x, y, cheio, height, color_or_image, 0x22c55e, height / 2);
    char buf[16]; snprintf(buf, sizeof(buf), "%d%%", percent);
    double tw = largura_texto(buf, 16);
    cor_cairo(0xffffff, 1.0);
    cairo_move_to(G.cr, x + (width - tw) / 2, y + height / 2.0 + 6);
    cairo_show_text(G.cr, buf);
}

static int *scroll_da_lista(int x, int y) {
    for (int i = 0; i < G.n_listas; i++)
        if (G.lista_x[i] == x && G.lista_y[i] == y) return &G.lista_scroll[i];
    if (G.n_listas < 16) {
        int i = G.n_listas++;
        G.lista_x[i] = x; G.lista_y[i] = y; G.lista_scroll[i] = 0;
        return &G.lista_scroll[i];
    }
    static int reserva;
    return &reserva;
}

int List(const char *items[], int count, int x, int y, int width, int height,
         int selected) {
    if (!G.cr || !items || count <= 0) return selected;
    int linha_h = 38;
    int visiveis = height / linha_h; if (visiveis < 1) visiveis = 1;
    int *scroll = scroll_da_lista(x, y);
    if (dentro(x, y, width, height)) *scroll += G.roda_mouse;
    int max_scroll = count - visiveis; if (max_scroll < 0) max_scroll = 0;
    if (*scroll < 0) *scroll = 0;
    if (*scroll > max_scroll) *scroll = max_scroll;
    cor_cairo(0x111827, 1.0);
    retangulo_redondo(x, y, width, height, 10);
    cairo_fill(G.cr);
    cor_cairo(0x475569, 1.0);
    cairo_set_line_width(G.cr, 1.5);
    retangulo_redondo(x + 1, y + 1, width - 2, height - 2, 9);
    cairo_stroke(G.cr);
    cairo_save(G.cr);
    cairo_rectangle(G.cr, x + 2, y + 2, width - 4, height - 4);
    cairo_clip(G.cr);
    for (int i = 0; i < visiveis && *scroll + i < count; i++) {
        int idx = *scroll + i;
        int ly = y + i * linha_h;
        if (G.clique_neste_quadro && dentro(x, ly, width, linha_h)) selected = idx;
        if (idx == selected) {
            cor_cairo(0x2563eb, 1.0);
            cairo_rectangle(G.cr, x + 3, ly + 2, width - 6, linha_h - 4);
            cairo_fill(G.cr);
        } else if (dentro(x, ly, width, linha_h)) {
            cor_cairo(0xffffff, 0.08);
            cairo_rectangle(G.cr, x + 3, ly + 2, width - 6, linha_h - 4);
            cairo_fill(G.cr);
        }
        largura_texto(items[idx], 19);
        cor_cairo(0xffffff, 1.0);
        cairo_move_to(G.cr, x + 16, ly + linha_h / 2.0 + 7);
        cairo_show_text(G.cr, items[idx]);
    }
    cairo_restore(G.cr);
    if (count > visiveis) {
        int barra_h = height * visiveis / count;
        int barra_y = y + (height - barra_h) * (*scroll) / (max_scroll ? max_scroll : 1);
        cor_cairo(0x64748b, 1.0);
        retangulo_redondo(x + width - 10, barra_y + 3, 6, barra_h - 6, 3);
        cairo_fill(G.cr);
    }
    return selected;
}

int ComboBox(const char *items[], int count, int x, int y, int width, int height,
             int selected) {
    if (!G.cr || !items || count <= 0) return selected;
    int aberto = G.combo_aberto && G.combo_x == x && G.combo_y == y;
    int linha_h = 38;
    int mostrados = count < 6 ? count : 6;
    if (aberto && G.clique_neste_quadro) {
        int escolheu = 0;
        for (int i = 0; i < mostrados; i++) {
            if (dentro(x, y + height + i * linha_h, width, linha_h)) {
                selected = i; escolheu = 1;
            }
        }
        G.combo_aberto = 0; aberto = 0;
        (void)escolheu;
    } else if (G.clique_neste_quadro && dentro(x, y, width, height)) {
        G.combo_aberto = 1; G.combo_x = x; G.combo_y = y; aberto = 1;
    }
    cor_cairo(0x111827, 1.0);
    retangulo_redondo(x, y, width, height, 10);
    cairo_fill(G.cr);
    cor_cairo(aberto ? 0x3b82f6 : 0x475569, 1.0);
    cairo_set_line_width(G.cr, 1.5);
    retangulo_redondo(x + 1, y + 1, width - 2, height - 2, 9);
    cairo_stroke(G.cr);
    const char *atual = (selected >= 0 && selected < count) ? items[selected] : "";
    largura_texto(atual, 19);
    cor_cairo(0xffffff, 1.0);
    cairo_move_to(G.cr, x + 14, y + height / 2.0 + 7);
    cairo_show_text(G.cr, atual);
    rotulo_ao_lado("v", x + width - 28, y + height / 2.0 + 7);
    if (aberto) {
        cor_cairo(0x1e293b, 1.0);
        retangulo_redondo(x, y + height + 4, width, mostrados * linha_h, 10);
        cairo_fill(G.cr);
        for (int i = 0; i < mostrados; i++) {
            int ly = y + height + 4 + i * linha_h;
            if (i == selected || dentro(x, ly, width, linha_h)) {
                cor_cairo(i == selected ? 0x2563eb : 0x334155, 1.0);
                cairo_rectangle(G.cr, x + 3, ly + 2, width - 6, linha_h - 4);
                cairo_fill(G.cr);
            }
            largura_texto(items[i], 19);
            cor_cairo(0xffffff, 1.0);
            cairo_move_to(G.cr, x + 16, ly + linha_h / 2.0 + 7);
            cairo_show_text(G.cr, items[i]);
        }
    }
    return selected;
}

void Label(int x, int y, int size, const char *color, const char *format, ...) {
    if (!G.cr || !format) return;
    char buf[1024];
    va_list ap; va_start(ap, format);
    vsnprintf(buf, sizeof(buf), format, ap);
    va_end(ap);
    texto(buf, x + 1, y + 1, size, 0x000000);
    texto(buf, x, y, size, ler_cor(color, 0xffffff));
}

void DrawRect(int x, int y, int width, int height, const char *color) {
    if (!G.cr) return;
    cor_cairo(ler_cor(color, 0xffffff), 1.0);
    cairo_rectangle(G.cr, x, y, width, height);
    cairo_fill(G.cr);
}

void DrawLine(int x1, int y1, int x2, int y2, const char *color) {
    if (!G.cr) return;
    cor_cairo(ler_cor(color, 0xffffff), 1.0);
    cairo_set_line_width(G.cr, 3);
    cairo_move_to(G.cr, x1, y1);
    cairo_line_to(G.cr, x2, y2);
    cairo_stroke(G.cr);
}

void DrawCircle(int x, int y, int radius, const char *color) {
    if (!G.cr) return;
    cor_cairo(ler_cor(color, 0xffffff), 1.0);
    cairo_arc(G.cr, x, y, radius, 0, 6.2832);
    cairo_fill(G.cr);
}

void Tooltip(int x, int y, int width, int height, const char *text) {
    if (!G.cr || !text || !dentro(x, y, width, height)) return;
    double tw = largura_texto(text, 16);
    int bw = (int)tw + 24, bh = 34;
    int bx = G.mouse_x + 14, by = G.mouse_y - bh - 8;
    if (bx + bw > G.largura) bx = G.largura - bw - 4;
    if (by < 4) by = G.mouse_y + 22;
    cor_cairo(0x000000, 0.88);
    retangulo_redondo(bx, by, bw, bh, 8);
    cairo_fill(G.cr);
    largura_texto(text, 16);
    cor_cairo(0xffffff, 1.0);
    cairo_move_to(G.cr, bx + 12, by + 22);
    cairo_show_text(G.cr, text);
}

int MouseX(void) { return G.mouse_x; }
int MouseY(void) { return G.mouse_y; }
int MouseClicked(void) { return G.clique_neste_quadro; }
int MouseDown(void) { return G.mouse_apertado; }
int MouseWheel(void) { return G.roda_mouse; }
int KeyDown(int key) {
    return key > 0 && key < 2048 ? G.tecla_segurada[key] : 0;
}
int WindowWidth(void) { return G.largura; }
int WindowHeight(void) { return G.altura; }
double TimeNow(void) { return (agora_ns() - G.inicio_ns) / 1e9; }

void ShowWindow(void) { mostrar(); }
void CloseWindow(void) { fechar(); }


int tecla(int t) {
    for (int i = 0; i < G.n_teclas; i++)
        if (G.teclas[i] == t) return 1;
    return 0;
}


/* Redimensionar: aplicado no fim do quadro, nunca no meio do desenho. */
/* Barra de titulo propria (decoracao do cliente): usada quando o
   compositor nao desenha a dele, como no GNOME Wayland. Sem ela a
   janela nasce sem mover, minimizar nem fechar. */
static int clique_na_barra(int x, int raw_y, unsigned int serial) {
    int total = altura_total();
    if (G.backend == 2 && G.wl_toplevel && G.wl_seat) {
        /* bordas: redimensionar arrastando (6 px) */
        int edge = 0;
        if (raw_y < 6) edge |= 1;                    /* top */
        if (raw_y > total - 7) edge |= 2;            /* bottom */
        if (x < 6) edge |= 4;                        /* left */
        if (x > G.largura - 7) edge |= 8;            /* right */
        if (edge && !(G.barra && raw_y < G.barra && x > G.largura - 150)) {
            xdg_toplevel_resize(G.wl_toplevel, G.wl_seat, serial, edge);
            return 1;
        }
    }
    if (!G.barra || raw_y >= G.barra) return 0;
    if (x >= G.largura - 46) { G.aberto = 0; return 1; }        /* fechar */
    if (x >= G.largura - 92) {                                   /* maximizar */
        G.maximizado = !G.maximizado;
        if (G.backend == 2 && G.wl_toplevel) {
            if (G.maximizado) xdg_toplevel_set_maximized(G.wl_toplevel);
            else xdg_toplevel_unset_maximized(G.wl_toplevel);
        }
        return 1;
    }
    if (x >= G.largura - 138) {                                  /* minimizar */
        if (G.backend == 2 && G.wl_toplevel)
            xdg_toplevel_set_minimized(G.wl_toplevel);
        else if (G.backend == 1 && G.dpy)
            XIconifyWindow(G.dpy, G.win, DefaultScreen(G.dpy));
        return 1;
    }
    long long agora = agora_ns();
    if (agora - G.ultimo_clique_barra_ns < 400000000LL) {        /* duplo clique */
        G.maximizado = !G.maximizado;
        if (G.backend == 2 && G.wl_toplevel) {
            if (G.maximizado) xdg_toplevel_set_maximized(G.wl_toplevel);
            else xdg_toplevel_unset_maximized(G.wl_toplevel);
        }
        G.ultimo_clique_barra_ns = 0;
        return 1;
    }
    G.ultimo_clique_barra_ns = agora;
    if (G.backend == 2 && G.wl_toplevel && G.wl_seat)
        xdg_toplevel_move(G.wl_toplevel, G.wl_seat, serial);     /* mover */
    return 1;
}

static void desenhar_barra(void) {
    if (!G.barra || !G.cr) return;
    cairo_save(G.cr);
    cairo_identity_matrix(G.cr);
    cor_cairo(0x1f2430, 1.0);
    cairo_rectangle(G.cr, 0, 0, G.largura, G.barra);
    cairo_fill(G.cr);
    cor_cairo(0x000000, 0.35);
    cairo_rectangle(G.cr, 0, G.barra - 1, G.largura, 1);
    cairo_fill(G.cr);
    cairo_select_font_face(G.cr, "Sans", CAIRO_FONT_SLANT_NORMAL,
                           CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(G.cr, 16);
    cor_cairo(0xffffff, 1.0);
    cairo_move_to(G.cr, 14, G.barra / 2.0 + 6);
    cairo_show_text(G.cr, G.titulo);
    const char *simbolos[3] = {"-", "", "x"}; /* minimizar, maximizar, fechar */
    for (int i = 0; i < 3; i++) {
        int bx = G.largura - 138 + i * 46;
        int hover = G.mouse_x >= bx && G.mouse_x < bx + 46 &&
                    G.mouse_raw_y >= 0 && G.mouse_raw_y < G.barra;
        if (hover) {
            cor_cairo(i == 2 ? 0xe81123 : 0xffffff, i == 2 ? 1.0 : 0.14);
            cairo_rectangle(G.cr, bx, 0, 46, G.barra);
            cairo_fill(G.cr);
        }
        if (i == 1) { /* maximizar: quadradinho desenhado, sem depender de fonte */
            cor_cairo(0xffffff, 1.0);
            cairo_set_line_width(G.cr, 2);
            cairo_rectangle(G.cr, bx + 17, G.barra / 2.0 - 6, 12, 12);
            cairo_stroke(G.cr);
            continue;
        }
        cairo_set_font_size(G.cr, 16);
        cairo_text_extents_t ext;
        cairo_text_extents(G.cr, simbolos[i], &ext);
        cor_cairo(0xffffff, 1.0);
        cairo_move_to(G.cr, bx + (46 - ext.width) / 2, G.barra / 2.0 + 6);
        cairo_show_text(G.cr, simbolos[i]);
    }
    cairo_restore(G.cr);
}

static void aplicar_resize(void) {
    int w = G.pendente_w, h = G.pendente_h;
    G.pendente_w = G.pendente_h = 0;
    if (w < 50 || h < 50 + G.barra || (w == G.largura && h == altura_total())) return;
    if (G.backend == 1) {
        unsigned char *novos = calloc((size_t)w * h, 4);
        if (!novos) return;
        cairo_destroy(G.cr); cairo_surface_destroy(G.superficie);
        if (G.ximage) { G.ximage->data = NULL; XDestroyImage(G.ximage); }
        free(G.pixels);
        G.largura = w; G.altura = h - G.barra; G.pixels = novos;
        G.ximage = XCreateImage(G.dpy, DefaultVisual(G.dpy, DefaultScreen(G.dpy)),
                                24, ZPixmap, 0, (char *)G.pixels, w, h, 32, w * 4);
        G.superficie = cairo_image_surface_create_for_data(
            G.pixels, CAIRO_FORMAT_ARGB32, w, h, w * 4);
        G.cr = criar_cr();
    } else if (G.backend == 2) {
        int stride = w * 4;
        size_t tam = (size_t)stride * h * 2;
        int fd = memfd_create("facilui", MFD_CLOEXEC);
        if (fd < 0 || ftruncate(fd, (off_t)tam) < 0) { if (fd>=0) close(fd); return; }
        void *mem = mmap(NULL, tam, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (mem == MAP_FAILED) { close(fd); return; }
        struct wl_shm_pool *pool = wl_shm_create_pool(G.wl_shm, fd, (int32_t)tam);
        struct wl_buffer *novos[2];
        for (int i = 0; i < 2; i++) {
            novos[i] = wl_shm_pool_create_buffer(pool, stride * h * i, w, h,
                                                 stride, WL_SHM_FORMAT_ARGB8888);
            wl_buffer_add_listener(novos[i], &wl_buffer_listener, (void *)(long)i);
        }
        wl_shm_pool_destroy(pool); close(fd);
        /* pool antigo fica guardado ate fechar: o compositor pode ainda
           estar usando o buffer dele; munmap agora seria crash. */
        if (G.n_wl_old < 16) {
            G.wl_old[G.n_wl_old] = G.wl_pool_mem;
            G.wl_old_tam[G.n_wl_old] = G.wl_pool_tam;
            G.n_wl_old++;
        }
        for (int i = 0; i < 2; i++)
            if (G.wl_buffers[i] && !G.wl_busy[i]) wl_buffer_destroy(G.wl_buffers[i]);
        cairo_destroy(G.cr); cairo_surface_destroy(G.superficie);
        G.largura = w; G.altura = h - G.barra;
        G.wl_pool_mem = mem; G.wl_pool_tam = tam;
        for (int i = 0; i < 2; i++) {
            G.wl_buffers[i] = novos[i];
            G.wl_pixels[i] = (unsigned char *)mem + (size_t)stride * h * i;
            G.wl_busy[i] = 0;
        }
        G.wl_atual = 0; G.pixels = G.wl_pixels[0];
        G.superficie = cairo_image_surface_create_for_data(
            G.pixels, CAIRO_FORMAT_ARGB32, w, h, stride);
        G.cr = criar_cr();
    }
}

void mostrar(void) {
    if (!G.aberto) return;
    if (G.quadros > 0) {
        double dt = (agora_ns() - G.ultimo_quadro_ns) / 1e9;
        if (dt > 0) {
            double medido = 1.0 / dt;
            G.fps_atual = G.fps_atual > 0 ? G.fps_atual * 0.8 + medido * 0.2 : medido;
        }
    }
    desenhar_barra();
    cairo_surface_flush(G.superficie);

    const char *shot = getenv("FACIL_SCREENSHOT");
    const char *sf = getenv("FACIL_SCREENSHOT_FRAME");
    long long quadro_shot = sf ? atoll(sf) : 30;
    if (shot && G.quadros == quadro_shot) cairo_surface_write_to_png(G.superficie, shot);

    if (G.backend == 1) {
        XPutImage(G.dpy, G.win, G.gc, G.ximage, 0, 0, 0, 0, G.largura, altura_total());
        XFlush(G.dpy);
    } else {
        wl_surface_attach(G.wl_surface, G.wl_buffers[G.wl_atual], 0, 0);
        wl_surface_damage_buffer(G.wl_surface, 0, 0, G.largura, altura_total());
        wl_surface_commit(G.wl_surface);
        G.wl_busy[G.wl_atual] = 1;
        wl_display_flush(G.wl_dpy);
    }
    G.quadros++;

    /* espera ate o proximo quadro coletando eventos */
    long long alvo = G.ultimo_quadro_ns + 1000000000LL / G.fps;
    G.clique_neste_quadro = 0;
    G.clique_direito = 0;
    G.roda_mouse = 0;
    G.n_teclas = 0;
    G.n_digitado = 0; G.digitado[0] = 0;
    for (;;) {
        long long resta = alvo - agora_ns();
        if (resta <= 0) break;
        int espera_ms = (int)(resta / 1000000);
        if (G.backend == 1) {
            eventos_x11();
            if (espera_ms > 0) usleep(espera_ms > 2 ? 2000 : espera_ms * 1000);
        } else {
            eventos_wayland(espera_ms);
        }
        if (!G.aberto) break;
    }
    if (G.backend == 1) eventos_x11();
    else eventos_wayland(0);
    G.ultimo_quadro_ns = agora_ns();

    if (G.pendente_w) {
        aplicar_resize();
    } else if (G.backend == 2) {
        int proximo = 1 - G.wl_atual;
        if (!G.wl_busy[proximo]) {
            G.wl_atual = proximo;
            G.pixels = G.wl_pixels[G.wl_atual];
            cairo_destroy(G.cr);
            cairo_surface_destroy(G.superficie);
            G.superficie = cairo_image_surface_create_for_data(
                G.pixels, CAIRO_FORMAT_ARGB32, G.largura, altura_total(), G.largura * 4);
            G.cr = criar_cr();
        }
    }
}

void fechar(void) {
    if (G.cr) cairo_destroy(G.cr);
    if (G.superficie) cairo_surface_destroy(G.superficie);
    for (int i = 0; i < G.n_imagens; i++) cairo_surface_destroy(G.imagens[i].superficie);
    if (G.backend == 1 && G.dpy) {
        if (G.ximage) { G.ximage->data = NULL; XDestroyImage(G.ximage); }
        free(G.pixels);
        XDestroyWindow(G.dpy, G.win);
        XCloseDisplay(G.dpy);
    } else if (G.backend == 2 && G.wl_dpy) {
        if (G.wl_deco) zxdg_toplevel_decoration_v1_destroy(G.wl_deco);
        if (G.wl_toplevel) xdg_toplevel_destroy(G.wl_toplevel);
        if (G.wl_xdg_surface) xdg_surface_destroy(G.wl_xdg_surface);
        if (G.wl_surface) wl_surface_destroy(G.wl_surface);
        for (int i = 0; i < 2; i++)
            if (G.wl_buffers[i]) wl_buffer_destroy(G.wl_buffers[i]);
        if (G.wl_pool_mem) munmap(G.wl_pool_mem, G.wl_pool_tam);
        for (int i = 0; i < G.n_wl_old; i++)
            munmap(G.wl_old[i], G.wl_old_tam[i]);
        wl_display_disconnect(G.wl_dpy);
    }
    memset(&G, 0, sizeof(G));
}
