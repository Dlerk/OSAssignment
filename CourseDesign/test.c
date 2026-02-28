#include<stdio.h>
#include<stdlib.h>
#include<string.h>

int main(){
    char* str = "ABCDEFG";

    char* file_content = (char*)malloc(strlen(str) + 1);
    strcat(file_content, str);

    printf("%s", file_content);
    return 0;
}