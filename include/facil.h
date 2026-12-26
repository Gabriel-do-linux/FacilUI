/*
 * FacilUI 3.0 — janela e widgets em C sem objetos, sem callbacks e sem
 * cadeia de 40 funcoes. X11 e Wayland, escolhido sozinho pelo ambiente.
 *
 * A API principal e em ingles:
 *
 *   #include <facil.h>
 *
 *   int main(void) {
 *       OpenWindow("Meu programa", 800, 600, 60); // titulo, largura, altura, FPSCount maximo
 *       int pontos = 0;
 *       while (WindowOpen()) {
 *           CleanWindow("0x10131a");              // cor OU caminho de imagem PNG
 *           WPrintf(40, 40, "Pontos: %d", pontos);
 *           if (Button("Jogar", 40, 120, 220, 60, "0x2563eb")) pontos++;
 *           if (Button("Bonito", 40, 210, 280, 72, "icone.png")) { }
 *           Widget("Painel decorativo", 420, 120, 300, 160, "0x1e293b");
 *           ShowWindow();
 *       }
 *       CloseWindow();
 *       return 0;
 *   }
 *
 * Estilo (cor ou imagem): onde um parametro se chama color_or_image,
 * passe "0xRRGGBB", "#RRGGBB" ou o caminho de um PNG ("fundo.png").
 * A biblioteca identifica sozinha: terminou em .png = imagem, senao = cor.
 *
 * Compilar depois de instalar o .deb (ja linka tudo sozinho):
 *   facilcc main.c -o meu-programa
 * Ou do jeito normal:
 *   gcc main.c -o meu-programa -lfacil
 */
#ifndef FACIL_H
#define FACIL_H

#ifdef __cplusplus
extern "C" {
#endif

/* Abre a janela. fps_count e o FPS maximo da janela (ex.: 60).
   Retorna 1 se abriu, 0 se nao conseguiu (sem X11 nem Wayland). */
int OpenWindow(const char *title, int width, int height, int fps_count);

/* 1 enquanto a janela estiver aberta. Use no while. */
int WindowOpen(void);

/* Limpa a janela inteira. color_or_image: "0x10131a", "#10131a" ou
   "fundo.png" (imagem cobre a janela toda). Chame no comeco do quadro. */
void CleanWindow(const char *color_or_image);

/* Botao. x,y = onde fica dentro da janela; width,height = tamanho.
   color_or_image = cor do fundo OU caminho de imagem PNG de fundo.
   Retorna 1 no quadro em que foi clicado e 0 nos outros quadros.
   Use direto no if:  if (Button("Jogar", 40, 120, 220, 60, "0x2563eb")) */
int Button(const char *label, int x, int y, int width, int height,
           const char *color_or_image);

/* Widget decorativo (painel, cartao, imagem, texto).
   content: texto qualquer OU caminho de PNG (identifica sozinho).
   color_or_image: cor ou imagem de fundo do widget.
   Ex.: Widget("Vendas de hoje", 40, 40, 300, 160, "0x1e293b");
        Widget("foto.png",       40, 40, 300, 160, "0x000000"); */
void Widget(const char *content, int x, int y, int width, int height,
            const char *color_or_image);

/* printf dentro da janela, na posicao x,y. Aceita variaveis:
   WPrintf(40, 40, "Pontos: %d  Vida: %d", pontos, vida); */
void WPrintf(int x, int y, const char *format, ...);

/* FPS medido agora (limitado ao maximo pedido no OpenWindow). */
int FPSCount(void);

/* 1 se a tecla foi apertada neste quadro. Ex.: KeyPressed('a'),
   KeyPressed(27)=Esc, setas: 1000=cima 1001=baixo 1002=esquerda 1003=direita. */
int KeyPressed(int key);

/* Mostra o quadro desenhado e espera o tempo certo do FPS. */
void ShowWindow(void);

/* Fecha a janela e libera tudo. */
void CloseWindow(void);


/* ---- Campos de texto (v3) ----
   O texto fica na SUA variavel (char nome[64] = "";). Clique no campo
   pra digitar; Backspace apaga. Retorna 1 no quadro em que apertou
   Enter, 0 nos outros. placeholder aparece quando esta vazio. */
int TextField(char *text, int max, int x, int y, int width, int height,
              const char *placeholder);
int PasswordField(char *text, int max, int x, int y, int width, int height,
                  const char *placeholder);
int TextArea(char *text, int max, int x, int y, int width, int height,
             const char *placeholder);

/* ---- Escolhas: devolvem o valor novo, guarde de volta ----
   ativo = Checkbox("Aceito", 40, 100, ativo);
   modo  = Radio("Facil", 40, 150, 0, modo);
   aba   = Tab("Inicio", 40, 40, 120, 40, 0, aba); */
int Checkbox(const char *label, int x, int y, int value);
int Switch(const char *label, int x, int y, int value);
int Radio(const char *label, int x, int y, int value, int current);
int Tab(const char *label, int x, int y, int width, int height,
        int value, int current);

/* ---- Numeros ---- */
int Slider(int x, int y, int width, int value, int min, int max);
int NumberField(int x, int y, int width, int height, int value, int min, int max);
void ProgressBar(int x, int y, int width, int height, int percent,
                 const char *color_or_image);

/* ---- Listas ----
   const char *frutas[] = {"Maca", "Banana", "Uva"};
   escolha = List(frutas, 3, 40, 100, 260, 180, escolha); */
int List(const char *items[], int count, int x, int y, int width, int height,
         int selected);
int ComboBox(const char *items[], int count, int x, int y, int width, int height,
             int selected);

/* ---- Texto e desenho ---- */
void Label(int x, int y, int size, const char *color, const char *format, ...);
void DrawRect(int x, int y, int width, int height, const char *color);
void DrawLine(int x1, int y1, int x2, int y2, const char *color);
void DrawCircle(int x, int y, int radius, const char *color);
void Tooltip(int x, int y, int width, int height, const char *text);

/* ---- Mouse, teclado, janela, tempo ---- */
int MouseX(void);
int MouseY(void);
int MouseClicked(void);   /* 1 no quadro do clique esquerdo */
int MouseDown(void);      /* 1 enquanto segura o botao esquerdo */
int MouseWheel(void);     /* +1 rolou pra baixo, -1 pra cima, 0 parado */
int KeyDown(int key);     /* 1 enquanto a tecla esta segurada */
int WindowWidth(void);
int WindowHeight(void);
double TimeNow(void);     /* segundos desde que a janela abriu */

/* ---- API antiga em portugues (v1), mantida pra nao quebrar nada ---- */
int janela(const char *titulo, int largura, int altura, int fps);
int aberta(void);
void limpar(unsigned int cor);
void texto(const char *texto, int x, int y, int tamanho, unsigned int cor);
void retangulo(int x, int y, int largura, int altura, unsigned int cor);
int botao(const char *nome, int x, int y, int largura, int altura);
int botao_com_imagem(const char *imagem_png, const char *nome,
                     int x, int y, int largura, int altura);
void imagem(const char *imagem_png, int x, int y, int largura, int altura);
int tecla(int tecla);
void mostrar(void);
void fechar(void);

#ifdef __cplusplus
}
#endif
#endif
