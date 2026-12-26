# FacilUI 3.0.2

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
sudo apt install ./facil-ui_3.0.2_amd64.deb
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
`"arquivo.png"` é imagem de fundo — ela identifica sozinha.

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

## Criticas
 - Aceitamos criticas construtivas pra melhorar a experiencia
 - Tamebem e importante manter o respeito sem usar xingamentos
 - E alias criticas e pedidos ajudam agente a saber no que melhorar
ass: Gabriel
## Limites honestos

- Uma janela por programa; imagens PNG; fonte Sans do sistema.
- Campo de texto edita no fim do texto, sem cursor clicável no meio.
- Sem área de transferência, diálogo de arquivo nem som.
- No Wayland, tecla morta de acento ainda não compõe.
- Nao a pacotes pra outras distros ou windows por equanto

## Licença

**MIT** — texto completo no arquivo `LICENSE`.

É a licença MIT normal: usar, copiar, modificar, distribuir e até
vender, mantendo o aviso de copyright e a licença junto.
