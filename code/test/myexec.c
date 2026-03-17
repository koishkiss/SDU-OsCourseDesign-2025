#include "syscall.h"

int main() {
    int i = 100, j = 90;
    PrintInt(114514);
    Exec("../test/myfunc.noff");
    for (; i > j; i--) {
        PrintInt(i);
    }
    Halt();
    /* not reached */
}