#include "syscall.h"

int main()
{
    int i = 1, j = 5;
    while (i <= 10) {
        PrintInt(i*j);
        i++;
    }
}