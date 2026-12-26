# FacilUI App Oficial

App oficial de exemplo da FacilUI, feito pelo Muse, o agente pessoal do Gabriel.

Telas: **Entrar** (logo, e-mail, senha, lembrar, criar conta), **Criar conta** (nome, e-mail, senha, confirmar, termos, notificações) e **App** com abas Início / Projetos / Ajustes usando todas as funções: imagem/logo, TextField, PasswordField, TextArea, Checkbox, Switch, Radio, Tab, Slider, NumberField, ProgressBar, List, ComboBox, Label, WPrintf, DrawRect/Line/Circle, Tooltip, Mouse, KeyPressed/KeyDown, WindowWidth/Height, FPSCount e TimeNow.

```sh
facilcc facilui_app.c -o facilui_app
./facilui_app
./facilui_app --demo   # tour automático das telas
```

O `icone.png` (logo) é procurado na pasta atual, na pasta do programa e em `/usr/share/facil`.
