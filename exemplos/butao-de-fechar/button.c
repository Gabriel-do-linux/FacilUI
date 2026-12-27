#include <facil.h>
#define preto "0x181818" /*define uma variavel global no codigo
com a cor preta*/
#define vermelho "0xE63946"


int main(){
 int y = 900; //define o tamanho y da tela
 int x = 600; //define o tamanho x da tela
 char name[100] = "titulo"; // define o titulo da janela
 int fps = 60; // define o fps
 char button_name[100] = "button red and close";
 OpenWindow(name,y,x,fps);
 while(WindowOpen()){ //loop principal que atualiza a tela
  CleanWindow(preto); //limpa a tela com a cor ou imagem
  if(Button(button_name, 350,300,244,40,vermelho)){break;} //sim e muita coisa mas segue a mesma regra se vc mudar os valores vc vai entender
  ShowWindow(); //chama e atualiza a tela
  }
 CloseWindow(); // fecha a tela se o loop terminar
return 0;
}
