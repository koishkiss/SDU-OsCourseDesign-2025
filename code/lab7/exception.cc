// exception.cc 
//	Entry point into the Nachos kernel from user programs.
//	There are two kinds of things that can cause control to
//	transfer back to here from user code:
//
//	syscall -- The user code explicitly requests to call a procedure
//	in the Nachos kernel.  Right now, the only function we support is
//	"Halt".
//
//	exceptions -- The user code does something that the CPU can't handle.
//	For instance, accessing memory that doesn't exist, arithmetic errors,
//	etc.  
//
//	Interrupts (which can also cause control to transfer from user
//	code into the Nachos kernel) are handled elsewhere.
//
// For now, this only handles the Halt() system call.
// Everything else core dumps.
//
// Copyright (c) 1992-1993 The Regents of the University of California.
// All rights reserved.  See copyright.h for copyright notice and limitation 
// of liability and disclaimer of warranty provisions.

#include "copyright.h"
#include "system.h"
#include "syscall.h"
#include "machine.h"
#include "addrspace.h"
#include "thread.h"

static void advancedPC() {
    int pc = machine->ReadRegister(PCReg);
    int nextpc = machine->ReadRegister(NextPCReg);
    machine->WriteRegister(PrevPCReg, pc);
    machine->WriteRegister(PCReg, nextpc);
    machine->WriteRegister(NextPCReg, nextpc + 4);
}

// 启动新用户进程的线程入口函数
static void StartUserProcess(_int arg) {
    // 新线程开始时，currentThread 已指向该线程，且其 space 已由创建者设置
    AddrSpace *space = currentThread->space;
    if (space == NULL) {
        printf("StartUserProcess: no address space\n");
        return;
    }
    space->InitRegisters();
    space->RestoreState();
    machine->Run(); // 不返回
}

static void HandleExec() {
    DEBUG('u', "Execute system call of Exec()\n");
 
    // 从用户内存中读取文件名
    char fileName[50];
    int addr = machine->ReadRegister(4);
    int i = 0;
    do {
        // 读取内存时容易发生页错误，因此一旦读取失败就需要再进行一次读取
        if (!machine->ReadMem(addr + i, 1, (int*) &fileName[i]))
            machine->ReadMem(addr + i, 1, (int*) &fileName[i]);  
    } while(fileName[i++] != '\0');
 
    DEBUG('u', "Exec(%s):\n", fileName);
 
    OpenFile *executable = fileSystem->Open(fileName);
    if (executable == NULL) {
        printf("Unable to open file %s to execute\n", fileName);
        return;
    }

    // 创建新的地址空间并为其创建线程
    AddrSpace *newSpace = new AddrSpace(executable);
    delete executable; // 关闭文件

    Thread *t = new Thread(fileName);
    t->space = newSpace;

    // Fork 新线程以在其地址空间中运行用户程序
    t->Fork(StartUserProcess, newSpace->GetSpaceId());
    currentThread->Yield(); // 让出 CPU 给新线程运行

    // 返回子进程 id
    machine->WriteRegister(2, newSpace->GetSpaceId());
}

//----------------------------------------------------------------------
// ExceptionHandler
// 	Entry point into the Nachos kernel.  Called when a user program
//	is executing, and either does a syscall, or generates an addressing
//	or arithmetic exception.
//
// 	For system calls, the following is the calling convention:
//
// 	system call code -- r2
//		arg1 -- r4
//		arg2 -- r5
//		arg3 -- r6
//		arg4 -- r7
//
//	The result of the system call, if any, must be put back into r2. 
//
// And don't forget to increment the pc before returning. (Or else you'll
// loop making the same system call forever!
//
//	"which" is the kind of exception.  The list of possible exceptions 
//	are in machine.h.
//----------------------------------------------------------------------

void ExceptionHandler(ExceptionType which) {
    int type = machine->ReadRegister(2);

    if (which == SyscallException) { // 系统调用分支
        switch (type) {
            case SC_Halt:  // 系统调用：停机
                DEBUG('a', "Shutdown, initiated by user program.\n");
                interrupt->Halt();
                break;
            case SC_Exit: {  // 系统调用：退出
                int status = machine->ReadRegister(4);
                DEBUG('u', "Execute system call of Exit(%d)\n", status);
                DEBUG('u', "User program exited with status %d\n", status);
                currentThread->Finish();
                break;
            }
            case SC_Exec:  // 系统调用：执行
                HandleExec();
                advancedPC();
                break;
            case SC_PrintInt: {  // 系统调用：打印
                int val = machine->ReadRegister(4);
                printf("%d\n", val);
                machine->WriteRegister(2, 0);  // 返回值为空
                advancedPC();
                break;
            }
            default:  // 默认
                printf("Unexpected syscall %d\n", type);
                ASSERT(FALSE);
                advancedPC();
                break;
        }
    } 
    else if (which == PageFaultException) {  // 页错误处理分支
        int faultAddr = machine->ReadRegister(BadVAddrReg);
        // DEBUG('v', "PageFaultException at address 0x%x\n", faultAddr);
        AddrSpace *space = currentThread->space;
        space->HandlePageFault(faultAddr);
    }
    else { // 其它错误
        printf("Unexpected user mode exception %d %d\n", which, type);
        ASSERT(FALSE);
    }
}
