  GNU nano 8.4                         test.c                                   
#include <stdio.h>
#include <facil.h>

int main(){
OpenWindow("hello world",900,600,30);
while(WindowOpen()){
 CleanWindow("0x181818");
 WPrintf(322,60,"Hello world");
 if(Button("fechar",300,100,267,60, "0xFF0000")){break;}
 ShowWindow();
 }
 CloseWindow();
return 0;
}
