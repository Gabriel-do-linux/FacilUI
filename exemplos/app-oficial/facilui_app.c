/* FacilUI App Oficial - exemplo completo da FacilUI
   Feito pelo Muse, o agente pessoal do Gabriel.
   Compilar: facilcc facilui_app.c -o facilui_app
   Rodar:    ./facilui_app          (demo automatica: ./facilui_app --demo)
   Usa: logo/imagem, login, criar conta, campos, escolhas, numeros,
        listas, desenho, mouse, teclado, janela e tempo. */
#include <facil.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    int demo = (argc > 1 && strcmp(argv[1], "--demo") == 0);
    OpenWindow("FacilUI App Oficial", 900, 620, 60);

    int tela = 0; /* 0 login, 1 criar conta, 2 app */
    int aba = 0;
    char nome[64] = "Gabriel";
    char email[96] = "gabriel@facilui.dev";
    char senha[64] = "segredo123";
    char confirma[64] = "segredo123";
    char nota[512] = "Nota do app oficial:\ntodas as funcoes da FacilUI\nem um app so.";
    char msg[160] = "Bem-vindo ao app oficial da FacilUI";
    int lembrar = 1, aceito = 1, notificacoes = 1;
    int tema = 0, volume = 70, idade = 18, projeto = 0, idioma = 0;
    const char *projetos[] = {"FacilUI", "Vitrea OS", "FreePlay OS", "Aegis", "Charme Matrix"};
    const char *idiomas[] = {"Portugues", "English", "Espanol"};

    while (WindowOpen())
    {
        CleanWindow("0x0b1020");
        DrawRect(0, 0, WindowWidth(), 8, "0x2563eb");
        DrawCircle(WindowWidth() - 42, 42, 16, "0x2563eb");
        DrawLine(0, 96, WindowWidth(), 96, "0x1e293b");
        Widget("icone.png", 28, 14, 150, 72, "0xffffff");
        Label(195, 38, 30, "0xffffff", "FacilUI App Oficial");
        WPrintf(700, 38, "FPS: %d", FPSCount());
        WPrintf(700, 62, "Tempo: %.0fs", TimeNow());
        Tooltip(28, 14, 150, 72, "Logo oficial da FacilUI");

        if (tela == 0)
        {
            Label(60, 130, 34, "0xffffff", "Entrar na conta");
            WPrintf(60, 180, "E-mail:");
            TextField(email, sizeof(email), 60, 205, 430, 52, "seu@email.com");
            WPrintf(60, 280, "Senha:");
            PasswordField(senha, sizeof(senha), 60, 305, 430, 52, "Sua senha");
            lembrar = Checkbox("Lembrar de mim", 60, 380, lembrar);
            if (Button("Entrar", 60, 430, 200, 58, "0x2563eb"))
            {
                tela = 2;
                snprintf(msg, sizeof(msg), "Ola, %s! Login feito.", nome);
            }
            if (Button("Criar conta", 285, 430, 205, 58, "0x334155"))
                tela = 1;
            Widget("Sem objetos. Sem callbacks.\nBotao direto no if.\nCor ou imagem: a lib identifica.", 560, 150, 290, 190, "0x16213a");
            ProgressBar(560, 380, 290, 24, 100, "0x22c55e");
            WPrintf(560, 425, "Biblioteca pronta: 100%%");
        }
        else if (tela == 1)
        {
            Label(60, 125, 34, "0xffffff", "Criar sua conta");
            WPrintf(60, 168, "Nome:");
            TextField(nome, sizeof(nome), 60, 192, 380, 48, "Seu nome");
            WPrintf(60, 258, "E-mail:");
            TextField(email, sizeof(email), 60, 282, 380, 48, "seu@email.com");
            WPrintf(490, 168, "Senha:");
            PasswordField(senha, sizeof(senha), 490, 192, 350, 48, "Crie uma senha");
            WPrintf(490, 258, "Confirmar senha:");
            PasswordField(confirma, sizeof(confirma), 490, 282, 350, 48, "Repita a senha");
            aceito = Checkbox("Aceito os termos", 60, 355, aceito);
            notificacoes = Switch("Notificacoes", 490, 355, notificacoes);
            if (Button("Criar conta e entrar", 60, 420, 300, 58, "0x22c55e"))
            {
                if (aceito && strcmp(senha, confirma) == 0)
                {
                    tela = 2;
                    snprintf(msg, sizeof(msg), "Conta criada! Bem-vindo, %s.", nome);
                }
                else
                    snprintf(msg, sizeof(msg), "Confira os termos e as senhas.");
            }
            if (Button("Voltar", 390, 420, 160, 58, "0x334155"))
                tela = 0;
        }
        else
        {
            aba = Tab("Inicio", 40, 112, 130, 42, 0, aba);
            aba = Tab("Projetos", 180, 112, 130, 42, 1, aba);
            aba = Tab("Ajustes", 320, 112, 130, 42, 2, aba);
            if (Button("Sair", 740, 112, 110, 42, "0xdc2626"))
                tela = 0;

            if (aba == 0)
            {
                Label(50, 185, 30, "0xffffff", "Ola, %s!", nome);
                WPrintf(50, 225, "%s", msg);
                Widget("icone.png", 50, 260, 330, 210, "0xffffff");
                WPrintf(430, 255, "Volume: %d", volume);
                volume = Slider(430, 290, 380, volume, 0, 100);
                WPrintf(430, 340, "Idade:");
                idade = NumberField(430, 368, 170, 48, idade, 0, 120);
                ProgressBar(430, 445, 380, 26, volume, "0x2563eb");
                WPrintf(430, 490, "Progresso do perfil");
            }
            else if (aba == 1)
            {
                Label(50, 185, 28, "0xffffff", "Meus projetos");
                projeto = List(projetos, 5, 50, 225, 340, 230, projeto);
                WPrintf(450, 225, "Selecionado: %s", projetos[projeto]);
                WPrintf(450, 260, "Nota:");
                TextArea(nota, sizeof(nota), 450, 288, 390, 150, "Escreva uma nota");
                if (Button("Salvar nota", 450, 460, 190, 50, "0x2563eb"))
                    snprintf(msg, sizeof(msg), "Nota salva em %s.", projetos[projeto]);
            }
            else
            {
                Label(50, 185, 28, "0xffffff", "Ajustes");
                tema = Radio("Tema escuro", 50, 235, 0, tema);
                tema = Radio("Tema azul", 50, 285, 1, tema);
                tema = Radio("Tema verde", 50, 335, 2, tema);
                notificacoes = Switch("Notificacoes", 360, 235, notificacoes);
                lembrar = Checkbox("Lembrar login", 360, 290, lembrar);
                WPrintf(360, 350, "Idioma:");
                idioma = ComboBox(idiomas, 3, 360, 380, 260, 50, idioma);
                WPrintf(50, 470, "Tema %d | Idioma %s | Clique: %d Segurando: %d Roda: %d",
                        tema, idiomas[idioma], MouseClicked(), MouseDown(), MouseWheel());
            }
        }

        WPrintf(40, WindowHeight() - 32, "%s", msg);
        if (KeyPressed(27))
            break;
        if (KeyDown('q'))
            break;

        if (demo)
        {
            double t = TimeNow();
            if (t > 2.0 && tela == 0) tela = 1;
            if (t > 4.0 && tela == 1) { tela = 2; aba = 0; }
            if (t > 6.0) aba = 1;
            if (t > 8.0) aba = 2;
            if (t > 10.0) break;
        }
        ShowWindow();
    }
    CloseWindow();
    return 0;
}
