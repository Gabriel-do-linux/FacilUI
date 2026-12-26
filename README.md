# FacilUI 3.0.4

Biblioteca C de janela e widgets **sem objetos, sem callbacks e sem
cadeia de 40 funções**. Você diz o que quer, onde quer (x, y) e com
que cor ou imagem. O botão responde direto no `if`, o campo de texto
usa a sua variável, a escolha devolve o valor novo.

Funciona em **X11 e Wayland** (escolhe sozinha pelo ambiente; force
com `FACIL_BACKEND=x11` ou `=wayland`). No Wayland sem barra do
servidor (ex.: GNOME), a própria biblioteca desenha a barra de
título — mover, minimizar, maximizar e fechar funcionam.

Feita pelo **Muse, o agente pessoal do Gabriel**, a pedido dele.
Não é pra esconder que foi feita por IA: é usar IA pra facilitar a
vida dos programadores, não pra dificultar.

**Documentação completa em HTML**, em seções, com exemplos e imagens:
`docs/index.html` — abre no navegador. No .deb ela vai pra
`/usr/share/doc/facil/docs/index.html`.

## Instalar

```sh
sudo apt install ./facil-ui_3.0.4_amd64.deb
facilcc main.c -o programa
./programa
```

O .deb instala a biblioteca já linkada com X11, Wayland e Cairo; o
`facilcc` linka tudo sozinho. Ou do jeito normal:
`gcc main.c -o programa -lfacil`

## Usar

```c
#include <facil.h>

int main(void)
{
    OpenWindow("Meu programa", 800, 600, 60);

    char nome[64] = "";
    int lembrar = 1;

    while (WindowOpen())
    {
        CleanWindow("0x10131a");

        WPrintf(60, 60, "Seu nome:");
        TextField(nome, sizeof(nome), 60, 100, 420, 52, "Digite aqui");

        lembrar = Checkbox("Lembrar de mim", 60, 180, lembrar);

        if (Button("Enviar", 60, 240, 200, 56, "0x2563eb"))
        {
            /* clicou */
        }

        ShowWindow();
    }

    CloseWindow();
    return 0;
}
```

Onde o parâmetro é `color_or_image`: `"0xRRGGBB"`/`"#RRGGBB"` é cor,
`"arquivo.png"`, `"foto.jpg"`, `"foto.webp"`, `"foto.bmp"` e
`"foto.gif"` são imagem de fundo — ela identifica sozinha e mostra
os pixels reais do arquivo (nada de ícone de play no lugar). A imagem
é procurada na pasta atual, na pasta do programa e em
`/usr/share/facil` (o `icone.png` dos exemplos acha sozinho);
caminho completo, `~/arquivo.png`, `$HOME/arquivo.png` e pasta com
barra (`"imagens/logo.png"`, `"./imagens/logo.png"`) também funcionam. Se não achar, avisa uma vez no terminal.

## O que tem

Janela (redimensionável, barra de título própria no Wayland quando
precisa), texto (`WPrintf`, `Label`), botão, widget decorativo,
tooltip, campos de texto/senha/várias linhas, checkbox, switch,
radio, abas, slider, campo de número, barra de progresso, lista com
rolagem, ComboBox, desenho (retângulo/círculo/linha), mouse completo
(posição, clique, segurar, rodinha) e teclado (`KeyPressed`,
`KeyDown`). A API antiga em português da v1 continua funcionando.

Exemplos completos em `exemplos/` (formulário, configurações, lista,
menu de jogo, painel de empresa, loja, player), instalados em
`/usr/share/facil/`.

## Limites honestos

- Uma janela por programa; imagens PNG/JPG/WebP/BMP/GIF; fonte Sans do sistema.
- Campo de texto edita no fim do texto, sem cursor clicável no meio.
- Sem área de transferência, diálogo de arquivo nem som.
- No Wayland, tecla morta de acento ainda não compõe.

## Licença

**MIT** — texto completo no arquivo `LICENSE`.

É a licença MIT normal: usar, copiar, modificar, distribuir e até
vender, mantendo o aviso de copyright e a licença junto.
