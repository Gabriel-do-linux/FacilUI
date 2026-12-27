#include <facil.h>
#define preto "0x181818" /*define uma variavel global no codigo
com a cor preta*/

int main(){ 
int y = 900; //define o tamanho y da tela
int x = 600; //define o tamanho x da tela
char name[] = "titulo"; // define o titulo da janela
int fps = 60; // define o fps
OpenWindow(name,y,x,fps);
while(WindowOpen()){ //loop principal que atualiza a tela
 CleanWindow(preto); //limpa a tela com a cor ou imagem
 ShowWindow(); //chama e atualiza a tela
 }
CloseWindow(); // fecha a tela se o loop terminar
return 0;
}

